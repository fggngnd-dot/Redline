#pragma once
// How wounds change the way someone moves: a hand pressed to the worst
// wound, a hurt arm hanging, a limp on a hurt leg, doubled over from a gut
// shot, the jolt of a stagger, and crawling along the ground.

#include "Animation.h"
#include "damage/Wounds.h"

#include <redline/physics/Humanoid.h>

namespace sandbox::damage {

// Changes a standing/walking/running pose for someone with these wounds.
// `stagger`: 0..1, how far into being knocked back (1 = just hit);
// `staggerSide`: the hit came from the left (+1) or right (-1).
void applyWoundPose(redline::physics::HumanoidPose& pose, const BodyDamage& body, const LocomotionState& loco,
                    float stagger, float staggerSide, float staggerBack);

// How fast someone with these wounds can move, as a fraction of normal.
float mobility(const BodyDamage& body);

// Crawling on the belly, dragging the body along with the arms (and the
// good leg). Meant to be placed tipped forward onto the ground: the body's
// up (+Y) points the way they crawl and its front (+Z) points down.
// `t`: seconds of crawling. Uses whichever arms and legs still work.
redline::physics::HumanoidPose crawlPose(float t, const BodyDamage& body);

// Lying on the ground hurt but awake: curled a little, a hand on the wound,
// moving now and then (placed like a ragdoll pose: blend on top of it).
float writhe(float t, uint32_t seed); // 0..1, how much they're moving right now

} // namespace sandbox::damage
