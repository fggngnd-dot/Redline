#include "GunAudio.h"

#include <redline/Audio.h>
#include <redline/Log.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::combat {

using redline::audio::Voice;
using Sound = GunAudio::Sound;

namespace {

constexpr float kTwoPi = 6.28318531f;

struct Noise {
    uint32_t state;
    explicit Noise(uint32_t seed) : state(seed * 747796405u + 2891336453u) {}
    float next()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return float(int32_t(state)) * (1.0f / 2147483648.0f);
    }
    float unit() { return next() * 0.5f + 0.5f; }
};

struct LowPass {
    float y = 0.0f;
    float run(float x, float hz, float sr)
    {
        y += (x - y) * (1.0f - std::exp(-kTwoPi * hz / sr));
        return y;
    }
};

struct HighPass {
    LowPass lp;
    float run(float x, float hz, float sr) { return x - lp.run(x, hz, sr); }
};

struct BandPass {
    float low = 0.0f, band = 0.0f;
    float run(float x, float hz, float q, float sr)
    {
        const float f = 2.0f * std::sin(3.14159265f * std::min(hz, sr * 0.2f) / sr);
        const float high = x - low - band / q;
        band += f * high;
        low += f * band;
        return band;
    }
};

float env(float t, float attack, float decay)
{
    if (t < 0.0f)
        return 0.0f;
    const float a = attack > 0.0f ? std::min(t / attack, 1.0f) : 1.0f;
    return a * std::exp(-t / decay);
}

// What a gun sounds like.
struct ShotRecipe {
    float crack;      // supersonic snap (rifles)
    float blast;      // muzzle blast loudness
    float blastDecay; // seconds
    float blastTone;  // its low-pass, Hz
    float thumpHz;    // the chest-thump body
    float thump;
    float thumpDecay;
    float action;     // the slide / bolt cycling right after
    float actionAt;   // seconds after the shot
    float pump;       // a pump shotgun racking the next shell
    float echo;       // how much of the street comes back
};

ShotRecipe recipe(Sound s)
{
    switch (s) {
    case Sound::SmgShot: return {0.25f, 0.85f, 0.022f, 3800.0f, 140.0f, 0.55f, 0.045f, 0.18f, 0.03f, 0.0f, 0.75f};
    case Sound::RifleShot: return {1.0f, 1.0f, 0.045f, 4200.0f, 95.0f, 0.9f, 0.08f, 0.22f, 0.045f, 0.0f, 1.0f};
    case Sound::ShotgunShot: return {0.35f, 1.15f, 0.07f, 2600.0f, 70.0f, 1.1f, 0.12f, 0.0f, 0.0f, 0.8f, 1.1f};
    default: return {0.35f, 0.95f, 0.03f, 3300.0f, 120.0f, 0.7f, 0.06f, 0.25f, 0.035f, 0.0f, 0.85f}; // pistol
    }
}

std::vector<float> bakeShot(const ShotRecipe& r, uint32_t seed, float sr)
{
    const float length = 1.6f;
    std::vector<float> dry(size_t(length * sr), 0.0f);
    Noise rng(seed);
    LowPass blastLp, blastLp2, crackLp;
    HighPass crackHp;
    BandPass actionBp, pumpBp, pumpBp2;
    const float detune = 0.9f + 0.2f * rng.unit();
    for (size_t n = 0; n < dry.size(); ++n) {
        const float t = float(n) / sr;
        const float noise = rng.next();
        float x = 0.0f;
        // The crack: a very fast, bright N-wave.
        if (t < 0.012f) {
            const float c = crackHp.run(noise, 1800.0f, sr);
            x += crackLp.run(c, 9000.0f, sr) * r.crack * 2.4f * env(t, 0.0002f, 0.0016f);
        }
        // The blast: broadband, falling darker as it decays.
        const float tone = r.blastTone * detune * (0.35f + 0.65f * std::exp(-t / (r.blastDecay * 1.5f)));
        x += blastLp2.run(blastLp.run(noise, tone, sr), tone * 1.3f, sr) * r.blast * 3.2f * env(t, 0.0006f, r.blastDecay);
        // The thump: a short falling sine.
        const float f = r.thumpHz * detune * (1.0f + 1.6f * std::exp(-t / 0.012f));
        x += std::sin(kTwoPi * f * t) * r.thump * 0.9f * env(t, 0.001f, r.thumpDecay);
        // The action cycling: two metallic clacks.
        for (float at : {r.actionAt, r.actionAt + 0.022f}) {
            const float u = t - at;
            if (r.action > 0.0f && u >= 0.0f && u < 0.05f)
                x += actionBp.run(noise, 3100.0f * detune, 6.0f, sr) * r.action * 1.6f * env(u, 0.0003f, 0.006f);
        }
        // Pump: shuck back (~0.38 s), then forward (~0.55 s).
        for (float at : {0.38f, 0.55f}) {
            const float u = t - at;
            if (r.pump > 0.0f && u >= 0.0f && u < 0.09f) {
                x += pumpBp.run(noise, 1500.0f, 3.0f, sr) * r.pump * 0.7f * env(u, 0.004f, 0.02f);
                x += pumpBp2.run(noise, 4200.0f, 8.0f, sr) * r.pump * 0.5f * env(u - 0.012f, 0.0005f, 0.008f);
            }
        }
        dry[n] = x;
    }
    // The street answering back: a few slapback echoes off buildings and a
    // soft rolling tail, each duller than the last.
    std::vector<float> out = dry;
    const float taps[][2] = {{0.061f, 0.34f}, {0.118f, 0.26f}, {0.19f, 0.2f}, {0.29f, 0.14f}, {0.43f, 0.09f}, {0.62f, 0.06f}};
    int k = 0;
    for (const auto& tap : taps) {
        LowPass lp, lp2;
        const size_t d = size_t((tap[0] * (0.92f + 0.16f * rng.unit())) * sr);
        const float cutoff = 2600.0f / float(1 + k++);
        for (size_t n = d; n < out.size(); ++n)
            out[n] += lp2.run(lp.run(dry[n - d], cutoff, sr), cutoff, sr) * tap[1] * r.echo;
    }
    LowPass tailLp;
    for (size_t n = 0; n < out.size(); ++n) {
        const float t = float(n) / sr;
        out[n] += tailLp.run(rng.next(), 900.0f, sr) * 0.22f * r.echo * env(t - 0.05f, 0.05f, 0.35f);
    }
    // Fade the very end.
    for (size_t n = out.size() - size_t(0.1f * sr); n < out.size(); ++n)
        out[n] *= float(out.size() - n) / (0.1f * sr);
    return out;
}

// A small metallic click (mags, slides, empty triggers): a few resonant modes.
std::vector<float> bakeClick(float length, std::initializer_list<std::pair<float, float>> clicks, float pitch, uint32_t seed,
                             float sr)
{
    std::vector<float> out(size_t(length * sr), 0.0f);
    Noise rng(seed);
    const float p = pitch * (0.94f + 0.12f * rng.unit());
    for (const auto& [at, level] : clicks) {
        BandPass a, b, c;
        for (size_t n = size_t(at * sr); n < out.size(); ++n) {
            const float u = float(n) / sr - at;
            if (u > 0.08f)
                break;
            const float x = rng.next();
            out[n] += (a.run(x, 2200.0f * p, 9.0f, sr) * 1.2f + b.run(x, 4700.0f * p, 14.0f, sr) * 0.8f +
                       c.run(x, 900.0f * p, 4.0f, sr) * 0.6f) *
                      level * env(u, 0.0002f, 0.009f);
        }
    }
    return out;
}

std::vector<float> bakeImpact(Sound s, uint32_t seed, float sr)
{
    Noise rng(seed);
    const float v = 0.9f + 0.2f * rng.unit();
    float length = 0.5f;
    if (s == Sound::Ricochet) length = 0.7f;
    if (s == Sound::ImpactGlass) length = 1.3f;
    if (s == Sound::TyrePop) length = 2.2f;
    if (s == Sound::Casing || s == Sound::ShellCasing) length = 0.6f;
    std::vector<float> out(size_t(length * sr), 0.0f);
    LowPass lp, lp2;
    HighPass hp;
    BandPass bp, bp2;
    // Glass and metal: a few ringing modes; glass also has tinkling pieces landing.
    float modes[6], decays[6], amps[6], starts[6];
    for (int i = 0; i < 6; ++i) {
        modes[i] = (s == Sound::ImpactGlass ? 2600.0f + 5200.0f * rng.unit() : 900.0f + 3200.0f * rng.unit() * rng.unit());
        decays[i] = s == Sound::ImpactGlass ? 0.02f + 0.08f * rng.unit() : 0.03f + 0.16f * rng.unit();
        amps[i] = 0.1f + 0.2f * rng.unit();
        starts[i] = s == Sound::ImpactGlass ? 0.05f + 0.7f * rng.unit() * rng.unit()
                  : s == Sound::Casing || s == Sound::ShellCasing ? 0.12f * float(i) * (0.7f + 0.6f * rng.unit())
                                                                    : 0.0f;
    }
    for (size_t n = 0; n < out.size(); ++n) {
        const float t = float(n) / sr;
        const float x = rng.next();
        float y = 0.0f;
        switch (s) {
        case Sound::Ricochet: {
            // A sharp hit, then the bullet whining away as it tumbles.
            y += hp.run(x, 1500.0f, sr) * 0.9f * env(t, 0.0002f, 0.004f);
            const float f = 3400.0f * v * (1.0f - 0.45f * std::min(t / 0.45f, 1.0f));
            y += (std::sin(kTwoPi * f * t + 3.0f * std::sin(kTwoPi * 37.0f * t)) * 0.35f + bp.run(x, f, 18.0f, sr) * 0.5f) *
                 env(t - 0.01f, 0.01f, 0.16f);
            break;
        }
        case Sound::ImpactHard:
            // Concrete and brick: a dull crack with grit.
            y += lp.run(x, 2400.0f * v, sr) * 1.6f * env(t, 0.0003f, 0.012f);
            y += bp.run(x, 600.0f * v, 2.0f, sr) * 0.8f * env(t, 0.0005f, 0.03f);
            break;
        case Sound::ImpactMetal:
            // Car panel: a hollow bang with ring.
            y += lp.run(x, 3000.0f, sr) * 1.2f * env(t, 0.0002f, 0.008f);
            for (int i = 0; i < 4; ++i)
                y += std::sin(kTwoPi * modes[i] * t) * amps[i] * env(t, 0.0003f, decays[i]);
            y += std::sin(kTwoPi * 180.0f * v * t) * 0.4f * env(t, 0.001f, 0.05f);
            break;
        case Sound::ImpactGlass:
            y += hp.run(x, 2500.0f, sr) * 1.3f * env(t, 0.0002f, 0.03f);
            for (int i = 0; i < 6; ++i)
                y += std::sin(kTwoPi * modes[i] * (t - starts[i])) * amps[i] * 0.8f * env(t - starts[i], 0.0002f, decays[i]);
            y += bp.run(x, 6000.0f, 3.0f, sr) * 0.35f * env(t - 0.05f, 0.05f, 0.25f); // pieces raining down
            break;
        case Sound::TyrePop:
            // Bang, then the air rushing out.
            y += lp.run(x, 1600.0f, sr) * 2.0f * env(t, 0.0003f, 0.02f);
            y += std::sin(kTwoPi * 75.0f * t) * 0.8f * env(t, 0.001f, 0.05f);
            y += bp.run(x, 4200.0f, 1.2f, sr) * 0.5f * env(t - 0.02f, 0.03f, 0.7f);
            break;
        case Sound::ImpactFlesh:
            y += lp2.run(lp.run(x, 700.0f * v, sr), 900.0f, sr) * 2.4f * env(t, 0.0008f, 0.025f);
            y += std::sin(kTwoPi * 110.0f * v * t) * 0.5f * env(t, 0.001f, 0.03f);
            break;
        case Sound::Whoosh:
        case Sound::BigWhoosh: {
            const bool big = s == Sound::BigWhoosh;
            const float dur = big ? 0.32f : 0.18f;
            const float u = std::clamp(t / dur, 0.0f, 1.0f);
            const float shape = std::sin(3.14159265f * u);
            const float f = (big ? 500.0f : 900.0f) + (big ? 1100.0f : 1500.0f) * shape;
            y += bp.run(x, f * v, 1.6f, sr) * (big ? 0.9f : 0.6f) * shape * shape * (t < dur ? 1.0f : 0.0f);
            break;
        }
        case Sound::Punch:
            y += lp.run(x, 1100.0f * v, sr) * 2.2f * env(t, 0.0005f, 0.018f);
            y += std::sin(kTwoPi * 95.0f * v * t) * 0.9f * env(t, 0.001f, 0.045f);
            break;
        case Sound::BatHit:
            y += lp.run(x, 2200.0f * v, sr) * 2.0f * env(t, 0.0003f, 0.015f);
            y += std::sin(kTwoPi * 160.0f * v * t) * 0.9f * env(t, 0.001f, 0.06f);
            y += std::sin(kTwoPi * 640.0f * v * t) * 0.3f * env(t, 0.0005f, 0.04f); // the wood's own knock
            break;
        case Sound::KnifeHit:
            y += lp.run(x, 1800.0f * v, sr) * 1.2f * env(t, 0.0008f, 0.02f);
            y += hp.run(x, 3000.0f, sr) * 0.3f * env(t, 0.002f, 0.04f);
            break;
        case Sound::Casing:
        case Sound::ShellCasing: {
            // Brass (or a plastic shell) bouncing on the pavement.
            const float pitch = s == Sound::Casing ? 1.0f : 0.35f;
            for (int i = 0; i < 4; ++i) {
                const float u = t - starts[i];
                if (u >= 0.0f)
                    y += std::sin(kTwoPi * (5200.0f + 2600.0f * amps[i]) * pitch * u) * (0.18f / float(1 + i)) *
                         env(u, 0.0001f, s == Sound::Casing ? 0.03f : 0.012f);
            }
            break;
        }
        default: break;
        }
        out[n] = y;
    }
    return out;
}

// Plays one baked sound: a delay, a gain, a pan and a distance low-pass.
class SampleVoice final : public Voice {
public:
    SampleVoice(std::shared_ptr<const std::vector<float>> samples, float gain, float pan, float cutoff, float sampleRate,
                float delay)
        : m_samples(std::move(samples)), m_gain(gain), m_cutoff(cutoff), m_wait(int(delay * sampleRate))
    {
        const float a = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * 0.25f * 3.14159265f;
        m_left = std::cos(a);
        m_right = std::sin(a);
    }
    void render(float* out, int frames, float sr) override
    {
        const std::vector<float>& s = *m_samples;
        const float a = 1.0f - std::exp(-kTwoPi * m_cutoff / sr);
        for (int n = 0; n < frames; ++n) {
            if (m_wait > 0) {
                --m_wait;
                continue;
            }
            if (m_pos >= s.size())
                return;
            m_lp += (s[m_pos++] - m_lp) * a;
            const float y = m_lp * m_gain;
            out[n * 2] += y * m_left;
            out[n * 2 + 1] += y * m_right;
        }
    }
    bool finished() const override { return m_pos >= m_samples->size(); }

private:
    std::shared_ptr<const std::vector<float>> m_samples;
    float m_gain, m_cutoff, m_left = 0.7f, m_right = 0.7f, m_lp = 0.0f;
    int m_wait;
    size_t m_pos = 0;
};

Sound shotSound(WeaponId id)
{
    switch (id) {
    case WeaponId::Smg: return Sound::SmgShot;
    case WeaponId::Rifle:
    case WeaponId::HuntingRifle: return Sound::RifleShot;
    case WeaponId::Shotgun: return Sound::ShotgunShot;
    default: return Sound::PistolShot;
    }
}

} // namespace

std::vector<float> GunAudio::bake(Sound sound, int variation, float sr)
{
    const uint32_t seed = uint32_t(int(sound) * 977 + variation * 131 + 7);
    switch (sound) {
    case Sound::PistolShot:
    case Sound::SmgShot:
    case Sound::RifleShot:
    case Sound::ShotgunShot: return bakeShot(recipe(sound), seed, sr);
    case Sound::DryClick: return bakeClick(0.12f, {{0.0f, 0.5f}}, 1.3f, seed, sr);
    case Sound::MagOut: return bakeClick(0.2f, {{0.0f, 0.45f}, {0.05f, 0.25f}}, 0.8f, seed, sr);
    case Sound::MagIn: return bakeClick(0.2f, {{0.0f, 0.6f}, {0.012f, 0.5f}}, 0.9f, seed, sr);
    case Sound::SlideRack: return bakeClick(0.3f, {{0.0f, 0.55f}, {0.09f, 0.7f}}, 1.1f, seed, sr);
    case Sound::ShellIn: return bakeClick(0.2f, {{0.0f, 0.4f}, {0.04f, 0.35f}}, 0.6f, seed, sr);
    case Sound::Holster: return bakeClick(0.2f, {{0.0f, 0.2f}, {0.06f, 0.3f}}, 0.5f, seed, sr);
    default: return bakeImpact(sound, seed, sr);
    }
}

GunAudio::GunAudio(redline::audio::AudioDevice& device) : m_device(device)
{
    const float sr = device.sampleRate();
    for (int s = 0; s < int(Sound::Count); ++s)
        for (int v = 0; v < kVariations; ++v)
            m_bank[size_t(s)][size_t(v)] = std::make_shared<const std::vector<float>>(bake(Sound(s), v, sr));
}

GunAudio::~GunAudio() = default;

void GunAudio::play(Sound sound, const glm::vec3& at, float gain, float delay)
{
    if (!m_device.running())
        return;
    const glm::vec3 d = at - m_listener;
    const float dist = glm::length(d);
    const float pan = dist > 0.5f ? glm::dot(d / dist, m_right) * 0.8f : 0.0f;
    const float g = gain / (1.0f + dist / 10.0f);
    const float cutoff = 18000.0f / (1.0f + dist / 70.0f); // far away sounds lose their top
    if (g < 0.003f)
        return;
    const auto& buffer = m_bank[size_t(sound)][size_t(m_counter++ % kVariations)];
    // Far-off shots arrive late (sound travels 343 m/s).
    m_device.add(std::make_shared<SampleVoice>(buffer, g, pan, cutoff, m_device.sampleRate(), delay + dist / 343.0f));
}

void GunAudio::update(const std::vector<ShotEvent>& shots, const std::vector<ImpactEvent>& impacts, const Combat& combat,
                      const glm::vec3& listener, const glm::vec3& listenerRight, float dt)
{
    (void)dt;
    m_listener = listener;
    m_right = listenerRight;
    int casings = 0;
    for (const ShotEvent& s : shots) {
        if (s.swing) {
            play(s.weapon == WeaponId::Bat ? Sound::BigWhoosh : Sound::Whoosh, s.muzzle, 0.6f);
            continue;
        }
        if (s.dry) {
            play(Sound::DryClick, s.muzzle, 0.5f);
            continue;
        }
        if (isProjectile(s.weapon)) {
            play(Sound::Whoosh, s.muzzle, 0.3f); // the string's thrum and the arrow's hiss
            continue;
        }
        play(shotSound(s.weapon), s.muzzle, s.weapon == WeaponId::Shotgun || s.weapon == WeaponId::HuntingRifle ? 1.0f : 0.85f);
        if (casings++ < 2 && !s.fromCar) // brass on the pavement a moment later
            play(s.weapon == WeaponId::Shotgun ? Sound::ShellCasing : Sound::Casing, s.muzzle - glm::vec3(0, 1.2f, 0), 0.5f,
                 s.weapon == WeaponId::Shotgun ? 0.75f : 0.35f);
    }
    int ricochets = 0;
    for (const ImpactEvent& e : impacts) {
        switch (e.surface) {
        case Surface::Flesh:
            if (e.melee)
                play(e.weapon == WeaponId::Bat ? Sound::BatHit : e.weapon == WeaponId::Knife ? Sound::KnifeHit : Sound::Punch,
                     e.point, 0.9f);
            else
                play(Sound::ImpactFlesh, e.point, 0.7f);
            break;
        case Surface::CarBody: play(e.melee ? Sound::BatHit : Sound::ImpactMetal, e.point, 0.55f); break;
        case Surface::CarGlass: play(Sound::ImpactGlass, e.point, 0.75f); break;
        case Surface::Tyre: play(Sound::TyrePop, e.point, 0.9f); break;
        case Surface::Prop: play(e.melee ? Sound::Punch : Sound::ImpactHard, e.point, 0.5f); break;
        case Surface::World:
            if (e.melee) {
                play(Sound::Punch, e.point, 0.5f);
            } else {
                play(Sound::ImpactHard, e.point, 0.45f);
                // Now and then one sings off the concrete (glancing hits more often).
                const float glance = 1.0f - std::abs(glm::dot(e.normal, e.direction));
                if (ricochets < 1 && (m_counter * 2654435761u >> 28) < uint32_t(3 + glance * 9.0f)) {
                    play(Sound::Ricochet, e.point, 0.45f);
                    ++ricochets;
                }
            }
            break;
        }
    }
    // Reloads: clicks at the right moments.
    const float r = combat.reloadProgress();
    const WeaponId w = combat.current();
    const glm::vec3 hands = listener; // close to the camera
    if (w != m_lastWeapon) {
        play(Sound::Holster, hands, 0.35f);
        m_lastWeapon = w;
    }
    if (r >= 0.0f) {
        if (weaponInfo(w).reloadsByShell) {
            if (m_lastReload >= 0.0f && r < m_lastReload)
                play(Sound::ShellIn, hands, 0.5f);
        } else {
            auto crossed = [&](float at) { return m_lastReload < at && r >= at; };
            if (crossed(0.18f)) play(Sound::MagOut, hands, 0.45f);
            if (crossed(0.62f)) play(Sound::MagIn, hands, 0.55f);
            if (crossed(0.86f)) play(Sound::SlideRack, hands, 0.5f);
        }
    }
    m_lastReload = r;
}

bool renderGunAudioDemo(const std::string& path)
{
    const float sr = 48000.0f;
    std::vector<float> mix;
    auto put = [&](const std::vector<float>& s, float at, float gain) {
        const size_t start = size_t(at * sr);
        if (mix.size() < (start + s.size()) * 2)
            mix.resize((start + s.size()) * 2, 0.0f);
        for (size_t i = 0; i < s.size(); ++i) {
            mix[(start + i) * 2] += s[i] * gain;
            mix[(start + i) * 2 + 1] += s[i] * gain;
        }
    };
    float t = 0.2f;
    // Each gun: three shots (the SMG a burst), then its reload.
    put(GunAudio::bake(Sound::PistolShot, 0, sr), t, 0.6f);
    put(GunAudio::bake(Sound::PistolShot, 1, sr), t + 0.45f, 0.6f);
    put(GunAudio::bake(Sound::PistolShot, 2, sr), t + 0.8f, 0.6f);
    put(GunAudio::bake(Sound::MagOut, 0, sr), t + 2.0f, 0.5f);
    put(GunAudio::bake(Sound::MagIn, 0, sr), t + 2.6f, 0.6f);
    put(GunAudio::bake(Sound::SlideRack, 0, sr), t + 2.95f, 0.6f);
    t += 4.0f;
    for (int i = 0; i < 12; ++i)
        put(GunAudio::bake(Sound::SmgShot, i % 4, sr), t + float(i) * 0.0667f, 0.5f);
    t += 2.6f;
    for (int i = 0; i < 8; ++i)
        put(GunAudio::bake(Sound::RifleShot, i % 4, sr), t + float(i) * 0.1f + (i >= 4 ? 0.5f : 0.0f), 0.55f);
    t += 3.0f;
    put(GunAudio::bake(Sound::ShotgunShot, 0, sr), t, 0.6f);
    put(GunAudio::bake(Sound::ShotgunShot, 1, sr), t + 1.0f, 0.6f);
    for (int i = 0; i < 2; ++i)
        put(GunAudio::bake(Sound::ShellIn, i, sr), t + 2.4f + float(i) * 0.52f, 0.6f);
    t += 3.8f;
    put(GunAudio::bake(Sound::DryClick, 0, sr), t, 0.6f);
    t += 0.6f;
    // What bullets hit.
    for (Sound s : {Sound::ImpactHard, Sound::Ricochet, Sound::ImpactMetal, Sound::ImpactGlass, Sound::TyrePop,
                    Sound::ImpactFlesh}) {
        put(GunAudio::bake(Sound::PistolShot, 3, sr), t, 0.35f);
        put(GunAudio::bake(s, 0, sr), t + 0.06f, 0.7f);
        t += s == Sound::TyrePop ? 2.4f : s == Sound::ImpactGlass ? 1.5f : 0.9f;
    }
    // Melee.
    put(GunAudio::bake(Sound::Whoosh, 0, sr), t, 0.6f);
    put(GunAudio::bake(Sound::Punch, 0, sr), t + 0.12f, 0.7f);
    put(GunAudio::bake(Sound::BigWhoosh, 0, sr), t + 0.8f, 0.6f);
    put(GunAudio::bake(Sound::BatHit, 0, sr), t + 1.05f, 0.7f);
    mix.resize(mix.size() + size_t(sr) * 2, 0.0f);
    // Soft limit, as the game's mixer does.
    for (float& x : mix)
        x = std::tanh(x);
    return redline::audio::writeWav(path, mix, int(sr));
}

} // namespace sandbox::combat
