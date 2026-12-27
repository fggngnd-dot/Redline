#pragma once
// Body animation for people. Standing, walking, jogging, running and
// sprinting come from motion capture (motion/Motion.h) when the clips are
// there, with a hand-made fallback; jumping, and the poses a ragdoll's
// "muscles" aim for, are worked out from a few numbers.

#include "motion/Motion.h"

#include <redline/physics/Humanoid.h>

#include <cstdint>

namespace sandbox {

struct LocomotionState {
    float speed = 0.0f;          // horizontal m/s
    float phase = 0.0f;          // where in the stride cycle (radians, advances with distance)
    bool grounded = true;
    float verticalSpeed = 0.0f;  // m/s, up is positive
    float time = 0.0f;           // seconds, for breathing and idle sway
    float lean = 0.0f;           // sideways lean into turns (-1..1)
    motion::Gait gait = motion::Gait::Normal; // how they walk (an older person, a limp, drunk...)
    uint32_t seed = 0;           // picks between variants (which idle, which everyday walk)
    float legScale = 1.0f;       // their legs against the 1.78 m body the clips were made for: a shorter person takes
                                 // shorter, quicker steps at the same speed (and their feet don't slide)
    float armsOut = 0.0f;        // radians each upper arm is held further out from the side: a broader body than
                                 // the clips' 75 kg one keeps its arms and hands clear of its belly and hips
};

// How far out a body of this height and mass holds its arms past the clips' 1.78 m, 75 kg one (LocomotionState::armsOut).
float armsOutFor(float heightMetres, float massKg); // REDLINE_NO_ARMS_OUT=1: 0 for everyone (to compare)

// Standing and moving on foot.
redline::physics::HumanoidPose locomotionPose(const LocomotionState& s);

// How far through a stride cycle (radians) `metres` of travel takes you at this speed.
float strideAdvance(float metres, float speed, motion::Gait gait = motion::Gait::Normal, uint32_t seed = 0);
inline float strideAdvance(float metres, float speed, const LocomotionState& s)
{
    // (Scaled as a body of that size walks: the same clip at speed / legScale, its strides legScale as long.)
    const float k = std::max(s.legScale, 0.5f);
    return strideAdvance(metres / k, speed / k, s.gait, s.seed);
}

// What a falling person's body does by reflex: arms out to break the fall,
// knees and hips bent, chin tucked. A ragdoll's motors aim for this.
redline::physics::HumanoidPose bracePose(float time);

// Crouched with the hands over the head (scared, cowering).
redline::physics::HumanoidPose cowerPose(float time);
// Hands up: a gun is pointed at them.
redline::physics::HumanoidPose handsUpPose(float time);
// Arm overrides on top of another pose: on the phone; looking at a phone.
void phoneToEar(redline::physics::HumanoidPose& p);
void phoneInHands(redline::physics::HumanoidPose& p);
// The right arm straight out in front (pointing, a gun held out), `pitch` up.
void aimRightArm(redline::physics::HumanoidPose& pose, float pitch);

// The emergency services at work.
// Down on one knee by a patient, both hands working at their chest.
redline::physics::HumanoidPose kneelPose(float time);
// Lying flat on the back (a patient on a stretcher; place it with the body tipped back).
redline::physics::HumanoidPose lyingPose();
// Arm overrides: a pistol held in both hands (pitch: radians, + = up); a fire
// hose held at the hip in both hands; a stretcher's handles in front; one hand
// talking; writing in a notebook; reaching forward to cuff someone; the shoulder radio.
void aimTwoHands(redline::physics::HumanoidPose& p, float pitch);
void pistolLowReady(redline::physics::HumanoidPose& p);
void holdHose(redline::physics::HumanoidPose& p, float time);
void carryHandles(redline::physics::HumanoidPose& p);
// Dragging a wounded person backwards by the collar.
void dragByCollar(redline::physics::HumanoidPose& p, float time);
void talkGesture(redline::physics::HumanoidPose& p, float time);
void writeNotes(redline::physics::HumanoidPose& p);
void reachToCuff(redline::physics::HumanoidPose& p, float time);
void shoulderRadio(redline::physics::HumanoidPose& p);
// An umbrella held up in the right hand: the forearm up in front of the chest, a little out.
void holdUmbrella(redline::physics::HumanoidPose& p, float time);
// Winter look: hunched against a raw wind, 0..1: back rounded, chin tucked
// into the collar, head turned a little from the wind (`windSide` -1..1: from
// the left .. the right), and hands in the coat pockets (`pockets`) or arms
// clamped to the sides, their swing nearly gone.
void bundleUp(redline::physics::HumanoidPose& p, float amount, float windSide, bool pockets);

// Blends two poses (t = 0 gives a, t = 1 gives b).
redline::physics::HumanoidPose blendPoses(const redline::physics::HumanoidPose& a,
                                          const redline::physics::HumanoidPose& b, float t);

} // namespace sandbox
