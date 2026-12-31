#include "aircraft/Rotorcraft.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::aircraft {

namespace {

constexpr float kG = 9.81f;

float approach(float v, float target, float rate)
{
    return v < target ? std::min(target, v + rate) : std::max(target, v - rate);
}

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

const FlightSpec& lacewingFlight()
{
    // Studied from the AW109 Power: 2,850 kg at most (flown at 2,600), an 11.0 m four-blade rotor at about
    // 385 rpm, two 418 kW PW206C turboshafts, 311 km/h never exceed, about 9.8 m/s (1,930 ft/min) of climb.
    // Inertias and the rotor's stiffness and damping are estimates for a light twin of this size.
    static const FlightSpec s = [] {
        FlightSpec f;
        f.wingArea = 1.0f;
        f.span = 11.0f;
        f.chord = 1.0f;
        f.mass = 2600.0f;
        f.inertia = {1800.0f, 6500.0f, 5800.0f};
        f.inertiaXZ = 300.0f;
        f.centreOfMass = {0.0f, -0.2f, 0.08f}; // under the mast, a quarter of the weight on the nosewheel
        f.engines = 2;
        f.thrust = 0.0f;
        f.idleShare = 0.0f;
        f.reverseShare = 0.0f;
        f.spoolUp = 8.0f;
        f.spoolDown = 10.0f;
        f.detents = {{0, 0.0f, 0.0f, 1.0f, 0.0f, 999.0f}};
        f.gearMaxSpeed = 75.0f;
        f.brakeMu = 0.5f;
        f.rollingMu = 0.02f;
        f.tillerMax = 0.0f;   // a free-castering nosewheel: it steers on the pedals' yaw
        f.pedalSteerMax = 0.5f;
        f.cruiseSpeed = 70.0f; // 136 kt, a fast cruise
        f.tourHeight = 300.0f;
        f.rotor.present = true;
        f.rotor.hub = {0.0f, 1.72f, 0.0f};
        f.rotor.radius = 5.5f;
        f.rotor.omega = 40.3f; // 385 rpm
        f.rotor.thrustShare = 1.55f;
        return f;
    }();
    return s;
}

FlightSpec helicopterFlight(const HelicopterNumbers& n)
{
    // The Lacewing (AW109 class, 2,600 kg, an 11 m rotor, an 11.4 m fuselage 3.4 m high) is the yardstick:
    // its time constants and control power are kept, scaled by each type's own mass, size and rotor.
    const FlightSpec& lac = lacewingFlight();
    constexpr float rho = 1.225f;
    FlightSpec f = lac;
    const float m = n.emptyKg + 0.6f * (n.maxKg - n.emptyKg);
    f.mass = m;
    const float W = m * kG;
    const float discs = n.rotors == HelicopterNumbers::Rotors::One ? 1.0f : n.rotors == HelicopterNumbers::Rotors::SideBySide ? 2.0f : 1.5f;
    const float area = discs * 3.14159265f * n.radius * n.radius; // (the meshing pair overlap: about 1.5 discs)
    const float req = std::sqrt(area / 3.14159265f);
    // Momentum theory: the hover's induced velocity and power (a figure of merit of 0.7).
    const float vi = std::sqrt(W / (2.0f * rho * area));
    const float hoverPower = W * vi / 0.7f;
    const float spare = 0.9f * n.powerKw * 1000.0f / hoverPower;
    f.rotor.thrustShare = std::clamp(1.0f + 0.57f * (spare - 1.0f), 1.12f, 1.75f); // (the Lacewing: 1.96 -> 1.55)
    f.rotor.climbLoss = 0.37f / vi;
    f.rotor.hub = n.hub;
    f.rotor.radius = n.radius;
    f.rotor.omega = n.rpm > 0.0f ? n.rpm * 3.14159265f / 30.0f : 210.0f / n.radius;
    // Inertias: the Lacewing's by mass and size squared (roll by the fuselage's width or height; twin
    // rotors far out on outriggers add their own).
    const bool outriggers = n.rotors == HelicopterNumbers::Rotors::SideBySide;
    const float lm = m / lac.mass, ll = n.length / 11.4f, lh = (outriggers ? n.height : std::max(n.width, n.height)) / 3.4f;
    f.inertia = {lac.inertia.x * lm * lh * lh, lac.inertia.y * lm * ll * ll, lac.inertia.z * lm * ll * ll};
    if (outriggers) // (the rotors, gearboxes and outrigger frames far out each side: about a sixth of the weight)
        f.inertia.x += 0.15f * m * (n.width * 0.45f) * (n.width * 0.45f);
    f.inertiaXZ = lac.inertiaXZ * lm * ll * lh;
    f.centreOfMass = n.centreOfMass;
    f.engines = n.engines;
    f.spoolUp = n.turbine ? 8.0f : 4.0f;
    f.spoolDown = n.turbine ? 10.0f : 6.0f;
    // The hub's stiffness: the Lacewing's by weight and rotor size; a two-blade teetering rotor has almost
    // none (it steers by tilting the thrust alone), four or more blades on a stiff head a little more. Two
    // rotors side by side roll by their collectives' difference: a long arm.
    const float sizeK = std::sqrt(req / 5.5f);
    float stiff = lac.rotor.hubStiffness * lm * (n.radius / 5.5f);
    stiff *= n.blades <= 2 ? 0.2f : n.blades >= 4 ? 1.2f : 1.0f;
    if (n.rotors != HelicopterNumbers::Rotors::One)
        stiff *= 2.0f;
    f.rotor.hubStiffness = stiff;
    // The rotor's damping: the Lacewing's time constants on the new inertias (bigger rotors a little slower).
    f.rotor.rollDamping = lac.rotor.rollDamping / lac.inertia.x * f.inertia.x / sizeK;
    f.rotor.pitchDamping = lac.rotor.pitchDamping / lac.inertia.y * f.inertia.y / sizeK;
    f.rotor.yawDamping = lac.rotor.yawDamping / lac.inertia.z * f.inertia.z / sizeK;
    f.rotor.pedalYaw = lac.rotor.pedalYaw / lac.inertia.z * f.inertia.z / sizeK;
    // Drag: the flat plate that a 10 degree nose-down disc pulls through at 85% of the top speed.
    const float vc = 0.85f * n.topSpeed;
    f.rotor.flatPlate = 2.0f * W * std::tan(0.1745f) / (rho * vc * vc);
    f.rotor.verticalArea = lac.rotor.verticalArea / (3.14159265f * 5.5f * 5.5f) * area;
    f.rotor.sideArea = lac.rotor.sideArea * std::pow(lm, 2.0f / 3.0f);
    f.rotor.finYaw = lac.rotor.finYaw / lac.inertia.z * f.inertia.z;
    f.rotor.stabPitch = lac.rotor.stabPitch / lac.inertia.y * f.inertia.y;
    f.rotor.spinUp = (n.turbine ? 22.0f : 30.0f) * sizeK;
    f.rotor.spinDown = lac.rotor.spinDown * sizeK;
    f.fixedGear = n.fixedGear;
    f.gearMaxSpeed = n.fixedGear ? 999.0f : lac.gearMaxSpeed;
    f.cruiseSpeed = 0.8f * n.topSpeed;
    f.tourHeight = 300.0f;
    return f;
}

float hoverCollective(const FlightSpec& spec, float altitude)
{
    const float rho = airDensity(altitude);
    return std::clamp(1.0f / (spec.rotor.thrustShare * rho / 1.225f), 0.0f, 1.0f);
}

void stepRotorControls(const FlightSpec& spec, const FlightInput& in, FlightState& s, float dt)
{
    // The aeroplane's common parts (gear, brakes, nosewheel), with no thrust levers or flaps of its own.
    FlightInput common = in;
    common.throttle = 0.0f;
    common.throttleIdle = common.throttleFull = common.reverse = false;
    common.flaps = 0;
    common.spoilers = false;
    common.tiller = 0.0f;
    const float lever = s.throttleLever;
    const auto n1 = s.n1;
    stepControls(spec, common, s, dt);
    s.throttleLever = lever;
    s.n1 = n1;
    s.speedBrake = false;
    s.spoilers = 0.0f;
    // The collective: about 2 s from bottom to top.
    s.collective = std::clamp(s.collective + in.throttle * dt * 0.5f, 0.0f, 1.0f);
    if (in.throttleIdle)
        s.collective = 0.0f;
    // Engines: the condition levers; the rotor follows their power up and coasts down.
    const bool run = s.throttleLever > 0.5f;
    for (int e = 0; e < spec.engines && e < 4; ++e)
        s.n1[size_t(e)] = approach(s.n1[size_t(e)], run ? 1.0f : 0.0f, dt / (run ? spec.spoolUp : spec.spoolDown));
    const float power = spec.engines > 0 ? s.n1[0] : 0.0f;
    s.rotorSpeed = approach(s.rotorSpeed, power, dt / (power > s.rotorSpeed ? spec.rotor.spinUp : spec.rotor.spinDown));
    const float w = spec.rotor.omega * s.rotorSpeed;
    s.rotorAngle = std::fmod(s.rotorAngle + w * dt, 6.2831853f);
    s.tailRotorAngle = std::fmod(s.tailRotorAngle + w * 5.6f * dt, 6.2831853f); // (the tail rotor turns ~5.6 times as fast)
    for (int e = 0; e < spec.engines && e < 4; ++e)
        s.fanAngle[size_t(e)] = s.rotorAngle;
}

AeroForces rotorForces(const FlightSpec& spec, FlightState& s, const glm::quat& rot, const glm::vec3& velocity,
                       const glm::vec3& angularVelocity, const glm::vec3& wind, float altitude, float dt)
{
    (void)dt;
    const FlightSpec::Rotor& R = spec.rotor;
    AeroForces out;
    const glm::quat inv = glm::inverse(rot);
    const glm::vec3 va = inv * (velocity - wind); // aircraft frame: +x left, +y up, +z nose
    const glm::vec3 wa = inv * angularVelocity;
    const float rho = airDensity(altitude);
    const float V = glm::length(va);
    s.airspeed = V;
    s.mach = V / speedOfSound(altitude);
    s.alpha = V > 1.0f ? std::atan2(-va.y, std::max(std::abs(va.z), 1.0f)) : 0.0f;
    s.beta = V > 1.0f ? std::asin(std::clamp(-va.x / V, -1.0f, 1.0f)) : 0.0f;
    s.stalled = false;
    // The disc: tilted by the cyclic (pull back: aft; right: to the right), and flapping back from the air
    // through it (it tilts away from the way it moves, which steadies the speed).
    const float forward = std::clamp(s.elevator / std::max(spec.elevatorMax, 1e-3f), -1.0f, 1.0f) * R.cyclicMax - R.blowback * va.z;
    const float right = std::clamp(s.aileronL / std::max(spec.aileronMax, 1e-3f), -1.0f, 1.0f) * R.cyclicMax - R.blowback * (-va.x);
    s.discForward = forward;
    s.discRight = right;
    const glm::vec3 n = glm::normalize(glm::vec3(-std::sin(right), std::cos(forward) * std::cos(right), std::sin(forward)));
    // Thrust: the collective's share of the most it gives, with the rotor's speed squared and the air's density.
    float T = s.collective * R.thrustShare * spec.mass * kG * s.rotorSpeed * s.rotorSpeed * rho / 1.225f;
    // (A blade gone: what's left is out of balance and stalls, a few percent of the lift at most.)
    if (s.rotorGone)
        T *= 0.08f;
    // Climbing through its own inflow it gives less, sinking more (a crude momentum-theory slope).
    const float through = glm::dot(va, n);
    T *= std::clamp(1.0f - R.climbLoss * through, 0.55f, 1.35f);
    // Translational lift: the disc meets fresh air once it moves 5-20 m/s across it.
    const float across = glm::length(va - n * through);
    T *= 1.0f + 0.14f * smooth(4.0f, 18.0f, across) - 0.04f * smooth(40.0f, 80.0f, across);
    // Ground effect (Cheeseman and Bennett): within a rotor's diameter of the ground.
    const float z = std::max(s.hubAgl, 0.3f * R.radius);
    T *= std::min(1.35f, 1.0f / (1.0f - std::pow(R.radius / (4.0f * z), 2.0f)));
    s.thrust = T;
    s.lift = T;
    glm::vec3 F = n * T;
    // The fuselage's drag along its own axes (flat-plate areas).
    const float hq = 0.5f * rho;
    F += -hq * glm::vec3(R.sideArea * va.x * std::abs(va.x), R.verticalArea * va.y * std::abs(va.y), R.flatPlate * va.z * std::abs(va.z));
    // Moments (aircraft frame): the disc's tilt through the hub's stiffness and the thrust's line above the
    // centre of mass; the rotor's damping; the tail rotor; the fin and tailplane into the airflow.
    const float hubAbove = R.hub.y - spec.centreOfMass.y;
    const float k = R.hubStiffness * s.rotorSpeed * s.rotorSpeed + T * hubAbove;
    glm::vec3 M(0.0f);
    M.x += k * forward;                 // + x turns the nose down
    M.z += k * right;                   // + z rolls right
    const float rs = std::max(s.rotorSpeed, 0.15f);
    M.x -= R.pitchDamping * rs * wa.x;
    M.z -= R.rollDamping * rs * wa.z;
    M.y -= R.yawDamping * wa.y;
    if (s.tailRotorGone) {
        // No tail rotor: the main rotor's torque turns the fuselage the other way, faster and faster, the
        // pedals do nothing (the yaw damping and the fin slow it only).
        M.y += 0.08f * std::max(T, 0.3f * spec.mass * kG * s.rotorSpeed) * R.radius * s.rotorSpeed;
    } else {
        M.y -= R.pedalYaw * std::clamp(s.rudder / std::max(spec.rudderMax, 1e-3f), -1.0f, 1.0f) * s.rotorSpeed * s.rotorSpeed; // right pedal: nose right
    }
    const float q = hq * V * V;
    if (V > 3.0f) {
        M.y -= R.finYaw * q * s.beta;   // the nose follows the airflow
        M.x += R.stabPitch * q * s.alpha;
    }
    // The centre of mass is the body's: the thrust acts at the hub, but its moment is in k above.
    out.force = rot * F;
    out.torque = rot * M;
    return out;
}

} // namespace sandbox::aircraft
