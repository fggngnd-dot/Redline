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
    // This body's legs against the clips' (hip to ankle, 1 = the 1.78 m reference):
    // runtime retargeting. Shorter legs take shorter, quicker steps for the same
    // speed (the gait is picked at speed / legs, the stride scaled by legs), so
    // feet don't slide on short or long-legged people.
    float legs = 1.0f;
};

// Standing and moving on foot.
redline::physics::HumanoidPose locomotionPose(const LocomotionState& s);

// How far through a stride cycle (radians) `metres` of travel takes you at this speed.
float strideAdvance(float metres, float speed, motion::Gait gait = motion::Gait::Normal, uint32_t seed = 0);
inline float strideAdvance(float metres, float speed, const LocomotionState& s)
{
    const float legs = s.legs > 0.3f ? s.legs : 1.0f;
    return strideAdvance(metres / legs, speed / legs, s.gait, s.seed);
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

// Fighting from cover (police and soldiers, ai/CombatBrain). Arm and torso
// overrides on top of the crouched or standing body:
//  coverHide   between peeks: pistol in tight at the chin ("compressed
//              ready"), elbows in, head down below the top (low cover) or
//              tucked against the wall (high cover);
//  coverLean   stepped out past a corner: both hands up on the target, the
//              torso leaning out (side +1 = out to their right, -1 = left;
//              amount 0..1) so the head and gun clear the edge first;
//  coverReload a pistol reload in four beats over t = 0..1: tilt and drop
//              the empty, off hand to the belt, new magazine up into the
//              grip, a rack of the slide;
//  coverBlindFire  the gun held up over the top (low) or out round the
//              corner (high) at arm's length, head kept down;
//  gunKick     muzzle climb after a shot (since: seconds since it fired).
void coverHide(redline::physics::HumanoidPose& p, bool low, float time);
void coverLean(redline::physics::HumanoidPose& p, float side, float amount, float pitch);
void coverReload(redline::physics::HumanoidPose& p, float t);
void coverBlindFire(redline::physics::HumanoidPose& p, bool low, float side, float time);
void gunKick(redline::physics::HumanoidPose& p, float since);

// Blends two poses (t = 0 gives a, t = 1 gives b).
redline::physics::HumanoidPose blendPoses(const redline::physics::HumanoidPose& a,
                                          const redline::physics::HumanoidPose& b, float t);

} // namespace sandbox
