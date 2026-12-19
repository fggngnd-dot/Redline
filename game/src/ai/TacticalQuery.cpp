#include "TacticalQuery.h"

#include "../World.h"

#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>

namespace sandbox::ai {

using redline::physics::PhysicsWorld;
using redline::physics::RayHit;

glm::vec3 hideEye(const CoverPoint& p)
{
    // Crouched behind something low (the eye just under its top), or standing
    // tucked in against a wall.
    const float eye = p.low() ? std::min(1.0f, p.height - 0.35f) : 1.55f;
    return {p.at.x, p.ground + eye, p.at.y};
}

glm::vec2 peekSpot(const CoverPoint& p)
{
    return p.at + p.peek * 0.8f;
}

glm::vec3 peekEye(const CoverPoint& p)
{
    const glm::vec2 s = peekSpot(p);
    return {s.x, p.ground + 1.55f, s.y};
}

float shieldGap(const PhysicsWorld& physics, const glm::vec3& eye, const glm::vec3& target)
{
    // Start clear of whoever is looking: a ray from inside the player's own
    // capsule would stop dead in it and prove nothing.
    const glm::vec3 d = target - eye;
    const float l = glm::length(d);
    if (l < 1.0f)
        return -1.0f;
    const glm::vec3 from = eye + d * (std::min(2.5f, l * 0.3f) / l);
    const RayHit hit = physics.castRay(from, target, false);
    if (!hit.hit)
        return -1.0f;
    return (1.0f - hit.fraction) * glm::length(target - from);
}

bool shielded(const PhysicsWorld& physics, const glm::vec3& eye, const glm::vec3& target, float within)
{
    const float gap = shieldGap(physics, eye, target);
    return gap >= 0.0f && gap <= within;
}

bool clearShot(const PhysicsWorld& physics, const glm::vec3& eye, const glm::vec3& to)
{
    const glm::vec3 d = to - eye;
    const float l = glm::length(d);
    if (l < 0.5f)
        return true;
    const glm::vec3 from = eye + d * (0.4f / l);
    const RayHit hit = physics.castRay(from, to, false);
    if (!hit.hit)
        return true;
    const float len = glm::length(to - from);
    return hit.fraction * len > len - 1.0f;
}

namespace {

float closestOnSegment(glm::vec2 a, glm::vec2 b, glm::vec2 p)
{
    const glm::vec2 ab = b - a;
    const float l2 = glm::dot(ab, ab);
    const float t = l2 > 1e-6f ? std::clamp(glm::dot(p - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
    return glm::length(a + ab * t - p);
}

} // namespace

CoverChoice findCover(const World& world, const PhysicsWorld& physics, CoverField& field, AiScheduler& scheduler, const CoverQuery& q)
{
    CoverChoice out;
    if (!scheduler.takeQuery(q.urgent)) {
        out.deferred = true;
        return out;
    }
    std::vector<CoverPoint> candidates;
    field.gather(world, q.agent, q.searchRadius, candidates);
    out.candidates = int(candidates.size());
    const glm::vec2 threat{q.threat.x, q.threat.z};
    const float toThreatNow = glm::length(q.agent - threat);

    struct Scored {
        float score;
        size_t index;
    };
    std::vector<Scored> scored;
    for (size_t i = 0; i < candidates.size(); ++i) {
        const CoverPoint& p = candidates[i];
        const glm::vec2 toThreat = threat - p.at;
        const float range = glm::length(toThreat);
        if (range < q.minRange || range > q.maxRange)
            continue;
        const glm::vec2 dir = toThreat / std::max(range, 1e-3f);
        // The solid thing has to be between them and the threat.
        const float facing = glm::dot(p.shield, dir);
        if (facing < 0.3f)
            continue;
        // Not a spot someone else has (or is running to), nor one right on top of a teammate.
        bool taken = false;
        for (glm::vec2 t : q.taken)
            if (glm::length(t - p.at) < 1.6f)
                taken = true;
        if (taken)
            continue;
        // Getting there mustn't mean running across in front of the threat.
        const float travel = glm::length(p.at - q.agent);
        const float pass = closestOnSegment(q.agent, p.at, threat);
        if (pass < std::min(6.0f, toThreatNow * 0.6f) && pass < range - 0.5f)
            continue;
        if (q.intent == CoverQuery::Intent::Advance && range > q.currentRange - 3.0f)
            continue;
        if (q.intent == CoverQuery::Intent::FallBack && range < q.currentRange + 4.0f)
            continue;
        // Flank: only spots well round to the side the coordinator picked.
        const float flankAlign = q.intent == CoverQuery::Intent::Flank ? glm::dot(-dir, q.flankDir) : 0.0f;
        if (q.intent == CoverQuery::Intent::Flank && flankAlign < 0.8f)
            continue;

        // Score (Killzone-style weights, out of ~100).
        float s = 0.0f;
        s += 20.0f * (1.0f - std::clamp(travel / q.searchRadius, 0.0f, 1.0f)); // close to hand
        if (range >= q.preferredMin && range <= q.preferredMax)
            s += 10.0f;                                                          // where they like to fight
        else
            s += 10.0f * std::max(0.0f, 1.0f - std::min(std::abs(range - q.preferredMin), std::abs(range - q.preferredMax)) / 15.0f);
        s += 8.0f * facing;                                                      // square on to the threat
        s += p.low() ? 0.0f : 6.0f;                                              // a wall beats a car door
        if (q.intent == CoverQuery::Intent::Advance)
            s += 15.0f * std::clamp((q.currentRange - range) / 15.0f, 0.0f, 1.0f);
        if (q.intent == CoverQuery::Intent::FallBack)
            s += 15.0f * std::clamp((range - q.currentRange) / 15.0f, 0.0f, 1.0f);
        if (q.intent == CoverQuery::Intent::Flank)
            s += 25.0f * (flankAlign - 0.8f) / 0.2f;
        // Spread out: a squad bunched behind one car is one grenade.
        for (glm::vec2 m : q.mates) {
            const float d = glm::length(m - p.at);
            if (d < 4.0f)
                s -= 10.0f * (1.0f - d / 4.0f);
        }
        scored.push_back({s, i});
    }
    out.passed = int(scored.size());
    if (scored.empty())
        return out;
    std::sort(scored.begin(), scored.end(), [](const Scored& a, const Scored& b) { return a.score > b.score; });

    const glm::vec3 eye = q.threat + glm::vec3(0.0f, q.threatEye, 0.0f);
    const glm::vec3 chest = q.threat + glm::vec3(0.0f, 1.3f, 0.0f);
    float best = -1e9f;
    const int finalists = std::min<int>(q.finalists, int(scored.size()));
    for (int k = 0; k < finalists; ++k) {
        const int rays = q.needLineOfFire ? 2 : 1;
        if (!scheduler.takeRays(rays, q.urgent && k == 0)) {
            if (k == 0)
                out.deferred = true;
            break;
        }
        const CoverPoint& p = candidates[scored[size_t(k)].index];
        ++out.rayTested;
        // Hidden from the threat. Best by the spot's own cover (it stays
        // cover when they move a little); anything else in the way still hides.
        const float gap = shieldGap(physics, eye, hideEye(p));
        if (gap < 0.0f) {
            if (std::getenv("REDLINE_AI_QUERY_LOG")) {
                const glm::vec3 t = hideEye(p);
                std::printf("   reject %s at (%.1f %.1f %.1f) h %.2f: in plain view\n", p.kind == CoverPoint::Kind::Car ? "car" : "corner",
                            double(t.x), double(t.y), double(t.z), double(p.height));
            }
            continue;
        }
        float s = scored[size_t(k)].score + (gap <= 3.5f ? 20.0f : 8.0f); // Killzone's "cover from threats"
        bool fire = false;
        if (q.needLineOfFire) {
            fire = clearShot(physics, peekEye(p), chest);
            if (fire)
                s += 40.0f; // line of fire to the main threat
        }
        if (s > best) {
            best = s;
            out.found = true;
            out.point = p;
            out.score = s;
            out.lineOfFire = fire;
        }
    }
    return out;
}

bool detour(glm::vec2 a, glm::vec2 b, glm::vec2 centre, glm::vec2 axisX, glm::vec2 half, float margin, glm::vec2& via)
{
    const glm::vec2 ax = glm::length(axisX) > 1e-4f ? glm::normalize(axisX) : glm::vec2(1.0f, 0.0f);
    const glm::vec2 az{-ax.y, ax.x};
    const glm::vec2 h = half + glm::vec2(margin);
    auto local = [&](glm::vec2 p) { return glm::vec2(glm::dot(p - centre, ax), glm::dot(p - centre, az)); };
    const glm::vec2 la = local(a), lb = local(b);
    // Slab test of the segment against the grown box.
    float t0 = 0.0f, t1 = 1.0f;
    const glm::vec2 d = lb - la;
    for (int k = 0; k < 2; ++k) {
        if (std::abs(d[k]) < 1e-6f) {
            if (la[k] < -h[k] || la[k] > h[k])
                return false;
            continue;
        }
        float e0 = (-h[k] - la[k]) / d[k], e1 = (h[k] - la[k]) / d[k];
        if (e0 > e1)
            std::swap(e0, e1);
        t0 = std::max(t0, e0);
        t1 = std::min(t1, e1);
        if (t0 > t1)
            return false;
    }
    // Ends inside the box (a cover spot right against it) don't need a way round
    // unless the line runs through the far side.
    if (t1 - t0 < 0.05f)
        return false;
    float bestLen = 1e30f;
    const float gx = h.x + 0.05f, gz = h.y + 0.05f;
    for (glm::vec2 c : {glm::vec2(gx, gz), glm::vec2(-gx, gz), glm::vec2(gx, -gz), glm::vec2(-gx, -gz)}) {
        const glm::vec2 w = centre + ax * c.x + az * c.y;
        const float len = glm::length(w - a) + glm::length(b - w);
        if (len < bestLen) {
            bestLen = len;
            via = w;
        }
    }
    return true;
}

} // namespace sandbox::ai
