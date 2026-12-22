#include "Wheel.h"
#include "tokyo/Drivers.h"

#include <algorithm>

namespace deck::tokyo {
using redline::Key;

namespace {
float headingOf(const glm::quat& q)
{
    const glm::vec3 f = q * glm::vec3(0, 0, 1);
    return std::atan2(f.x, f.z);
}
} // namespace

void Wheel::enter(const Parked& p)
{
    m_car = p;
    m_vehicle = std::make_unique<redline::physics::Vehicle>(m_physics, m_garage.driving(p.model), p.at + glm::vec3(0, 0.06f, 0), p.turn);
    m_vehicle->afterPhysics();
    m_steer = m_spin = m_orbit = m_tilt = 0.0f;
    m_behind = headingOf(p.turn);
}

Parked Wheel::leave()
{
    Parked p = m_car;
    p.at = m_vehicle->state().position;
    p.turn = m_vehicle->state().rotation;
    m_vehicle.reset();
    return p;
}

float Wheel::yaw() const { return headingOf(m_vehicle->state().rotation); }

glm::vec3 Wheel::door() const
{
    const auto& s = m_vehicle->state();
    const glm::vec3 size = Garage::spec(m_car.model).size, right = s.rotation * glm::vec3(-1, 0, 0), up(0, 0.7f, 0);
    for (float side : {1.0f, -1.0f}) {
        const glm::vec3 out = s.position + right * (side * (size.x * 0.5f + 0.55f));
        if (m_physics.sphereCast(s.position + up, out + up, 0.28f, true) > 0.98f)
            return out + glm::vec3(0, 0.2f, 0);
    }
    return s.position - s.rotation * glm::vec3(0, 0, size.z * 0.5f + 0.7f) + glm::vec3(0, 0.2f, 0);
}

void Wheel::drive(float dt, const redline::Window& w, float wet)
{
    redline::physics::DriverInput in;
    in.throttle = w.isKeyDown(Key::W) ? 1.0f : 0.0f;
    in.brake = w.isKeyDown(Key::S) ? 1.0f : 0.0f;
    in.steer = float(int(w.isKeyDown(Key::D)) - int(w.isKeyDown(Key::A)));
    in.handbrake = w.isKeyDown(Key::Space);
    if (test >= 0.0f) {
        test = std::max(0.0f, test - dt);
        in.throttle = test > 0.0f ? 1.0f : 0.0f;
        in.handbrake = test <= 0.0f;
    }
    if (w.wasKeyPressed(Key::L))
        m_lamps = !m_lamps;
    if (w.wasKeyPressed(Key::C))
        m_inside = !m_inside;
    for (int k = 0; k < 4; ++k)
        m_vehicle->setWheelSurface(k, {1.0f - 0.26f * wet, 0.0f});
    m_vehicle->drive(in, dt);
}

void Wheel::settle(float dt)
{
    m_vehicle->afterPhysics();
    const auto& s = m_vehicle->state();
    m_steer = m_vehicle->wheels()[0].steerAngle;
    m_spin += s.forwardSpeed * dt / 0.3f;
    if (glm::length(s.velocity) > 0.8f && !s.reversing) {
        const float want = std::atan2(s.velocity.x, s.velocity.z);
        const float blend = std::abs(std::remainder(want - yaw(), kTau)) < 1.6f ? want : yaw();
        m_behind += std::remainder(blend - m_behind, kTau) * (1.0f - std::exp(-dt * 4.0f));
    } else
        m_behind += std::remainder(yaw() - m_behind, kTau) * (1.0f - std::exp(-dt * 1.5f));
}

Eye Wheel::eye(const redline::Window& w, float dt)
{
    m_idle += dt;
    if (w.isCursorCaptured() && glm::length(w.mouseDelta()) > 0.0f) {
        m_orbit -= w.mouseDelta().x * 0.0025f;
        m_tilt = std::clamp(m_tilt - w.mouseDelta().y * 0.0020f, -0.75f, 0.45f);
        m_idle = 0.0f;
    } else if (m_idle > 1.5f && std::abs(m_vehicle->state().forwardSpeed) > 2.0f) { // the camera drifts back behind you
        m_orbit = std::remainder(m_orbit, kTau) * std::exp(-dt * 2.0f);
        m_tilt *= std::exp(-dt * 2.0f);
    }
    const auto& s = m_vehicle->state();
    const Garage::Spec& sp = Garage::spec(m_car.model);
    Eye e;
    e.fov = 58.0f + std::min(12.0f, std::abs(s.forwardSpeed) * 0.45f);
    if (m_inside && m_car.model != Model::Scooter) {
        const glm::quat look = s.rotation * glm::angleAxis(m_orbit, glm::vec3(0, 1, 0)) * glm::angleAxis(-m_tilt + 0.05f, glm::vec3(1, 0, 0));
        e.at = s.position + s.rotation * (sp.driver + glm::vec3(0, 0.68f, 0.12f));
        e.forward = look * glm::vec3(0, 0, 1);
        e.up = s.rotation * glm::vec3(0, 1, 0);
        return e;
    }
    const float yawNow = m_behind + m_orbit, pitch = -0.17f + m_tilt, back = sp.size.z * 0.62f + 3.1f;
    e.forward = {std::sin(yawNow) * std::cos(pitch), std::sin(pitch), std::cos(yawNow) * std::cos(pitch)};
    const glm::vec3 pivot = s.position + glm::vec3(0, sp.size.y + 0.25f, 0), want = pivot - e.forward * back;
    e.at = glm::mix(pivot, want, std::max(0.15f, m_physics.sphereCast(pivot, want, 0.25f, true)));
    e.at.y = std::max(e.at.y, s.position.y + 0.4f);
    return e;
}

void Wheel::draw(const People& people, const glm::vec3& eye, float seconds, float nightLights, std::vector<redline::MeshInstance>& out,
                 std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const
{
    const auto& s = m_vehicle->state();
    Motion m;
    m.at = s.position;
    m.turn = glm::mat3_cast(s.rotation);
    m.steer = m_steer;
    m.spin = m_spin;
    m.lamps = m_lamps;
    m.braking = s.braking;
    m.reversing = s.reversing;
    m.scheme = m_car.scheme;
    m_garage.draw(m_car.model, m, eye, seconds, nightLights, out, lights);
    if (m_inside && m_car.model != Model::Scooter)
        return;
    const glm::vec3 hip = Garage::spec(m_car.model).driver;
    Person p;
    p.dress = Dress::SuitOld;
    p.stance = Stance::Sit;
    p.seat = hip.y - 0.09f;
    p.at = {hip.x, 0.0f, hip.z};
    p.seed = 11;
    p.hold = atTheWheel(m_car.model, m.steer);
    people.draw(Stage{m.turn, m.at, &out, &lights, &bones}, p, eye, seconds);
}

} // namespace deck::tokyo
