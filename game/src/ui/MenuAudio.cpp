#include "ui/MenuAudio.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace sandbox::ui {

namespace {

constexpr float kTau = 6.2831853f;

struct Noise {
    uint32_t s = 0x9E3779B9u;
    float next()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return float(s) / 2147483648.0f - 1.0f;
    }
};

// One-pole low-pass filter.
struct LowPass {
    float y = 0.0f;
    float run(float x, float cutoff, float sr)
    {
        const float a = 1.0f - std::exp(-kTau * cutoff / sr);
        y += (x - y) * a;
        return y;
    }
};

float saw(float phase) { return 2.0f * (phase - std::floor(phase)) - 1.0f; }

float midiHz(float note) { return 440.0f * std::pow(2.0f, (note - 69.0f) / 12.0f); }

// A stereo echo with a fixed maximum length (allocated once, up front).
struct Echo {
    std::vector<float> left, right;
    size_t pos = 0;
    void init(size_t samples)
    {
        left.assign(samples, 0.0f);
        right.assign(samples, 0.0f);
    }
    // Ping-pong: the left echo comes back on the right and the other way round.
    void run(float& l, float& r, size_t delay, float feedback, float mix)
    {
        if (left.empty())
            return;
        delay = std::min(delay, left.size() - 1);
        const size_t read = (pos + left.size() - delay) % left.size();
        const float dl = left[read], dr = right[read];
        left[pos] = l + dr * feedback;
        right[pos] = r + dl * feedback;
        pos = (pos + 1) % left.size();
        l += dl * mix;
        r += dr * mix;
    }
};

} // namespace

// --- The menu theme ---------------------------------------------------------
// 92 BPM in A minor, Am - F - C - G. Pads and bass first, then drums, then an
// arpeggio; after the first pass it loops the full part.
class MenuMusic final : public redline::audio::Voice {
public:
    std::atomic<float> level{0.0f};
    std::atomic<bool> muffled{false};

    redline::audio::Bus bus() const override { return redline::audio::Bus::Music; }

    void render(float* out, int frames, float sr) override
    {
        if (m_echo.left.empty())
            m_echo.init(size_t(sr * 1.0f));
        const float target = level.load();
        const float muffle = muffled.load() ? 1.0f : 0.0f;
        const float beat = 60.0f / 92.0f;
        const float sixteenth = beat / 4.0f;
        const size_t echoDelay = size_t(sixteenth * 3.0f * sr);
        static const float chords[4][3] = {{57, 60, 64}, {53, 57, 60}, {48, 52, 55}, {55, 59, 62}}; // Am F C G
        static const float roots[4] = {45, 41, 48, 43};
        for (int i = 0; i < frames; ++i) {
            m_gain += (target - m_gain) * (1.0f / (sr * 0.8f)); // ~1 s fades
            m_muffle += (muffle - m_muffle) * (1.0f / (sr * 0.3f));
            if (m_gain < 1e-4f && target <= 0.0f) {
                // Silent: hold the song where it is.
                continue;
            }
            const double t = m_time;
            m_time += 1.0 / double(sr);
            const float bars = float(t / double(beat * 4.0f));
            int bar = int(bars);
            if (bar >= 16)
                bar = 4 + (bar - 4) % 12; // the first four bars (pads alone) play once
            const int chord = bar % 4;
            const float inBar = bars - std::floor(bars);
            const float beatPos = inBar * 4.0f;            // 0..4
            const float inBeat = beatPos - std::floor(beatPos);
            const int step16 = int(inBar * 16.0f);
            const float in16 = inBar * 16.0f - float(step16);

            float l = 0.0f, r = 0.0f;
            // Pad: two slightly detuned saws per note, slowly opening and closing.
            {
                float pad = 0.0f;
                for (int n = 0; n < 3; ++n) {
                    const float f = midiHz(chords[chord][n]);
                    m_padPhase[n][0] += f * 0.997f / sr;
                    m_padPhase[n][1] += f * 1.003f / sr;
                    pad += saw(m_padPhase[n][0]) + saw(m_padPhase[n][1]);
                }
                const float lfo = 0.5f + 0.5f * std::sin(float(t) * 0.35f);
                const float cutoff = (600.0f + 900.0f * lfo) * (1.0f - 0.6f * m_muffle);
                pad = m_padLp2.run(m_padLp1.run(pad, cutoff, sr), cutoff, sr) * 0.055f;
                // Chord changes swell in rather than click.
                pad *= std::min(1.0f, inBar * 16.0f) * 0.7f + 0.3f;
                l += pad;
                r += pad;
            }
            // Bass: root on the eighths, a soft square through a filter.
            {
                const float f = midiHz(roots[chord]);
                m_bassPhase += f / sr;
                const float eighth = inBar * 8.0f - std::floor(inBar * 8.0f);
                const float env = std::exp(-eighth * 3.0f) * 0.8f + 0.2f;
                float b = std::sin(m_bassPhase * kTau) * 0.8f + (saw(m_bassPhase) > 0.0f ? 0.25f : -0.25f);
                b = m_bassLp.run(b, 380.0f, sr) * env * 0.22f;
                l += b;
                r += b;
            }
            const bool drums = bar >= 4;
            if (drums) {
                // Kick on 1 and 3.
                const int beatIndex = int(beatPos);
                if (beatIndex == 0 || beatIndex == 2) {
                    const float k = inBeat * beat; // seconds into the beat
                    const float f = 45.0f + 90.0f * std::exp(-k * 28.0f);
                    m_kickPhase += f / sr;
                    const float kick = std::sin(m_kickPhase * kTau) * std::exp(-k * 7.0f) * 0.42f;
                    l += kick;
                    r += kick;
                } else {
                    m_kickPhase = 0.0f;
                    // Clap on 2 and 4.
                    const float k = inBeat * beat;
                    const float n = m_noise.next();
                    const float clap = (n - m_clapLp.run(n, 900.0f, sr)) * std::exp(-k * 22.0f) * 0.16f;
                    l += clap * 0.9f;
                    r += clap * 1.1f;
                    m_sendL += clap * 0.4f;
                    m_sendR += clap * 0.4f;
                }
                // Hats on the off-beat eighths.
                const float eighth = inBar * 8.0f;
                if (int(eighth) % 2 == 1) {
                    const float k = (eighth - std::floor(eighth)) * beat * 0.5f;
                    const float n = m_noise.next();
                    const float hat = (n - m_hatLp.run(n, 6000.0f, sr)) * std::exp(-k * 60.0f) * 0.06f * (1.0f - m_muffle);
                    l += hat * 0.7f;
                    r += hat;
                }
            }
            if (bar >= 8) {
                // Arpeggio: the chord's notes up and down, an octave higher, plucked.
                static const int pattern[8] = {0, 1, 2, 1, 0, 2, 1, 2};
                const float note = chords[chord][pattern[step16 % 8]] + 12.0f + ((step16 / 8) % 2 ? 12.0f : 0.0f);
                const float f = midiHz(note);
                m_arpPhase += f / sr;
                const float k = in16 * sixteenth;
                float a = std::sin(m_arpPhase * kTau) + 0.3f * std::sin(m_arpPhase * kTau * 2.0f);
                a *= std::exp(-k * 18.0f) * 0.07f * (1.0f - 0.7f * m_muffle);
                l += a * 0.8f;
                r += a * 0.6f;
                m_sendL += a * 0.9f;
                m_sendR += a * 0.9f;
            }
            // Echo on the sends.
            float el = m_sendL, er = m_sendR;
            m_sendL = m_sendR = 0.0f;
            const float dryL = el, dryR = er;
            m_echo.run(el, er, echoDelay, 0.42f, 1.0f);
            l += (el - dryL) * 0.5f;
            r += (er - dryR) * 0.5f;

            out[i * 2] += l * m_gain;
            out[i * 2 + 1] += r * m_gain;
        }
    }

private:
    double m_time = 0.0;
    float m_gain = 0.0f, m_muffle = 0.0f;
    float m_padPhase[3][2] = {};
    float m_bassPhase = 0.0f, m_kickPhase = 0.0f, m_arpPhase = 0.0f;
    float m_sendL = 0.0f, m_sendR = 0.0f;
    LowPass m_padLp1, m_padLp2, m_bassLp, m_clapLp, m_hatLp;
    Noise m_noise;
    Echo m_echo;
};

namespace {

// --- The logo sting -----------------------------------------------------------
class Sting final : public redline::audio::Voice {
public:
    redline::audio::Bus bus() const override { return redline::audio::Bus::Music; }
    bool finished() const override { return m_time > 5.5; }

    void render(float* out, int frames, float sr) override
    {
        if (m_echo.left.empty())
            m_echo.init(size_t(sr * 0.8f));
        const float hit = MenuAudio::kStingHit;
        for (int i = 0; i < frames; ++i) {
            const float t = float(m_time);
            m_time += 1.0 / double(sr);
            float l = 0.0f, r = 0.0f;
            if (t < hit + 0.08f) {
                // The rev: a six-cylinder's firing note climbing toward the red line.
                const float x = std::clamp(t / hit, 0.0f, 1.0f);
                const float rpm = 900.0f + 7600.0f * std::pow(x, 1.7f);
                const float f = rpm / 60.0f * 3.0f; // three firing pulses per turn
                m_revPhase += f / sr;
                float e = saw(m_revPhase) * 0.6f + saw(m_revPhase * 0.5f) * 0.4f + m_noise.next() * 0.15f;
                e = std::tanh(e * (2.0f + 3.0f * x));
                e = m_revLp.run(e, 400.0f + 3500.0f * x, sr);
                float env = std::min(1.0f, t / 0.15f) * (0.25f + 0.55f * x);
                if (t > hit)
                    env *= std::max(0.0f, 1.0f - (t - hit) / 0.08f);
                l += e * env * 0.6f;
                r += e * env * 0.6f;
            }
            if (t >= hit) {
                const float k = t - hit;
                // Sub drop.
                const float f = 30.0f + 50.0f * std::exp(-k * 6.0f);
                m_subPhase += f / sr;
                const float sub = std::sin(m_subPhase * kTau) * std::exp(-k * 2.2f) * 0.75f;
                // Impact: a burst of filtered noise.
                const float n = m_noise.next();
                const float crack = m_hitLp.run(n, 2200.0f, sr) * std::exp(-k * 14.0f) * 0.9f;
                // The chord stab: A minor, wide and detuned, fading out slowly.
                static const float notes[5] = {45, 52, 57, 60, 64};
                float stabL = 0.0f, stabR = 0.0f;
                for (int v = 0; v < 5; ++v) {
                    const float fv = midiHz(notes[v]);
                    m_stabPhase[v][0] += fv * 0.996f / sr;
                    m_stabPhase[v][1] += fv * 1.004f / sr;
                    stabL += saw(m_stabPhase[v][0]);
                    stabR += saw(m_stabPhase[v][1]);
                }
                const float cutoff = 300.0f + 4200.0f * std::exp(-k * 1.6f);
                stabL = m_stabLpL.run(stabL, cutoff, sr) * std::exp(-k * 0.9f) * 0.14f;
                stabR = m_stabLpR.run(stabR, cutoff, sr) * std::exp(-k * 0.9f) * 0.14f;
                float el = stabL + crack * 0.3f, er = stabR + crack * 0.3f;
                const float dl = el, dr = er;
                m_echo.run(el, er, size_t(sr * 0.29f), 0.45f, 1.0f);
                l += sub + crack + stabL + (el - dl) * 0.45f;
                r += sub + crack + stabR + (er - dr) * 0.45f;
            }
            out[i * 2] += l;
            out[i * 2 + 1] += r;
        }
    }

private:
    double m_time = 0.0;
    float m_revPhase = 0.0f, m_subPhase = 0.0f;
    float m_stabPhase[5][2] = {};
    LowPass m_revLp, m_hitLp, m_stabLpL, m_stabLpR;
    Noise m_noise;
    Echo m_echo;
};

// --- Interface clicks -------------------------------------------------------------
class Blip final : public redline::audio::Voice {
public:
    explicit Blip(UiSound kind) : m_kind(kind) {}
    redline::audio::Bus bus() const override { return redline::audio::Bus::Interface; }
    bool finished() const override { return m_time > 0.25; }

    void render(float* out, int frames, float sr) override
    {
        for (int i = 0; i < frames; ++i) {
            const float t = float(m_time);
            m_time += 1.0 / double(sr);
            float f = 0.0f, env = 0.0f, amp = 0.0f;
            switch (m_kind) {
            case UiSound::Move:
                f = 1700.0f - 300.0f * std::min(t / 0.03f, 1.0f);
                env = std::exp(-t * 90.0f);
                amp = 0.10f;
                break;
            case UiSound::Slider:
                f = 2600.0f;
                env = std::exp(-t * 160.0f);
                amp = 0.06f;
                break;
            case UiSound::Confirm:
                f = t < 0.06f ? 740.0f : 1110.0f;
                env = std::exp(-(t < 0.06f ? t : t - 0.06f) * 30.0f) * (t < 0.2f ? 1.0f : 0.0f);
                amp = 0.12f;
                break;
            case UiSound::Back:
                f = t < 0.06f ? 880.0f : 587.0f;
                env = std::exp(-(t < 0.06f ? t : t - 0.06f) * 34.0f) * (t < 0.2f ? 1.0f : 0.0f);
                amp = 0.10f;
                break;
            case UiSound::Error:
                f = 196.0f;
                env = t < 0.18f ? 1.0f - t / 0.18f : 0.0f;
                amp = 0.12f;
                break;
            }
            m_phase += f / sr;
            float s = std::sin(m_phase * kTau);
            if (m_kind == UiSound::Error)
                s = s > 0.0f ? 0.6f : -0.6f;
            s *= env * amp * std::min(1.0f, t * sr / 24.0f); // no click at the start
            out[i * 2] += s;
            out[i * 2 + 1] += s;
        }
    }

private:
    UiSound m_kind;
    double m_time = 0.0;
    float m_phase = 0.0f;
};

} // namespace

MenuAudio::MenuAudio(redline::audio::AudioDevice& device) : m_device(device), m_music(std::make_shared<MenuMusic>())
{
    m_device.add(m_music);
}

MenuAudio::~MenuAudio() { m_device.remove(m_music.get()); }

void MenuAudio::playSting() { m_device.add(std::make_shared<Sting>()); }

void MenuAudio::setMusic(float level, bool muffled)
{
    m_music->level = level;
    m_music->muffled = muffled;
}

void MenuAudio::play(UiSound sound) { m_device.add(std::make_shared<Blip>(sound)); }

bool renderMenuAudioDemo(const std::string& path)
{
    const int sr = 48000;
    std::vector<float> mix;
    auto renderVoice = [&](redline::audio::Voice& v, float seconds, size_t at) {
        const size_t frames = size_t(seconds * float(sr));
        if (mix.size() < (at + frames) * 2)
            mix.resize((at + frames) * 2, 0.0f);
        v.render(mix.data() + at * 2, int(frames), float(sr));
    };
    Sting sting;
    renderVoice(sting, 5.0f, 0);
    MenuMusic music;
    music.level = 1.0f;
    renderVoice(music, 60.0f, size_t(4 * sr));
    for (float& s : mix)
        s = std::tanh(s * 0.8f);
    return redline::audio::writeWav(path, mix, sr);
}

} // namespace sandbox::ui
