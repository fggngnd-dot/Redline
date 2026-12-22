#include "hud/HudLogic.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::hud {

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kSpread = 0.38f;     // radians: how wide one threat's glow is round the edge
constexpr float kInViewHalf = 0.62f; // radians either side of ahead that count as "in view"
constexpr float kInViewFade = 0.3f;  // radians past that over which the glow fades in
} // namespace

float wrapPi(float a)
{
    while (a > kPi)
        a -= 2.0f * kPi;
    while (a < -kPi)
        a += 2.0f * kPi;
    return a;
}

float relativeAngle(glm::vec2 from, glm::vec2 forward, glm::vec2 to)
{
    const glm::vec2 d = to - from;
    const float fl = glm::length(forward);
    const glm::vec2 f = fl > 1e-5f ? forward / fl : glm::vec2(0.0f, -1.0f);
    const glm::vec2 r(-f.y, f.x); // north (0, -1) -> east (1, 0)
    if (glm::length(d) < 1e-5f)
        return 0.0f;
    return std::atan2(glm::dot(d, r), glm::dot(d, f));
}

glm::vec2 screenDirection(float angle) { return {std::sin(angle), -std::cos(angle)}; }

glm::vec2 edgePoint(glm::vec2 screen, glm::vec2 dir, float inset)
{
    const glm::vec2 c = screen * 0.5f;
    const glm::vec2 half = c - glm::vec2(inset);
    float t = 1e9f;
    if (std::abs(dir.x) > 1e-6f)
        t = std::min(t, half.x / std::abs(dir.x));
    if (std::abs(dir.y) > 1e-6f)
        t = std::min(t, half.y / std::abs(dir.y));
    if (t > 1e8f)
        t = 0.0f;
    return c + dir * t;
}

float falloff(float distance, float range)
{
    if (distance >= range)
        return 0.0f;
    const float near = range * 0.25f;
    if (distance <= near)
        return 1.0f;
    const float t = (distance - near) / (range - near);
    return 1.0f - t * t * (3.0f - 2.0f * t); // smooth
}

float hiddenWeight(float angle)
{
    const float x = std::clamp((std::abs(wrapPi(angle)) - kInViewHalf) / kInViewFade, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

void edgeGlow(const std::vector<Threat>& threats, glm::vec2 me, glm::vec2 forward, int samples,
              std::vector<EdgeSample>& out)
{
    out.assign(size_t(std::max(samples, 0)), EdgeSample{});
    if (samples <= 0)
        return;
    for (const Threat& t : threats) {
        const float range = t.kind == ThreatKind::Police ? kPoliceRange : t.kind == ThreatKind::Caller ? kCallerRange : kShooterRange;
        float s = std::clamp(t.strength, 0.0f, 1.0f) * falloff(glm::distance(me, t.position), range);
        if (s <= 0.001f)
            continue;
        const float a = relativeAngle(me, forward, t.position);
        s *= hiddenWeight(a); // you can see them already: the edge is for what's behind you
        if (s <= 0.001f)
            continue;
        for (int i = 0; i < samples; ++i) {
            const float ai = 2.0f * kPi * float(i) / float(samples);
            const float d = wrapPi(ai - a) / kSpread;
            const float w = s * std::exp(-d * d);
            if (w < 0.002f)
                continue;
            EdgeSample& e = out[size_t(i)];
            float& v = t.kind == ThreatKind::Police ? e.police : t.kind == ThreatKind::Caller ? e.caller : e.shooter;
            v = 1.0f - (1.0f - v) * (1.0f - w); // several close together add up, never past 1
        }
    }
    // Surrounded (a six-star fight, the Guard on every side) the glow used to
    // fill the whole rim, red and blue, for minutes on end: it said nothing
    // and hid the game. The edge is a pointer, so only the directions that
    // stand out above the rest show, and no channel ever covers more than
    // kMaxEdgeCover (15%) of the rim's worth of glow.
    const size_t n = out.size();
    std::vector<float> sorted(n);
    for (int ch = 0; ch < 3; ++ch) {
        auto at = [&](EdgeSample& e) -> float& { return ch == 0 ? e.police : ch == 1 ? e.caller : e.shooter; };
        float sum = 0.0f;
        for (size_t i = 0; i < n; ++i)
            sum += sorted[i] = at(out[i]);
        if (sum <= 0.0f)
            continue;
        std::nth_element(sorted.begin(), sorted.begin() + std::ptrdiff_t(n / 2), sorted.end());
        const float bg = sorted[n / 2]; // what half the rim is above anyway
        float kept = 0.0f;
        for (size_t i = 0; i < n; ++i) {
            float& v = at(out[i]);
            v = bg > 0.0f ? std::max(v - bg, 0.0f) / std::max(1.0f - bg, 0.05f) : v;
            kept += v;
        }
        const float cover = kept / float(n);
        if (cover > kMaxEdgeCover)
            for (size_t i = 0; i < n; ++i)
                at(out[i]) *= kMaxEdgeCover / cover;
    }
}

void DamageIndicators::add(const Attack& a, float now)
{
    if (a.source != 0)
        for (Arrow& r : m_arrows)
            if (r.attack.source == a.source && r.attack.kind == a.kind && now - r.time < kLife) {
                r.attack.from = a.from;
                r.attack.damage += a.damage;
                r.time = now;
                r.hits = std::min(r.hits + 1.0f, 4.0f);
                return;
            }
    m_arrows.push_back({a, now, 1.0f});
    if (m_arrows.size() > kMax)
        m_arrows.erase(m_arrows.begin());
}

void DamageIndicators::prune(float now)
{
    m_arrows.erase(std::remove_if(m_arrows.begin(), m_arrows.end(),
                                  [&](const Arrow& r) { return now - r.time >= kLife || now < r.time - 1.0f; }),
                   m_arrows.end());
}

float DamageIndicators::alpha(const Arrow& a, float now)
{
    const float age = now - a.time;
    if (age < 0.0f || age >= kLife)
        return 0.0f;
    const float hold = kLife * 0.45f;
    if (age <= hold)
        return 1.0f;
    return 1.0f - (age - hold) / (kLife - hold);
}

} // namespace sandbox::hud
