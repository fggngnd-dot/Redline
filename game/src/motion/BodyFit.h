#pragma once
// Runtime retargeting, the pose half (the skeleton half is each body's own
// HumanoidRig, measured by measureHumanBody). Clips are captured on average
// bodies; on a heavier one an arm swinging past the hip or a hand on the belly
// goes through the skin, and heavy thighs rub through each other. This keeps
// each arm outside this body's own torso (pushed out sideways past the hips and
// waist, forward over a belly, the least turn of the shoulder that clears it)
// and stands heavy thighs apart with the feet kept flat and on the ground,
// as GTA 6 adapts its motion to every body shape.

#include <redline/physics/Humanoid.h>

namespace sandbox::motion {

// Fits `pose` to the rig's body. `weight` 0..1 blends it in (0: untouched);
// `arms` false leaves the arms alone (hands held on something by IK). True if
// anything moved.
bool fitPoseToBody(redline::physics::HumanoidPose& pose, const redline::physics::HumanoidRig& rig, float weight = 1.0f,
                   bool arms = true);

// How far (metres) an arm (0 left, 1 right) is inside the torso at its worst
// point (elbow, forearm, wrist), its own thickness counted; 0 when it's clear.
float armInTorso(const redline::physics::HumanoidPose& pose, const redline::physics::HumanoidRig& rig, int side);

} // namespace sandbox::motion
