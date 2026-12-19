#include "water/BoatSpray.h"

#include "Player.h"
#include "Simulation.h"
#include "combat/CombatView.h"
#include "water/WaterSystem.h"

#include <glm/geometric.hpp>
#include <cmath>

namespace sandbox::water {

void BoatSpray::update(Simulation& sim, combat::CombatView& view, const glm::vec3& camera, float dt, float range)
{
    if (dt <= 0.0f)
        return;
    BoatSystem& boats = sim.boats();
    WaterSystem& water = sim.water();
    auto surface = [&](const glm::vec3& p) { return water.heightAt({p.x, p.z}); };
    for (const auto& bp : boats.boats()) {
        const Boat& b = *bp;
        if (b.sunk || b.asleep)
            continue;
        const float dist = glm::length(b.current.position - camera);
        float& last = m_lastSlam[b.id];
        const float slam = b.slamShake;
        if (dist > range) {
            last = slam;
            continue;
        }
        const float speed = boats.speed(b);
        const BoatDesign& d = boats.design(b);
        const HullModel& hull = boatHull(b.model);
        // The bow parts the water a little aft of the stem; the faster she goes the further aft
        // (and the less) it climbs as she rises onto the plane.
        const float plane = std::clamp((speed - 6.0f) / 10.0f, 0.0f, 1.0f);
        const float t = 0.82f - 0.22f * plane;
        // How much water a hull this size throws: beam and weight; a canoe barely any.
        const float size = std::clamp(hull.shape.beam / 2.6f, 0.3f, 2.0f) * std::clamp(std::sqrt(d.mass / 2700.0f), 0.3f, 2.5f);
        const float strength = size * std::clamp((speed - 3.0f) / 6.0f, 0.0f, 1.0f) * (1.0f - 0.35f * plane);
        if (strength > 0.01f) {
            for (float side : {1.0f, -1.0f}) {
                const glm::vec3 root = waterlineAt(b.current.position, b.current.rotation, b.model, t, side, surface);
                glm::vec3 out = b.current.rotation * glm::vec3(side, 0.0f, 0.0f);
                out.y = 0.0f;
                if (glm::length(out) < 0.1f)
                    continue;
                view.bowSpray(root, glm::normalize(out), b.velocity, strength, dt);
            }
        }
        // A hull slamming down off a wave throws a sheet of water up both sides.
        if (slam > last + 0.25f) {
            const glm::vec3 at = b.current.position + b.current.rotation * glm::vec3(0.0f, 0.0f, hull.shape.length * 0.15f);
            view.waterSplash({at.x, surface(at), at.z}, b.velocity, std::min(0.6f + (slam - last) * 1.2f, 3.0f) * size);
            ++m_splashes;
        }
        last = slam;
    }
    // Someone going into the water.
    const Player& player = sim.player();
    const bool swimming = player.swimming();
    if (swimming && !m_wasSwimming) {
        const glm::vec3 f = player.feet();
        view.waterSplash({f.x, surface(f), f.z}, player.velocity(), 1.0f);
        ++m_splashes;
    }
    m_wasSwimming = swimming;
}

} // namespace sandbox::water
