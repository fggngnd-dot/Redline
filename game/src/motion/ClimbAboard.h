#pragma once
// Climbing aboard a boat from the water (boats B1), timed to vvslov's
// reference footage: about 3.2 s from the last stroke to standing on deck.
//
//   0.0-0.2 s  both hands reach up to the gunwale
//   0.2-0.9 s  hangs, body upright in the water (the boat rolls toward him)
//   0.9-1.4 s  pulls up, chest onto the gunwale
//   1.4-2.0 s  swings the leg over
//   2.0-2.9 s  rolls over into a crouch on deck, dripping
//   2.9-3.2 s  stands
//
// The boats thread owns the state and the call (Player::climbAboard); the
// animation thread owns the pose behind this function and will swap the
// inside for clip-based beats warped to the freeboard. This first version is
// procedural.

#include "water/BoatDeck.h"

#include <redline/physics/Humanoid.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace sandbox::motion {

constexpr float kClimbAboardTime = 3.2f;

// The body at time t (0 .. kClimbAboardTime) of the climb: the pose, and where the feet are and which
// way the body faces in the world. `deckToWorld` is the boat's hull frame to world now (it moves and rolls).
void climbAboardPose(float t, const water::BoatGrip& g, const glm::mat4& deckToWorld, const redline::physics::HumanoidRig& rig,
                     redline::physics::HumanoidPose& pose, glm::vec3& feet, glm::quat& facing);

} // namespace sandbox::motion
