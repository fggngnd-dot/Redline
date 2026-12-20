// Storm damage in the running game (Simulation's side of weather/StormDamage):
// what fell gets a collider to drive into, a road it blocks is driven round,
// the streets a downed line fed go dark, live wires on the ground bite.

#include "Simulation.h"

#include "Player.h"
#include "weather/StormDamage.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

namespace {

// The trunk (or pole) lying as it fell: a box from its foot along it.
// Trees: only the trunk up into the crown is solid (the crown gives).
void fallenBox(const weather::Downed& d, glm::vec3& centre, glm::vec3& half, glm::quat& rot)
{
    const float len = std::max(d.height - d.pivot, 1.0f) * (d.kind == weather::DownKind::Pole ? 1.0f : 0.62f);
    const glm::vec3 axis(d.dir.x * std::sin(d.angle), std::cos(d.angle), d.dir.y * std::sin(d.angle));
    centre = d.foot() + axis * (len * 0.5f);
    const float r = std::max(d.radius, 0.12f);
    half = glm::vec3(r, r, len * 0.5f);
    // +Z of the box along the trunk.
    const glm::vec3 z = glm::normalize(axis);
    glm::vec3 x = glm::cross(glm::vec3(0, 1, 0), z);
    if (glm::length(x) < 1e-3f)
        x = {1, 0, 0};
    x = glm::normalize(x);
    const glm::vec3 y = glm::cross(z, x);
    rot = glm::quat_cast(glm::mat3(x, y, z));
}

} // namespace

void Simulation::stepStormDamage()
{
    if (!m_storm)
        return;
    m_storm->enabled = stormDamageEnabled;
    const glm::vec3 focus = m_playerCar ? m_playerCar->current.position : m_player->feet();
    m_storm->step(kStep, *m_weather, focus, focus);

    // Where a falling thing stops: a house, a wall, a car in the way (once
    // the chunk has dropped the standing tree from its collision).
    m_storm->checkRests([this](const weather::Downed& d) -> float {
        const glm::vec3 foot = d.foot();
        if (m_collision->rebuilding(m_collision->chunkOf(foot)) || d.since < 0.6f)
            return std::nanf(""); // not yet
        const float len = std::max(d.height - d.pivot, 1.0f) * 0.9f;
        for (float a = 0.3f; a < std::min(d.rest, 1.3f); a += 0.07f) {
            const glm::vec3 axis(d.dir.x * std::sin(a), std::cos(a), d.dir.y * std::sin(a));
            const redline::physics::RayHit hit = m_physics->castRay(foot + axis * 2.5f, foot + axis * len, false);
            if (hit.hit)
                return a - 0.04f;
        }
        return d.rest;
    });

    // Chunks to build again (the standing copy gone, or a new pole up), a
    // few at once: wild trees coming down in a storm come in bursts.
    for (const auto& r : m_storm->takeRebuilds())
        m_stormRebuilds.push_back(r);
    m_stormRebuildIn -= kStep;
    if (!m_stormRebuilds.empty() && m_stormRebuildIn <= 0.0f) {
        for (const auto& [lo, hi] : m_stormRebuilds)
            rebuildChunksAround(lo, hi);
        m_stormRebuilds.clear();
        m_stormRebuildIn = 0.4f;
    }

    // Colliders for what's lying there (and none for what's been cleared).
    JPH::BodyInterface& bi = m_physics->bodies();
    std::unordered_set<uint32_t> present;
    for (const weather::Downed& d : m_storm->downed()) {
        if (!d.landed)
            continue;
        present.insert(d.id);
        if (m_stormBodies.count(d.id))
            continue;
        glm::vec3 centre, half;
        glm::quat rot;
        fallenBox(d, centre, half, rot);
        JPH::RefConst<JPH::Shape> box = new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z), 0.02f);
        m_stormBodies[d.id] = m_physics->addStatic(box.GetPtr(), centre, rot);
    }
    for (auto it = m_stormBodies.begin(); it != m_stormBodies.end();) {
        if (!present.count(it->first)) {
            m_physics->removeAndDestroy(it->second);
            it = m_stormBodies.erase(it);
        } else {
            ++it;
        }
    }
    (void)bi;

    // The streets with no power.
    if (m_storm->outageVersion() != m_stormOutages) {
        m_stormOutages = m_storm->outageVersion();
        m_grid->setLineOutages(m_storm->outages());
    }

    // Live wires on the ground: walk into one and it bites (once a second
    // while you're in it, hard enough to put you down in a few).
    m_stormShock = std::max(m_stormShock - kStep, 0.0f);
    if (!m_playerCar && m_player->state() == Player::State::OnFoot) {
        const glm::vec3 me = m_player->feet();
        for (const weather::DownedSpan& sp : m_storm->spans()) {
            if (!sp.live)
                continue;
            if (glm::length(glm::vec2(me.x - sp.ground.x, me.z - sp.ground.z)) < 1.6f && std::abs(me.y - sp.ground.y) < 1.5f &&
                m_stormShock <= 0.0f) {
                changeHealth(-34.0f);
                m_stormShock = 1.0f;
                m_stormEvents.push_back({weather::StormEvent::Kind::Arc, sp.ground + glm::vec3(0, 0.2f, 0), 1.5f, 0});
            }
        }
    }

    for (const weather::StormEvent& e : m_storm->takeEvents())
        m_stormEvents.push_back(e);
    if (m_stormEvents.size() > 256)
        m_stormEvents.erase(m_stormEvents.begin(), m_stormEvents.end() - 256);
}

void Simulation::stormObstacles(std::vector<TrafficObstacle>& out) const
{
    if (!m_storm)
        return;
    for (const weather::Downed& d : m_storm->downed()) {
        if (!d.landed || !d.onRoad)
            continue;
        const glm::vec3 a = d.foot(), b = d.top();
        TrafficObstacle o;
        o.position = {(a.x + b.x) * 0.5f, (a.z + b.z) * 0.5f};
        o.forward = d.dir;
        o.halfLength = 0.5f * glm::length(glm::vec2(b.x - a.x, b.z - a.z)) + 0.5f;
        o.halfWidth = d.kind == weather::DownKind::Pole ? 0.6f : std::max(1.5f, d.height * 0.22f);
        o.stalled = true;
        out.push_back(o);
    }
}

} // namespace sandbox
