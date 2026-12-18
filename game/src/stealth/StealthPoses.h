#pragma once
// Body poses for sneaking about: a crouched walk, and the arms of a
// takedown from behind. Procedural, like the rest of Animation.h.

#include "Animation.h"

namespace sandbox::stealth {

// Crouched low, knees bent, leaning forward, hands up and ready: a slow,
// careful heel-to-toe step when moving.
redline::physics::HumanoidPose sneakPose(const LocomotionState& s);
// Arms for a takedown: `t` 0..1 through it. Bare hands: a reach, then a
// choke hold (forearm across a throat); holding something: a short swing down.
void takedownArms(redline::physics::HumanoidPose& p, float t, bool armed);

} // namespace sandbox::stealth
