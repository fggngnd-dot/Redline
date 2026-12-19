#include "water/Wakes.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>

namespace sandbox::water {

namespace {

constexpr float kG = 9.81f;
constexpr float kRho = 1000.0f;
constexpr float kPi = 3.14159265f;
// The diverging family: waves at ~55 degrees to the track (cos 55 = 0.574).
constexpr float kDivCos = 0.574f;
constexpr float kDivK = 1.0f / (kDivCos * kDivCos); // 3.04: shorter waves
// Tuning against the checks (a 25 ft boat at hull speed: ~0.3-0.5 m waves 30 m off).
constexpr float kCalibrate = 4.0f;
constexpr float kViscousLife = 40.0f;

// One family: a ring at radius R of width w, crests k r - phase.
inline void family(float r, float k, float R, float phase, float amp, float& h, float& dhdr, float& dhdt)
{
    const float w = kPi / k + 0.1f * R;
    const float s = (r - R) / w;
    const float e = std::exp(-s * s);
    if (e < 1e-4f)
        return;
    const float ph = k * r - phase;
    const float c = std::cos(ph), sn = std::sin(ph);
    h += amp * e * c;
    dhdr += amp * e * (-2.0f * s / w * c - k * sn);
    dhdt += amp * e * std::sqrt(kG * k) * sn; // the crests move out through the ring
}

} // namespace

float wakeReach(const WakeRing& r)
{
    const float R = 0.5f * std::sqrt(kG / r.k) * r.tau;
    return std::max(R + 3.0f * (kPi / r.k + 0.1f * R), 2.5f * r.foamRadius + glm::length(r.back - r.p));
}

float wakeHeight(const WakeRing* rings, size_t count, glm::vec2 xz, glm::vec2* slope, glm::vec3* velocity, float* foam)
{
    float h = 0.0f, f = 0.0f;
    glm::vec2 grad(0.0f);
    glm::vec3 vel(0.0f);
    for (size_t i = 0; i < count; ++i) {
        const WakeRing& w = rings[i];
        const glm::vec2 d = xz - w.p;
        const float r2 = glm::dot(d, d);
        const float r = std::sqrt(r2) + 1e-3f;
        const glm::vec2 dir = d / r;
        if (w.foam > 0.0f) {
            // Churned water: a strip along the track from this sample back to the one before.
            const glm::vec2 seg = w.back - w.p;
            const float t = std::clamp(glm::dot(d, seg) / std::max(glm::dot(seg, seg), 1e-4f), 0.0f, 1.0f);
            const glm::vec2 off = d - seg * t;
            f += w.foam * std::exp(-glm::dot(off, off) / (w.foamRadius * w.foamRadius));
        }
        const float R = 0.5f * std::sqrt(kG / w.k) * w.tau;
        const float phase = std::sqrt(kG * w.k) * w.tau;
        float hi = 0.0f, dr = 0.0f, dt = 0.0f;
        if (w.amp > 0.0f)
            family(r, w.k, R, phase, w.amp, hi, dr, dt);
        float hd = 0.0f, ddr = 0.0f, ddt = 0.0f;
        family(r, w.k2, 0.5f * std::sqrt(kG / w.k2) * w.tau, std::sqrt(kG * w.k2) * w.tau, w.amp2, hd, ddr, ddt);
        h += hi + hd;
        grad += dir * (dr + ddr);
        // Deep-water orbits: the surface water runs outward under a crest at omega * height.
        vel += glm::vec3(dir.x, 0.0f, dir.y) * (std::sqrt(kG * w.k) * hi + std::sqrt(kG * w.k2) * hd);
        vel.y += dt + ddt;
    }
    // Soft limit (tanh): the shaders do the same.
    const float t = std::tanh(h / kWakeLimit);
    const float squash = 1.0f - t * t;
    h = kWakeLimit * t;
    grad *= squash;
    vel *= squash;
    if (slope)
        *slope = grad;
    if (velocity)
        *velocity = vel;
    if (foam)
        *foam = std::min(f, 1.0f);
    return h;
}

void WakeField::emit(uint32_t source, glm::vec2 at, glm::vec2 velocity, float length, float beam, float waveDrag, double now)
{
    const float U = glm::length(velocity);
    if (U < 0.8f) {
        stop(source);
        return;
    }
    const float lambda = 2.0f * kPi * U * U / kG;
    const float spacing = std::clamp(0.2f * lambda, 1.5f, 12.0f);
    auto it = m_last.find(source);
    if (it == m_last.end()) {
        m_last[source] = at;
        return;
    }
    Head& head = m_heads[source];
    head.at = at;
    head.back = it->second;
    head.foam = std::clamp((U - 1.5f) / 8.0f, 0.0f, 1.0f) * 0.8f;
    head.foamRadius = 0.5f * beam;
    head.t = now;
    const float ds = glm::length(at - it->second);
    if (ds < spacing)
        return;
    Sample s;
    s.p = at;
    s.back = it->second;
    it->second = at;
    s.t0 = now;
    s.k = kG / (U * U);
    // The diverging waves: ~55 degrees off the track, but a hull can't make waves much
    // shorter than itself, so a fast boat's are set by its length: a narrow V of short waves.
    s.k2 = std::max(s.k * kDivK, 2.0f * kPi / (1.2f * std::max(length, 1.0f)));
    // Slow and heavy: big transverse rollers. On the plane: mostly the diverging arms.
    const float fn = U / std::sqrt(kG * std::max(length, 1.0f));
    s.transverse = std::clamp(1.3f - 1.5f * fn, 0.1f, 1.0f);
    s.diverging = 1.0f - 0.3f * s.transverse;
    s.energy = std::max(waveDrag, 0.0f) * ds;
    // Churned water: a planing hull's prop wash and spray whiten a strip about its beam wide.
    s.foam = std::clamp((U - 1.5f) / 8.0f, 0.0f, 1.0f) * 0.8f;
    s.foamRadius = 0.5f * beam;
    s.length = std::max(length, 1.0f);
    s.source = source;
    m_samples.push_back(s);
}

void WakeField::expire(double now)
{
    m_samples.erase(std::remove_if(m_samples.begin(), m_samples.end(),
                                   [&](const Sample& s) {
                                       const WakeRing r = ringAt(s, now);
                                       return r.tau > kLife || (r.amp + r.amp2 < 0.003f && r.foam < 0.01f && r.tau > 2.0f);
                                   }),
                    m_samples.end());
    for (auto it = m_heads.begin(); it != m_heads.end();)
        it = now - it->second.t > 0.5 ? m_heads.erase(it) : std::next(it); // its boat has gone
}

WakeRing WakeField::headRing(const Head& h)
{
    WakeRing r;
    r.p = h.at;
    r.back = h.back;
    r.k = r.k2 = 1.0f; // no waves: amp 0
    r.foam = h.foam;
    r.foamRadius = h.foamRadius;
    return r;
}

WakeRing WakeField::ringAt(const Sample& s, double now) const
{
    WakeRing r;
    r.p = s.p;
    r.k = s.k;
    r.tau = std::max(float(now - s.t0), 0.0f);
    // Each family's share of the energy, spread round the half ring carrying it and
    // across its (Gaussian) width: height falls as 1 / sqrt(distance).
    const float fade = std::exp(-r.tau / kViscousLife);
    // The spacing the samples were dropped at (WakeField::emit).
    const float spacing = std::clamp(0.2f * (2.0f * kPi / s.k), 1.5f, 12.0f);
    const float total = s.transverse + s.diverging;
    auto height = [&](float k, float share) {
        const float R = 0.5f * std::sqrt(kG / k) * r.tau;
        const float width = kPi / k + 0.1f * R;
        const float area = kPi * std::max({R, width, 1.5f * s.length}) * 1.7725f * width;
        const float a = kCalibrate * std::sqrt(2.0f * s.energy * share / total / (kRho * kG * area)) * fade;
        // No steeper than a wake wave runs (ak ~ 0.12, well short of breaking) once the neighbouring
        // rings that crest with this one (a ring's half-wavelength width over the sample spacing) add in.
        const float lambda = 2.0f * kPi / k;
        const float overlap = std::max(0.5f * lambda / spacing, 1.0f);
        return std::min(a, 0.12f / k / overlap);
    };
    r.k2 = s.k2;
    r.amp = height(s.k, s.transverse);
    r.amp2 = height(s.k2, s.diverging);
    r.back = s.back;
    // The white strip spreads and thins as the bubbles rise out of it.
    r.foamRadius = s.foamRadius + 0.25f * r.tau;
    r.foam = s.foam * std::exp(-r.tau / 10.0f) * s.foamRadius / r.foamRadius;
    return r;
}

void WakeField::ringsNear(glm::vec2 p, float radius, uint32_t ignore, double now, std::vector<WakeRing>& out) const
{
    out.clear();
    for (const auto& [source, h] : m_heads) {
        const float reach = 2.5f * h.foamRadius + glm::length(h.back - h.at) + radius;
        if (source != ignore && glm::dot(p - h.at, p - h.at) < reach * reach)
            out.push_back(headRing(h));
    }
    for (const Sample& s : m_samples) {
        if (s.source == ignore)
            continue;
        const WakeRing r = ringAt(s, now);
        const float reach = wakeReach(r) + radius;
        const glm::vec2 d = p - s.p;
        if (glm::dot(d, d) < reach * reach)
            out.push_back(r);
    }
}

int WakeField::pack(glm::vec2 focus, double now, glm::vec4* out) const
{
    // Nearest first (the patch only draws ~250 m round the camera).
    std::vector<std::pair<float, const Sample*>> order;
    order.reserve(m_samples.size());
    for (const Sample& s : m_samples) {
        const WakeRing r = ringAt(s, now);
        const float gap = glm::length(focus - s.p) - wakeReach(r);
        if (gap < 260.0f)
            order.push_back({gap, &s});
    }
    // The boats' own churned water from the stern back comes first.
    size_t used = 0;
    for (const auto& [source, h] : m_heads) {
        if (used >= size_t(kRendered) / 4 || glm::length(focus - h.at) > 300.0f)
            continue;
        const WakeRing r = headRing(h);
        out[3 * used] = {r.p.x, r.p.y, r.k, 0.0f};
        out[3 * used + 1] = {0.0f, 0.0f, r.k2, 0.0f};
        out[3 * used + 2] = {r.back.x, r.back.y, r.foam, r.foamRadius};
        ++used;
    }
    out += 3 * used;
    const size_t n = std::min(order.size(), size_t(kRendered) - used);
    std::partial_sort(order.begin(), order.begin() + std::ptrdiff_t(n), order.end(),
                      [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < n; ++i) {
        const WakeRing r = ringAt(*order[i].second, now);
        out[3 * i] = {r.p.x, r.p.y, r.k, r.tau};
        out[3 * i + 1] = {r.amp, r.amp2, r.k2, 0.0f};
        out[3 * i + 2] = {r.back.x, r.back.y, r.foam, r.foamRadius};
    }
    return int(n + used);
}

} // namespace sandbox::water
