#pragma once
// The driving models every AI car shares (research doc, part 2).
//
//  - IDM, the Intelligent Driver Model (Treiber, Hennecke and Helbing 2000):
//    one formula for how hard to accelerate or brake given your speed, the
//    gap to the car ahead and how fast you're closing on it. It keeps a
//    safe time gap, never needs more than a comfortable brake in normal
//    traffic and brakes as hard as it must when someone cuts in. Waves of
//    braking roll back through a queue the way they do on real roads.
//  - MOBIL, "minimise overall braking induced by lane changes" (Kesting,
//    Treiber and Helbing 2007): change lanes if it helps you by more than a
//    threshold plus `politeness` times what it costs the cars around you, and
//    never if it makes the car behind in the new lane brake harder than
//    `bSafe`. Politeness 0 is a selfish driver, 1 a saint.
//  - Pure pursuit (Coulter 1992): steer for a point a look-ahead distance
//    along the lane: delta = atan(2 L sin(alpha) / Ld), Ld = k v + Lmin, so
//    the faster you go the further ahead you look and the smoother you drive.
//
// All pure functions, no state: Traffic and anything else that drives uses them.

#include <glm/vec2.hpp>

namespace sandbox::ai {

struct IdmParams {
    float desiredSpeed = 30.0f; // v0, m/s
    float timeGap = 1.5f;       // T, seconds
    float minGap = 2.0f;        // s0, metres bumper to bumper when stopped
    float accel = 1.4f;         // a, m/s^2
    float comfortBrake = 2.0f;  // b, m/s^2
    float delta = 4.0f;         // acceleration exponent
};

// Typical drivers by road (the IDM papers' calibrations, a bit livelier).
IdmParams idmCity(float speedLimit);
IdmParams idmFreeway(float speedLimit);
IdmParams idmTruck(float speedLimit);

// Acceleration (m/s^2, negative = braking) for a car at `speed` with a
// gap of `gap` metres (bumper to bumper) to a car ahead going `leadSpeed`.
// No car ahead: pass gap = a large number.
float idmAccel(const IdmParams& p, float speed, float gap, float leadSpeed);
// The same with nothing ahead (free road).
float idmFree(const IdmParams& p, float speed);
// Desired gap s* (metres) at this speed and closing speed.
float idmDesiredGap(const IdmParams& p, float speed, float closing);

struct MobilParams {
    float politeness = 0.3f;    // p
    float threshold = 0.2f;     // a_th, m/s^2: not worth it below this
    float safeBrake = 4.0f;     // b_safe, m/s^2: never make the new follower brake harder than this
    float keepRightBias = 0.3f; // a_bias, m/s^2: drift back right when the left is no faster (keep-right rule)
};

// What a lane change would do, as accelerations (IDM, m/s^2): mine now and
// after; the new follower's now and after (0 if none); the old follower's
// now and after (it gains a gap when I leave).
struct LaneChangeView {
    float meNow = 0.0f, meAfter = 0.0f;
    float newFollowerNow = 0.0f, newFollowerAfter = 0.0f;
    float oldFollowerNow = 0.0f, oldFollowerAfter = 0.0f;
    bool toRight = false; // moving toward the slow (right) lane
};
// MOBIL's incentive (m/s^2); the change is safe and worth it when it's > 0.
// Returns a very negative number if unsafe.
float mobilIncentive(const MobilParams& p, const LaneChangeView& v);

// Pure pursuit: the front-wheel angle (radians) for a car with this
// wheelbase to arc onto a point `lookAhead` metres away at angle `alpha` off
// its heading (same sign convention in and out).
float purePursuit(float alpha, float wheelbase, float lookAhead);
// Look-ahead distance for a speed: Ld = k v + Lmin, clamped.
float lookAheadFor(float speed, float k = 0.55f, float minimum = 4.0f, float maximum = 40.0f);

} // namespace sandbox::ai
