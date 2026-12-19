#pragma once
// How the police end a car chase: the PIT (a nudge behind the rear wheel that
// spins the car round), spike strips and roadblocks. This file is the
// geometry and the timing, with no idea of crews or radios; Services.cpp and
// PursuitTactics.cpp (EmergencyServices::stepRoadblock and friends) put real
// units to work with it.
//
// What it's modelled on:
//   * The PIT starts by matching speed, then the cruiser's front corner is
//     put against the car behind its rear wheel and steered into it. Many US
//     agencies cap it at 35 mph; Shy Town's police drop that cap at 5 stars.
//   * Spike strips are hollow quills that let a tyre down at a controlled
//     rate. They slow a car, they don't stop it dead.
//   * A roadblock is set well ahead of the suspect by cars that can get there
//     first, and leaves a way out (here, the sidewalk).

#include "../Streets.h"
#include "../World.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <vector>

namespace sandbox::pursuit {

constexpr float kPitSpeedCap = 15.6f;     // m/s: 35 mph
constexpr float kPitSpeedCapFiveStars = 29.0f;
constexpr float kPitSlowest = 5.0f;       // slower than this there's nothing to spin: box them in

// A car as the tactics see it, flat on the ground plane.
struct Body {
    glm::vec2 position{0.0f};
    glm::vec2 forward{0.0f, 1.0f};
    glm::vec2 velocity{0.0f};
    float halfLength = 2.4f, halfWidth = 0.95f;
};

// Which side of the target the cruiser is on: +1 its right, -1 its left.
float sideOf(const Body& target, glm::vec2 point);

// One step of the PIT: where to steer, how fast, and whether the cruiser is
// in position to strike.
struct PitPlan {
    glm::vec2 aim{0.0f};
    float speed = 0.0f;
    float along = 0.0f;   // metres still to go forward to be in position (- = too far up)
    float across = 0.0f;  // metres still to go sideways (either way)
    bool inPosition = false;
};
// Coming up beside the rear wheel on `side`, matching speed.
PitPlan pitApproach(const Body& cruiser, const Body& target, float side);
// The nudge: steer in across the target's tail.
PitPlan pitStrike(const Body& cruiser, const Body& target, float side);

// A spot for a roadblock: mid-block, straight on along the road the suspect is
// on. `blocks` whole blocks past the next junction.
struct BlockPoint {
    bool found = false;
    glm::vec2 centre{0.0f};
    glm::vec2 travel{1.0f, 0.0f}; // the way the suspect would come through
    float distance = 0.0f;        // by road from the suspect
};
BlockPoint blockPoint(const World& world, glm::vec2 position, glm::vec2 velocity, int blocks);

// Where car `slot` of a block stands (position, yaw): nose in, angled across
// its half of the road. Slot 0 covers the lanes the suspect is coming up.
struct Slot {
    glm::vec2 position{0.0f};
    float yaw = 0.0f;
};
Slot blockSlot(const World& world, const BlockPoint& at, int slot);

// Did something moving from `p0` to `p1` cross the line `a`-`b`?
bool crosses(glm::vec2 p0, glm::vec2 p1, glm::vec2 a, glm::vec2 b);

// A spike strip lying across the road.
struct SpikeStrip {
    static constexpr float kThrow = 0.45f; // seconds to slide right across
    uint32_t id = 0;
    uint32_t unit = 0;          // whose it is (0: nobody's, laid by a check or the dev menu)
    glm::vec2 from{0.0f};       // the officer's end, at the kerb
    glm::vec2 to{0.0f};         // the far end once it's out
    float height = 0.0f;        // the road's surface
    float thrownAt = 0.0f;      // game time
    float pulledAt = -1.0f;     // pulled back in (-1: still out)
    float out(float time) const; // how much of it is across the road, 0..1
    glm::vec2 tip(float time) const;
};

// A tyre that has picked up quills: going down, then flat.
struct TyreLeak {
    uint32_t carId = 0;
    int wheel = 0;
    float flatAt = 0.0f;
};

} // namespace sandbox::pursuit
