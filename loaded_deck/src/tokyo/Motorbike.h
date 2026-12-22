#pragma once
// A 1964 twin: 305 cc, four speeds, drum brakes, 160 kg. Two real wheels on
// springs, tyres that let go in the wet, an engine with a power band, and a
// rider who holds it at the lean the corner needs. Ask too much of it and it
// goes down the road on its side, with the rider after it.
//
// The balance is Redline's bicycle code (game/src/bikes) carried over; the
// engine, brakes and falls are this one's own. Frame as for the cars: +Z the
// nose, +X its left, y = 0 on the road. Nothing here draws.
#include "../Core.h"

#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/Vehicle.h>

#include <memory>

namespace deck::tokyo {

class Motorbike {
public:
    struct Tune {
        float power = 1.0f, grip = 1.0f;
        float rider = 65.0f; // kg
    };
    Motorbike(redline::physics::PhysicsWorld& physics, const glm::vec3& at, float yaw, const Tune& tune);
    ~Motorbike();
    Motorbike(const Motorbike&) = delete;
    Motorbike& operator=(const Motorbike&) = delete;

    void drive(const redline::physics::DriverInput& in, float dt, float wet); // before the physics step
    void settle(float dt);                                                    // after it
    // Back on two wheels where it lies, or somewhere else.
    void lift(const glm::vec3& at, float yaw);

    const redline::physics::VehicleState& state() const { return m_state; } // as a car's, so a race needn't care
    float lean() const { return m_lean; }   // radians, + = to the right
    float steer() const { return m_steer; } // the front wheel, + = to its left
    float spin() const { return m_spin; }   // the rear wheel, radians rolled
    float slip() const { return m_slip; }   // 0 gripping .. 1 a tyre has let go: for the sound
    bool fallen() const { return m_fallen; }
    float down() const { return m_down; }   // seconds since it fell
    // Whoever came off it, sliding down the road after it: their hips, and which way they went.
    glm::vec3 rider() const { return m_rider; }
    const char* why() const { return m_why; }
    glm::vec3 thrown() const { return m_thrown; }
    JPH::BodyID body() const { return m_body; }

    static constexpr float kWheelbase = 1.295f, kFront = 0.310f, kRear = 0.315f; // m
    static constexpr float kLock = 0.62f;                                       // rad, the bars hard over
    static constexpr float kIdle = 1200.0f, kRedline = 9200.0f;

private:
    struct Rig;
    redline::physics::PhysicsWorld& m_physics;
    std::unique_ptr<Rig> m_rig;
    JPH::BodyID m_body;
    Tune m_tune;
    redline::physics::VehicleState m_state;
    glm::vec3 m_before{0.0f}, m_thrown{0.0f}, m_rider{0.0f}, m_sliding{0.0f}, m_turning{0.0f};
    float m_lean = 0.0f, m_steer = 0.0f, m_spin = 0.0f, m_slip = 0.0f, m_down = 0.0f, m_bars = 0.0f, m_turn = 0.0f, m_due = 0.0f, m_trim = 0.0f;
    float m_yaw = 0.0f, m_front = 1.0f, m_ease = 1.0f, m_shift = 0.0f, m_gone = 0.0f, m_prop = 0.0f;
    bool m_fallen = false;
    const char* m_why = "";
};

} // namespace deck::tokyo
