#pragma once
// Hand-made (procedural) body animation for people: standing, walking,
// jogging, sprinting and jumping, plus the poses a ragdoll's "muscles" aim
// for. No animation files yet: every pose is worked out from a few numbers.

#include <redline/physics/Humanoid.h>

namespace sandbox {

struct LocomotionState {
    float speed = 0.0f;          // horizontal m/s
    float phase = 0.0f;          // where in the stride cycle (radians, advances with distance)
    bool grounded = true;
    float verticalSpeed = 0.0f;  // m/s, up is positive
    float time = 0.0f;           // seconds, for breathing and idle sway
    float lean = 0.0f;           // sideways lean into turns (-1..1)
};

// Standing and moving on foot.
redline::physics::HumanoidPose locomotionPose(const LocomotionState& s);

// How far through a stride cycle `metres` of travel takes you at this speed.
float strideAdvance(float metres, float speed);

// What a falling person's body does by reflex: arms out to break the fall,
// knees and hips bent, chin tucked. A ragdoll's motors aim for this.
redline::physics::HumanoidPose bracePose(float time);

// Crouched with the hands over the head (scared, cowering).
redline::physics::HumanoidPose cowerPose(float time);
// Hands up: a gun is pointed at them.
redline::physics::HumanoidPose handsUpPose(float time);
// Arm overrides on top of another pose: on the phone; looking at a phone; aiming a pistol (pitch: radians, + = up).
void phoneToEar(redline::physics::HumanoidPose& p);
void phoneInHands(redline::physics::HumanoidPose& p);
void aimRightArm(redline::physics::HumanoidPose& p, float pitch);

// Blends two poses (t = 0 gives a, t = 1 gives b).
redline::physics::HumanoidPose blendPoses(const redline::physics::HumanoidPose& a,
                                          const redline::physics::HumanoidPose& b, float t);

} // namespace sandbox
