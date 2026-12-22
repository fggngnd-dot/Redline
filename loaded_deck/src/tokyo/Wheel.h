#pragma once
// You, driving: one vehicle taken from the kerb, simulated properly, with the
// camera behind it or in the driver's seat.
#include "../ship/Aboard.h"
#include "Traffic.h"

#include <redline/Window.h>
#include <redline/physics/Vehicle.h>

namespace deck::tokyo {

class Wheel {
public:
    Wheel(const Garage& garage, redline::physics::PhysicsWorld& physics) : m_garage(garage), m_physics(physics) {}
    bool driving() const { return m_vehicle != nullptr; }
    void enter(const Parked& p);
    Parked leave(); // stops being yours to drive; still where it stands
    // Before the physics step, and after it.
    void drive(float dt, const redline::Window& w, float wet);
    float test = -1.0f; // for checks without a player: full throttle for this long, then the brakes
    void settle(float dt);
    Eye eye(const redline::Window& w, float dt);
    void draw(const People& people, const glm::vec3& eye, float seconds, float nightLights, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const;
    glm::vec3 position() const { return m_vehicle->state().position; }
    glm::vec3 velocity() const { return m_vehicle->state().velocity; }
    const redline::physics::VehicleState& state() const { return m_vehicle->state(); }
    Model model() const { return m_car.model; }
    bool yours() const { return m_car.yours; }
    float size() const { return Garage::spec(m_car.model).size.x * 0.5f; }
    float length() const { return Garage::spec(m_car.model).size.z; }
    // A clear place to step out to, driver's side first.
    glm::vec3 door() const;
    float yaw() const;
    JPH::BodyID body() const { return m_vehicle->body(); } // for the wind (Gale.h)

private:
    const Garage& m_garage;
    redline::physics::PhysicsWorld& m_physics;
    std::unique_ptr<redline::physics::Vehicle> m_vehicle;
    Parked m_car;
    float m_steer = 0.0f, m_spin = 0.0f;
    bool m_lamps = true, m_inside = false;
    float m_orbit = 0.0f, m_tilt = 0.0f, m_idle = 9.0f; // the mouse looking round, and since when it hasn't
    float m_behind = 0.0f;                              // the heading the camera follows
};

} // namespace deck::tokyo
