#pragma once
// How a person holds what's in their hands: arms reaching for a pistol held
// out at eye level, a rifle tucked into the shoulder, a bat cocked and
// swung, a punch thrown. Worked out with simple two-bone arm IK on top of
// whatever the legs are doing (walking, strafing, standing).

#include "Weapons.h"

#include <redline/physics/Humanoid.h>

#include <glm/vec3.hpp>

namespace sandbox::combat {

struct WeaponHold {
    HoldStyle style = HoldStyle::Empty;
    bool aiming = false;    // raised and pointing (else held low, ready)
    float aimPitch = 0.0f;  // radians, + = up
    float swing = -1.0f;    // melee attack 0..1 while it lasts, else < 0
    float reload = -1.0f;   // 0..1 while reloading, else < 0
    float kick = 0.0f;      // recoil, 1 right after a shot, fading to 0
    float muzzle = 0.2f;    // grip to muzzle (metres), for how far forward a long gun sits

    // Written by applyWeaponHold (model space: the person faces +Z, left is +X):
    // where the weapon's grip is and which way it points.
    glm::vec3 gripModel{0.0f};
    glm::vec3 forwardModel{0.0f, 0.0f, 1.0f};
    glm::vec3 upModel{0.0f, 1.0f, 0.0f};
    bool posed = false;
};

// Changes the arms (and leans the chest for the aim) of `pose`.
void applyWeaponHold(redline::physics::HumanoidPose& pose, WeaponHold& hold, const redline::physics::HumanoidRig& rig);

// Where the palm sits along the forearm bone (which includes the hand), metres for a 1.78 m person.
constexpr float kPalmAlongForearm = 0.36f;

} // namespace sandbox::combat
