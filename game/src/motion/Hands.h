#pragma once
// What people's hands are doing: which grip (anim/Skeleton.h) each hand
// closes into for what they hold or do. A phone held to read, a coffee, a
// cigarette between two fingers, fists up in a fight, a pistol with the
// trigger finger along the frame, a broom handle in both hands.

#include "motion/Activities.h"

#include <redline/anim/Skeleton.h>

namespace sandbox {
struct Pedestrian;
}

namespace sandbox::motion {

struct GripPair {
    redline::anim::Grip left = redline::anim::Grip::Relaxed, right = redline::anim::Grip::Relaxed;
};

// The hands for holding `prop` (in the right hand, or the left if `leftHanded`).
GripPair gripsForProp(Prop prop, bool leftHanded);
// The hands for a weapon (combat::WeaponId as a number; 0 = fists).
GripPair gripsForWeapon(int weaponId);
// Everything about a person: their state, fight stance, weapon, orders, what they carry.
GripPair gripsFor(const Pedestrian& p);

} // namespace sandbox::motion
