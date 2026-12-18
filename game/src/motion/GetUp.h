#pragma once
// Getting up off the ground with motion capture: the clip whose first frame
// lies most like the body does (on its back, face down, on its side) is
// turned and moved to line up with it, blended in from the ragdoll's pose,
// and played through to standing.

#include <redline/anim/MotionClip.h>
#include <redline/physics/Humanoid.h>

#include <array>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace sandbox::motion {

struct GetUp {
    const redline::anim::MotionClip* clip = nullptr;
    float yaw = 0.0f;        // facing once up (radians, 0 = +Z)
    glm::vec3 feet{0.0f};    // where they'll stand
    float time = 0.0f;       // seconds into the get-up
    float rate = 1.35f;      // playback speed (people in a hurry get up faster)
    redline::physics::HumanoidPose from; // the lying pose (pelvis entry = world rotation)
    glm::vec3 fromPelvis{0.0f};
    float duration() const { return clip ? clip->duration() / rate : 0.0f; }
    bool done() const { return !clip || time >= duration(); }
};

// Plans a get-up from the body lying as `lying` (world bones) on ground at
// `groundY`. Returns false when there are no clips (the caller falls back to
// its own blend).
bool planGetUp(const std::array<redline::physics::BoneTransform, redline::physics::BoneCount>& lying,
               const redline::physics::HumanoidRig& rig, float groundY, uint32_t seed, GetUp& out);

// Advances by dt and writes every bone (world). `stand`: the standing pose to
// settle into at the end. Returns true once they're up.
bool stepGetUp(GetUp& g, const redline::physics::HumanoidRig& rig, const redline::physics::HumanoidPose& stand,
               float dt, std::array<redline::physics::BoneTransform, redline::physics::BoneCount>& bones);

} // namespace sandbox::motion
