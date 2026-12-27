#include "aircraft/Airship.h"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::aircraft {

namespace {

constexpr float kG = 9.81f;

float approach(float v, float target, float rate)
{
    return v < target ? std::min(target, v + rate) : std::max(target, v - rate);
}

} // namespace

const FlightSpec& cumulusFlight()
{
    // Studied from the Goodyear GZ-20A: 58.7 m long, a 14.0 m envelope of 5,740 m^3 (202,700 ft^3) of helium,
    // 5,824 kg at most, two 210 hp Continental IO-360s pushing reversible propellers, 80 km/h flat out and 48 in
    // cruise, flown ~100-250 kg heavy. The hull's aerodynamics are the textbook body-of-revolution ones (Munk,
    // Lamb's added masses for a fineness of 4.2, Hoerner's drag), the fin sizes and inertias estimates for a
    // blimp of this size; nothing tuned to feel.
    static const FlightSpec s = [] {
        FlightSpec f;
        f.wingArea = 1.0f;
        f.span = 14.0f;
        f.chord = 58.7f;
        f.mass = 5800.0f;
        // Pendulum-heavy gondola under a light, long envelope; the air the hull carries with it adds to pitch
        // and yaw (Lamb's k' ~ 0.6).
        f.inertia = {1.6e5f, 2.1e6f, 2.1e6f};
        f.inertiaXZ = 0.0f;
        f.centreOfMass = {0.0f, 8.47f, -8.56f}; // under the envelope's centre of volume, 2.7 m below it
        f.elevatorMax = 0.52f;  // 30 deg each way
        f.aileronMax = 0.0f;
        f.rudderMax = 0.52f;
        f.engines = 2;
        f.thrust = 2600.0f;     // N each standing, a 210 hp engine on a 2 m propeller
        f.idleShare = 0.06f;
        f.reverseShare = 0.6f;
        f.spoolUp = 1.6f;       // piston engines: the lever is the power
        f.spoolDown = 1.2f;
        f.detents = {{0, 0.0f, 0.0f, 1.0f, 0.0f, 999.0f}};
        f.gearMaxSpeed = 999.0f;
        f.brakeMu = 0.3f;
        f.rollingMu = 0.03f;
        f.tillerMax = 0.0f;     // one castering wheel
        f.pedalSteerMax = 0.0f;
        f.cruiseSpeed = 13.5f;  // 48 km/h
        f.tourHeight = 300.0f;  // 1,000 ft, as the blimps fly over a stadium
        f.envelope.present = true;
        f.envelope.buoyancy = {0.0f, 11.15f, -8.56f};
        f.envelope.hullCentre = {0.0f, 11.15f, -14.0f};
        f.envelope.fins = {0.0f, 11.15f, -31.0f};
        f.envelope.nose = {0.0f, 11.15f, 18.7f};
        f.envelope.props[0] = {2.15f, 2.75f, -4.15f};
        f.envelope.props[1] = {-2.15f, 2.75f, -4.15f};
        return f;
    }();
    return s;
}

void stepAirshipControls(const FlightSpec& spec, const FlightInput& in, FlightState& s, float dt)
{
    // The common parts, with both rudder keys on the rudders and no flaps, gear lever or spoilers.
    FlightInput common = in;
    common.yaw = std::clamp(in.yaw + in.roll, -1.0f, 1.0f);
    common.roll = 0.0f;
    common.reverse = false;
    common.flaps = 0;
    common.gear = common.spoilers = false;
    common.tiller = 0.0f;
    const std::array<float, 4> n1 = s.n1, fans = s.fanAngle;
    const float reverse = s.reverse;
    stepControls(spec, common, s, dt);
    s.n1 = n1;
    s.fanAngle = fans;
    s.gearLeverDown = true;
    s.gear = 1.0f;
    s.gearDoors = 0.0f;
    s.spoilers = 0.0f;
    s.speedBrake = false;
    // Reversing propellers: the pitch goes over in about a second and a half with the levers back, in the air too.
    const bool wantReverse = in.reverse && s.throttleLever < 0.05f;
    s.reverse = approach(reverse, wantReverse ? 1.0f : 0.0f, dt / 1.5f);
    for (int e = 0; e < spec.engines && e < 4; ++e) {
        const float target = s.reverse > 0.9f && in.reverse ? 0.85f : s.reverse > 0.05f ? 0.0f : s.throttleLever;
        s.n1[size_t(e)] = approach(s.n1[size_t(e)], target, dt / (target > s.n1[size_t(e)] ? spec.spoolUp : spec.spoolDown));
        // About 2,700 rpm flat out, 700 at idle.
        s.fanAngle[size_t(e)] = std::fmod(s.fanAngle[size_t(e)] + dt * (73.0f + 210.0f * s.n1[size_t(e)]), 6.2831853f);
    }
}

float airshipStaticLift(const FlightSpec& spec, float altitude)
{
    const float lift = (spec.mass - spec.envelope.heaviness) * kG;
    const float ph = spec.envelope.pressureHeight;
    return altitude <= ph ? lift : lift * airDensity(altitude) / airDensity(ph);
}

AeroForces airshipForces(const FlightSpec& spec, FlightState& s, const glm::quat& rot, const glm::vec3& velocity,
                         const glm::vec3& angularVelocity, const glm::vec3& wind, float altitude, float dt)
{
    (void)dt;
    const FlightSpec::Envelope& e = spec.envelope;
    const glm::quat inv = glm::inverse(rot);
    const glm::vec3 v = inv * (velocity - wind); // the centre of mass through the air (aircraft frame)
    const glm::vec3 w = inv * angularVelocity;
    const glm::vec3 com = spec.centreOfMass;
    const float rho = airDensity(altitude);
    const float vol23 = std::pow(e.volume, 2.0f / 3.0f);
    glm::vec3 F(0.0f), M(0.0f); // aircraft frame, about the centre of mass
    auto at = [&](const glm::vec3& p, const glm::vec3& f) {
        F += f;
        M += glm::cross(p - com, f);
    };
    auto airAt = [&](const glm::vec3& p) { return v + glm::cross(w, p - com); };

    // The gas's lift, straight up, at the envelope's centre.
    const float lift = airshipStaticLift(spec, altitude);
    at(e.buoyancy, inv * glm::vec3(0.0f, lift, 0.0f));

    // The hull: drag along and across it, its own small lift, and the Munk moment.
    {
        const glm::vec3 u = airAt(e.buoyancy);
        const float speed = glm::length(u);
        const float q = 0.5f * rho * speed * speed;
        const float alpha = std::atan2(-u.y, std::max(std::abs(u.z), 0.5f)); // air from below: +
        const float beta = std::atan2(u.x, std::max(std::abs(u.z), 0.5f));   // moving to its left: +
        s.airspeed = speed;
        s.alpha = alpha;
        s.beta = beta;
        glm::vec3 drag(-0.5f * rho * e.crossCD * e.crossArea * u.x * std::abs(u.x),
                       -0.5f * rho * e.crossCD * e.crossArea * u.y * std::abs(u.y),
                       -0.5f * rho * e.axialCD * vol23 * u.z * std::abs(u.z));
        at(e.buoyancy, drag);
        const float a = std::clamp(alpha, -0.6f, 0.6f), b = std::clamp(beta, -0.6f, 0.6f);
        const float forward = u.z >= 0.0f ? 1.0f : -1.0f;
        at(e.hullCentre, glm::vec3(-q * e.hullLift * vol23 * b, q * e.hullLift * vol23 * a, 0.0f) * forward);
        // Munk: a long body turns broadside to the air (nose-up with the air from below, away from a sideslip).
        const float munk = e.munkShare * q * e.volume * e.addedMass;
        M += glm::vec3(-munk * std::sin(2.0f * a), -munk * std::sin(2.0f * b), 0.0f) * forward;
        s.lift = lift + q * e.hullLift * vol23 * a;
    }

    // The fins at their own air (so they also damp the turn and the pitching), the elevators and rudders on them.
    {
        const glm::vec3 u = airAt(e.fins);
        const float speed = glm::length(u);
        const float q = 0.5f * rho * speed * speed;
        const float back = u.z >= 0.0f ? 1.0f : -1.0f; // going backwards the fins still weathervane it
        const float at_ = std::clamp(std::atan2(-u.y, std::max(std::abs(u.z), 0.5f)), -0.4f, 0.4f);
        const float bt = std::clamp(std::atan2(u.x, std::max(std::abs(u.z), 0.5f)), -0.4f, 0.4f);
        const float up = q * e.finArea * (e.finLift * at_ * back + e.controlLift * s.elevator);
        const float side = q * e.finArea * (-e.finLift * bt * back + e.controlLift * s.rudder);
        at(e.fins, glm::vec3(side, up, 0.0f));
    }

    // What the hull's air does beyond the fins to a turn, a pitch and a roll (the crossflow along its length).
    M -= glm::vec3(e.pitchDamping * w.x, e.yawDamping * w.y, e.rollDamping * w.z);

    // The propellers, pushing along the nose (back in reverse).
    {
        const float fade = std::max(0.3f, 1.0f - e.thrustFade * std::max(0.0f, v.z) / 25.0f);
        float total = 0.0f;
        for (int k = 0; k < spec.engines && k < 2; ++k) {
            const float n = s.n1[size_t(k)];
            float t = spec.thrust * (spec.idleShare + (1.0f - spec.idleShare) * n) * fade * rho / 1.225f;
            if (s.reverse > 0.05f)
                t = t * (1.0f - s.reverse) - spec.thrust * spec.reverseShare * n * s.reverse * rho / 1.225f;
            at(e.props[k], glm::vec3(0.0f, 0.0f, t));
            total += t;
        }
        s.thrust = total;
    }
    AeroForces out;
    out.force = rot * F;
    out.torque = rot * M;
    return out;
}

} // namespace sandbox::aircraft
