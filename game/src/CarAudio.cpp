#include "CarAudio.h"

#include <redline/Audio.h>
#include <redline/Log.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox {

using redline::audio::Voice;

namespace {

constexpr float kTwoPi = 6.28318531f;

// Tiny fast random numbers for the audio thread.
struct Noise {
    uint32_t state;
    explicit Noise(uint32_t seed) : state(seed * 747796405u + 2891336453u) {}
    float next() // -1..1
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return float(int32_t(state)) * (1.0f / 2147483648.0f);
    }
    float unit() { return next() * 0.5f + 0.5f; }
};

// One-pole low-pass filter.
struct LowPass {
    float y = 0.0f;
    float run(float x, float cutoffHz, float sr)
    {
        const float a = 1.0f - std::exp(-kTwoPi * cutoffHz / sr);
        y += (x - y) * a;
        return y;
    }
};

// Resonant band-pass (state-variable filter).
struct BandPass {
    float low = 0.0f, band = 0.0f;
    float run(float x, float centreHz, float q, float sr)
    {
        const float f = 2.0f * std::sin(3.14159265f * std::min(centreHz, sr * 0.2f) / sr);
        const float high = x - low - band / q;
        band += f * high;
        low += f * band;
        return band;
    }
};

// Follows a target smoothly (no zipper noise when a value jumps).
struct Smoothed {
    float value = 0.0f;
    void toward(float target, float rate) { value += (target - value) * rate; }
};

void panStereo(float* out, float s, float pan)
{
    const float a = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * 0.25f * 3.14159265f;
    out[0] += s * std::cos(a);
    out[1] += s * std::sin(a);
}

} // namespace

// ---------------------------------------------------------------------------
// Engine

class EngineVoice final : public Voice {
public:
    std::atomic<float> rpm{800.0f}, load{0.0f}, volume{0.0f}, pan{0.0f}, redline{6500.0f};

    EngineVoice(EngineSound type, int cylinders, uint32_t seed) : m_type(type), m_cyl(std::max(cylinders, 1)), m_rng(seed)
    {
        // Each cylinder's exhaust pulse is a little different; a cross-plane
        // V8's firing pattern makes the two banks lumpy (the "burble").
        for (int i = 0; i < 16; ++i)
            m_pattern[i] = 0.85f + 0.3f * m_rng.unit();
        if (type == EngineSound::V8)
            for (int i = 0; i < 8; ++i)
                m_pattern[i] *= (i == 0 || i == 3 || i == 4 || i == 6) ? 1.25f : 0.8f;
        switch (type) {
        case EngineSound::Inline4: m_res = 210.0f; m_resRpm = 0.035f; m_decay = 0.006f; m_bright = 3200.0f; break;
        case EngineSound::V6: m_res = 150.0f; m_resRpm = 0.03f; m_decay = 0.008f; m_bright = 2600.0f; break;
        case EngineSound::V8: m_res = 90.0f; m_resRpm = 0.022f; m_decay = 0.011f; m_bright = 1900.0f; break;
        case EngineSound::Flat6: m_res = 240.0f; m_resRpm = 0.045f; m_decay = 0.005f; m_bright = 4200.0f; break;
        case EngineSound::Inline6: m_res = 170.0f; m_resRpm = 0.03f; m_decay = 0.007f; m_bright = 3000.0f; break;
        case EngineSound::Electric: break;
        }
    }

    void render(float* out, int frames, float sr) override
    {
        const float smooth = 1.0f - std::exp(-1.0f / (0.025f * sr));
        for (int n = 0; n < frames; ++n) {
            m_rpm.toward(rpm.load(std::memory_order_relaxed), smooth);
            m_load.toward(load.load(std::memory_order_relaxed), smooth * 0.5f);
            m_vol.toward(volume.load(std::memory_order_relaxed), smooth);
            m_pan.toward(pan.load(std::memory_order_relaxed), smooth);
            const float s = m_type == EngineSound::Electric ? electric(sr) : combustion(sr);
            panStereo(out + n * 2, s * m_vol.value, m_pan.value);
        }
    }

private:
    float combustion(float sr)
    {
        const float rpmNow = std::max(m_rpm.value, 300.0f);
        const float load = std::clamp(m_load.value, 0.0f, 1.0f);
        const float rev = std::clamp(rpmNow / std::max(redline.load(), 1000.0f), 0.0f, 1.2f);
        // Four-stroke: every cylinder fires once per two turns of the crank.
        const double cyclesPerSecond = double(rpmNow) / 60.0 / 2.0;
        m_crank += cyclesPerSecond / double(sr);
        const double firing = std::floor(m_crank * double(m_cyl));
        if (firing != m_lastFiring) {
            m_lastFiring = firing;
            const int cyl = int(std::fmod(firing, double(m_cyl)));
            Pulse p;
            p.t = 0.0f;
            p.amp = (0.32f + 0.68f * load) * m_pattern[cyl % 16] * (0.92f + 0.16f * m_rng.unit());
            p.freq = (m_res + rpmNow * m_resRpm) * (0.97f + 0.06f * m_rng.unit());
            p.decay = m_decay * (1.15f - 0.5f * rev);
            // Lifting off at high revs: unburnt fuel pops in the exhaust.
            if (load < 0.05f && rev > 0.55f && m_rng.unit() < 0.04f && m_type != EngineSound::Inline4)
                p.amp *= 2.4f;
            m_pulses[m_next] = p;
            m_next = (m_next + 1) % kPulses;
        }
        float x = 0.0f;
        const float dt = 1.0f / sr;
        for (Pulse& p : m_pulses) {
            if (p.amp <= 0.0f)
                continue;
            const float env = std::exp(-p.t / p.decay);
            if (env < 0.002f) {
                p.amp = 0.0f;
                continue;
            }
            const float ph = kTwoPi * p.freq * p.t;
            x += p.amp * env * (std::sin(ph) + 0.45f * std::sin(ph * 2.07f) + 0.2f * std::sin(ph * 3.3f));
            x += p.amp * 0.5f * std::exp(-p.t / 0.0012f); // the sharp crack at the start of each pulse
            p.t += dt;
        }
        // Intake roar and mechanical hiss grow with revs and throttle.
        const float hiss = m_rng.next() * (0.04f + 0.18f * load * rev);
        x += m_hissFilter.run(hiss, 900.0f + 2500.0f * rev, sr);
        // Muffler: darker when cruising, brighter at full throttle and high revs.
        const float cutoff = m_bright * (0.35f + 0.5f * load + 0.4f * rev);
        x = m_lp2.run(m_lp1.run(x, cutoff, sr), cutoff * 1.4f, sr);
        return x * 0.55f;
    }

    float electric(float sr)
    {
        const float rpmNow = std::max(m_rpm.value, 0.0f);
        const float load = std::clamp(m_load.value, 0.0f, 1.0f);
        const float f = rpmNow / 60.0f * 3.0f; // motor poles: a rising whine
        m_phase += f / sr;
        m_phase -= std::floor(m_phase);
        m_phase2 += f * 7.1f / sr;
        m_phase2 -= std::floor(m_phase2);
        const float speedish = std::clamp(rpmNow / 9000.0f, 0.0f, 1.0f);
        float x = std::sin(kTwoPi * m_phase) * (0.05f + 0.35f * load) * speedish;
        x += std::sin(kTwoPi * m_phase2) * 0.04f * load * speedish; // inverter whistle
        x += m_hissFilter.run(m_rng.next(), 400.0f, sr) * 0.05f * speedish;
        return x;
    }

    struct Pulse {
        float t = 0.0f, amp = 0.0f, freq = 100.0f, decay = 0.01f;
    };
    static constexpr int kPulses = 24;

    EngineSound m_type;
    int m_cyl;
    Noise m_rng;
    float m_pattern[16];
    float m_res = 150.0f, m_resRpm = 0.03f, m_decay = 0.008f, m_bright = 2500.0f;
    Smoothed m_rpm{800.0f}, m_load, m_vol, m_pan;
    double m_crank = 0.0, m_lastFiring = -1.0;
    Pulse m_pulses[kPulses];
    int m_next = 0;
    LowPass m_lp1, m_lp2, m_hissFilter;
    float m_phase = 0.0f, m_phase2 = 0.0f;
};

// ---------------------------------------------------------------------------
// Tyres, road and wind

class TyreVoice final : public Voice {
public:
    std::atomic<float> skid{0.0f}, speed{0.0f}, volume{0.0f};

    explicit TyreVoice(uint32_t seed) : m_rng(seed) {}

    void render(float* out, int frames, float sr) override
    {
        const float smooth = 1.0f - std::exp(-1.0f / (0.04f * sr));
        for (int n = 0; n < frames; ++n) {
            m_skid.toward(skid.load(std::memory_order_relaxed), smooth);
            m_speed.toward(speed.load(std::memory_order_relaxed), smooth);
            m_vol.toward(volume.load(std::memory_order_relaxed), smooth);
            const float noise = m_rng.next();
            // Squeal: rubber stick-slip, a wavering whistle around 1 kHz.
            m_wobble += (5.0f + 3.0f * m_rng.unit()) / sr;
            const float centre = 820.0f + 260.0f * m_skid.value + 70.0f * std::sin(kTwoPi * m_wobble);
            float squeal = m_squeal.run(noise, centre, 14.0f, sr) * 1.4f;
            squeal += m_squeal2.run(noise, centre * 1.9f, 10.0f, sr) * 0.5f;
            const float skidAmount = std::pow(std::clamp(m_skid.value, 0.0f, 1.0f), 1.3f);
            // Road roar (low) and wind (higher, grows with speed squared).
            const float v = std::clamp(m_speed.value / 40.0f, 0.0f, 1.5f);
            const float roar = m_roar2.run(m_roar.run(noise, 260.0f, sr), 380.0f, sr) * 1.6f * v;
            const float wind = m_wind.run(noise, 700.0f + 500.0f * v, 1.2f, sr) * 0.22f * v * v;
            const float s = (squeal * skidAmount * 0.35f + roar + wind) * m_vol.value;
            out[n * 2] += s;
            out[n * 2 + 1] += s;
        }
    }

private:
    Noise m_rng;
    Smoothed m_skid, m_speed, m_vol;
    BandPass m_squeal, m_squeal2, m_wind;
    LowPass m_roar, m_roar2;
    float m_wobble = 0.0f;
};

// ---------------------------------------------------------------------------
// Horn: two notes a third apart, like a real dual-tone horn.

class HornVoice final : public Voice {
public:
    std::atomic<bool> on{false};
    std::atomic<float> volume{0.5f};

    void render(float* out, int frames, float sr) override
    {
        for (int n = 0; n < frames; ++n) {
            const float target = on.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
            m_env += (target - m_env) * (1.0f - std::exp(-1.0f / (0.012f * sr)));
            if (m_env < 1e-4f && target == 0.0f)
                continue;
            m_p1 += 415.0f / sr;
            m_p2 += 520.0f / sr;
            m_p1 -= std::floor(m_p1);
            m_p2 -= std::floor(m_p2);
            // Buzzy (square-ish) tones, softened by the horn's trumpet.
            float x = std::tanh(std::sin(kTwoPi * m_p1) * 4.0f) + std::tanh(std::sin(kTwoPi * m_p2) * 4.0f);
            x = m_lp.run(x, 2400.0f, sr);
            const float s = x * 0.16f * m_env * volume.load(std::memory_order_relaxed);
            out[n * 2] += s;
            out[n * 2 + 1] += s;
        }
    }

private:
    float m_env = 0.0f, m_p1 = 0.0f, m_p2 = 0.0f;
    LowPass m_lp;
};

// ---------------------------------------------------------------------------
// A siren: a swept tone through a horn speaker. Police wail up and down,
// ambulances go hi-lo, fire engines wind up slowly like the old mechanical ones.

class SirenVoice final : public Voice {
public:
    std::atomic<float> gain{0.0f};
    std::atomic<float> pan{0.0f};
    std::atomic<int> kind{0};

    void render(float* out, int frames, float sr) override
    {
        const float g = gain.load(std::memory_order_relaxed), p = pan.load(std::memory_order_relaxed);
        const int k = kind.load(std::memory_order_relaxed);
        for (int n = 0; n < frames; ++n) {
            m_gain += (g - m_gain) * (1.0f - std::exp(-1.0f / (0.05f * sr)));
            m_pan += (p - m_pan) * (1.0f - std::exp(-1.0f / (0.05f * sr)));
            m_t += 1.0f / sr;
            if (m_gain < 1e-4f)
                continue;
            float f;
            if (k == 1) {
                f = std::fmod(m_t, 1.2f) < 0.6f ? 960.0f : 770.0f;
            } else if (k == 2) {
                const float c = std::fmod(m_t, 7.0f) / 7.0f;
                f = 420.0f + 720.0f * (c < 0.7f ? std::sqrt(c / 0.7f) : 1.0f - (c - 0.7f) / 0.3f);
            } else {
                f = 680.0f + 640.0f * (0.5f - 0.5f * std::cos(kTwoPi * m_t / 4.4f));
            }
            m_phase += f / sr;
            m_phase -= std::floor(m_phase);
            float x = std::tanh(std::sin(kTwoPi * m_phase) * (k == 2 ? 2.0f : 3.2f));
            if (k == 2)
                x += 0.35f * (2.0f * m_phase - 1.0f); // the growl of the rotor
            x = m_lp.run(x, 3800.0f, sr);
            panStereo(out + n * 2, x * 0.11f * m_gain, m_pan);
        }
    }

private:
    float m_gain = 0.0f, m_pan = 0.0f, m_t = 0.0f, m_phase = 0.0f;
    LowPass m_lp;
};

// ---------------------------------------------------------------------------
// A crash: a heavy thump, ringing panels, crunching metal, and glass.

class CrashVoice final : public Voice {
public:
    CrashVoice(float strength, bool glass, float pan, float gain, uint32_t seed)
        : m_strength(std::clamp(strength, 0.0f, 1.0f)), m_glass(glass), m_pan(pan), m_gain(gain), m_rng(seed)
    {
        for (Mode& m : m_modes) {
            m.freq = 160.0f + 2400.0f * m_rng.unit() * m_rng.unit();
            m.decay = 0.06f + 0.5f * m_rng.unit();
            m.amp = (0.2f + 0.8f * m_rng.unit()) * 0.12f;
        }
        for (float& t : m_pingTimes)
            t = m_rng.unit() * m_rng.unit() * 0.7f;
    }

    void render(float* out, int frames, float sr) override
    {
        const float dt = 1.0f / sr;
        for (int n = 0; n < frames; ++n) {
            const float t = m_t;
            const float noise = m_rng.next();
            float x = 0.0f;
            x += m_thump.run(noise, 180.0f, sr) * 3.0f * std::exp(-t / 0.06f);
            x += std::sin(kTwoPi * 55.0f * t) * 0.5f * std::exp(-t / 0.12f);
            x += m_crunch.run(noise, 1800.0f, 1.5f, sr) * 0.5f * std::exp(-t / (0.08f + 0.15f * m_strength));
            for (const Mode& m : m_modes)
                x += std::sin(kTwoPi * m.freq * t) * m.amp * std::exp(-t / m.decay);
            if (m_glass)
                for (float pt : m_pingTimes)
                    if (t >= pt) {
                        const float u = t - pt;
                        x += std::sin(kTwoPi * (3500.0f + 4000.0f * std::fmod(pt * 97.0f, 1.0f)) * u) * 0.07f *
                             std::exp(-u / 0.025f);
                    }
            panStereo(out + n * 2, x * m_gain * (0.25f + 0.75f * m_strength), m_pan);
            m_t += dt;
        }
    }
    bool finished() const override { return m_t > 1.6f; }

private:
    struct Mode {
        float freq, decay, amp;
    };
    float m_strength;
    bool m_glass;
    float m_pan, m_gain;
    Noise m_rng;
    Mode m_modes[7];
    float m_pingTimes[28];
    float m_t = 0.0f;
    LowPass m_thump;
    BandPass m_crunch;
};


// ---------------------------------------------------------------------------
// Another driver's horn: a short (or long, angry) blast, placed in the street.

class HornBlipVoice final : public Voice {
public:
    HornBlipVoice(float seconds, float pitch, float pan, float gain) : m_len(seconds), m_pitch(pitch), m_pan(pan), m_gain(gain) {}

    void render(float* out, int frames, float sr) override
    {
        const float dt = 1.0f / sr;
        for (int n = 0; n < frames; ++n) {
            const float target = m_t < m_len ? 1.0f : 0.0f;
            m_env += (target - m_env) * (1.0f - std::exp(-1.0f / (0.012f * sr)));
            m_p1 += 400.0f * m_pitch * dt;
            m_p2 += 505.0f * m_pitch * dt;
            m_p1 -= std::floor(m_p1);
            m_p2 -= std::floor(m_p2);
            float x = std::tanh(std::sin(kTwoPi * m_p1) * 4.0f) + std::tanh(std::sin(kTwoPi * m_p2) * 4.0f);
            x = m_lp.run(x, 2200.0f, sr);
            panStereo(out + n * 2, x * 0.13f * m_env * m_gain, m_pan);
            m_t += dt;
        }
    }
    bool finished() const override { return m_t > m_len + 0.2f; }

private:
    float m_len, m_pitch, m_pan, m_gain;
    float m_t = 0.0f, m_env = 0.0f, m_p1 = 0.0f, m_p2 = 0.25f;
    LowPass m_lp;
};

// A pistol shot: a sharp crack, a low boom, and the echo off the buildings.

class GunshotVoice final : public Voice {
public:
    GunshotVoice(float pan, float gain, uint32_t seed) : m_pan(pan), m_gain(gain), m_rng(seed) {}

    void render(float* out, int frames, float sr) override
    {
        const float dt = 1.0f / sr;
        for (int n = 0; n < frames; ++n) {
            const float t = m_t;
            const float noise = m_rng.next();
            float x = 0.0f;
            // The crack: bright noise, gone in a few milliseconds.
            x += (noise - m_crackLp.run(noise, 900.0f, sr)) * 1.6f * std::exp(-t / 0.006f);
            // The boom.
            x += m_boomLp.run(noise, 260.0f, sr) * 5.0f * std::exp(-t / 0.05f);
            x += std::sin(kTwoPi * 70.0f * t) * 0.6f * std::exp(-t / 0.09f);
            // Echoes from the street walls, softer and duller each time.
            for (int e = 1; e <= 4; ++e) {
                const float te = t - 0.11f * float(e) - 0.03f * float(e * e);
                if (te > 0.0f)
                    x += m_echoLp[e - 1].run(noise, 1400.0f / float(e), sr) * 1.4f / float(e + 1) * std::exp(-te / 0.09f);
            }
            panStereo(out + n * 2, std::tanh(x) * 0.8f * m_gain, m_pan);
            m_t += dt;
        }
    }
    bool finished() const override { return m_t > 1.4f; }

private:
    float m_pan, m_gain;
    Noise m_rng;
    float m_t = 0.0f;
    LowPass m_crackLp, m_boomLp, m_echoLp[4];
};

// ---------------------------------------------------------------------------

CarAudio::CarAudio(redline::audio::AudioDevice& device) : m_device(device)
{
    m_tyres = std::make_shared<TyreVoice>(7u);
    m_horn = std::make_shared<HornVoice>();
    m_device.add(m_tyres);
    m_device.add(m_horn);
    for (auto& v : m_sirens) {
        v = std::make_shared<SirenVoice>();
        m_device.add(v);
    }
}

CarAudio::~CarAudio()
{
    if (m_engine)
        m_device.remove(m_engine.get());
    m_device.remove(m_tyres.get());
    m_device.remove(m_horn.get());
    for (auto& v : m_sirens)
        m_device.remove(v.get());
}

void CarAudio::sirens(const std::vector<SirenSource>& sources, const glm::vec3& listener, const glm::vec3& listenerRight)
{
    // The two nearest.
    const SirenSource* best[2] = {nullptr, nullptr};
    float dist[2] = {1e30f, 1e30f};
    for (const SirenSource& s : sources) {
        const float d = glm::length(s.position - listener);
        if (d < dist[0]) {
            best[1] = best[0];
            dist[1] = dist[0];
            best[0] = &s;
            dist[0] = d;
        } else if (d < dist[1]) {
            best[1] = &s;
            dist[1] = d;
        }
    }
    for (int i = 0; i < 2; ++i) {
        SirenVoice& v = *m_sirens[i];
        if (!best[i]) {
            v.gain = 0.0f;
            continue;
        }
        const glm::vec3 d = best[i]->position - listener;
        const float len = glm::length(d);
        v.kind = best[i]->kind;
        v.pan = len > 0.5f ? glm::dot(d / len, listenerRight) * 0.7f : 0.0f;
        v.gain = 1.0f / (1.0f + (len / 45.0f) * (len / 45.0f)); // sirens carry
    }
}

void CarAudio::events(const std::vector<HornEvent>& horns, const std::vector<glm::vec3>& shots, const glm::vec3& listener,
                      const glm::vec3& listenerRight)
{
    auto panOf = [&](const glm::vec3& p) {
        const glm::vec3 d = p - listener;
        const float len = glm::length(d);
        return len > 0.5f ? glm::dot(d / len, listenerRight) * 0.7f : 0.0f;
    };
    for (const HornEvent& h : horns) {
        const float d = glm::length(h.position - listener);
        const float gain = 1.0f / (1.0f + (d / 14.0f) * (d / 14.0f));
        if (gain > 0.02f)
            m_device.add(std::make_shared<HornBlipVoice>(h.seconds, h.pitch, panOf(h.position), gain));
    }
    for (const glm::vec3& p : shots) {
        const float d = glm::length(p - listener);
        m_device.add(std::make_shared<GunshotVoice>(panOf(p), 1.0f / (1.0f + d / 25.0f), ++m_seed));
    }
}

void CarAudio::update(const Car* car, const std::vector<CrashEvent>& crashes, const glm::vec3& listener,
                      const glm::vec3& listenerRight, bool horn, float /*dt*/)
{
    auto distanceGain = [&](const glm::vec3& p) {
        const float d = glm::length(p - listener);
        return 1.0f / (1.0f + (d / 12.0f) * (d / 12.0f));
    };
    auto panOf = [&](const glm::vec3& p) {
        const glm::vec3 d = p - listener;
        const float len = glm::length(d);
        return len > 0.5f ? glm::dot(d / len, listenerRight) * 0.7f : 0.0f;
    };

    // Engine: a voice for the car being driven.
    const uint32_t id = car ? car->id : 0;
    if (id != m_engineCar) {
        if (m_engine) {
            m_device.remove(m_engine.get());
            m_engine.reset();
        }
        if (car) {
            const CarDesign& d = carCatalogue()[size_t(car->model)];
            m_engine = std::make_shared<EngineVoice>(d.sound, d.cylinders, ++m_seed);
            m_engine->redline = d.physics.redlineRpm;
            m_device.add(m_engine);
        }
        m_engineCar = id;
    }
    if (car && m_engine) {
        const auto& s = car->vehicle->state();
        m_engine->rpm = s.rpm;
        m_engine->load = s.throttle;
        m_engine->volume = 0.9f * std::min(1.0f, distanceGain(car->current.position) * 1.5f);
        m_engine->pan = panOf(car->current.position) * 0.4f;

        float skid = 0.0f;
        const float speed = glm::length(s.velocity);
        for (const auto& w : car->wheels) {
            if (!w.onGround)
                continue;
            const float lateral = std::max(0.0f, glm::degrees(w.lateralSlip) - 7.0f) / 18.0f;
            const float longitudinal = std::max(0.0f, w.longitudinalSlip - 0.18f) * 1.6f;
            skid = std::max(skid, std::min(lateral, 1.0f) * std::min(speed / 4.0f, 1.0f) + std::min(longitudinal, 1.0f));
        }
        m_tyres->skid = std::min(skid, 1.0f);
        m_tyres->speed = s.wheelsOnGround > 0 ? speed : speed * 0.3f;
        m_tyres->volume = 0.8f;
    } else {
        m_tyres->volume = 0.0f;
        m_tyres->skid = 0.0f;
    }
    m_horn->on = horn && car != nullptr;

    for (const CrashEvent& e : crashes) {
        const float gain = distanceGain(e.position) * (e.involvesPlayer ? 1.6f : 1.0f);
        if (gain < 0.02f)
            continue;
        m_device.add(std::make_shared<CrashVoice>(e.speed / 20.0f, e.glass, panOf(e.position), gain, ++m_seed));
    }
}

bool renderCarAudioDemo(const std::string& path)
{
    redline::audio::AudioDevice mixer(false);
    const int sr = int(mixer.sampleRate());
    std::vector<float> all;
    std::vector<float> block(size_t(512 * 2));
    auto run = [&](float seconds, const auto& setParams) {
        const int blocks = int(seconds * float(sr) / 512.0f);
        for (int b = 0; b < blocks; ++b) {
            setParams(float(b) / float(blocks));
            std::fill(block.begin(), block.end(), 0.0f);
            mixer.mix(block.data(), 512);
            all.insert(all.end(), block.begin(), block.end());
        }
    };
    // Each engine: idle, a full-throttle pull through the revs with gear changes, then lifting off.
    for (const CarDesign& d : carCatalogue()) {
        if (d.make == "Hondon't" || d.make == "BMV")
            continue; // same sound as another model; keep the file short
        auto engine = std::make_shared<EngineVoice>(d.sound, d.cylinders, 11u);
        engine->redline = d.physics.redlineRpm;
        engine->volume = 0.9f;
        mixer.add(engine);
        const float idle = d.physics.idleRpm, top = d.physics.shiftUpRpm;
        run(1.0f, [&](float) { engine->rpm = idle; engine->load = 0.0f; });
        for (int gear = 0; gear < 3; ++gear)
            run(1.1f + 0.4f * float(gear), [&](float u) {
                const float from = gear == 0 ? idle * 1.6f : top * 0.62f;
                engine->rpm = from + (top - from) * u;
                engine->load = 1.0f;
            });
        run(1.2f, [&](float u) { engine->rpm = top - (top - idle * 1.3f) * u; engine->load = 0.0f; });
        mixer.remove(engine.get());
        run(0.3f, [](float) {});
    }
    // A handbrake slide, then a crash.
    auto tyres = std::make_shared<TyreVoice>(3u);
    tyres->volume = 0.8f;
    mixer.add(tyres);
    run(2.0f, [&](float u) { tyres->speed = 25.0f - 15.0f * u; tyres->skid = u < 0.15f ? u / 0.15f : 1.0f - 0.6f * u; });
    mixer.remove(tyres.get());
    mixer.add(std::make_shared<CrashVoice>(0.9f, true, 0.0f, 1.2f, 5u));
    run(1.8f, [](float) {});
    auto horn = std::make_shared<HornVoice>();
    mixer.add(horn);
    run(0.8f, [&](float u) { horn->on = u < 0.7f; });
    return redline::audio::writeWav(path, all, sr);
}

} // namespace sandbox
