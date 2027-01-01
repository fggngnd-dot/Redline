#include "trees/Trample.h"

#include <redline/Renderer.h>

#include <algorithm>
#include <cmath>

namespace sandbox::trees {

void Trample::touch(uint32_t key, const glm::vec3& at, float radius, PushKind kind)
{
    Spot s;
    s.at = s.to = at;
    s.radius = radius;
    s.strength = 1.0f;
    m_live.push_back(s);
    // Grass stems stand up again in ~half a minute after a foot, a few minutes
    // after a car's weight (crushed, some stay kinked), longer under a body.
    const float recover = kind == PushKind::Foot ? 35.0f : kind == PushKind::Paw ? 20.0f : kind == PushKind::Tyre ? 240.0f : 400.0f;
    const float strength = kind == PushKind::Foot ? 0.75f : kind == PushKind::Paw ? 0.5f : 1.0f;
    // The trail: one stretch at a time, closed when it gets long or turns.
    auto [it, fresh] = m_open.try_emplace(key);
    Open& o = it->second;
    if (fresh || o.seen > 0.5f || glm::length(at - o.last) > 3.0f) {
        if (!fresh && glm::length(o.spot.to - o.spot.at) > 0.05f)
            m_trail.push_back(o.spot);
        o.spot = s;
        o.spot.recover = recover;
        o.spot.strength = strength;
    }
    o.seen = 0.0f;
    o.last = at;
    o.spot.to = at;
    o.spot.radius = radius;
    o.spot.strength = strength;
    const glm::vec2 run(o.spot.to.x - o.spot.at.x, o.spot.to.z - o.spot.at.z);
    if (glm::length(run) > 4.0f) {
        m_trail.push_back(o.spot);
        o.spot.at = at;
    }
    if (m_trail.size() >= kMaxTrail)
        m_trail.erase(m_trail.begin(), m_trail.begin() + long(kMaxTrail / 10));
}

void Trample::step(float dt)
{
    m_live.clear();
    for (Spot& s : m_trail)
        s.strength -= dt / s.recover;
    m_trail.erase(std::remove_if(m_trail.begin(), m_trail.end(), [](const Spot& s) { return s.strength <= 0.0f; }), m_trail.end());
    // Stretches nobody is laying any more go to the trail.
    for (auto it = m_open.begin(); it != m_open.end();) {
        it->second.seen += dt;
        if (it->second.seen > 0.5f) {
            if (glm::length(it->second.spot.to - it->second.spot.at) > 0.05f)
                m_trail.push_back(it->second.spot);
            it = m_open.erase(it);
        } else {
            ++it;
        }
    }
}

void Trample::pack(const glm::vec3& view, redline::Environment& env) const
{
    constexpr size_t kMax = redline::Environment::kMaxPushers;
    // Live ones first (they move), then the stretches being laid, then the
    // trail, nearest first; only within ~60 m (the grass's reach).
    auto dist = [&](const Spot& s) {
        const glm::vec3 ab = s.to - s.at;
        const float t = glm::dot(ab, ab) > 1e-6f ? std::clamp(glm::dot(view - s.at, ab) / glm::dot(ab, ab), 0.0f, 1.0f) : 0.0f;
        return glm::length(s.at + ab * t - view);
    };
    std::vector<std::pair<float, const Spot*>> pick;
    pick.reserve(m_live.size() + m_open.size() + m_trail.size());
    for (const Spot& s : m_live)
        if (const float d = dist(s); d < 70.0f)
            pick.push_back({d - 2000.0f, &s});
    for (const auto& [key, o] : m_open)
        if (const float d = dist(o.spot); d < 60.0f && glm::length(o.spot.to - o.spot.at) > 0.05f)
            pick.push_back({d - 1000.0f, &o.spot});
    for (const Spot& s : m_trail)
        if (const float d = dist(s); d < 60.0f)
            pick.push_back({d / std::max(s.strength, 0.2f), &s});
    const size_t n = std::min(pick.size(), kMax);
    std::partial_sort(pick.begin(), pick.begin() + long(n), pick.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < kMax; ++i) {
        if (i < n) {
            const Spot& s = *pick[i].second;
            // Two rows each: (start, radius m (< 16) + 16 x strength in 64ths), (end, 0).
            const float strength = std::floor(std::clamp(s.strength, 0.0f, 1.0f) * 63.0f + 0.5f);
            env.pushers[i * 2] = glm::vec4(s.at, std::min(s.radius, 15.9f) + 16.0f * strength);
            env.pushers[i * 2 + 1] = glm::vec4(s.to, 0.0f);
        } else {
            env.pushers[i * 2] = env.pushers[i * 2 + 1] = glm::vec4(0.0f);
        }
    }
    env.pusherInfo = glm::vec4(float(n), 0.0f, 0.0f, 0.0f);
}

void Trample::clear()
{
    m_live.clear();
    m_trail.clear();
    m_open.clear();
}

} // namespace sandbox::trees
