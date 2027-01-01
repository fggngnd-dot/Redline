#include "Waves.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::water {

namespace {

constexpr double kTwoPi = 6.283185307179586;

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float wrapAngle(float a)
{
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}

// Where each slot sits in the fan round the wind (-1 .. 1). Longer waves
// keep near the wind; the short chop is spread wider (scaled below).
constexpr float kFan[kWaveSlots] = {0.0f,  0.35f, -0.4f, 0.7f, -0.75f, 0.15f, -0.2f, 0.9f,
                                    -0.95f, 0.5f, -0.55f, 0.3f, -0.1f, 0.8f, -0.65f, 0.05f};
// Lowest and highest frequency kept, as multiples of the peak.
constexpr float kLowest = 0.72f, kHighest = 5.5f;

} // namespace

float significantHeight(float u10, float fetch)
{
    const float u = std::max(u10, 0.1f);
    const float u2g = u * u / kGravity;
    const float grown = 0.0016f * std::sqrt(kGravity * std::max(fetch, 0.0f) / (u * u)) * u2g;
    return std::min(grown, 0.2433f * u2g);
}

float peakPeriod(float u10, float fetch)
{
    const float u = std::max(u10, 0.1f);
    const float grown = 0.2857f * std::cbrt(kGravity * std::max(fetch, 0.0f) / (u * u)) * u / kGravity;
    return std::min(grown, 8.134f * u / kGravity);
}

float whitecapCover(float u10) { return std::clamp(3.84e-6f * std::pow(std::max(u10, 0.0f), 3.41f), 0.0f, 0.5f); }

float angularFrequency(float k) { return std::sqrt(kGravity * std::max(k, 0.0f)); }
float waveSpeed(float k) { return k > 1e-6f ? angularFrequency(k) / k : 0.0f; }

SeaTarget seaTarget(glm::vec2 wind, float referenceFetch, float severity)
{
    SeaTarget t;
    const float ground = glm::length(wind);
    // Wind over open water blows a little harder than over land (less friction).
    t.u10 = ground * 1.15f;
    t.windDir = ground > 0.05f ? wind / ground : glm::vec2(1.0f, 0.0f);
    t.hs = std::max(significantHeight(t.u10, referenceFetch), 0.03f);
    t.tp = std::max(peakPeriod(t.u10, referenceFetch), 1.0f);
    severity = std::clamp(severity, 0.0f, 1.0f);
    t.spread = 0.35f + 0.2f * smooth(3.0f, 15.0f, t.u10) + 0.45f * severity;
    t.steepness = std::clamp(0.35f + 0.45f * smooth(4.0f, 18.0f, t.u10) + 0.1f * severity, 0.0f, 0.9f);
    return t;
}

namespace {
thread_local std::uint64_t t_waveSums = 0;
}

std::uint64_t waveSums() { return t_waveSums; }

glm::vec3 displacement(const Surface& s, glm::vec2 xz, float exposure, float ahead, glm::vec3* normal, float* crest,
                       float detail)
{
    ++t_waveSums;
    const float e = std::clamp(exposure, 0.0f, 1.0f);
    // Circular orbits (true deep-water waves) until the crests would loop:
    // then the sideways motion is shared out so the sum of k * h stays under Q.
    const float slope = s.slopeSum * e;
    const float side = slope > s.steepness ? s.steepness / slope : 1.0f;
    const glm::vec2 rel = xz - s.origin;
    glm::vec3 disp(0.0f), n(0.0f, 1.0f, 0.0f);
    glm::vec3 jac(0.0f); // how the sideways motion squeezes the surface: dX/dx, dZ/dz, dX/dz
    for (int i = 0; i < s.count; ++i) {
        const Wave& w = s.waves[size_t(i)];
        const glm::vec2 d(std::cos(w.angle), std::sin(w.angle));
        const float a = w.amp * e * (w.k > 0.6f ? detail : 1.0f);
        const float h = a * side;
        const float ph = w.k * glm::dot(d, rel) + w.phase - angularFrequency(w.k) * ahead;
        const float c = std::cos(ph), sn = std::sin(ph);
        disp.x += h * d.x * c;
        disp.z += h * d.y * c;
        disp.y += a * sn;
        n.x -= d.x * w.k * a * c;
        n.z -= d.y * w.k * a * c;
        n.y -= w.k * h * sn;
        jac -= w.k * h * sn * glm::vec3(d.x * d.x, d.y * d.y, d.x * d.y);
    }
    if (normal)
        *normal = glm::normalize(n);
    if (crest) {
        // Crests are where the surface bunches up (the Jacobian falls below 1): whitecaps break there.
        const float squeeze = 1.0f - ((1.0f + jac.x) * (1.0f + jac.y) - jac.z * jac.z);
        *crest = std::clamp(squeeze * 2.0f, 0.0f, 1.0f);
    }
    return disp;
}

float elevation(const Surface& s, glm::vec2 xz, float exposure, float ahead, glm::vec3* normal)
{
    // The still point that moved to xz: x = xz - D(x), a few fixed-point steps
    // (the sideways motion is under 1 / k, so this converges fast).
    glm::vec2 x = xz;
    glm::vec3 d(0.0f);
    for (int it = 0; it < 4; ++it) {
        d = displacement(s, x, exposure, ahead);
        x = xz - glm::vec2(d.x, d.z);
    }
    d = displacement(s, x, exposure, ahead, normal);
    return d.y;
}

glm::vec3 orbitalVelocity(const Surface& s, glm::vec2 xz, float exposure, float ahead)
{
    glm::vec2 x = xz;
    for (int it = 0; it < 4; ++it) {
        const glm::vec3 d = displacement(s, x, exposure, ahead);
        x = xz - glm::vec2(d.x, d.z);
    }
    const float e = std::clamp(exposure, 0.0f, 1.0f);
    const float slope = s.slopeSum * e;
    const float side = slope > s.steepness ? s.steepness / slope : 1.0f;
    const glm::vec2 rel = x - s.origin;
    glm::vec3 v(0.0f);
    ++t_waveSums;
    for (int i = 0; i < s.count; ++i) {
        const Wave& w = s.waves[size_t(i)];
        const glm::vec2 d(std::cos(w.angle), std::sin(w.angle));
        const float a = w.amp * e, h = a * side, om = angularFrequency(w.k);
        const float ph = w.k * glm::dot(d, rel) + w.phase - om * ahead;
        // d/dt of the displacement (the phase falls at omega).
        v.x += h * d.x * om * std::sin(ph);
        v.z += h * d.y * om * std::sin(ph);
        v.y -= a * om * std::cos(ph);
    }
    return v;
}

float surfaceHs(const Surface& s)
{
    float m0 = 0.0f;
    for (int i = 0; i < s.count; ++i)
        m0 += 0.5f * s.waves[size_t(i)].amp * s.waves[size_t(i)].amp;
    return 4.0f * std::sqrt(m0);
}

// ---------------------------------------------------------------------------

WaveSlots::WaveSlots(uint64_t seed) : m_rng(seed ? seed : 0x9E3779B97F4A7C15ULL) {}

uint32_t WaveSlots::rand()
{
    m_rng ^= m_rng << 13;
    m_rng ^= m_rng >> 7;
    m_rng ^= m_rng << 17;
    return uint32_t(m_rng >> 16);
}

std::array<WaveSlots::Want, kWaveSlots> WaveSlots::wanted(const SeaTarget& t) const
{
    // Frequencies from just below the peak to 5.5 x it, geometrically spaced;
    // amplitudes from the JONSWAP spectrum (gamma 3.3), scaled so the kept
    // waves together hold the target significant height.
    std::array<Want, kWaveSlots> w{};
    const float wp = 6.2831853f / std::max(t.tp, 0.5f);
    const float r = std::pow(kHighest / kLowest, 1.0f / float(kWaveSlots - 1));
    const float windAngle = std::atan2(t.windDir.y, t.windDir.x);
    float m0 = 0.0f;
    for (int i = 0; i < kWaveSlots; ++i) {
        const float om = wp * kLowest * std::pow(r, float(i));
        const float k = om * om / kGravity;
        const float sigma = om <= wp ? 0.07f : 0.09f;
        const float peak = std::exp(-(om - wp) * (om - wp) / (2.0f * sigma * sigma * wp * wp));
        const float spec = std::pow(om, -5.0f) * std::exp(-1.25f * std::pow(wp / om, 4.0f)) * std::pow(3.3f, peak);
        const float dOm = om * (r - 1.0f);
        float a = std::sqrt(2.0f * spec * dOm);
        if (6.2831853f / k < kShortestWave)
            a = 0.0f; // shorter than the patch can show: left to the ripples
        // Shorter waves fan out wider round the wind.
        const float fan = t.spread * kFan[i] * (0.55f + 0.45f * std::min(om / wp - 0.7f, 1.0f));
        w[size_t(i)] = {wrapAngle(windAngle + fan), k, a};
        m0 += 0.5f * a * a;
    }
    const float scale = m0 > 0.0f ? (t.hs / 4.0f) / std::sqrt(m0) : 0.0f;
    for (Want& x : w)
        x.amp *= scale;
    return w;
}

void WaveSlots::step(float dt, const SeaTarget& target)
{
    m_clock += double(dt);
    m_steepness += (target.steepness - m_steepness) * (1.0f - std::exp(-dt / 20.0f));
    const auto want = wanted(target);
    const float kp = std::pow(6.2831853f / std::max(target.tp, 0.5f), 2.0f) / kGravity;
    constexpr float kFade = 8.0f; // seconds for a wave to fade out or in
    for (int i = 0; i < kWaveSlots; ++i) {
        Slot& s = m_slots[size_t(i)];
        const Want& w = want[size_t(i)];
        const bool mismatch = std::abs(wrapAngle(s.angle - w.angle)) > 0.35f || std::abs(std::log(s.k / w.k)) > 0.22f;
        if (mismatch && s.weight <= 0.0f) {
            // Empty (or fully faded): reborn as the wave the wind wants now.
            s.angle = w.angle;
            s.k = w.k;
            s.phase0 = double(rand() & 0xFFFF) / 65536.0 * kTwoPi;
            s.dying = false;
        } else if (mismatch) {
            s.dying = true;
        }
        if (s.dying) {
            s.weight -= dt / kFade;
            if (s.weight <= 0.0f) {
                s.weight = 0.0f;
                s.dying = false; // reborn next step
            }
        } else {
            s.weight = std::min(1.0f, s.weight + dt / kFade);
        }
        // Real seas: short chop answers a gust in seconds, the long waves take
        // minutes to build (and longer to die down).
        const float tau = 4.0f + 120.0f * std::min(kp / std::max(s.k, 1e-4f), 2.0f);
        const float target = mismatch ? s.amp : w.amp;
        const float rate = target > s.amp ? tau : tau * 1.5f;
        s.amp += (target - s.amp) * (1.0f - std::exp(-dt / rate));
    }
}

void WaveSlots::settle(const SeaTarget& target)
{
    const auto want = wanted(target);
    m_steepness = target.steepness;
    for (int i = 0; i < kWaveSlots; ++i) {
        Slot& s = m_slots[size_t(i)];
        const Want& w = want[size_t(i)];
        if (std::abs(wrapAngle(s.angle - w.angle)) > 0.35f || std::abs(std::log(s.k / w.k)) > 0.22f || s.weight <= 0.0f) {
            s.angle = w.angle;
            s.k = w.k;
            s.phase0 = double(rand() & 0xFFFF) / 65536.0 * kTwoPi;
        }
        s.amp = w.amp;
        s.weight = 1.0f;
        s.dying = false;
    }
}

Surface WaveSlots::surface(glm::vec2 origin) const
{
    Surface out;
    out.origin = origin;
    out.steepness = m_steepness;
    for (const Slot& s : m_slots) {
        const float a = s.amp * s.weight;
        if (a < 1e-4f)
            continue;
        // The phase at `origin` now, worked out in double so the GPU and the
        // CPU only ever see small angles.
        const double om = std::sqrt(double(kGravity) * double(s.k));
        const double ph = s.phase0 + double(s.k) * (std::cos(double(s.angle)) * double(origin.x) + std::sin(double(s.angle)) * double(origin.y)) -
                          om * m_clock;
        double wrapped = std::fmod(ph, kTwoPi);
        if (wrapped < 0.0)
            wrapped += kTwoPi;
        Wave& w = out.waves[size_t(out.count++)];
        w.angle = s.angle;
        w.k = s.k;
        w.amp = a;
        w.phase = float(wrapped);
        out.slopeSum += s.k * a;
    }
    return out;
}

} // namespace sandbox::water
