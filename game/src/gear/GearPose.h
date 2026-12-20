#pragma once
// How Teo holds each piece of equipment: binoculars and the camera in both
// hands up at his eyes, the flashlight pointed like a pistol (or low at his
// side), a pry bar or bolt cutters carried in the right hand, the metal
// detector swept side to side in front of his feet, the fishing rod held up
// in front. Arm IK on top of whatever the legs are doing, like the weapon
// holds; writes where the tool's grip is and which way it points, so the
// tool is drawn exactly in the hand.

#include "gear/Gear.h"

#include <redline/physics/Humanoid.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace sandbox::gear {

enum class HoldPose : uint8_t {
    None,     // nothing in the hands
    Carry,    // one hand, at his side, relaxed (pry bar, cutters, jerry can, rod down)
    Small,    // one hand, in front of the belly, looking at it (snap gun, cloner, picks, lighter)
    Point,    // the flashlight: low and forward, or raised to the eye line when aiming
    Eyes,     // both hands at the eyes (binoculars, camera)
    Sweep,    // the metal detector: arm in the cuff, coil swinging over the ground
    Rod,      // the fishing rod: both hands, rod up and out
    TwoHand,  // both hands on a tool at chest height (cut-off tool, laptop, first aid)
};

HoldPose holdPoseFor(GearId id);

struct GearHold {
    HoldPose pose = HoldPose::None;
    float raise = 0.0f;      // 0..1: up at the eyes / pointed (eased by GearSystem)
    float aimPitch = 0.0f;   // radians, + = up: where the camera looks
    float time = 0.0f;       // seconds (sweeps, idle sway)
    float work = -1.0f;      // 0..1 through a job (first aid wrapping, cutting), -1 idle
    // Written by applyGearHold (model space: he faces +Z, his left is +X): the tool's
    // grip (origin of its model), its forward (+Z of the model) and up (+Y).
    glm::vec3 gripModel{0.0f};
    glm::vec3 forwardModel{0.0f, 0.0f, 1.0f};
    glm::vec3 upModel{0.0f, 1.0f, 0.0f};
    bool posed = false;
};

// Changes the arms (and a little of the head) of `pose` for a body standing at
// `feet` turned by `facing`.
void applyGearHold(redline::physics::HumanoidPose& pose, GearHold& hold, const redline::physics::HumanoidRig& rig,
                   const glm::vec3& feet, const glm::quat& facing);

} // namespace sandbox::gear
