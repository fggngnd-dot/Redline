#include "water/Swimmer.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::water {

namespace {
constexpr float kG = 9.81f;
float approach(float x, float target, float rate)
{
    return x < target ? std::min(x + rate, target) : std::max(x - rate, target);
}
} // namespace

float Swimmer::feetBelow() const
{
    // Upright treading: feet 1.35 m under the chest; flat out: barely below it.
    return 1.35f - 1.1f * pace;
}

void Swimmer::step(WaterSampler& water, const SwimInput& in, float bottom, float dt)
{
    const glm::vec2 xz(chest.x, chest.z);
    const float surface = water.height(xz);
    glm::vec3 flow = water.velocity(xz);
    // Near the surface the water rises and falls with it (the surface's own rate, step to step).
    const float rate = started && dt > 0.0f ? std::clamp((surface - lastSurface) / dt, -3.0f, 3.0f) : 0.0f;
    lastSurface = surface;
    started = true;
    flow.y = rate * std::exp(-std::max(surface - chest.y, 0.0f) * 0.4f);
    depth = surface - chest.y;

    // --- Stroke: which way, how hard ---
    glm::vec3 wish(in.wish.x, 0.0f, in.wish.z);
    const float want = std::min(glm::length(wish), 1.0f);
    if (want > 1e-3f)
        wish /= glm::length(wish);
    const bool sprinting = in.sprint && want > 0.1f && stamina > 0.05f;
    stamina = std::clamp(stamina + (sprinting ? -dt / 25.0f : dt / 15.0f), 0.0f, 1.0f);
    const float push = want * (sprinting ? kSprintStroke : kStroke);
    glm::vec3 force = wish * push;
    // Diving: strokes drive down; let go and they kick back up for air.
    if (in.dive) {
        force.y -= kStroke * 1.1f;
    } else if (depth > 0.9f) {
        force.y += kStroke * 0.9f; // swimming back up
    } else {
        // At the surface: kicking to keep the head out as the waves lift and drop it
        // (a near-neutral body would otherwise wallow a foot under every crest).
        const float rest = 0.28f - 0.2f * pace; // lying flat, the back awash
        const float keep = 700.0f * (depth - rest) + 220.0f * (flow.y - velocity.y);
        force.y += std::clamp(keep, -200.0f, 260.0f);
    }

    // --- Floating: the share of the body under water lifts it ---
    const float sub = std::clamp(0.5f + depth / kThickness, 0.0f, 1.0f);
    force.y += kWaterDensity * kG * kVolume * sub - kMass * kG;

    // --- Drag through the water, which moves with the waves ---
    const glm::vec3 rel = velocity - flow;
    const glm::vec3 relH(rel.x, 0.0f, rel.z);
    const float lying = 0.3f + 0.7f * pace; // flat out it slips through; upright it's a wall
    const float areaH = 0.12f / lying;       // m² frontal
    const float wet = std::max(sub, 0.15f);
    force -= 0.5f * kWaterDensity * 0.9f * areaH * wet * glm::length(relH) * relH;
    force.y -= 0.5f * kWaterDensity * 1.0f * 0.35f * wet * std::abs(rel.y) * rel.y;
    // (Out of the water, falling off the pier, the weight in that sum is all there is.)
    velocity += (force / (kMass + kAddedMass * sub)) * dt;
    chest += velocity * dt;
    // The lake bed.
    const float floor = bottom + 0.25f;
    if (chest.y < floor) {
        chest.y = floor;
        velocity.y = std::max(velocity.y, 0.0f);
    }

    // --- How the body lies, facing, the arms ---
    const float speed = glm::length(glm::vec2(velocity.x - flow.x, velocity.z - flow.z));
    pace = approach(pace, std::clamp(std::max(speed / 1.1f, in.dive ? 1.0f : 0.0f), 0.0f, 1.0f), dt * 1.5f);
    if (want > 0.1f) {
        const float target = std::atan2(wish.x, wish.z);
        float d = target - yaw;
        while (d > 3.14159265f)
            d -= 6.2831853f;
        while (d < -3.14159265f)
            d += 6.2831853f;
        yaw += d * std::min(dt * 3.0f, 1.0f);
    }
    // A full arm cycle about every second (a steady recreational crawl; ~0.8 s flat out).
    stroke += dt * (sprinting ? 7.8f : 6.0f) * std::max(want, 0.35f);

    // --- Breath ---
    depth = water.height(glm::vec2(chest.x, chest.z)) - chest.y;
    under = depth > 0.35f + 0.25f * (1.0f - pace); // the head: higher above the chest while treading
    if (under)
        breath = std::max(breath - dt * (sprinting ? 1.6f : 1.0f), 0.0f);
    else
        breath = std::min(breath + dt * kBreath / 6.0f, kBreath);
    drowning = under && breath <= 0.0f;
}

} // namespace sandbox::water
