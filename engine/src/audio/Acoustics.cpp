#include "redline/Acoustics.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>

namespace redline::audio {

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kHeadRadius = 0.0875f; // m: an average adult head (Brown and Duda use 8.75 cm)
std::atomic<bool> g_headphones{false};

float bandHz(int i) // 32 bands, 250 Hz .. 24 kHz, evenly on a log scale
{
    return 250.0f * std::pow(96.0f, float(i) / 31.0f);
}
} // namespace

void setHeadphones(bool on) { g_headphones.store(on, std::memory_order_relaxed); }
bool headphones() { return g_headphones.load(std::memory_order_relaxed); }

float speedOfSound(float temperatureC)
{
    return 331.3f * std::sqrt(1.0f + std::max(temperatureC, -80.0f) / 273.15f);
}

float airAbsorptionDbPerMetre(float f, const AirConditions& air)
{
    // ISO 9613-1:1993, equations (1)-(5).
    const double T = double(air.temperatureC) + 273.15;
    const double T0 = 293.15, T01 = 273.16;
    const double pr = 101.325, pa = std::max(double(air.pressureKPa), 1.0);
    const double C = -6.8346 * std::pow(T01 / T, 1.261) + 4.6151;
    const double psatOverPr = std::pow(10.0, C);
    const double h = std::clamp(double(air.humidity), 0.0, 100.0) * psatOverPr / (pa / pr); // molar water vapour, %
    const double frO = (pa / pr) * (24.0 + 4.04e4 * h * (0.02 + h) / (0.391 + h));
    const double frN = (pa / pr) * std::pow(T / T0, -0.5) * (9.0 + 280.0 * h * std::exp(-4.170 * (std::pow(T / T0, -1.0 / 3.0) - 1.0)));
    const double ff = double(f) * double(f);
    const double alpha = 8.686 * ff *
                         (1.84e-11 * (pr / pa) * std::sqrt(T / T0) +
                          std::pow(T / T0, -2.5) * (0.01275 * std::exp(-2239.1 / T) / (frO + ff / frO) +
                                                    0.1068 * std::exp(-3352.0 / T) / (frN + ff / frN)));
    return float(alpha);
}

void Listener::updateAir()
{
    for (int i = 0; i < 32; ++i)
        m_alpha[size_t(i)] = airAbsorptionDbPerMetre(bandHz(i), air);
    m_ready = true;
}

float Listener::airCutoffHz(float metres) const
{
    if (!m_ready) {
        const_cast<Listener*>(this)->updateAir();
    }
    if (metres <= 0.0f)
        return 20000.0f;
    // Where the loss reaches 3 dB, interpolated between bands on a log scale.
    float prevLoss = m_alpha[0] * metres;
    if (prevLoss >= 3.0f)
        return bandHz(0);
    for (int i = 1; i < 32; ++i) {
        const float loss = m_alpha[size_t(i)] * metres;
        if (loss >= 3.0f) {
            const float t = (3.0f - prevLoss) / std::max(loss - prevLoss, 1e-6f);
            const float lo = std::log(bandHz(i - 1)), hi = std::log(bandHz(i));
            return std::exp(lo + (hi - lo) * t);
        }
        prevLoss = loss;
    }
    return 20000.0f;
}

float dopplerFactor(const glm::vec3& source, const glm::vec3& sourceVelocity, const glm::vec3& listener,
                    const glm::vec3& listenerVelocity, float c)
{
    const glm::vec3 d = listener - source;
    const float len = glm::length(d);
    if (len < 0.01f)
        return 1.0f;
    const glm::vec3 n = d / len; // source -> listener
    const float towardListener = glm::dot(sourceVelocity, n);
    const float towardSource = -glm::dot(listenerVelocity, n);
    // Keep well clear of the sound barrier: nothing in Kaskaw goes supersonic.
    const float f = (c + std::clamp(towardSource, -0.5f * c, 0.5f * c)) / (c - std::clamp(towardListener, -0.5f * c, 0.5f * c));
    return std::clamp(f, 0.5f, 2.0f);
}

Placement place(const Listener& l, const glm::vec3& at, const glm::vec3& velocity, const Blocking& b)
{
    Placement p;
    const glm::vec3 d = at - l.position;
    p.distance = glm::length(d);
    if (p.distance > 0.05f) {
        const glm::vec3 dir = d / p.distance;
        const float x = glm::dot(dir, l.right), y = glm::dot(dir, l.up), z = glm::dot(dir, l.forward);
        p.azimuth = std::atan2(x, z);
        p.elevation = std::asin(std::clamp(y, -1.0f, 1.0f));
        p.pan = std::clamp(x, -1.0f, 1.0f);
    }
    const float c = speedOfSound(l.air.temperatureC);
    p.delay = p.distance / c;
    p.doppler = dopplerFactor(at, velocity, l.position, l.velocity, c);
    const float occ = std::clamp(b.occlusion, 0.0f, 1.0f), obs = std::clamp(b.obstruction, 0.0f, 1.0f);
    // Through a brick wall about -15 dB and little left above ~650 Hz; around
    // a corner about -5 dB and dull above ~2.5 kHz (the high end doesn't bend).
    p.gainScale = (1.0f - 0.82f * occ) * (1.0f - 0.45f * obs);
    float cutoff = l.airCutoffHz(p.distance);
    cutoff = std::min(cutoff, 20000.0f * std::pow(650.0f / 20000.0f, occ));
    cutoff = std::min(cutoff, 20000.0f * std::pow(2500.0f / 20000.0f, obs));
    p.cutoffHz = std::max(cutoff, 120.0f);
    // The room's reverb hardly falls off with distance while the direct sound
    // does, so a far sound is mostly echo; one behind a wall reaches you through
    // the space more than straight through.
    p.send = std::clamp(0.22f * (1.0f + p.distance / 12.0f) / std::sqrt(std::max(p.gainScale, 0.05f)), 0.0f, 3.0f);
    return p;
}

float headShadowAlpha(float angle)
{
    // Brown & Duda (1998) eq. 3: alpha(theta) = (1 + amin/2) + (1 - amin/2) cos(theta / thetaMin * 180 deg),
    // amin = 0.1, thetaMin = 150 deg.
    const float theta = std::clamp(angle, 0.0f, kPi);
    return (1.0f + 0.05f) + (1.0f - 0.05f) * std::cos(theta / (150.0f / 180.0f * kPi) * kPi);
}

namespace {
// Per-ear arrival delay (seconds) for an ear `angle` off its axis (Brown & Duda eq. 4), offset to be >= 0.
float earDelay(float angle)
{
    const float a = kHeadRadius / 343.0f;
    const float t = angle < kPi * 0.5f ? -a * std::cos(angle) : a * (angle - kPi * 0.5f);
    return t + a;
}

void earAngles(float azimuth, float elevation, float& left, float& right)
{
    const float x = std::sin(azimuth) * std::cos(elevation); // toward the right ear
    right = std::acos(std::clamp(x, -1.0f, 1.0f));
    left = std::acos(std::clamp(-x, -1.0f, 1.0f));
}
} // namespace

float interauralDelay(float azimuth, float elevation)
{
    float l, r;
    earAngles(azimuth, elevation, l, r);
    return earDelay(r) - earDelay(l);
}

void SpatialPanner::begin(float azimuth, float elevation, float sampleRate, int frames)
{
    const bool phones = headphones();
    const float x = std::sin(azimuth) * std::cos(elevation);
    m_back = std::max(0.0f, -std::cos(azimuth)) * std::cos(elevation);
    // The outer ear shades sounds from behind: a gentle darkening above ~4 kHz.
    m_backA = 1.0f - std::exp(-2.0f * kPi * 4000.0f / sampleRate);
    if (phones) {
        float la, ra;
        earAngles(azimuth, elevation, la, ra);
        m_tdl = earDelay(la) * sampleRate;
        m_tdr = earDelay(ra) * sampleRate;
        const float K = 2.0f * sampleRate, beta = 2.0f * 343.0f / kHeadRadius;
        auto shelf = [&](Shelf& s, float alpha) {
            const float den = K + beta;
            s.b0 = (alpha * K + beta) / den;
            s.b1 = (beta - alpha * K) / den;
            s.a1 = (beta - K) / den;
        };
        shelf(m_shadowL, headShadowAlpha(la));
        shelf(m_shadowR, headShadowAlpha(ra));
        // Both ears hear it: no level panning at low frequencies, the head does the rest.
        m_tgl = m_tgr = 0.72f;
    } else {
        m_tdl = m_tdr = 0.0f;
        // Never fully one speaker (a real room bleeds both ways, and hard pans tire the ears).
        const float a = (std::clamp(x, -1.0f, 1.0f) * 0.82f + 1.0f) * 0.25f * kPi;
        m_tgl = std::cos(a);
        m_tgr = std::sin(a);
    }
    if (!m_started || phones != m_phones) {
        m_dl = m_tdl;
        m_dr = m_tdr;
        m_gl = m_tgl;
        m_gr = m_tgr;
        m_started = true;
        m_phones = phones;
        m_shadowL.x1 = m_shadowL.y1 = m_shadowR.x1 = m_shadowR.y1 = 0.0f;
    }
    m_step = 1.0f / float(std::max(frames, 1));
    m_az = azimuth;
    m_el = elevation;
}

void SpatialPanner::process(float mono, float& left, float& right)
{
    // Glide toward this block's direction.
    m_dl += (m_tdl - m_dl) * std::min(1.0f, m_step * 4.0f);
    m_dr += (m_tdr - m_dr) * std::min(1.0f, m_step * 4.0f);
    m_gl += (m_tgl - m_gl) * std::min(1.0f, m_step * 4.0f);
    m_gr += (m_tgr - m_gr) * std::min(1.0f, m_step * 4.0f);
    m_lpBack += (mono - m_lpBack) * m_backA;
    const float s = mono + (m_lpBack - mono) * 0.6f * m_back;
    if (!m_phones) {
        left = s * m_gl;
        right = s * m_gr;
        return;
    }
    m_line[m_write] = s;
    auto tap = [&](float delay) {
        const float pos = float(m_write) - std::clamp(delay, 0.0f, float(kDelay - 2));
        const float fl = std::floor(pos);
        const float t = pos - fl;
        const int i0 = (int(fl) + kDelay) % kDelay, i1 = (i0 + 1) % kDelay;
        return m_line[i0] + (m_line[i1] - m_line[i0]) * t;
    };
    left = m_shadowL.run(tap(m_dl)) * m_gl;
    right = m_shadowR.run(tap(m_dr)) * m_gr;
    m_write = (m_write + 1) % kDelay;
}

} // namespace redline::audio
