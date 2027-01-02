#include "aircraft/Planes.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <string>
#include <utility>

namespace sandbox::aircraft {

namespace {

constexpr float kRho = 1.225f;
constexpr float kG = 9.81f;
constexpr float kPi = 3.14159265f;

// Each plane's flight numbers, kept for the catalogue's lifetime (designs point at them).
const FlightSpec* keep(const PlaneNumbers& n)
{
    static std::deque<FlightSpec> specs;
    specs.push_back(planeFlight(n));
    return &specs.back();
}

AircraftDesign plane(const char* slug, const char* maker, const char* model, int year, const PlaneNumbers& n)
{
    AircraftDesign d;
    d.slug = slug;
    d.maker = maker;
    d.model = model;
    d.name = std::string(maker) + " " + model;
    d.kind = AircraftKind::LightPlane;
    d.year = year;
    d.flight = keep(n);
    d.airstairs = false;
    d.doorWidth = 0.8f;
    return d;
}

} // namespace

FlightSpec planeFlight(const PlaneNumbers& n)
{
    // The Whinchat (Cessna 172S: 16.2 m^2 on 11.0 m, 8.28 m long, 1,050 kg as flown) is the yardstick: its
    // derivatives are per unit of wing and speed, so they carry over to other conventional light aeroplanes;
    // the wing, mass, inertias, power and drag are each type's own.
    // (A jet: the Zephyrine, Learjet 45, 17.68 m long; a heavy jet, the Cloudbreak, 767-300F, 54.94 m; a heavy
    // turboprop, the Brambling, ATR 42 class, 22.67 m: the nearest yardstick of the same kind.)
    const bool jet = n.jetKn > 0.0f;
    const FlightSpec& base = jet ? (n.maxKg > 60000.0f ? cloudbreakFlight() : zephyrineFlight())
                                 : n.maxKg > 15000.0f ? bramblingFlight() : whinchatFlight();
    const float baseLength = jet ? (n.maxKg > 60000.0f ? 54.94f : 17.68f) : n.maxKg > 15000.0f ? 22.67f : 8.28f;
    FlightSpec f = base;
    f.wingArea = n.wingArea;
    f.span = n.span;
    f.chord = n.wingArea / n.span;
    f.mass = n.emptyKg + 0.45f * (n.maxKg - n.emptyKg); // crew, some passengers, tanks half full
    // Inertias by mass and size squared; a twin's engines out on the wing add their own to roll and yaw (each
    // engine and nacelle about a seventh of the empty weight, at a third of the span out).
    const float km = f.mass / base.mass, kb = n.span / base.span, kl = n.length / baseLength;
    f.inertia = {base.inertia.x * km * kb * kb, base.inertia.y * km * kl * kl,
                 base.inertia.z * km * 0.5f * (kb * kb + kl * kl)};
    if (n.engines >= 2 && &base == &whinchatFlight()) { // (the other yardsticks have their engines in theirs)
        const float arm = n.span / 3.0f, nacelles = float(n.engines) * n.emptyKg / 7.0f * arm * arm;
        f.inertia.x += nacelles;
        f.inertia.z += nacelles;
    }
    f.centreOfMass = n.centreOfMass;
    // The engines: power on the propeller (per engine), and its static pull from momentum theory with the
    // Whinchat's ratio of real to ideal (its 2.4 kN from 134 kW on 1.93 m is 0.475 of the ideal).
    f.engines = n.engines;
    f.propPower = n.powerKw * 1000.0f;
    const float disc = kPi * 0.25f * n.propDiameter * n.propDiameter;
    f.thrust = 0.475f * std::cbrt(2.0f * kRho * disc * f.propPower * f.propPower);
    f.propEfficiency = n.turbine ? 0.82f : 0.8f;
    if (n.turbine) {
        f.spoolUp = 4.5f;      // a free turbine: power follows the lever in a few seconds
        f.spoolDown = 3.0f;
        f.idleShare = 0.08f;
        f.reverseShare = 0.35f; // beta range: the blades past flat on the ground
    }
    if (jet) {
        // Jets: each engine's static thrust, spooling as a turbofan does; reversers where it has them.
        f.propPower = 0.0f;
        f.thrust = n.jetKn * 1000.0f;
        f.spoolUp = n.maxKg > 60000.0f ? 7.0f : 5.0f;
        f.spoolDown = 3.0f;
        f.idleShare = 0.05f;
        f.reverseShare = n.reversers ? 0.35f : 0.0f;
    }
    if (n.rocketKn > 0.0f) {
        // A rocket: its chamber's thrust, lit in a second, off at idle, for as long as the fuel lasts.
        f.engines = 1;
        f.propPower = 0.0f;
        f.thrust = n.rocketKn * 1000.0f;
        f.rocketBurn = n.rocketBurn;
        f.spoolUp = 1.0f;
        f.spoolDown = 0.5f;
        f.idleShare = 0.0f;
        f.reverseShare = 0.0f;
    }
    // Drag from the top speed: the power through the propeller at full throttle (a rocket's thrust) balances the
    // drag there.
    const float aspect = n.span * n.span / n.wingArea;
    f.inducedK = 1.0f / (kPi * 0.8f * aspect);
    if (n.biplane) {
        f.inducedK *= 0.8f;
        f.CL0 = 0.5f;
    }
    const float v = n.topSpeed, q = 0.5f * kRho * v * v;
    const float cl = f.mass * kG / (q * n.wingArea);
    // (A jet's thrust lapses with speed as totalThrust() has it: 1 - 0.45 M + 0.2 M^2 at sea level.)
    const float mach = v / 340.3f, jetLapse = std::max(0.2f, 1.0f - 0.45f * mach + 0.2f * mach * mach);
    const float powerDrag = n.rocketKn > 0.0f ? f.thrust / (q * n.wingArea)
                            : jet             ? f.thrust * jetLapse * float(n.engines) / (q * n.wingArea)
                                              : f.propEfficiency * f.propPower * float(n.engines) / (v * q * n.wingArea);
    f.CD0 = std::clamp(powerDrag - f.inducedK * cl * cl, 0.016f, 0.06f);
    // Gear and flaps: the Whinchat's flap detents with placards scaled by speed; folding gear adds its drag down.
    // (The yardstick's own top speed: Whinchat 63.8 m/s, Brambling 154, Zephyrine 237, Cloudbreak 250.)
    const float ks = n.topSpeed / (jet ? (n.maxKg > 60000.0f ? 250.0f : 237.0f) : n.maxKg > 15000.0f ? 154.0f : 63.8f);
    for (FlightSpec::Detent& d : f.detents)
        if (d.maxSpeed < 900.0f)
            d.maxSpeed *= ks;
    if (!n.flaps)
        for (FlightSpec::Detent& d : f.detents) {
            const int degrees = d.degrees;
            d = f.detents.front();
            d.degrees = degrees;
        }
    f.fixedGear = n.fixedGear;
    if (!n.fixedGear) {
        if (!jet) {
            f.gearCD = 0.012f;
            // (A slow one's placard is nearer its top speed: the gear comes down above its approach speed.)
            f.gearMaxSpeed = std::max(0.55f * n.topSpeed, std::min(0.85f * n.topSpeed, 45.0f));
        } else {
            f.gearMaxSpeed = std::min(0.5f * n.topSpeed, 135.0f); // (jets: 200-260 kt)
        }
    }
    f.dropsGear = n.dropsGear;
    f.tailwheel = n.tailwheel;
    f.restPitch = n.restPitch;
    f.cruiseSpeed = jet ? std::min(0.78f * n.topSpeed, 170.0f) : 0.78f * n.topSpeed; // (a jet tours at 330 kt at most)
    f.tourHeight = std::clamp(4.5f * n.topSpeed + 200.0f, 450.0f, 900.0f);
    return f;
}

// Positions are the models' own (aircraft frame: +x left, +y up, +z the nose; the ground under the wheels at
// y -1.25), measured from the handed-over files: wheels, doors, seats, and the body's cross-sections for the hull.
void addPlanesOne(std::vector<AircraftDesign>& c)
{
    using H = AircraftDesign::HullPart;
    // Kestren Aerospace Wheatear (1956), sized from the Cessna 310.
    {
        PlaneNumbers n;
        n.emptyKg = 1293.0f; n.maxKg = 2087.0f; n.wingArea = 16.3f; n.span = 10.67f; n.length = 8.23f;
        n.powerKw = 179.0f; n.engines = 2; n.propDiameter = 2.06f; n.topSpeed = 98.3333f; // 354 km/h
        n.turbine = false; n.fixedGear = false; n.tailwheel = false; n.centreOfMass = {0.0f, -0.05f, 0.0296f};
        AircraftDesign d = plane("kestren-wheatear", "Kestren Aerospace", "Wheatear", 1956, n);
        d.legs = {
            {"main_gear_L", "main_wheel_", {1.83f, -0.8704f, -0.25f}, 0.215f, 0.16f, 0.44f, false, true},
            {"main_gear_R", "main_wheel_", {-1.83f, -0.8704f, -0.25f}, 0.215f, 0.16f, 0.44f, false, true},
            {"nose_gear", "nose_wheel", {0.0f, -0.9054f, 2.08f}, 0.18f, 0.16f, 0.12f, true, false},
        };
        d.door = "cabin_door_R";
        d.doorSill = {-0.28f, 0.12f, -2.4f};
        d.doorOutside = {-1.3f, -1.05f, -2.4f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_copilot";
        d.insideLo = {-0.79f, -0.14f, -1.7f};
        d.insideHi = {0.79f, 1.12f, 0.92f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.064f, -4.36f}, {2.52f, 0.886f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.265f, -2.72f}, {1.86f, 0.435f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.23f, -1.08f}, {5.12f, 0.68f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.25f, 0.56f}, {4.89f, 0.63f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.11f, 2.19f}, {1.96f, 0.43f, 0.82f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Whimbrel (1967), sized from the Piper PA-31 Navajo.
    {
        PlaneNumbers n;
        n.emptyKg = 1783.0f; n.maxKg = 2948.0f; n.wingArea = 21.3f; n.span = 12.4f; n.length = 9.94f;
        n.powerKw = 231.0f; n.engines = 2; n.propDiameter = 2.03f; n.topSpeed = 108.3333f; // 390 km/h
        n.turbine = false; n.fixedGear = false; n.tailwheel = false; n.centreOfMass = {0.0f, -0.05f, 0.3064f};
        AircraftDesign d = plane("kestren-whimbrel", "Kestren Aerospace", "Whimbrel", 1967, n);
        d.legs = {
            {"main_gear_L", "main_wheel_", {2.11f, -0.8604f, -0.08f}, 0.225f, 0.16f, 0.44f, false, true},
            {"main_gear_R", "main_wheel_", {-2.11f, -0.8604f, -0.08f}, 0.225f, 0.16f, 0.44f, false, true},
            {"nose_gear", "nose_wheel", {0.0f, -0.9004f, 3.14f}, 0.185f, 0.16f, 0.12f, true, false},
        };
        d.door = "cabin_door_stairs";
        d.doorsWith = {"cabin_door_upper", "door_damper_a", "door_damper_a_rod", "door_damper_b", "door_damper_b_rod"};
        d.doorSill = {0.17f, 0.24f, -2.12f};
        d.doorOutside = {1.6f, -1.05f, -2.12f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_copilot";
        d.insideLo = {-0.8f, 0.02f, -2.05f};
        d.insideHi = {0.8f, 1.24f, 1.72f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.499f, -4.71f}, {2.71f, 1.211f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.51f, -3.07f}, {0.56f, 0.57f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.325f, -1.42f}, {2.34f, 0.735f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.3f, 0.22f}, {5.16f, 0.75f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.32f, 1.87f}, {2.27f, 0.62f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.08f, 3.51f}, {0.52f, 0.43f, 0.82f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Stonechat (2001), sized from the Beechcraft T-6 Texan II.
    {
        PlaneNumbers n;
        n.emptyKg = 2135.0f; n.maxKg = 2948.0f; n.wingArea = 16.49f; n.span = 10.19f; n.length = 10.16f;
        n.powerKw = 820.0f; n.engines = 1; n.propDiameter = 2.46f; n.topSpeed = 162.5f; // 585 km/h
        n.turbine = true; n.fixedGear = false; n.tailwheel = false; n.centreOfMass = {0.0f, -0.05f, 0.2256f};
        AircraftDesign d = plane("kestren-stonechat", "Kestren Aerospace", "Stonechat", 2001, n);
        d.legs = {
            {"main_gear_L", "main_wheel_", {1.755f, -0.8554f, -0.06f}, 0.23f, 0.16f, 0.44f, false, true},
            {"main_gear_R", "main_wheel_", {-1.755f, -0.8554f, -0.06f}, 0.23f, 0.16f, 0.44f, false, true},
            {"nose_gear", "nose_wheel", {0.0f, -0.8904f, 2.32f}, 0.195f, 0.16f, 0.12f, true, false},
        };
        d.door = "canopy";
        d.doorSill = {0.3f, 0.5f, 0.08f};
        d.doorOutside = {1.6f, -1.05f, -0.3f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_rear_seat";
        d.insideLo = {-0.5f, 0.3f, -1.89f};
        d.insideHi = {0.5f, 1.7f, 0.98f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.218f, -5.41f}, {1.8f, 0.782f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.52f, -3.83f}, {0.36f, 0.42f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.493f, -2.26f}, {0.48f, 0.727f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.33f, -0.68f}, {3.06f, 0.64f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.44f, 0.9f}, {3.95f, 0.76f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.26f, 2.47f}, {0.54f, 0.52f, 0.79f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Turnstone (1937), sized from the Beechcraft Model 18.
    {
        PlaneNumbers n;
        n.emptyKg = 2458.0f; n.maxKg = 3402.0f; n.wingArea = 32.4f; n.span = 14.53f; n.length = 10.44f;
        n.powerKw = 336.0f; n.engines = 2; n.propDiameter = 2.52f; n.topSpeed = 100.5556f; // 362 km/h
        n.turbine = false; n.fixedGear = false; n.tailwheel = true; n.centreOfMass = {0.0f, -0.05f, -0.026f};
        n.restPitch = 0.189f; // 10.8 deg nose up on its wheels
        AircraftDesign d = plane("kestren-turnstone", "Kestren Aerospace", "Turnstone", 1937, n);
        d.legs = {
            {"main_gear_L", "main_wheel_", {1.98f, -0.6824f, 0.627f}, 0.41f, 0.16f, 0.45f, false, true},
            {"main_gear_R", "main_wheel_", {-1.98f, -0.6824f, 0.627f}, 0.41f, 0.16f, 0.45f, false, true},
            {"tail_wheel_fork", "tail_wheel", {0.0f, 0.2916f, -5.903f}, 0.14f, 0.16f, 0.1f, true, false},
        };
        d.door = "cabin_door";
        d.doorSill = {0.32f, 0.72f, -2.26f};
        d.doorOutside = {1.62f, -1.05f, -2.26f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_copilot";
        d.insideLo = {-0.83f, 0.45f, -1.88f};
        d.insideHi = {0.79f, 1.72f, 1.22f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.043f, -6.09f}, {2.34f, 0.507f, 0.86f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.78f, -4.36f}, {0.49f, 0.55f, 0.86f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.75f, -2.63f}, {2.0f, 0.77f, 0.86f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.71f, -0.9f}, {5.65f, 0.78f, 0.86f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.69f, 0.82f}, {4.67f, 0.8f, 0.86f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.48f, 2.55f}, {2.42f, 0.52f, 0.86f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Redstart (1949), sized from the Grumman F8F Bearcat as raced.
    {
        PlaneNumbers n;
        n.emptyKg = 3470.0f; n.maxKg = 4500.0f; n.wingArea = 22.7f; n.span = 10.92f; n.length = 8.61f;
        n.powerKw = 2983.0f; n.engines = 1; n.propDiameter = 3.83f; n.topSpeed = 216.6667f; // 780 km/h
        n.turbine = false; n.fixedGear = false; n.tailwheel = true; n.centreOfMass = {0.0f, -0.05f, 0.018f};
        n.restPitch = 0.2427f; // 13.9 deg nose up on its wheels
        AircraftDesign d = plane("kestren-redstart", "Kestren Aerospace", "Redstart", 1949, n);
        d.legs = {
            {"main_gear_L", "main_wheel_", {2.09f, -0.7454f, 0.564f}, 0.35f, 0.16f, 0.45f, false, true},
            {"main_gear_R", "main_wheel_", {-2.09f, -0.7454f, 0.564f}, 0.35f, 0.16f, 0.45f, false, true},
            {"tail_wheel_fork", "tail_wheel", {0.0f, 0.3746f, -4.896f}, 0.125f, 0.16f, 0.1f, true, false},
        };
        d.door = "canopy";
        d.doorSill = {0.3f, 0.95f, -1.18f};
        d.doorOutside = {1.4f, -1.05f, -1.6f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_pilot";
        d.insideLo = {-0.5f, 0.75f, -1.88f};
        d.insideHi = {0.5f, 1.95f, -0.28f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.411f, -4.77f}, {2.02f, 0.809f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.763f, -3.17f}, {0.44f, 0.557f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.76f, -1.57f}, {0.63f, 0.74f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.66f, 0.03f}, {3.9f, 0.69f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.68f, 1.63f}, {0.72f, 0.65f, 0.8f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Sanderling (1935), sized from the Hughes H-1 Racer.
    {
        PlaneNumbers n;
        n.emptyKg = 1620.0f; n.maxKg = 2496.0f; n.wingArea = 12.8f; n.span = 9.67f; n.length = 8.23f;
        n.powerKw = 746.0f; n.engines = 1; n.propDiameter = 2.75f; n.topSpeed = 157.2222f; // 566 km/h
        n.turbine = false; n.fixedGear = false; n.tailwheel = true; n.centreOfMass = {0.0f, -0.05f, -0.0117f};
        n.restPitch = 0.1939f; // 11.1 deg nose up on its wheels
        AircraftDesign d = plane("kestren-sanderling", "Kestren Aerospace", "Sanderling", 1935, n);
        d.legs = {
            {"main_gear_L", "main_wheel_", {1.49f, -0.7664f, 0.503f}, 0.325f, 0.16f, 0.45f, false, true},
            {"main_gear_R", "main_wheel_", {-1.49f, -0.7664f, 0.503f}, 0.325f, 0.16f, 0.45f, false, true},
            {"tail_skid", "", {0.0f, -0.0344f, -4.644f}, 0.05f, 0.16f, 0.1f, false, true, true},
        };
        d.door = "canopy";
        d.doorSill = {0.3f, 0.28f, -1.07f};
        d.doorOutside = {1.3f, -1.05f, -1.6f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_pilot";
        d.insideLo = {-0.5f, 0.08f, -1.77f};
        d.insideHi = {0.5f, 1.28f, -0.17f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.832f, -4.8f}, {1.47f, 0.548f, 0.78f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.344f, -3.24f}, {0.33f, 0.366f, 0.78f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.282f, -1.68f}, {0.48f, 0.608f, 0.78f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.16f, -0.11f}, {3.46f, 0.52f, 0.78f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.2f, 1.45f}, {0.62f, 0.6f, 0.78f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Godwit (1979), sized from the Rutan Long-EZ.
    {
        PlaneNumbers n;
        n.emptyKg = 322.0f; n.maxKg = 601.0f; n.wingArea = 7.62f; n.span = 7.96f; n.length = 5.12f;
        n.powerKw = 86.0f; n.engines = 1; n.propDiameter = 1.52f; n.topSpeed = 82.7778f; // 298 km/h
        n.turbine = false; n.fixedGear = true; n.tailwheel = false; n.centreOfMass = {0.0f, -0.05f, -0.2272f};
        AircraftDesign d = plane("kestren-godwit", "Kestren Aerospace", "Godwit", 1979, n);
        d.legs = {
            {"main_wheel_L", "main_wheel_", {0.86f, -0.9054f, -0.52f}, 0.18f, 0.16f, 0.44f, false, true},
            {"main_wheel_R", "main_wheel_", {-0.86f, -0.9054f, -0.52f}, 0.18f, 0.16f, 0.44f, false, true},
            {"nose_gear", "nose_wheel", {0.0f, -0.9474f, 1.92f}, 0.138f, 0.16f, 0.12f, true, false},
        };
        d.door = "canopy";
        d.doorSill = {0.3f, -0.26f, 0.02f};
        d.doorOutside = {1.2f, -1.05f, 0.0f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_passenger";
        d.insideLo = {-0.5f, -0.46f, -1.63f};
        d.insideHi = {0.5f, 0.78f, 0.92f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.294f, -1.88f}, {3.94f, 0.696f, 0.84f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.271f, -0.19f}, {0.81f, 0.491f, 0.84f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.23f, 1.5f}, {1.21f, 0.31f, 0.84f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Dabchick (2014), sized from the ICON A5.
    {
        PlaneNumbers n;
        n.emptyKg = 490.0f; n.maxKg = 685.0f; n.wingArea = 12.6f; n.span = 10.61f; n.length = 7.01f;
        n.powerKw = 75.0f; n.engines = 1; n.propDiameter = 1.75f; n.topSpeed = 48.8889f; // 176 km/h
        n.turbine = false; n.fixedGear = false; n.tailwheel = false; n.centreOfMass = {0.0f, -0.05f, -0.0768f};
        AircraftDesign d = plane("kestren-dabchick", "Kestren Aerospace", "Dabchick", 2014, n);
        d.legs = {
            {"main_gear_L", "main_wheel_", {0.69f, -0.8954f, -0.3f}, 0.19f, 0.16f, 0.44f, false, true},
            {"main_gear_R", "main_wheel_", {-0.69f, -0.8954f, -0.3f}, 0.19f, 0.16f, 0.44f, false, true},
            {"nose_gear", "nose_wheel", {0.0f, -0.9204f, 1.56f}, 0.165f, 0.16f, 0.12f, true, false},
        };
        d.door = "canopy";
        d.doorSill = {0.3f, -0.12f, 0.2f};
        d.doorOutside = {1.3f, -1.05f, 0.2f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_passenger";
        d.insideLo = {-0.77f, -0.32f, -0.5f};
        d.insideHi = {0.77f, 0.88f, 1.1f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.564f, -3.23f}, {1.25f, 0.626f, 0.87f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.299f, -1.49f}, {0.51f, 0.731f, 0.87f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.06f, 0.26f}, {1.09f, 0.85f, 0.87f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.29f, 2.01f}, {0.59f, 0.5f, 0.87f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Treecreeper (1982), sized from the Quicksilver MX.
    {
        PlaneNumbers n;
        n.emptyKg = 113.0f; n.maxKg = 238.0f; n.wingArea = 14.5f; n.span = 8.53f; n.length = 5.51f;
        n.powerKw = 22.0f; n.engines = 1; n.propDiameter = 1.52f; n.topSpeed = 24.1667f; // 87 km/h
        n.turbine = false; n.fixedGear = true; n.tailwheel = false; n.centreOfMass = {0.0f, -0.05f, -0.0538f};
        AircraftDesign d = plane("kestren-treecreeper", "Kestren Aerospace", "Treecreeper", 1982, n);
        d.legs = {
            {"main_wheel_L", "main_wheel_", {0.75f, -0.8854f, -0.25f}, 0.2f, 0.16f, 0.44f, false, true},
            {"main_wheel_R", "main_wheel_", {-0.75f, -0.8854f, -0.25f}, 0.2f, 0.16f, 0.44f, false, true},
            {"nose_gear", "nose_wheel", {0.0f, -0.9154f, 1.385f}, 0.17f, 0.16f, 0.12f, true, false},
        };
        d.door = "";
        d.doorSill = {0.3f, -0.17f, 0.12f};
        d.doorOutside = {1.0f, -1.05f, 0.12f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_pilot";
        d.insideLo = {-0.5f, -0.37f, -0.58f};
        d.insideHi = {0.5f, 0.83f, 1.02f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.459f, -3.09f}, {1.32f, 0.541f, 0.87f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.433f, -1.34f}, {3.56f, 0.887f, 0.87f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.32f, 0.4f}, {3.79f, 1.12f, 0.87f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Hoopoe (1963), sized from the Curtiss-Wright X-19 (flown as an aeroplane, propellers forward).
    {
        PlaneNumbers n;
        n.emptyKg = 4423.0f; n.maxKg = 6690.0f; n.wingArea = 16.7f; n.span = 7.16f; n.length = 13.54f;
        n.powerKw = 1976.0f; n.engines = 2; n.propDiameter = 5.6f; n.topSpeed = 205.5556f; // 740 km/h
        n.turbine = true; n.fixedGear = false; n.tailwheel = false; n.centreOfMass = {0.0f, -0.05f, -0.5012f};
        AircraftDesign d = plane("kestren-hoopoe", "Kestren Aerospace", "Hoopoe", 1963, n);
        d.legs = {
            {"main_gear_L", "main_wheel_", {0.985f, -0.8454f, -1.16f}, 0.24f, 0.16f, 0.44f, false, true},
            {"main_gear_R", "main_wheel_", {-0.985f, -0.8454f, -1.16f}, 0.24f, 0.16f, 0.44f, false, true},
            {"nose_gear", "nose_wheel", {0.0f, -0.9014f, 4.33f}, 0.184f, 0.16f, 0.12f, true, false},
        };
        d.door = "cabin_door";
        d.doorSill = {0.56f, 0.61f, 0.53f};
        d.doorOutside = {1.86f, -1.05f, 0.53f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_copilot";
        d.insideLo = {-0.93f, 0.26f, -1.12f};
        d.insideHi = {0.83f, 1.61f, 3.88f};
        d.hull = {
            {H::Kind::Box, {0.0f, 2.27f, -7.09f}, {0.34f, 1.61f, 0.84f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.416f, -5.41f}, {0.67f, 1.204f, 0.84f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.82f, -3.73f}, {3.24f, 0.85f, 0.84f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.6f, -2.05f}, {1.15f, 0.93f, 0.84f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.67f, -0.37f}, {1.14f, 0.98f, 0.84f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.7f, 1.31f}, {2.61f, 0.94f, 0.84f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.63f, 2.99f}, {0.89f, 0.94f, 0.84f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.41f, 4.67f}, {0.68f, 0.68f, 0.84f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Whitethroat (1944), sized from the Messerschmitt Me 163B.
    {
        PlaneNumbers n;
        n.emptyKg = 1905.0f; n.maxKg = 4309.0f; n.wingArea = 19.6f; n.span = 9.3f; n.length = 5.7f;
        n.engines = 1; n.topSpeed = 250.0f; // 900 km/h
        n.turbine = false; n.fixedGear = false; n.tailwheel = true; n.centreOfMass = {0.0f, -0.05f, -0.08f};
        n.rocketKn = 16.7f; n.rocketBurn = 270.0f; // the Walter motor: 1,700 kgf, 4.5 minutes flat out
        n.dropsGear = true;
        n.restPitch = 0.0f; // 0.0 deg nose up on its wheels
        AircraftDesign d = plane("kestren-whitethroat", "Kestren Aerospace", "Whitethroat", 1944, n);
        d.legs = {
            {"takeoff_trolley", "trolley_wheel_", {0.715f, -0.7354f, 0.15f}, 0.35f, 0.16f, 0.45f, false, true},
            {"takeoff_trolley", "trolley_wheel_", {-0.715f, -0.7354f, 0.15f}, 0.35f, 0.16f, 0.45f, false, true},
            {"tail_wheel_fork", "tail_wheel", {0.0f, -0.9354f, -2.185f}, 0.15f, 0.16f, 0.1f, true, false, false, true},
            {"landing_skid", "", {0.0f, -0.7154f, 0.9f}, 0.05f, 0.16f, 0.35f, false, true, true, true},
            {"landing_skid", "", {0.0f, -0.7154f, -0.2f}, 0.05f, 0.16f, 0.35f, false, true, true, true},
        };
        d.door = "canopy";
        d.dropped = {"takeoff_trolley"};
        d.doorSill = {0.3f, 0.14f, 0.27f};
        d.doorOutside = {1.0f, -1.05f, 0.27f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_pilot";
        d.insideLo = {-0.5f, -0.06f, -0.43f};
        d.insideHi = {0.5f, 1.14f, 1.17f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.363f, -1.84f}, {4.26f, 0.627f, 0.86f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.004f, -0.11f}, {3.86f, 0.636f, 0.86f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.02f, 1.61f}, {0.45f, 0.44f, 0.86f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Marrable Brothers No. 1 (1903), sized from the Wright Flyer.
    {
        PlaneNumbers n;
        n.emptyKg = 274.0f; n.maxKg = 338.0f; n.wingArea = 47.0f; n.span = 12.29f; n.length = 6.43f;
        n.powerKw = 4.5f; n.engines = 2; n.propDiameter = 2.59f; n.topSpeed = 13.3333f; // 48 km/h
        n.turbine = false; n.fixedGear = false; n.tailwheel = false; n.centreOfMass = {0.0f, -0.05f, 0.25f};
        n.dropsGear = true;
        AircraftDesign d = plane("marrable-no1", "Marrable Brothers", "No. 1", 1903, n);
        d.legs = {
            {"launch_trolley", "trolley_wheel_front", {0.3f, -1.0284f, 0.52f}, 0.057f, 0.16f, 0.3f, true, true},
            {"launch_trolley", "trolley_wheel_front", {-0.3f, -1.0284f, 0.52f}, 0.057f, 0.16f, 0.3f, true, true},
            {"launch_trolley", "trolley_wheel_rear", {0.3f, -1.0284f, -0.06f}, 0.057f, 0.16f, 0.2f, false, true},
            {"launch_trolley", "trolley_wheel_rear", {-0.3f, -1.0284f, -0.06f}, 0.057f, 0.16f, 0.2f, false, true},
            {"body", "", {0.47f, -0.7354f, 1.8f}, 0.05f, 0.16f, 0.25f, false, true, true, true},
            {"body", "", {-0.47f, -0.7354f, 1.8f}, 0.05f, 0.16f, 0.25f, false, true, true, true},
            {"body", "", {0.47f, -0.7354f, -0.5f}, 0.05f, 0.16f, 0.25f, false, true, true, true},
            {"body", "", {-0.47f, -0.7354f, -0.5f}, 0.05f, 0.16f, 0.25f, false, true, true, true},
        };
        d.door = "";
        d.dropped = {"launch_trolley"};
        d.leftBehind = {"launch_rail_1", "launch_rail_2", "launch_rail_3", "launch_rail_4", "launch_post", "wing_stand"};
        d.doorSill = {0.3f, -0.52f, 0.8f};
        d.doorOutside = {1.0f, -1.05f, 0.8f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_pilot";
        d.proneSeat = "seat_pilot";
        d.insideLo = {-0.2f, -0.72f, 0.1f};
        d.insideHi = {0.8f, 0.48f, 1.7f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.541f, -2.26f}, {0.41f, 0.789f, 0.73f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.446f, -0.8f}, {3.98f, 1.004f, 0.73f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.415f, 0.65f}, {5.77f, 1.045f, 0.73f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.195f, 2.11f}, {0.63f, 0.435f, 0.73f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Graupel (1991), sized from the BAE/McDonnell Douglas T-45A Goshawk.
    {
        PlaneNumbers n;
        n.emptyKg = 4460.0f; n.maxKg = 6387.0f; n.wingArea = 17.7f; n.span = 9.39f; n.length = 11.99f;
        n.engines = 1; n.topSpeed = 288.3333f; // 1038 km/h
        n.turbine = false; n.fixedGear = false; n.tailwheel = false; n.centreOfMass = {0.0f, -0.05f, -0.8128f};
        n.jetKn = 26.0f; // one Rolls-Royce Turbomeca Adour 871 class turbofan
        AircraftDesign d = plane("kestren-graupel", "Kestren Aerospace", "Graupel", 1991, n);
        d.legs = {
            {"main_gear_L", "main_wheel_", {1.98f, -0.8004f, -1.42f}, 0.285f, 0.16f, 0.44f, false, true},
            {"main_gear_R", "main_wheel_", {-1.98f, -0.8004f, -1.42f}, 0.285f, 0.16f, 0.44f, false, true},
            {"nose_gear", "nose_wheel", {0.0f, -0.8704f, 3.64f}, 0.215f, 0.16f, 0.12f, true, false},
        };
        d.door = "canopy";
        d.doorSill = {0.3f, 0.5f, 2.18f};
        d.doorOutside = {1.6f, -1.05f, 1.6f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_rear_seat";
        d.insideLo = {-0.5f, 0.3f, 0.21f};
        d.insideHi = {0.5f, 1.7f, 3.08f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.476f, -5.23f}, {0.41f, 1.364f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.41f, -3.6f}, {0.56f, 0.54f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.29f, -1.97f}, {4.39f, 0.66f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.43f, -0.34f}, {1.7f, 0.79f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.4f, 1.29f}, {0.53f, 0.61f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.48f, 2.92f}, {0.51f, 0.71f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.24f, 4.54f}, {0.44f, 0.45f, 0.81f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Foehn (1949), sized from the de Havilland Vampire FB.5.
    {
        PlaneNumbers n;
        n.emptyKg = 3290.0f; n.maxKg = 5620.0f; n.wingArea = 24.3f; n.span = 11.58f; n.length = 9.37f;
        n.engines = 1; n.topSpeed = 245.0f; // 882 km/h
        n.turbine = false; n.fixedGear = false; n.tailwheel = false; n.centreOfMass = {0.0f, -0.05f, 0.4252f};
        n.jetKn = 14.9f; // one de Havilland Goblin 3 class centrifugal turbojet
        AircraftDesign d = plane("kestren-foehn", "Kestren Aerospace", "Foehn", 1949, n);
        d.legs = {
            {"main_gear_L", "main_wheel_", {1.66f, -0.7654f, 0.13f}, 0.32f, 0.16f, 0.44f, false, true},
            {"main_gear_R", "main_wheel_", {-1.66f, -0.7654f, 0.13f}, 0.32f, 0.16f, 0.44f, false, true},
            {"nose_gear", "nose_wheel", {0.0f, -0.8854f, 2.59f}, 0.2f, 0.16f, 0.12f, true, false},
        };
        d.door = "canopy";
        d.doorSill = {0.3f, 0.14f, 1.41f};
        d.doorOutside = {1.6f, -1.05f, 1.0f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_pilot";
        d.insideLo = {-0.5f, -0.06f, 0.71f};
        d.insideHi = {0.5f, 1.14f, 2.31f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.853f, -4.45f}, {1.23f, 0.587f, 0.76f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.041f, -2.93f}, {1.27f, 0.099f, 0.76f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.006f, -1.42f}, {3.21f, 0.384f, 0.76f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.04f, 0.09f}, {5.0f, 0.58f, 0.76f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.0f, 1.6f}, {0.69f, 0.67f, 0.76f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.06f, 3.11f}, {0.57f, 0.6f, 0.76f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Hoarfrost (1950), sized from the Mikoyan-Gurevich MiG-15bis.
    {
        PlaneNumbers n;
        n.emptyKg = 3681.0f; n.maxKg = 6045.0f; n.wingArea = 20.6f; n.span = 10.08f; n.length = 10.11f;
        n.engines = 1; n.topSpeed = 298.8889f; // 1076 km/h
        n.turbine = false; n.fixedGear = false; n.tailwheel = false; n.centreOfMass = {0.0f, -0.05f, -0.7532f};
        n.jetKn = 26.5f; // one Klimov VK-1 class centrifugal turbojet
        AircraftDesign d = plane("kestren-hoarfrost", "Kestren Aerospace", "Hoarfrost", 1950, n);
        d.legs = {
            {"main_gear_L", "main_wheel_", {2.16f, -0.7554f, -1.205f}, 0.33f, 0.16f, 0.44f, false, true},
            {"main_gear_R", "main_wheel_", {-2.16f, -0.7554f, -1.205f}, 0.33f, 0.16f, 0.44f, false, true},
            {"nose_gear", "nose_wheel", {0.0f, -0.8454f, 2.56f}, 0.24f, 0.16f, 0.12f, true, false},
        };
        d.door = "canopy";
        d.doorSill = {0.3f, 0.64f, 0.88f};
        d.doorOutside = {1.6f, -1.05f, 0.9f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_pilot";
        d.insideLo = {-0.5f, 0.44f, 0.18f};
        d.insideHi = {0.5f, 1.64f, 1.78f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.37f, -2.67f}, {5.0f, 0.66f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.41f, -1.06f}, {2.78f, 0.66f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.45f, 0.56f}, {0.72f, 0.77f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.43f, 2.18f}, {0.62f, 0.63f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.34f, 3.79f}, {0.61f, 0.6f, 0.81f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Afterglow (2015), sized from the HondaJet HA-420.
    {
        PlaneNumbers n;
        n.emptyKg = 3350.0f; n.maxKg = 4853.0f; n.wingArea = 17.3f; n.span = 12.12f; n.length = 12.99f;
        n.engines = 2; n.topSpeed = 217.2222f; // 782 km/h
        n.turbine = false; n.fixedGear = false; n.tailwheel = false; n.centreOfMass = {0.0f, -0.05f, -0.0188f};
        n.jetKn = 9.3f; // two GE Honda HF120 class turbofans, over the wing
        AircraftDesign d = plane("kestren-afterglow", "Kestren Aerospace", "Afterglow", 2015, n);
        d.legs = {
            {"main_gear_L", "main_wheel_", {1.69f, -0.8604f, -0.68f}, 0.225f, 0.16f, 0.44f, false, true},
            {"main_gear_R", "main_wheel_", {-1.69f, -0.8604f, -0.68f}, 0.225f, 0.16f, 0.44f, false, true},
            {"nose_gear", "nose_wheel", {0.0f, -0.8954f, 4.83f}, 0.19f, 0.16f, 0.12f, true, false},
        };
        d.door = "cabin_door";
        d.doorsWith = {"door_damper_a", "door_damper_a_rod", "door_damper_b", "door_damper_b_rod"};
        d.doorSill = {0.36f, 0.27f, 1.23f};
        d.doorOutside = {1.66f, -1.05f, 1.23f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_copilot";
        d.insideLo = {-0.92f, -0.04f, -1.92f};
        d.insideHi = {0.92f, 1.27f, 3.45f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.838f, -6.06f}, {2.01f, 1.392f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.741f, -4.44f}, {0.61f, 0.639f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.45f, -2.83f}, {2.21f, 0.69f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.3f, -1.22f}, {5.56f, 0.82f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.26f, 0.4f}, {5.2f, 0.82f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.36f, 2.01f}, {0.84f, 0.81f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.3f, 3.62f}, {0.79f, 0.73f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.08f, 5.23f}, {0.57f, 0.44f, 0.81f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Overcast (1982), sized from the Antonov An-124-100 Ruslan.
    {
        PlaneNumbers n;
        n.emptyKg = 175000.0f; n.maxKg = 402000.0f; n.wingArea = 628.0f; n.span = 73.3f; n.length = 69.1f;
        n.engines = 4; n.topSpeed = 240.2778f; // 865 km/h
        n.turbine = false; n.fixedGear = false; n.tailwheel = false; n.centreOfMass = {0.0f, -0.05f, 4.08f};
        n.jetKn = 229.5f; // four Lotarev D-18T class turbofans
        n.reversers = true;
        AircraftDesign d = plane("kestren-overcast", "Kestren Aerospace", "Overcast", 1982, n);
        d.legs = {
            {"main_gear_1_L", "main_wheels_1_L", {4.06f, -4.7154f, 5.85f}, 0.621f, 0.16f, 0.092f, false, true},
            {"main_gear_1_R", "main_wheels_1_R", {-4.06f, -4.7154f, 5.85f}, 0.621f, 0.16f, 0.092f, false, true},
            {"main_gear_2_L", "main_wheels_2_L", {4.06f, -4.7154f, 4.05f}, 0.621f, 0.16f, 0.092f, false, true},
            {"main_gear_2_R", "main_wheels_2_R", {-4.06f, -4.7154f, 4.05f}, 0.621f, 0.16f, 0.092f, false, true},
            {"main_gear_3_L", "main_wheels_3_L", {4.06f, -4.7154f, 2.25f}, 0.621f, 0.16f, 0.092f, false, true},
            {"main_gear_3_R", "main_wheels_3_R", {-4.06f, -4.7154f, 2.25f}, 0.621f, 0.16f, 0.092f, false, true},
            {"main_gear_4_L", "main_wheels_4_L", {4.06f, -4.7154f, 0.45f}, 0.621f, 0.16f, 0.092f, false, true},
            {"main_gear_4_R", "main_wheels_4_R", {-4.06f, -4.7154f, 0.45f}, 0.621f, 0.16f, 0.092f, false, true},
            {"main_gear_5_L", "main_wheels_5_L", {4.06f, -4.7154f, -1.35f}, 0.621f, 0.16f, 0.092f, false, true},
            {"main_gear_5_R", "main_wheels_5_R", {-4.06f, -4.7154f, -1.35f}, 0.621f, 0.16f, 0.092f, false, true},
            {"nose_gear_L", "nose_wheels_L", {1.01f, -4.8364f, 25.15f}, 0.501f, 0.16f, 0.04f, true, false},
            {"nose_gear_R", "nose_wheels_R", {-1.01f, -4.8364f, 25.15f}, 0.501f, 0.16f, 0.04f, true, false},
        };
        d.door = "crew_door";
        d.seatReach = 1.3f; // (its captain's seat sits in by the side console)
        d.ladder = true; // (walked in: up its own ladder or steps to the sill)
        d.doorSill = {2.6f, -2.85f, 22.2f};
        d.doorOutside = {5.2f, -5.3f, 22.2f};
        d.captainSeat = "seat_captain";
        d.firstOfficerSeat = "seat_captain";
        d.insideLo = {0.45f, 2.26f, 26.68f};
        d.insideHi = {1.45f, 3.46f, 28.28f};
        d.hull = {
            {H::Kind::Box, {0.0f, 8.83f, -31.83f}, {12.54f, 6.62f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 8.89f, -30.22f}, {12.6f, 6.76f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 8.51f, -28.62f}, {11.85f, 6.88f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 7.62f, -27.01f}, {9.33f, 6.98f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 6.72f, -25.4f}, {6.81f, 6.19f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 5.58f, -23.8f}, {4.24f, 5.55f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 4.65f, -22.19f}, {2.07f, 4.83f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 3.64f, -20.58f}, {2.27f, 4.25f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 2.39f, -18.98f}, {2.53f, 3.44f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.76f, -17.37f}, {2.75f, 3.2f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.31f, -15.76f}, {2.95f, 3.14f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.025f, -14.16f}, {3.11f, 3.305f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.859f, -12.55f}, {36.32f, 3.481f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.508f, -10.94f}, {36.65f, 3.472f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.153f, -9.34f}, {36.48f, 3.457f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.127f, -7.73f}, {35.69f, 3.773f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.011f, -6.13f}, {31.3f, 3.999f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.12f, -4.52f}, {28.25f, 3.93f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.37f, -2.91f}, {26.26f, 3.93f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.36f, -1.31f}, {21.88f, 4.02f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.18f, 0.3f}, {19.33f, 4.2f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.1f, 1.91f}, {17.29f, 4.27f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.04f, 3.51f}, {17.41f, 4.31f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.01f, 5.12f}, {17.55f, 4.35f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.02f, 6.73f}, {17.59f, 4.22f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.8f, 8.33f}, {9.52f, 3.94f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.66f, 9.94f}, {9.66f, 3.88f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.0f, 11.55f}, {9.74f, 4.42f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.59f, 13.15f}, {3.56f, 4.83f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.7f, 14.76f}, {3.6f, 4.82f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.21f, 16.37f}, {3.47f, 4.31f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.33f, 17.97f}, {3.61f, 3.1f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.28f, 19.58f}, {3.6f, 3.69f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.08f, 21.19f}, {3.61f, 4.14f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.15f, 22.79f}, {3.34f, 3.01f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.2f, 24.4f}, {2.72f, 3.36f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.28f, 26.01f}, {3.24f, 3.75f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.08f, 27.61f}, {3.19f, 3.84f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 2.77f, 29.22f}, {1.37f, 0.59f, 0.8f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Permafrost (1959), sized from the Antonov An-12BP.
    {
        PlaneNumbers n;
        n.emptyKg = 28000.0f; n.maxKg = 61000.0f; n.wingArea = 121.7f; n.span = 38.0f; n.length = 33.1f;
        n.powerKw = 3169.0f; n.engines = 4; n.propDiameter = 4.5f; n.topSpeed = 215.8333f; // 777 km/h
        n.turbine = true; n.fixedGear = false; n.tailwheel = false; n.centreOfMass = {0.0f, -0.05f, 2.5f};
        AircraftDesign d = plane("kestren-permafrost", "Kestren Aerospace", "Permafrost", 1959, n);
        d.legs = {
            {"main_gear_front_L", "main_wheel_front_L", {2.23f, -2.5604f, 2.28f}, 0.525f, 0.16f, 0.225f, false, true},
            {"main_gear_front_R", "main_wheel_front_R", {-2.23f, -2.5604f, 2.28f}, 0.525f, 0.16f, 0.225f, false, true},
            {"main_gear_rear_L", "main_wheel_rear_L", {2.23f, -2.5604f, 0.84f}, 0.525f, 0.16f, 0.225f, false, true},
            {"main_gear_rear_R", "main_wheel_rear_R", {-2.23f, -2.5604f, 0.84f}, 0.525f, 0.16f, 0.225f, false, true},
            {"nose_gear", "nose_wheels", {0.0f, -2.6054f, 10.981f}, 0.48f, 0.16f, 0.1f, true, false},
        };
        d.door = "crew_door";
        d.ladder = true; // (walked in: up its own ladder or steps to the sill)
        d.doorSill = {1.35f, -1.92f, 9.6f};
        d.doorOutside = {3.2f, -3.05f, 9.74f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_pilot";
        d.insideLo = {0.12f, -0.08f, 11.35f};
        d.insideHi = {1.12f, 1.12f, 12.95f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.422f, -15.69f}, {0.74f, 0.678f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 3.85f, -14.07f}, {5.84f, 3.14f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 4.11f, -12.45f}, {6.07f, 3.17f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 3.56f, -10.83f}, {4.38f, 3.23f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.99f, -9.22f}, {1.49f, 1.8f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.13f, -7.6f}, {1.78f, 1.66f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.53f, -5.98f}, {1.95f, 1.78f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.263f, -4.36f}, {2.08f, 1.927f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.03f, -2.74f}, {2.1f, 2.04f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.107f, -1.12f}, {2.7f, 2.247f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.25f, 0.5f}, {11.91f, 2.24f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.13f, 2.12f}, {18.08f, 2.34f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.12f, 3.74f}, {16.99f, 2.29f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.0f, 5.36f}, {10.67f, 1.96f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.04f, 6.98f}, {10.57f, 2.0f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.28f, 8.59f}, {2.1f, 2.12f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.26f, 10.21f}, {2.0f, 2.14f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.29f, 11.83f}, {1.89f, 1.99f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.1f, 13.45f}, {1.41f, 1.16f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.74f, 15.07f}, {1.09f, 1.12f, 0.81f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Downburst (1987), sized from the Tupolev Tu-160.
    {
        PlaneNumbers n;
        n.emptyKg = 110000.0f; n.maxKg = 275000.0f; n.wingArea = 400.0f; n.span = 55.7f; n.length = 54.1f;
        n.engines = 4; n.topSpeed = 616.6667f; // 2220 km/h
        n.turbine = false; n.fixedGear = false; n.tailwheel = false; n.centreOfMass = {0.0f, -0.05f, -2.45f};
        n.jetKn = 245.0f; // four NK-32 class afterburning turbofans (137 kN dry)
        AircraftDesign d = plane("kestren-downburst", "Kestren Aerospace", "Downburst", 1987, n);
        d.legs = {
            {"main_gear_L", "main_wheels_1_L", {2.44f, -3.5154f, -2.75f}, 0.519f, 0.16f, 0.15f, false, true},
            {"main_gear_R", "main_wheels_1_R", {-2.44f, -3.5154f, -2.75f}, 0.519f, 0.16f, 0.15f, false, true},
            {"main_gear_L", "main_wheels_2_L", {2.44f, -3.5154f, -3.75f}, 0.519f, 0.16f, 0.15f, false, true},
            {"main_gear_R", "main_wheels_2_R", {-2.44f, -3.5154f, -3.75f}, 0.519f, 0.16f, 0.15f, false, true},
            {"main_gear_L", "main_wheels_3_L", {2.44f, -3.5154f, -4.75f}, 0.519f, 0.16f, 0.15f, false, true},
            {"main_gear_R", "main_wheels_3_R", {-2.44f, -3.5154f, -4.75f}, 0.519f, 0.16f, 0.15f, false, true},
            {"nose_gear", "nose_wheels", {0.0f, -3.5354f, 12.55f}, 0.501f, 0.16f, 0.1f, true, false},
        };
        d.door = "crew_hatch";
        d.doorsWith = {"hatch_ladder"};
        d.seatReach = 1.9f; // (the pilots sit past the navigators' console: stepped round from behind it)
        d.ladder = true; // (walked in: up its own ladder or steps to the sill)
        d.doorSill = {0.0f, -0.45f, 16.05f};
        d.doorOutside = {1.6f, -4.0f, 15.0f};
        d.captainSeat = "seat_captain";
        d.firstOfficerSeat = "seat_captain";
        d.insideLo = {0.02f, 0.08f, 18.75f};
        d.insideHi = {1.02f, 1.28f, 20.35f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.999f, -25.68f}, {0.37f, 1.201f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 2.099f, -24.08f}, {0.49f, 1.641f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.963f, -22.47f}, {0.66f, 1.847f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 2.167f, -20.86f}, {0.79f, 2.393f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.61f, -19.26f}, {0.94f, 2.13f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.51f, -17.65f}, {1.06f, 2.23f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.72f, -16.05f}, {1.18f, 1.69f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.16f, -14.44f}, {6.37f, 1.5f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.1f, -12.83f}, {6.29f, 1.35f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.45f, -11.23f}, {6.31f, 1.14f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.34f, -9.62f}, {6.48f, 1.25f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.4f, -8.01f}, {6.29f, 1.21f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.35f, -6.41f}, {6.5f, 1.31f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.25f, -4.8f}, {6.23f, 1.44f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.22f, -3.19f}, {6.92f, 1.48f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.16f, -1.59f}, {7.68f, 1.42f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.2f, 0.02f}, {7.66f, 1.46f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.18f, 1.63f}, {6.53f, 1.44f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.07f, 3.23f}, {5.95f, 1.53f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.09f, 4.84f}, {5.08f, 1.51f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.12f, 6.45f}, {4.42f, 1.47f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.1f, 8.05f}, {3.74f, 1.65f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.1f, 9.66f}, {3.36f, 1.57f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.05f, 11.27f}, {2.27f, 1.58f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.06f, 12.87f}, {1.53f, 1.54f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.03f, 14.48f}, {1.44f, 1.5f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.15f, 16.09f}, {1.47f, 1.4f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.37f, 17.69f}, {1.35f, 0.72f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.08f, 19.3f}, {1.15f, 1.06f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.43f, 20.91f}, {0.97f, 0.68f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.15f, 22.51f}, {1.06f, 0.84f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.17f, 24.12f}, {0.77f, 0.67f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.14f, 25.73f}, {0.48f, 0.46f, 0.8f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
}

} // namespace sandbox::aircraft
