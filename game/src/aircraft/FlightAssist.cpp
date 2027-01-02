#include "aircraft/FlightAssist.h"

#include "aircraft/Aircraft.h"
#include "aircraft/Pilot.h"

#include <algorithm>
#include <cmath>

namespace sandbox::aircraft {

namespace {
constexpr float kDeg = 0.01745329f;
float bankOf(const Aircraft& a) { return std::asin(std::clamp(-(a.rotation * glm::vec3(-1, 0, 0)).y, -1.0f, 1.0f)); }
} // namespace

float FlightAssist::rollRate(const FlightSpec& spec)
{
    const float heavy = std::clamp((spec.mass - 5000.0f) / 60000.0f, 0.0f, 1.0f);
    return (50.0f - 35.0f * heavy) * kDeg;
}

FlightInput FlightAssist::apply(const Aircraft& a, const FlightSpec& spec, const FlightInput& keys, float dt)
{
    FlightInput in = keys;
    const int detent = std::clamp(a.state.flapLever, 0, std::max(0, int(spec.detents.size()) - 1));
    const float vs = Pilot::stallSpeed(spec, detent, a.position.y);
    const float v = glm::length(a.velocity);
    // (Not the 1903 flyer and its like, a wing under 8 kg a square metre: it barely flies, hops and is flown raw.)
    if (!on || spec.mass / spec.wingArea < 8.0f || spec.rotor.present || spec.envelope.present || a.state.onGround || a.state.airspeed < 1.05f * vs || v < 1.0f) {
        m_engaged = false;
        return in;
    }
    const glm::vec3 w = glm::inverse(a.rotation) * a.angularVelocity;
    const float p = w.z, q = -w.x; // roll rate (+ right), pitch rate (+ nose up)
    const float bank = bankOf(a);
    const float path = std::asin(std::clamp(a.velocity.y / v, -1.0f, 1.0f));
    if (!m_engaged) {
        m_engaged = true;
        m_bank = std::clamp(bank, -35.0f * kDeg, 35.0f * kDeg);
        m_path = path;
        m_pitchI = 0.0f;
        m_rollI = 0.0f;
    }
    // How quick it is: an airliner rolls at about 15 deg/s and changes its flight path at a few degrees a second,
    // a light aircraft at three times that.
    const float heavy = std::clamp((spec.mass - 5000.0f) / 60000.0f, 0.0f, 1.0f);
    const float rollRate = FlightAssist::rollRate(spec);
    const float pathRate = (5.0f - 2.0f * heavy) * kDeg;

    // Roll: the key banks it, up to a turn's 35 deg and no further; let go, it rolls back to wings level at
    // half the rate. (Before: let go, it held the bank, and 5 s of the key took an airliner to 56 deg; on the PC
    // the Solstice rolled on to 77, stalled and lost 145 m. 12-31 PC check.)
    const float limit = 35.0f * kDeg;
    const bool rolling = std::abs(keys.roll) > 0.05f;
    if (rolling)
        m_bank = std::clamp(std::clamp(m_bank + keys.roll * rollRate * dt, bank - 10.0f * kDeg, bank + 10.0f * kDeg), -limit, limit);
    else
        // (easing in over the last 10 deg, so it settles level instead of rolling 6 deg past: 01-01 PC check)
        m_bank -= std::copysign(std::min(std::abs(m_bank), 0.5f * rollRate * dt * std::clamp(std::abs(m_bank) / (10.0f * kDeg), 0.25f, 1.0f)), m_bank);
    m_bank = std::clamp(m_bank, -limit, limit);
    m_rolling = rolling;
    const float bankErr = m_bank - bank;
    // (The integral only while it holds a bank: rolling, it would wind up and carry the roll on.)
    // (Nor while it rolls back level by itself: wound up chasing the bank down, it carried it past level.)
    const bool easing = !rolling && std::abs(m_bank) > 0.5f * kDeg;
    m_rollI = rolling || easing ? m_rollI * (1.0f - 2.0f * dt) : std::clamp(m_rollI + bankErr * dt * 0.5f, -0.3f, 0.3f);
    // (The key's own push fades out toward 67 deg, or a heavy wing rolls on past it.)
    const float feed = 0.5f * keys.roll * std::clamp((limit - 5.0f * kDeg - bank * (keys.roll > 0 ? 1.0f : -1.0f)) / (15.0f * kDeg), 0.0f, 1.0f);
    in.roll = std::clamp(feed + (2.4f + 1.6f * heavy) * bankErr - (1.1f + 0.6f * heavy) * p + m_rollI, -1.0f, 1.0f);
    // (Rolling on toward 67 deg faster than it can stop there: the opposite wheel, as hard as it takes.)
    if (std::abs(bank) > 66.0f * kDeg)
        in.roll = -std::copysign(std::min(1.0f, 0.2f + 8.0f * (std::abs(bank) - 66.0f * kDeg)), bank);
    else if (std::abs(bank) + 0.6f * std::abs(p) > 62.0f * kDeg && bank * p > 0.0f && std::abs(p) > 0.02f)
        in.roll = std::min(in.roll * (bank > 0 ? 1.0f : -1.0f), -std::clamp(std::abs(p) / 0.15f, 0.2f, 1.0f)) * (bank > 0 ? 1.0f : -1.0f);

    // Pitch: the key moves the flight path held; let go, it stays. The load the wing has to carry for it, in
    // the bank it's at, as an angle of attack, and the column flown onto that angle.
    if (std::abs(keys.pitch) > 0.05f)
        m_path = std::clamp(m_path + keys.pitch * pathRate * dt, -25.0f * kDeg, 25.0f * kDeg);
    // (Below 1.25 times stall speed the nose comes down to keep its speed: the path held sinks with it.)
    const float slow = std::clamp((1.25f * vs - a.state.airspeed) / (0.2f * vs), 0.0f, 1.0f);
    if (slow > 0.0f && m_path > path - 0.02f)
        m_path -= slow * 3.0f * kDeg * dt;
    const float g = 9.81f;
    const float cosBank = std::max(std::cos(bank), 0.35f);
    float load = std::cos(path) / cosBank + v / g * 0.7f * (m_path - path);
    load = std::clamp(load, 0.0f, 2.5f);
    const float qbar = 0.5f * airDensity(a.position.y) * a.state.airspeed * a.state.airspeed;
    const float clWanted = load * spec.mass * g / std::max(qbar * spec.wingArea, 1.0f);
    float clMax = spec.CLmax;
    if (!spec.detents.empty())
        clMax = spec.detents[size_t(detent)].CLmax;
    const float alphaMax = (clMax - spec.CL0) / spec.CLalpha - 0.035f;
    const float alphaWanted = std::clamp((clWanted - spec.CL0) / spec.CLalpha, -0.12f, alphaMax);
    const float alphaErr = alphaWanted - a.state.alpha;
    m_pitchI = std::clamp(m_pitchI + alphaErr * dt * (1.5f + 1.5f * (1.0f - heavy)), -0.8f, 0.8f);
    in.pitch = std::clamp(4.0f * alphaErr - (2.0f + 1.0f * heavy) * q + m_pitchI, -1.0f, 1.0f);

    // Yaw: no sideslip (the turn coordinated), the pedals on top.
    in.yaw = std::clamp(keys.yaw + 2.5f * a.state.beta, -1.0f, 1.0f);
    return in;
}

} // namespace sandbox::aircraft
