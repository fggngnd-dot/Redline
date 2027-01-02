#pragma once
// How a person holds what's in their hands: arms reaching for a pistol held
// out at eye level, a rifle tucked into the shoulder, a bat cocked and
// swung, a punch thrown. Worked out with simple two-bone arm IK on top of
// whatever the legs are doing (walking, strafing, standing).

#include "Weapons.h"

#include <redline/anim/Skeleton.h>
#include <redline/physics/Humanoid.h>

#include <array>
#include <glm/vec3.hpp>

namespace sandbox::combat {

// Where each hand holds things, in its own forearm bone's space (metres, at this person's size): the middle of
// the closed hand (anim::gripSocket), on the person's own hand skeleton and in the grip the hand is in now. A
// held weapon, the arm aiming it, its muzzle, a throw and the bow string all go by it. (They sat
// kPalmAlongForearm down the forearm before, which takes no account of the hand: the sculpted hands' knuckles
// are about 356 mm down it against the old body's 382, so weapons floated in front of every hand.)
struct HandHold {
    std::array<glm::vec3, 2> palm{}; // [0] left, [1] right; all zero = not known (nobody has said yet)
    bool known() const { return palm[0] != glm::vec3(0.0f) || palm[1] != glm::vec3(0.0f); }
    // The hand's grip point in its forearm's space; not known, the default hand's closed round a handle.
    glm::vec3 local(bool left, float scale) const;
    glm::vec3 world(const redline::physics::BoneTransform& fore, bool left, float scale) const;
    // The closed hand's knuckle line in its forearm's space, from the little finger's knuckle to the index's (unit):
    // the way a handle runs through the fist, thumb side. Not known, the default hand's.
    std::array<glm::vec3, 2> knuckles{};
    glm::vec3 knuckleLine(bool left) const;
};
// From a person's posed hands and their own hand skeleton. (REDLINE_OLD_WEAPON_GRIP=1: kPalmAlongForearm down
// the forearm, as before.)
HandHold handHoldFrom(const redline::anim::DetailPose& hands, const redline::anim::DetailRig& rig);

struct WeaponHold {
    HoldStyle style = HoldStyle::Empty;
    bool aiming = false;    // raised and pointing (else held low, ready)
    float aimPitch = 0.0f;  // radians, + = up
    float swing = -1.0f;    // melee attack 0..1 while it lasts, else < 0
    float reload = -1.0f;   // 0..1 while reloading, else < 0
    float kick = 0.0f;      // recoil, 1 right after a shot, fading to 0
    float muzzle = 0.2f;    // grip to muzzle (metres), for how far forward a long gun sits
    HandHold hands;         // where each hand's grip point is (set by Combat::setHands)
    // First person: raised, a gun's sights come up to his eye (eyeLocal: the eye in the head bone's space) so
    // the view looks along them. `sight`: a point on the sight line, weapon space (sightLine in WeaponMeshes.h).
    bool atEye = false;
    glm::vec3 eyeLocal{0.0f, 0.135f, 0.09f};
    glm::vec3 sight{0.0f, 0.05f, 0.0f};

    // Written by applyWeaponHold (model space: the person faces +Z, left is +X):
    // where the weapon's grip is and which way it points.
    glm::vec3 gripModel{0.0f};
    glm::vec3 forwardModel{0.0f, 0.0f, 1.0f};
    glm::vec3 upModel{0.0f, 1.0f, 0.0f};
    bool posed = false;
};

// Changes the arms (and leans the chest for the aim) of `pose`.
void applyWeaponHold(redline::physics::HumanoidPose& pose, WeaponHold& hold, const redline::physics::HumanoidRig& rig);

// Where the palm sat along the forearm bone (which includes the hand), metres for a 1.78 m person: only for
// REDLINE_OLD_WEAPON_GRIP now (HandHold goes by the real hand).
constexpr float kPalmAlongForearm = 0.36f;

} // namespace sandbox::combat
