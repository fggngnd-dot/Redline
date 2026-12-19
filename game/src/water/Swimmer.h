#pragma once
// A person in the water (water milestone 5): floating, treading water,
// swimming, diving and coming up for air, carried and shoved about by the
// waves and boats' wakes.
//
// The body is a little lighter than the water it displaces with a breath held
// (75 kg in 76 litres), so it floats with the head just out: the swimmer rides
// the local surface where the waves put it. Strokes push it along against
// water drag (0.5 rho Cd A v^2) through the water, which itself moves with the
// waves' orbits, so a breaking sea or a passing wake carries the swimmer off
// line and lifts them. Underwater the breath runs down; out of it, drowning.
// Research doc part 6 ("Swimming").

#include "water/BoatHull.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace sandbox::water {

struct SwimInput {
    glm::vec3 wish{0.0f}; // which way to swim (world, horizontal), length 0..1
    bool sprint = false;  // fast crawl (tires you)
    bool dive = false;    // held: swim down
};

struct Swimmer {
    static constexpr float kMass = 75.0f;          // kg
    static constexpr float kVolume = 0.0761f;      // m³ with a breath held (density ~985 kg/m³)
    static constexpr float kAddedMass = 20.0f;     // kg of water that moves with the body
    static constexpr float kBreath = 40.0f;        // s a person holds their breath swimming
    static constexpr float kThickness = 0.5f;      // m: the body's depth over which it goes from dry to wholly under
    static constexpr float kStroke = 60.0f;        // N a steady crawl pushes with (~1 m/s)
    static constexpr float kSprintStroke = 145.0f; // N flat out (~1.6 m/s)

    glm::vec3 chest{0.0f};    // the chest (centre of buoyancy), world
    glm::vec3 velocity{0.0f}; // world
    float yaw = 0.0f;         // facing (0 = +Z, as the player's)
    float breath = kBreath;   // s left
    float stamina = 1.0f;     // 0..1: sprinting runs it down
    float stroke = 0.0f;      // stroke cycle (radians, for the arms)
    float pace = 0.0f;        // 0 treading water .. 1 swimming flat out (how the body lies)
    float depth = 0.0f;       // the chest below the local surface (m, + = under)
    bool under = false;       // head below the surface
    bool drowning = false;    // out of breath and still under
    float lastSurface = 0.0f; // the surface over the swimmer last step (how fast it rises and falls)
    bool started = false;

    // One step. `bottom` is the lake bed under the swimmer (world y): it can't swim through it.
    void step(WaterSampler& water, const SwimInput& in, float bottom, float dt);
    // How far below the chest the feet hang (m): the body lies flat as it swims.
    float feetBelow() const;
};

} // namespace sandbox::water
