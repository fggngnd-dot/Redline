#pragma once
// The time car off the ground: the wheels slide out and swing flat, their hubs
// become four lift thrusters, the licence plate folds away and a booster comes
// out behind it.
//
// It is still the same 1.6 tonnes of car in the physics world: lift, thrust,
// braking and steering are forces with limits, so it leans into turns, takes
// time to stop, and a hard knock spins it before the thrusters catch it.

#include "Cars.h"
#include "World.h"

#include <redline/physics/PhysicsWorld.h>

#include <array>

namespace sandbox::timetravel {

struct HoverInput {
    float throttle = 0.0f, brake = 0.0f;
    float steer = 0.0f; // -1 left .. +1 right
    float climb = 0.0f; // -1 down .. +1 up
};

// Where each part of the change is at `fold` (0 wheels down .. 1 flying), each
// 0..1 and eased at both ends. The car model's thread checks its clearances
// against the same numbers (time-car/ENGINE-SPEC.md).
struct FoldPose {
    float slide = 0.0f;   // wheels out sideways
    float swing = 0.0f;   // wheels over to flat
    float plate = 0.0f;   // the licence plate panel away
    float booster = 0.0f; // the booster out
};
FoldPose foldPose(float fold);

class HoverDrive {
public:
    enum class Mode : uint8_t { Wheels, Rising, Hover, Landing };
    static constexpr float kFoldSeconds = 1.6f;
    static constexpr float kHoverHeight = 1.0f; // under the car, with nothing pressed
    static constexpr float kTopSpeed = 95.0f;   // m/s, level (213 mph)
    static constexpr float kCeiling = 1500.0f;  // m

    Mode mode() const { return m_mode; }
    bool flying() const { return m_mode != Mode::Wheels; }
    float fold() const { return m_fold; }
    float lift() const { return m_lift; }     // 0..1: how much of the car the thrusters carry
    float thrust() const { return m_thrust; } // 0..1: the booster
    float height() const { return m_height; } // m over what's below

    // Up off the wheels, or down to land (from any height: it settles first).
    void toggle();
    void reset() { *this = {}; }
    // Straight to flying, folded up (out of a time jump, tests).
    void setFlying(float altitude);

    // Before each physics step. `car` null: the car is gone.
    void step(redline::physics::PhysicsWorld& physics, const World& world, const Car* car, const HoverInput& input, float dt);

    // The wheels as they're drawn: folded by fold().
    std::array<redline::physics::WheelState, 4> foldWheels(const std::array<redline::physics::WheelState, 4>& wheels,
                                                           const glm::quat& body) const;

private:
    Mode m_mode = Mode::Wheels;
    float m_fold = 0.0f, m_lift = 0.0f, m_thrust = 0.0f, m_height = 0.0f;
    float m_hold = 0.0f;      // the altitude it keeps, up high
    bool m_holding = false;
    float m_touchdown = kHoverHeight; // the height it settles at, down to the ground as it lands
};

} // namespace sandbox::timetravel
