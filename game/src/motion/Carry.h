#pragma once
// The fireman's carry (the reference footage's buck off the truck bed): a
// carcass across both shoulders, its body over the back of his neck, the
// front legs gathered in his left hand and the hind legs in his right, both
// held in front of his chest. He walks heavy under it: torso pitched forward
// 10-15 degrees, knees softer, shorter steps, and the carcass rocks and
// bounces on his shoulders with every stride, its head and neck hanging
// loose down his left side.
//
// This side poses the carrier and keeps the carcass's sway (a pair of damped
// springs pushed by his steps and turns). The carcass's own bones are posed
// from CarryFrame by wildlife::carriedPose (wildlife/AnimalBody.h).

#include <redline/physics/Humanoid.h>

#include <array>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace sandbox::motion {

// Heaviest thing he'll put on his shoulders (kg): a big whitetail buck or a
// small black bear, not an elk.
constexpr float kMaxShoulderKg = 115.0f;

struct ShoulderCarry {
    float blend = 0.0f;              // 0..1 how far into the carry pose
    glm::vec2 sway{0.0f};            // carcass rock: x fore/aft, y side to side (rad)
    glm::vec2 swayVel{0.0f};
    float bounce = 0.0f;             // m, the carcass settling down on each footfall
    float bounceVel = 0.0f;
    float lift = 1.0f;               // 0..1 heaving it up: he squats to it and stands with it

    // Steps the springs: `speed` m/s, `phase` the stride (radians), `turn` rad/s,
    // `accel` forward acceleration (m/s^2), `kg` what's carried.
    void step(float dt, float speed, float phase, float turn, float accel, float kg);
};

// The carrier's pose over whatever the legs are doing (weight `w`): leaning
// into the load, knees soft, both arms up to the legs held at his chest.
void shoulderCarryPose(redline::physics::HumanoidPose& pose, const redline::physics::HumanoidRig& rig,
                       const glm::vec3& feet, const glm::quat& facing, const ShoulderCarry& carry, float kg, float w);

// Where the carcass sits, read off the carrier's posed bones.
struct CarryFrame {
    glm::vec3 shoulders{0.0f}; // the back of his neck, where the carcass's belly rests
    glm::quat facing{1, 0, 0, 0}; // his chest's turn (model +Z forward, +X his left)
    glm::vec3 gripFront{0.0f};    // his left hand: the front legs
    glm::vec3 gripHind{0.0f};     // his right hand: the hind legs
    glm::vec2 sway{0.0f};
    float bounce = 0.0f;
};
CarryFrame shoulderCarryFrame(const std::array<redline::physics::BoneTransform, redline::physics::BoneCount>& bones,
                              const redline::physics::HumanoidRig& rig, const ShoulderCarry& carry);

} // namespace sandbox::motion
