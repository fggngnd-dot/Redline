#include "timetravel/HoverDrive.h"

#include "Island.h"
#include "roads/RoadNetwork.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::timetravel {

using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {

constexpr float kGravity = 9.81f;
constexpr float kLowFlight = 3.5f; // under this it follows the ground, over it it keeps its altitude

float part(float t, float from, float to)
{
    const float x = std::clamp((t - from) / (to - from), 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

// `solid`: there is something to stand on (not water, nor a street still streaming in).
float groundUnder(redline::physics::PhysicsWorld& physics, const World& world, const glm::vec3& p, bool* solid = nullptr)
{
    const glm::vec2 xz{p.x, p.z};
    const redline::physics::RayHit hit = physics.castRay(p + glm::vec3(0, 0.6f, 0), p - glm::vec3(0, 60.0f, 0));
    const float land = world.groundHeight(xz);
    float y = hit.hit ? hit.point.y : land;
    if (solid)
        *solid = hit.hit;
    if (land < kWaterLevel && !world.roads().dryBelowSea(xz) && y < kWaterLevel) {
        y = kWaterLevel; // it rides over water the same
        if (solid)
            *solid = false;
    }
    return y;
}

} // namespace

FoldPose foldPose(float t) { return {part(t, 0.0f, 0.25f), part(t, 0.2f, 0.85f), part(t, 0.0f, 0.45f), part(t, 0.4f, 1.0f)}; }

void HoverDrive::toggle()
{
    if (m_mode == Mode::Wheels || m_mode == Mode::Landing) {
        m_mode = Mode::Rising;
        m_touchdown = kHoverHeight;
    } else {
        m_mode = Mode::Landing;
    }
    m_holding = false;
}

void HoverDrive::setFlying(float altitude)
{
    m_mode = Mode::Hover;
    m_fold = m_lift = 1.0f;
    m_hold = altitude;
    m_holding = true;
    m_touchdown = kHoverHeight;
}

void HoverDrive::step(redline::physics::PhysicsWorld& physics, const World& world, const Car* car, const HoverInput& in, float dt)
{
    if (!car) {
        reset();
        return;
    }
    if (m_mode == Mode::Wheels) {
        m_thrust = m_lift = m_fold = 0.0f;
        return;
    }
    JPH::BodyInterface& bi = physics.bodies();
    const JPH::BodyID body = car->vehicle->body();
    bi.ActivateBody(body);
    const float mass = car->vehicle->settings().mass;
    const glm::vec3 pos = toGlm(bi.GetPosition(body));
    const glm::quat rot = toGlm(bi.GetRotation(body));
    const glm::vec3 v = toGlm(bi.GetLinearVelocity(body)), w = toGlm(bi.GetAngularVelocity(body));

    // What's below, and what's coming: a rise in the ground lifts it before it gets there.
    bool solid = false;
    const float under = groundUnder(physics, world, pos, &solid);
    const float ground = std::max(under, groundUnder(physics, world, pos + glm::vec3(v.x, 0.0f, v.z) * 0.35f));
    m_height = pos.y - under;
    const float over = pos.y - ground;

    // --- The change ---
    const bool landing = m_mode == Mode::Landing;
    if (!landing) {
        m_lift = std::min(m_lift + dt / 0.5f, 1.0f);
        if (m_height > 0.45f || m_fold > 0.0f) // clear of the road before the wheels swing
            m_fold = std::min(m_fold + dt / kFoldSeconds, 1.0f);
        if (m_fold >= 1.0f)
            m_mode = Mode::Hover;
    } else if (solid && (m_height < kHoverHeight + 0.8f || m_fold < 1.0f)) { // over water it just hovers
        m_fold = std::max(m_fold - dt / kFoldSeconds, 0.0f);
        if (m_fold <= 0.0f) { // on its wheels again: let it down
            m_touchdown = std::max(m_touchdown - 0.9f * dt, -0.1f);
            if (car->vehicle->state().wheelsOnGround >= 3 || m_touchdown < 0.0f)
                m_lift = std::max(m_lift - dt / 0.35f, 0.0f);
            if (m_lift <= 0.0f) {
                m_mode = Mode::Wheels;
                m_thrust = 0.0f;
                m_touchdown = kHoverHeight;
                return;
            }
        }
    }

    // --- Up and down ---
    float climb = m_mode == Mode::Hover ? std::clamp(in.climb, -1.0f, 1.0f) : 0.0f;
    float rise;
    if (landing) {
        rise = std::clamp((m_touchdown - over) * 3.0f, -9.0f, 5.0f);
    } else if (climb != 0.0f) {
        rise = climb * 14.0f;
        m_hold = pos.y + v.y * 0.4f;
        m_holding = true;
    } else if (over < kLowFlight) {
        rise = std::clamp((kHoverHeight - over) * 3.0f, -3.0f, 7.0f);
        m_holding = false;
    } else {
        if (!m_holding) {
            m_hold = pos.y;
            m_holding = true;
        }
        rise = std::clamp((m_hold - pos.y) * 1.5f, -8.0f, 8.0f);
    }
    rise = std::min(rise, kCeiling - pos.y);
    if (!landing) // never into the ground, however hard down is held
        rise = std::max(rise, (kHoverHeight * 0.8f - over) * 3.5f);
    const float up = std::clamp((rise - v.y) * 6.0f, -14.0f, 20.0f);

    // --- Along: the booster and the brakes ---
    glm::vec3 nose = rot * glm::vec3(0, 0, 1);
    const glm::vec3 level = glm::length(glm::vec2(nose.x, nose.z)) > 1e-3f ? glm::normalize(glm::vec3(nose.x, 0.0f, nose.z)) : glm::vec3(0, 0, 1);
    const glm::vec3 left = glm::cross(glm::vec3(0, 1, 0), level);
    const float ahead = glm::dot(v, level), side = glm::dot(v, left);
    const float go = std::clamp(in.throttle, 0.0f, 1.0f), stop = std::clamp(in.brake, 0.0f, 1.0f);
    const float share = std::clamp(std::abs(ahead) / kTopSpeed, 0.0f, 1.0f);
    float along = 0.0f;
    if (go > 0.0f)
        along = go * 14.0f * (1.0f - share * share);
    else if (stop > 0.0f)
        along = std::clamp(((ahead > 0.5f ? 0.0f : -7.0f) - ahead) * 3.0f, -15.0f, 15.0f) * stop; // then slowly backwards
    else
        along = -std::clamp(ahead * 0.25f, -1.5f, 1.5f); // it coasts a long way
    m_thrust += (go * m_fold - m_thrust) * std::min(dt * 6.0f, 1.0f);
    const float across = -std::clamp(side * 2.2f, -16.0f, 16.0f); // the thrusters lean to hold the line through a turn

    const glm::vec3 force = glm::vec3(0, 1, 0) * (kGravity + up) + (level * along + left * across) * m_fold;
    bi.AddForce(body, toJolt(force * (mass * m_lift)));

    // --- Attitude: nose up a little under power and in a climb, over into the turn ---
    const float fast = std::clamp(std::abs(ahead) / 40.0f, 0.0f, 1.0f);
    const float steer = std::clamp(in.steer, -1.0f, 1.0f) * m_fold;
    const float turn = -steer * glm::mix(1.5f, 0.75f, fast); // rad/s about up (+ = left)
    const float bank = steer * glm::radians(6.0f + 30.0f * fast);
    const float pitch = -(glm::radians(4.0f) * m_thrust * (1.0f - 0.5f * fast) + glm::radians(16.0f) * std::clamp(v.y / 16.0f, -1.0f, 1.0f) * fast);
    const float yaw = std::atan2(level.x, level.z);
    const glm::quat want = glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(pitch, glm::vec3(1, 0, 0)) * glm::angleAxis(bank, glm::vec3(0, 0, 1));
    glm::quat off = want * glm::conjugate(rot);
    if (off.w < 0.0f)
        off = -off;
    const glm::vec3 axis(off.x, off.y, off.z);
    const glm::vec3 spin = axis * (2.0f * 5.0f) + glm::vec3(0.0f, turn, 0.0f);
    glm::vec3 change = (spin - w) * std::min(dt * 9.0f, 1.0f);
    const float most = 14.0f * m_lift * dt; // rad/s² the thrusters can manage
    if (glm::length(change) > most)
        change *= most / glm::length(change);
    bi.SetAngularVelocity(body, toJolt(w + change));
}

std::array<redline::physics::WheelState, 4> HoverDrive::foldWheels(const std::array<redline::physics::WheelState, 4>& wheels,
                                                                   const glm::quat& body) const
{
    std::array<redline::physics::WheelState, 4> out = wheels;
    if (m_fold <= 0.0f)
        return out;
    const FoldPose pose = foldPose(m_fold);
    for (size_t i = 0; i < 4; ++i) {
        const float s = i % 2 == 0 ? 1.0f : -1.0f; // +X is the car's left
        // The hinge: inboard of the wheel's middle and a little below it. Outer face down at the end.
        const glm::vec3 fromHinge(s * 0.2f, 0.05f, 0.0f);
        const glm::quat swing = glm::angleAxis(-s * pose.swing * glm::half_pi<float>(), glm::vec3(0, 0, 1));
        const glm::vec3 local = swing * fromHinge - fromHinge + glm::vec3(s * 0.17f * pose.slide, 0.0f, 0.0f);
        out[i].position += body * local;
        out[i].steering = body * swing * glm::conjugate(body) * wheels[i].steering;
    }
    return out;
}

} // namespace sandbox::timetravel
