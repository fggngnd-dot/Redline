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
    const FlightSpec& base = whinchatFlight();
    FlightSpec f = base;
    f.wingArea = n.wingArea;
    f.span = n.span;
    f.chord = n.wingArea / n.span;
    f.mass = n.emptyKg + 0.45f * (n.maxKg - n.emptyKg); // crew, some passengers, tanks half full
    // Inertias by mass and size squared; a twin's engines out on the wing add their own to roll and yaw (each
    // engine and nacelle about a seventh of the empty weight, at a third of the span out).
    const float km = f.mass / base.mass, kb = n.span / base.span, kl = n.length / 8.28f;
    f.inertia = {base.inertia.x * km * kb * kb, base.inertia.y * km * kl * kl,
                 base.inertia.z * km * 0.5f * (kb * kb + kl * kl)};
    if (n.engines >= 2) {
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
    // Drag from the top speed: the power through the propeller at full throttle balances the drag there.
    const float aspect = n.span * n.span / n.wingArea;
    f.inducedK = 1.0f / (kPi * 0.8f * aspect);
    const float v = n.topSpeed, q = 0.5f * kRho * v * v;
    const float cl = f.mass * kG / (q * n.wingArea);
    const float powerDrag = f.propEfficiency * f.propPower * float(n.engines) / (v * q * n.wingArea);
    f.CD0 = std::clamp(powerDrag - f.inducedK * cl * cl, 0.016f, 0.06f);
    // Gear and flaps: the Whinchat's flap detents with placards scaled by speed; folding gear adds its drag down.
    const float ks = n.topSpeed / 63.8f;
    for (FlightSpec::Detent& d : f.detents)
        if (d.maxSpeed < 900.0f)
            d.maxSpeed *= ks;
    f.fixedGear = n.fixedGear;
    if (!n.fixedGear) {
        f.gearCD = 0.012f;
        f.gearMaxSpeed = 0.55f * n.topSpeed;
    }
    f.tailwheel = n.tailwheel;
    f.restPitch = n.restPitch;
    f.cruiseSpeed = 0.78f * n.topSpeed;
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
            {H::Kind::Box, {0.0f, 1.01f, -4.36f}, {2.52f, 0.94f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.24f, -2.72f}, {1.86f, 0.46f, 0.82f}, 0.0f, 0.0f, 0.0f},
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
            {H::Kind::Box, {0.0f, 1.4f, -4.71f}, {2.71f, 1.31f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.4f, -3.07f}, {0.56f, 0.68f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.31f, -1.42f}, {2.34f, 0.75f, 0.82f}, 0.0f, 0.0f, 0.0f},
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
        d.doorSill = {0.3f, 0.5f, -0.3f};
        d.doorOutside = {1.6f, -1.05f, -0.3f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_rear_seat";
        d.insideLo = {-0.5f, 0.3f, -1.89f};
        d.insideHi = {0.5f, 1.7f, 0.98f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.13f, -5.41f}, {1.8f, 0.87f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.47f, -3.83f}, {0.36f, 0.47f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.47f, -2.26f}, {0.48f, 0.75f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.33f, -0.68f}, {3.06f, 0.64f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.44f, 0.9f}, {3.95f, 0.76f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.26f, 2.47f}, {0.54f, 0.52f, 0.79f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
}

} // namespace sandbox::aircraft
