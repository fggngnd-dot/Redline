#include "gore/GoreDemo.h"

#include "Simulation.h"

#include <redline/Log.h>

#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <string>

namespace sandbox::gore {

using namespace redline::physics;
using damage::Cause;
using damage::Organ;
using R = damage::HitOutcome::Reaction;

namespace {

glm::vec3 surfacePoint(const Pedestrian& p, int bone, const glm::vec3& local)
{
    const BoneTransform& t = p.bones[size_t(bone)];
    return t.position + t.rotation * local;
}

} // namespace

void GoreDemo::stage(Simulation& sim)
{
    m_staged = true;
    const glm::vec3 feet = sim.player().feet();
    // The most open direction from the player (not into a shop front or a parked car).
    m_yaw = sim.player().yaw();
    float best = -1.0f;
    for (int i = 0; i < 16; ++i) {
        const float yaw = sim.player().yaw() + float(i) * 3.14159265f / 8.0f;
        const glm::vec3 f{std::sin(yaw), 0.0f, std::cos(yaw)};
        const glm::vec3 side{std::cos(yaw), 0.0f, -std::sin(yaw)};
        float clear = 1e9f;
        for (float s : {-5.5f, 0.0f, 5.5f})
            for (float h : {0.4f, 1.2f}) {
                const glm::vec3 from = feet + glm::vec3(0.0f, h, 0.0f);
                const glm::vec3 to = feet + f * 11.0f + side * s + glm::vec3(0.0f, h, 0.0f);
                const RayHit r = sim.physics().castRay(from, to, false);
                clear = std::min(clear, r.hit ? r.fraction * 11.0f : 11.0f);
            }
        if (clear > best + 0.5f) {
            best = clear;
            m_yaw = yaw;
        }
    }
    const glm::vec3 fwd{std::sin(m_yaw), 0.0f, std::cos(m_yaw)};
    const glm::vec3 across{std::cos(m_yaw), 0.0f, -std::sin(m_yaw)};
    m_centre = feet + fwd * 7.0f;
    const int count = m_scene == 1 ? 5 : m_scene == 4 ? 3 : 4;
    const int looks[] = {2, 7, 11, 15, 20, 5};
    PedestrianSystem& peds = sim.pedestrians();
    for (int i = 0; i < count; ++i) {
        const float off = (float(i) - float(count - 1) * 0.5f) * (m_scene == 3 ? 1.5f : 1.9f);
        glm::vec3 at = m_centre + across * off;
        at.y = peds.groundHeight(sim.world(), {at.x, at.z});
        const uint32_t id = peds.spawnStaff(at, m_yaw + 3.14159265f, looks[i]);
        if (Pedestrian* p = peds.find(id)) {
            p->stationed = false; // free to run, fall and crawl like anyone else
            p->keep = true;
        }
        m_people.push_back(id);
    }
    m_centre.y = peds.groundHeight(sim.world(), {m_centre.x, m_centre.z});
}

void GoreDemo::fire(Simulation& sim)
{
    m_fired = true;
    PedestrianSystem& peds = sim.pedestrians();
    const glm::vec3 fwd{std::sin(m_yaw), 0.0f, std::cos(m_yaw)};
    const glm::vec3 shooter = m_centre - fwd * 7.0f + glm::vec3(0.0f, 1.45f, 0.0f);
    auto shoot = [&](size_t who, int bone, const glm::vec3& local, Cause cause, float energy, float push,
                     Organ organ = Organ::None, int reaction = -1) {
        if (who >= m_people.size())
            return;
        Pedestrian* p = peds.find(m_people[who]);
        if (!p)
            return;
        const glm::vec3 at = surfacePoint(*p, bone, local);
        const glm::vec3 dir = glm::normalize(at - shooter);
        peds.wound(*p, bone, cause, energy, dir * push, at, organ, reaction);
    };
    switch (m_scene) {
    case 1:
        shoot(0, Head, {0.0f, 0.16f, 0.1f}, Cause::Bullet, 1.0f, 30.0f);
        shoot(1, Chest, {-0.08f, 0.1f, 0.12f}, Cause::Bullet, 2.4f, 40.0f, Organ::Lung, int(R::Collapse));
        for (int k = 0; k < 9; ++k) {
            // Buckshot from two metres: most of the load in one leg.
            const float s = float(k);
            if (k < 6)
                shoot(2, ShinR, {0.02f * std::sin(s * 2.1f), -0.12f - 0.03f * s, 0.05f}, Cause::Pellet, 0.45f, 11.0f);
            else
                shoot(2, ThighR, {0.03f * std::sin(s), -0.2f - 0.04f * s, 0.07f}, Cause::Pellet, 0.45f, 11.0f);
        }
        shoot(3, Head, {0.01f, 0.14f, 0.1f}, Cause::Bullet, 3.2f, 45.0f);
        shoot(4, ThighR, {0.05f, -0.16f, 0.06f}, Cause::Bullet, 1.0f, 30.0f, Organ::Femoral, int(R::Collapse));
        break;
    case 2:
        shoot(0, Spine, {0.04f, 0.12f, 0.11f}, Cause::Bullet, 1.0f, 30.0f, Organ::Gut, int(R::Stagger));
        shoot(1, UpperArmL, {0.03f, -0.12f, 0.04f}, Cause::Bullet, 1.0f, 30.0f, Organ::Muscle, int(R::Stagger));
        shoot(2, ShinR, {0.0f, -0.2f, 0.05f}, Cause::Bullet, 0.9f, 25.0f, Organ::Muscle, int(R::Stagger));
        shoot(3, ThighL, {-0.02f, -0.1f, 0.07f}, Cause::Bullet, 1.0f, 30.0f, Organ::Bone, int(R::Collapse));
        break;
    case 3:
        peds.blast(m_centre + fwd * 0.6f + glm::vec3(0.0f, 0.3f, 0.0f), 9.0f, 14.0f);
        break;
    case 4: {
        const float speeds[] = {9.0f, 16.0f, 28.0f};
        for (size_t i = 0; i < m_people.size() && i < 3; ++i)
            if (Pedestrian* p = peds.find(m_people[i])) {
                damage::applyImpact(p->wounds, speeds[i], ShinR, {0.0f, -0.2f, 0.06f}, Cause::Vehicle, true, 77u + uint32_t(i));
                const glm::vec3 push = fwd * speeds[i] * 1.05f + glm::vec3(0.0f, 1.2f + speeds[i] * 0.18f, 0.0f);
                peds.injure(*p, push, std::max(0.6f, p->wounds.severity()));
            }
        break;
    }
    default:
        break;
    }
    for (uint32_t id : m_people)
        if (const Pedestrian* p = peds.find(id)) {
            std::string line = "Gore demo: person " + std::to_string(id) + (p->wounds.dead ? " DEAD" : " alive") + ":";
            for (const damage::Wound& w : p->wounds.wounds)
                line += " [" + damage::describe(w) + "]";
            redline::log::info(line);
        }
}

void GoreDemo::step(Simulation& sim, long frame)
{
    if (m_scene <= 0)
        return;
    if (!m_staged && frame >= m_frame)
        stage(sim);
    if (m_staged && !m_fired && frame >= m_frame + 30)
        fire(sim);
    if (m_fired && (frame - m_frame - 30) % 600 == 300) {
        const damage::SceneSeverity s = sim.sceneSeverity(m_centre, 25.0f);
        char msg[400];
        std::snprintf(msg, sizeof msg, "Gore demo +%.0f s: scene %s: %s (%.1f l of blood)", double(frame - m_frame - 30) / 60.0,
                      s.levelName(), s.summary().c_str(), double(s.bloodLitres));
        redline::log::info(msg);
    }
}

} // namespace sandbox::gore
