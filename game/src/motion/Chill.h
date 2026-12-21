#pragma once
// "Chilling": left alone, the hero settles into a pose that fits the spot
// (the reference footage's idle behaviour): back against a wall or a pillar
// with his arms folded and his weight on one leg, forearms on a railing,
// sitting on the ground with his phone, or just standing easy with his arms
// folded. Only breathing and slow weight shifts play once he's settled.

#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>

#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace sandbox::motion {

enum class Chill : uint8_t { None, ArmsFolded, LeanWall, LeanRail, SitGround, Count };
const char* chillName(Chill c);

struct ChillSpot {
    Chill pose = Chill::None;
    glm::vec3 feet{0.0f};   // where he stands (or sits) for it
    float yaw = 0.0f;       // facing (0 = +Z)
    float railHeight = 0.0f; // LeanRail: the top of the rail above his feet (m)
};

// Looks round `feet` for a wall or pillar to lean on (within ~2.5 m: he strolls over), then a
// railing at waist height; otherwise sits down (if `canSit`: dry, nothing in
// the way) or stands easy. `seed` varies the choice where several fit.
ChillSpot findChillSpot(const redline::physics::PhysicsWorld& world, const glm::vec3& feet, float yaw,
                        const redline::physics::HumanoidRig& rig, bool canSit, uint32_t seed);

// The settled pose `time` seconds in (breathing, weight shifts), standing at
// `feet` turned by `facing` (for the hand IK).
redline::physics::HumanoidPose chillPose(const ChillSpot& spot, float time, uint32_t seed,
                                         const redline::physics::HumanoidRig& rig, const glm::vec3& feet,
                                         const glm::quat& facing);

// Seconds left alone before he settles.
constexpr float kChillAfter = 10.0f;

} // namespace sandbox::motion
