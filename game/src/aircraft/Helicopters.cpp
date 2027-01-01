#include "aircraft/Helicopters.h"

#include "aircraft/Rotorcraft.h"

#include <deque>
#include <string>
#include <utility>

namespace sandbox::aircraft {

namespace {

// Each helicopter's flight numbers, kept for the catalogue's lifetime (designs point at them).
const FlightSpec* keep(const HelicopterNumbers& n)
{
    static std::deque<FlightSpec> specs;
    specs.push_back(helicopterFlight(n));
    return &specs.back();
}

AircraftDesign helicopter(const char* slug, const char* maker, const char* model, int year, const HelicopterNumbers& n)
{
    AircraftDesign d;
    d.slug = slug;
    d.maker = maker;
    d.model = model;
    d.name = std::string(maker) + " " + model;
    d.kind = AircraftKind::Helicopter;
    d.year = year;
    d.flight = keep(n);
    d.airstairs = false;
    d.doorWidth = 0.9f;
    return d;
}

} // namespace

// Positions are the models' own (aircraft frame: +x left, +y up, +z the nose; the ground under the wheels or
// skids at y -1.25), measured from the handed-over files: the wheels' centres and sizes, the skids' ends, the
// rotor hubs, the doors' hinges and the seats. Each leg's axle sits its resting squash above the wheel's (so the
// tyres stand on the ground, not in it), and shares the weight by where the centre of mass is (under the mast).
// The hull is the body's own cross-sections every ~1.6 m along it, a box each, above the gear.
void addHelicopters(std::vector<AircraftDesign>& c)
{
    using H = AircraftDesign::HullPart;
    // Kestren Aerospace Shoebill (1940), sized from the Focke-Achgelis Fa 223.
    {
        HelicopterNumbers n;
        n.emptyKg = 3180.0f; n.maxKg = 4315.0f; n.powerKw = 750.0f; n.engines = 1; n.topSpeed = 50.5556f; // 182 km/h
        n.turbine = false; n.rpm = 275.0f; n.blades = 3; n.rotors = HelicopterNumbers::Rotors::SideBySide;
        n.hub = {0.0f, 2.928f, 0.0f}; n.radius = 6.015f;
        n.length = 13.74f; n.width = 12.92f; n.height = 3.85f; n.centreOfMass = {0.0f, 0.4212f, 0.05f};
        n.fixedGear = true;
        AircraftDesign d = helicopter("kestren-shoebill", "Kestren Aerospace", "Shoebill", 1940, n);
        d.legs = {
            {"main_leg_L", "main_wheel_", {1.72f, -0.7254f, -0.62f}, 0.36f, 0.16f, 0.4199f, false, true, false},
            {"main_leg_R", "main_wheel_", {-1.72f, -0.7254f, -0.62f}, 0.36f, 0.16f, 0.4199f, false, true, false},
            {"nose_gear", "nose_wheel", {0.0f, -0.8204f, 3.56f}, 0.265f, 0.16f, 0.1603f, true, false, false},
        };
        d.door = "load_bay_door";
        d.doorSill = {-0.58f, 0.21f, 1.59f};
        d.doorOutside = {-1.78f, -1.05f, 1.59f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_observer";
        d.insideLo = {-0.9f, -0.05f, -0.08f};
        d.insideHi = {0.9f, 1.66f, 3.63f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.06f, -7.51f}, {0.15f, 0.64f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.56f, -5.86f}, {0.18f, 0.18f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.51f, -4.21f}, {0.27f, 0.29f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.32f, -2.57f}, {0.73f, 0.8f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.76f, -0.92f}, {5.83f, 1.4f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.85f, 0.72f}, {6.29f, 1.42f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.26f, 2.37f}, {0.94f, 0.91f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.32f, 4.02f}, {0.86f, 0.72f, 0.82f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Orlo Rotorcraft Deathwatch (2004), sized from the Boeing-Sikorsky RAH-66.
    {
        HelicopterNumbers n;
        n.emptyKg = 4218.0f; n.maxKg = 7896.0f; n.powerKw = 2332.0f; n.engines = 2; n.topSpeed = 90.0f; // 324 km/h
        n.turbine = true; n.rpm = 0.0f; n.blades = 5; n.rotors = HelicopterNumbers::Rotors::One;
        n.hub = {0.0f, 2.188f, 0.0f}; n.radius = 6.1f;
        n.length = 13.06f; n.width = 2.96f; n.height = 3.51f; n.centreOfMass = {0.0f, 0.1252f, 0.05f};
        n.fixedGear = false;
        AircraftDesign d = helicopter("orlo-deathwatch", "Orlo Rotorcraft", "Deathwatch", 2004, n);
        d.legs = {
            {"main_gear_L", "main_wheel_", {0.663f, -0.8294f, 0.375f}, 0.256f, 0.16f, 0.4738f, false, true, false},
            {"main_gear_R", "main_wheel_", {-0.663f, -0.8294f, 0.375f}, 0.256f, 0.16f, 0.4738f, false, true, false},
            {"nose_gear", "nose_wheel", {0.0f, -0.9294f, -5.825f}, 0.156f, 0.16f, 0.0524f, true, false, false},
        };
        d.door = "front_canopy_door_L";
        d.doorSill = {0.04f, 0.33f, 1.75f};
        d.doorOutside = {1.24f, -1.05f, 1.75f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_weapons_officer";
        d.insideLo = {-0.5f, 0.18f, 0.52f};
        d.insideHi = {0.5f, 2.04f, 3.32f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.08f, -7.38f}, {1.47f, 1.12f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.41f, -5.76f}, {0.38f, 0.61f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.39f, -4.14f}, {0.68f, 0.64f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.4f, -2.51f}, {0.88f, 0.95f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.49f, -0.89f}, {0.8f, 0.88f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.39f, 0.74f}, {0.74f, 1.07f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.2f, 2.36f}, {0.61f, 0.89f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.05f, 3.99f}, {0.45f, 0.52f, 0.81f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Orlo Rotorcraft Ladybird (2018), sized from the Bell 505.
    {
        HelicopterNumbers n;
        n.emptyKg = 989.0f; n.maxKg = 1669.0f; n.powerKw = 377.0f; n.engines = 1; n.topSpeed = 72.2222f; // 260 km/h
        n.turbine = true; n.rpm = 0.0f; n.blades = 2; n.rotors = HelicopterNumbers::Rotors::One;
        n.hub = {0.0f, 1.915f, 0.0f}; n.radius = 5.65f;
        n.length = 10.69f; n.width = 2.34f; n.height = 2.82f; n.centreOfMass = {0.0f, 0.016f, 0.05f};
        n.fixedGear = true;
        AircraftDesign d = helicopter("orlo-ladybird", "Orlo Rotorcraft", "Ladybird", 2018, n);
        d.legs = {
            {"skid_front_L", "", {1.11f, -0.9908f, 1.7f}, 0.15f, 0.1f, 0.2232f, false, true, true},
            {"skid_front_R", "", {-1.11f, -0.9908f, 1.7f}, 0.15f, 0.1f, 0.2232f, false, true, true},
            {"skid_rear_L", "", {1.11f, -0.9908f, -1.28f}, 0.15f, 0.1f, 0.2768f, false, true, true},
            {"skid_rear_R", "", {-1.11f, -0.9908f, -1.28f}, 0.15f, 0.1f, 0.2768f, false, true, true},
        };
        d.door = "door_front_R";
        d.doorSill = {-0.39f, -0.03f, 1.42f};
        d.doorOutside = {-1.59f, -1.05f, 1.42f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_copilot";
        d.insideLo = {-0.9f, -0.18f, -0.95f};
        d.insideHi = {0.9f, 1.42f, 1.72f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.71f, -6.46f}, {0.13f, 0.77f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.46f, -4.95f}, {1.02f, 0.23f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.5f, -3.44f}, {0.22f, 0.34f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.52f, -1.94f}, {0.53f, 0.87f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.39f, -0.43f}, {0.71f, 1.04f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.19f, 1.08f}, {0.76f, 0.89f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.04f, 2.59f}, {0.72f, 0.71f, 0.75f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Orlo Rotorcraft Stonefly (2003), sized from the Airbus H125 (AS350 B3).
    {
        HelicopterNumbers n;
        n.emptyKg = 1174.0f; n.maxKg = 2250.0f; n.powerKw = 632.0f; n.engines = 1; n.topSpeed = 79.7222f; // 287 km/h
        n.turbine = true; n.rpm = 390.0f; n.blades = 3; n.rotors = HelicopterNumbers::Rotors::One;
        n.hub = {0.0f, 1.745f, 0.0f}; n.radius = 5.35f;
        n.length = 10.96f; n.width = 2.56f; n.height = 2.79f; n.centreOfMass = {0.0f, -0.052f, 0.05f};
        n.fixedGear = true;
        AircraftDesign d = helicopter("orlo-stonefly", "Orlo Rotorcraft", "Stonefly", 2003, n);
        d.legs = {
            {"skid_front_L", "", {1.09f, -0.9908f, 1.69f}, 0.15f, 0.1f, 0.2329f, false, true, true},
            {"skid_front_R", "", {-1.09f, -0.9908f, 1.69f}, 0.15f, 0.1f, 0.2329f, false, true, true},
            {"skid_rear_L", "", {1.09f, -0.9908f, -1.38f}, 0.15f, 0.1f, 0.2671f, false, true, true},
            {"skid_rear_R", "", {-1.09f, -0.9908f, -1.38f}, 0.15f, 0.1f, 0.2671f, false, true, true},
        };
        d.door = "door_front_R";
        d.doorSill = {-0.53f, -0.01f, 1.46f};
        d.doorOutside = {-1.73f, -1.05f, 1.46f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_copilot";
        d.insideLo = {-1.12f, -0.18f, -0.9f};
        d.insideHi = {1.12f, 1.44f, 1.8f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.65f, -6.82f}, {0.15f, 0.85f, 0.77f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.45f, -5.27f}, {1.27f, 0.25f, 0.77f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.49f, -3.73f}, {1.24f, 0.37f, 0.77f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.49f, -2.18f}, {0.65f, 0.81f, 0.77f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.35f, -0.64f}, {0.87f, 1.01f, 0.77f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.23f, 0.91f}, {0.89f, 0.93f, 0.77f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.04f, 2.46f}, {0.85f, 0.7f, 0.77f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Orlo Rotorcraft Midge (2004), sized from the Composite-FX Mosquito.
    {
        HelicopterNumbers n;
        n.emptyKg = 135.0f; n.maxKg = 277.0f; n.powerKw = 48.0f; n.engines = 1; n.topSpeed = 36.1111f; // 130 km/h
        n.turbine = false; n.rpm = 0.0f; n.blades = 2; n.rotors = HelicopterNumbers::Rotors::One;
        n.hub = {0.0f, 0.84f, 0.0f}; n.radius = 2.98f;
        n.length = 5.07f; n.width = 1.66f; n.height = 1.63f; n.centreOfMass = {0.0f, -0.414f, 0.05f};
        n.fixedGear = true;
        AircraftDesign d = helicopter("orlo-midge", "Orlo Rotorcraft", "Midge", 2004, n);
        d.legs = {
            {"skid_front_L", "", {0.77f, -0.9908f, 0.74f}, 0.15f, 0.1f, 0.2125f, false, true, true},
            {"skid_front_R", "", {-0.77f, -0.9908f, 0.74f}, 0.15f, 0.1f, 0.2125f, false, true, true},
            {"skid_rear_L", "", {0.77f, -0.9908f, -0.46f}, 0.15f, 0.1f, 0.2875f, false, true, true},
            {"skid_rear_R", "", {-0.77f, -0.9908f, -0.46f}, 0.15f, 0.1f, 0.2875f, false, true, true},
        };
        d.door = "door_L";
        d.doorSill = {-0.01f, -0.35f, 0.44f};
        d.doorOutside = {1.19f, -1.05f, 0.44f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_pilot";
        d.insideLo = {-0.5f, -0.5f, -0.26f};
        d.insideHi = {0.5f, 1.1f, 1.14f};
        d.hull = {
            {H::Kind::Box, {0.0f, -0.26f, -2.47f}, {0.07f, 0.35f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.27f, -0.84f}, {0.27f, 0.43f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.2f, 0.8f}, {0.37f, 0.5f, 0.82f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Orlo Rotorcraft Goliath Beetle (2009), sized from the Mil Mi-28.
    {
        HelicopterNumbers n;
        n.emptyKg = 8590.0f; n.maxKg = 11500.0f; n.powerKw = 3272.0f; n.engines = 2; n.topSpeed = 88.8889f; // 320 km/h
        n.turbine = true; n.rpm = 0.0f; n.blades = 5; n.rotors = HelicopterNumbers::Rotors::One;
        n.hub = {0.0f, 2.898f, 0.0f}; n.radius = 8.62f;
        n.length = 16.81f; n.width = 5.02f; n.height = 5.18f; n.centreOfMass = {0.0f, 0.4092f, 0.05f};
        n.fixedGear = true;
        AircraftDesign d = helicopter("orlo-goliath-beetle", "Orlo Rotorcraft", "Goliath Beetle", 2009, n);
        d.legs = {
            {"main_leg_L", "main_wheel_", {1.13f, -0.7204f, 0.952f}, 0.365f, 0.16f, 0.4561f, false, true, false},
            {"main_leg_R", "main_wheel_", {-1.13f, -0.7204f, 0.952f}, 0.365f, 0.16f, 0.4561f, false, true, false},
            {"tail_gear", "tail_wheel", {0.0f, -0.8474f, -9.316f}, 0.238f, 0.16f, 0.0878f, true, false, false},
        };
        d.door = "rear_door";
        d.doorSill = {-0.34f, 0.87f, 1.78f};
        d.doorOutside = {-1.54f, -1.05f, 1.78f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_gunner";
        d.insideLo = {-0.5f, 0.2f, 0.74f};
        d.insideHi = {0.5f, 2.32f, 3.72f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.58f, -10.25f}, {1.21f, 1.06f, 0.83f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.49f, -8.59f}, {0.27f, 0.65f, 0.83f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.83f, -6.92f}, {0.35f, 0.54f, 0.83f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.68f, -5.26f}, {0.44f, 0.67f, 0.83f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.91f, -3.6f}, {1.34f, 0.86f, 0.83f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.92f, -1.94f}, {2.17f, 0.96f, 0.83f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.07f, -0.27f}, {2.29f, 1.17f, 0.83f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.56f, 1.39f}, {0.97f, 1.25f, 0.83f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.52f, 3.05f}, {0.63f, 0.93f, 0.83f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.16f, 4.72f}, {0.66f, 0.69f, 0.83f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Orlo Rotorcraft Katydid (1995), sized from the Bell 206L-4 LongRanger.
    {
        HelicopterNumbers n;
        n.emptyKg = 1057.0f; n.maxKg = 2018.0f; n.powerKw = 541.0f; n.engines = 1; n.topSpeed = 66.6667f; // 240 km/h
        n.turbine = true; n.rpm = 0.0f; n.blades = 2; n.rotors = HelicopterNumbers::Rotors::One;
        n.hub = {0.0f, 1.88f, 0.0f}; n.radius = 5.65f;
        n.length = 10.72f; n.width = 2.38f; n.height = 2.79f; n.centreOfMass = {0.0f, 0.002f, 0.05f};
        n.fixedGear = true;
        AircraftDesign d = helicopter("orlo-katydid", "Orlo Rotorcraft", "Katydid", 1995, n);
        d.legs = {
            {"skid_front_L", "", {1.13f, -0.9908f, 1.7f}, 0.15f, 0.1f, 0.2406f, false, true, true},
            {"skid_front_R", "", {-1.13f, -0.9908f, 1.7f}, 0.15f, 0.1f, 0.2406f, false, true, true},
            {"skid_rear_L", "", {1.13f, -0.9908f, -1.48f}, 0.15f, 0.1f, 0.2594f, false, true, true},
            {"skid_rear_R", "", {-1.13f, -0.9908f, -1.48f}, 0.15f, 0.1f, 0.2594f, false, true, true},
        };
        d.door = "door_front_R";
        d.doorSill = {-0.31f, -0.08f, 1.41f};
        d.doorOutside = {-1.51f, -1.05f, 1.41f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_copilot";
        d.insideLo = {-0.91f, -0.24f, -1.16f};
        d.insideHi = {0.91f, 1.37f, 1.82f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.57f, -6.47f}, {0.12f, 0.71f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.44f, -4.96f}, {1.0f, 0.23f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.46f, -3.46f}, {0.23f, 0.35f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.48f, -1.96f}, {0.59f, 1.01f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.33f, -0.46f}, {0.66f, 1.03f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.16f, 1.05f}, {0.66f, 0.86f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.06f, 2.55f}, {0.64f, 0.63f, 0.75f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Orlo Rotorcraft Cranefly (1968), sized from the Sikorsky S-64 Skycrane.
    {
        HelicopterNumbers n;
        n.emptyKg = 8724.0f; n.maxKg = 19051.0f; n.powerKw = 6800.0f; n.engines = 2; n.topSpeed = 56.3889f; // 203 km/h
        n.turbine = true; n.rpm = 0.0f; n.blades = 6; n.rotors = HelicopterNumbers::Rotors::One;
        n.hub = {0.0f, 4.173f, 0.0f}; n.radius = 10.99f;
        n.length = 21.87f; n.width = 3.41f; n.height = 5.73f; n.centreOfMass = {0.0f, 0.9192f, 0.05f};
        n.fixedGear = true;
        AircraftDesign d = helicopter("orlo-cranefly", "Orlo Rotorcraft", "Cranefly", 1968, n);
        d.legs = {
            {"main_leg_L", "main_wheel_", {3.01f, -0.5974f, -1.738f}, 0.488f, 0.16f, 0.3787f, false, true, false},
            {"main_leg_R", "main_wheel_", {-3.01f, -0.5974f, -1.738f}, 0.488f, 0.16f, 0.3787f, false, true, false},
            {"nose_gear", "nose_wheel", {0.0f, -0.7554f, 5.632f}, 0.33f, 0.16f, 0.2426f, true, false, false},
        };
        d.door = "cab_door";
        d.doorSill = {0.76f, 0.91f, 4.53f};
        d.doorOutside = {1.96f, -1.05f, 4.53f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_observer";
        d.insideLo = {-1.2f, 0.65f, 3.92f};
        d.insideHi = {0.96f, 2.36f, 6.1f};
        d.hull = {
            {H::Kind::Box, {0.0f, 3.07f, -13.28f}, {1.82f, 1.34f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 2.03f, -11.64f}, {0.28f, 0.44f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.97f, -10.0f}, {0.33f, 0.48f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.94f, -8.37f}, {0.4f, 0.53f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 2.01f, -6.73f}, {0.47f, 0.58f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.92f, -5.09f}, {0.54f, 0.66f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.96f, -3.46f}, {0.6f, 0.73f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 2.29f, -1.82f}, {0.73f, 0.81f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.68f, -0.18f}, {1.2f, 1.68f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.77f, 1.46f}, {1.22f, 1.55f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.69f, 3.09f}, {1.14f, 1.67f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.61f, 4.73f}, {1.07f, 1.84f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.83f, 6.37f}, {0.98f, 1.1f, 0.82f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Orlo Rotorcraft Hawkmoth (2006), sized from the Eurocopter EC155.
    {
        HelicopterNumbers n;
        n.emptyKg = 2618.0f; n.maxKg = 4920.0f; n.powerKw = 1394.0f; n.engines = 2; n.topSpeed = 90.0f; // 324 km/h
        n.turbine = true; n.rpm = 0.0f; n.blades = 5; n.rotors = HelicopterNumbers::Rotors::One;
        n.hub = {0.0f, 2.362f, 0.0f}; n.radius = 6.31f;
        n.length = 12.78f; n.width = 3.44f; n.height = 3.64f; n.centreOfMass = {0.0f, 0.1948f, 0.05f};
        n.fixedGear = false;
        AircraftDesign d = helicopter("orlo-hawkmoth", "Orlo Rotorcraft", "Hawkmoth", 2006, n);
        d.legs = {
            {"main_gear_L", "main_wheel_", {0.8f, -0.8294f, -0.875f}, 0.256f, 0.16f, 0.3899f, false, true, false},
            {"main_gear_R", "main_wheel_", {-0.8f, -0.8294f, -0.875f}, 0.256f, 0.16f, 0.3899f, false, true, false},
            {"nose_gear", "nose_wheel", {0.0f, -0.9164f, 3.325f}, 0.169f, 0.16f, 0.2202f, true, false, false},
        };
        d.door = "door_front_R";
        d.doorSill = {-0.65f, 0.13f, 1.69f};
        d.doorOutside = {-1.85f, -1.05f, 1.69f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_lounge_facing_back";
        d.insideLo = {-1.02f, -0.05f, -1.68f};
        d.insideHi = {1.02f, 1.58f, 2.42f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.04f, -7.14f}, {0.23f, 1.31f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.55f, -5.56f}, {1.7f, 0.4f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.46f, -3.99f}, {0.43f, 0.58f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.61f, -2.42f}, {0.9f, 1.02f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.62f, -0.85f}, {1.0f, 1.04f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.57f, 0.72f}, {1.0f, 1.25f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.19f, 2.29f}, {0.97f, 0.89f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.03f, 3.87f}, {0.82f, 0.64f, 0.79f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Orlo Rotorcraft June Bug (1967), sized from the Bell UH-1H.
    {
        HelicopterNumbers n;
        n.emptyKg = 2363.0f; n.maxKg = 4309.0f; n.powerKw = 820.0f; n.engines = 1; n.topSpeed = 56.6667f; // 204 km/h
        n.turbine = true; n.rpm = 324.0f; n.blades = 2; n.rotors = HelicopterNumbers::Rotors::One;
        n.hub = {0.0f, 2.507f, 0.0f}; n.radius = 7.33f;
        n.length = 13.3f; n.width = 3.06f; n.height = 3.37f; n.centreOfMass = {0.0f, 0.2528f, 0.05f};
        n.fixedGear = true;
        AircraftDesign d = helicopter("orlo-june-bug", "Orlo Rotorcraft", "June Bug", 1967, n);
        d.legs = {
            {"skid_front_L", "", {1.46f, -0.9908f, 2.18f}, 0.15f, 0.1f, 0.2122f, false, true, true},
            {"skid_front_R", "", {-1.46f, -0.9908f, 2.18f}, 0.15f, 0.1f, 0.2122f, false, true, true},
            {"skid_rear_L", "", {1.46f, -0.9908f, -1.52f}, 0.15f, 0.1f, 0.2878f, false, true, true},
            {"skid_rear_R", "", {-1.46f, -0.9908f, -1.52f}, 0.15f, 0.1f, 0.2878f, false, true, true},
        };
        d.door = "door_front_R";
        d.doorSill = {-0.75f, 0.07f, 1.88f};
        d.doorOutside = {-1.95f, -1.05f, 1.88f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_troop_facing_back";
        d.insideLo = {-1.17f, -0.14f, -1.65f};
        d.insideHi = {1.17f, 1.52f, 2.25f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.3f, -8.17f}, {0.17f, 0.78f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.71f, -6.56f}, {0.26f, 0.31f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.67f, -4.94f}, {0.33f, 0.39f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.87f, -3.33f}, {0.63f, 0.87f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.53f, -1.71f}, {1.18f, 1.23f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.63f, -0.1f}, {1.08f, 1.26f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.27f, 1.52f}, {1.22f, 0.96f, 0.81f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.03f, 3.13f}, {1.01f, 0.73f, 0.81f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Orlo Rotorcraft Luna Moth (2021), sized from the Airbus H160.
    {
        HelicopterNumbers n;
        n.emptyKg = 4050.0f; n.maxKg = 6050.0f; n.powerKw = 1910.0f; n.engines = 2; n.topSpeed = 83.3333f; // 300 km/h
        n.turbine = true; n.rpm = 0.0f; n.blades = 5; n.rotors = HelicopterNumbers::Rotors::One;
        n.hub = {0.0f, 2.793f, 0.0f}; n.radius = 6.74f;
        n.length = 12.71f; n.width = 3.58f; n.height = 4.06f; n.centreOfMass = {0.0f, 0.3672f, 0.05f};
        n.fixedGear = false;
        AircraftDesign d = helicopter("orlo-luna-moth", "Orlo Rotorcraft", "Luna Moth", 2021, n);
        d.legs = {
            {"main_gear_L", "main_wheel_", {0.78f, -0.8194f, -1.352f}, 0.266f, 0.16f, 0.3585f, false, true, false},
            {"main_gear_R", "main_wheel_", {-0.78f, -0.8194f, -1.352f}, 0.266f, 0.16f, 0.3585f, false, true, false},
            {"nose_gear", "nose_wheel", {0.0f, -0.9094f, 3.601f}, 0.175f, 0.16f, 0.2831f, true, false, false},
        };
        d.door = "door_front_R";
        d.doorSill = {-0.65f, 0.15f, 1.88f};
        d.doorOutside = {-1.85f, -1.05f, 1.88f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_copilot";
        d.insideLo = {-0.96f, -0.05f, -1.4f};
        d.insideHi = {1.18f, 1.6f, 2.65f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.42f, -6.63f}, {0.21f, 1.33f, 0.77f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.85f, -5.08f}, {1.77f, 0.55f, 0.77f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.77f, -3.53f}, {0.6f, 0.82f, 0.77f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.61f, -1.99f}, {0.97f, 1.13f, 0.77f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.68f, -0.44f}, {0.99f, 1.15f, 0.77f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.38f, 1.11f}, {0.97f, 1.04f, 0.77f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.24f, 2.66f}, {0.98f, 0.94f, 0.77f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.11f, 4.21f}, {0.84f, 0.69f, 0.77f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Wryneck (1942), sized from the Flettner Fl 282.
    {
        HelicopterNumbers n;
        n.emptyKg = 760.0f; n.maxKg = 1000.0f; n.powerKw = 119.0f; n.engines = 1; n.topSpeed = 41.6667f; // 150 km/h
        n.turbine = false; n.rpm = 0.0f; n.blades = 2; n.rotors = HelicopterNumbers::Rotors::Meshing;
        n.hub = {0.0f, 0.985f, 0.176f}; n.radius = 5.88f;
        n.length = 6.6f; n.width = 2.0f; n.height = 2.15f; n.centreOfMass = {0.0f, -0.356f, 0.05f};
        n.fixedGear = true;
        AircraftDesign d = helicopter("kestren-wryneck", "Kestren Aerospace", "Wryneck", 1942, n);
        d.legs = {
            {"main_leg_L", "main_wheel_", {0.95f, -0.8354f, -0.52f}, 0.25f, 0.16f, 0.3822f, false, true, false},
            {"main_leg_R", "main_wheel_", {-0.95f, -0.8354f, -0.52f}, 0.25f, 0.16f, 0.3822f, false, true, false},
            {"nose_gear", "nose_wheel", {0.0f, -0.8954f, 1.9f}, 0.19f, 0.16f, 0.2355f, true, false, false},
        };
        d.door = "";
        d.doorSill = {0.2f, 0.02f, 1.02f};
        d.doorOutside = {1.4f, -1.05f, 1.02f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_observer";
        d.insideLo = {-0.5f, -0.13f, -2.63f};
        d.insideHi = {0.5f, 1.6f, 1.72f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.11f, -3.38f}, {0.3f, 0.73f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.15f, -1.73f}, {0.48f, 0.55f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.04f, -0.09f}, {0.5f, 0.66f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.21f, 1.56f}, {0.36f, 0.39f, 0.82f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Dipper (1943), sized from the Sikorsky R-4.
    {
        HelicopterNumbers n;
        n.emptyKg = 912.0f; n.maxKg = 1152.0f; n.powerKw = 138.0f; n.engines = 1; n.topSpeed = 33.6111f; // 121 km/h
        n.turbine = false; n.rpm = 0.0f; n.blades = 3; n.rotors = HelicopterNumbers::Rotors::One;
        n.hub = {0.0f, 2.02f, 0.0f}; n.radius = 6.01f;
        n.length = 10.82f; n.width = 3.1f; n.height = 2.94f; n.centreOfMass = {0.0f, 0.058f, 0.05f};
        n.fixedGear = true;
        AircraftDesign d = helicopter("kestren-dipper", "Kestren Aerospace", "Dipper", 1943, n);
        d.legs = {
            {"main_leg_L", "main_wheel_", {1.5f, -0.7854f, 0.4f}, 0.3f, 0.16f, 0.4593f, false, true, false},
            {"main_leg_R", "main_wheel_", {-1.5f, -0.7854f, 0.4f}, 0.3f, 0.16f, 0.4593f, false, true, false},
            {"tail_gear", "tail_wheel", {0.0f, -0.9304f, -3.9f}, 0.155f, 0.16f, 0.0814f, true, false, false},
        };
        d.door = "door_R";
        d.doorSill = {-0.35f, 0.05f, 1.03f};
        d.doorOutside = {-1.55f, -1.05f, 1.03f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_student";
        d.insideLo = {-0.83f, -0.1f, 0.12f};
        d.insideHi = {0.83f, 1.5f, 1.52f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.49f, -6.66f}, {0.14f, 0.43f, 0.83f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.31f, -5.0f}, {0.23f, 0.3f, 0.83f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, -0.08f, -3.33f}, {0.34f, 0.61f, 0.83f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.1f, -1.66f}, {0.49f, 0.53f, 0.83f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.3f, 0.01f}, {0.77f, 1.0f, 0.83f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.08f, 1.68f}, {0.67f, 0.68f, 0.83f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Kestren Aerospace Phalarope (1946), sized from the Sikorsky S-51.
    {
        HelicopterNumbers n;
        n.emptyKg = 1715.0f; n.maxKg = 2189.0f; n.powerKw = 335.0f; n.engines = 1; n.topSpeed = 47.5f; // 171 km/h
        n.turbine = false; n.rpm = 0.0f; n.blades = 3; n.rotors = HelicopterNumbers::Rotors::One;
        n.hub = {0.0f, 2.3f, 0.0f}; n.radius = 7.32f;
        n.length = 13.43f; n.width = 3.78f; n.height = 3.19f; n.centreOfMass = {0.0f, 0.17f, 0.05f};
        n.fixedGear = true;
        AircraftDesign d = helicopter("kestren-phalarope", "Kestren Aerospace", "Phalarope", 1946, n);
        d.legs = {
            {"main_leg_L", "main_wheel_", {1.83f, -0.7454f, -0.38f}, 0.34f, 0.16f, 0.4368f, false, true, false},
            {"main_leg_R", "main_wheel_", {-1.83f, -0.7454f, -0.38f}, 0.34f, 0.16f, 0.4368f, false, true, false},
            {"nose_gear", "nose_wheel", {0.0f, -0.8604f, 3.02f}, 0.225f, 0.16f, 0.1265f, true, false, false},
        };
        d.door = "cabin_door_L";
        d.doorSill = {0.39f, 0.13f, 1.66f};
        d.doorOutside = {1.59f, -1.05f, 1.66f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_bench_left";
        d.insideLo = {-0.93f, -0.08f, 0.35f};
        d.insideHi = {0.93f, 1.58f, 2.9f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.58f, -8.04f}, {0.15f, 0.45f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.58f, -6.45f}, {0.19f, 0.25f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.45f, -4.87f}, {0.23f, 0.28f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.41f, -3.29f}, {0.29f, 0.33f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.32f, -1.71f}, {0.55f, 0.67f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.41f, -0.13f}, {0.77f, 1.02f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.14f, 1.46f}, {0.74f, 0.82f, 0.79f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.19f, 3.04f}, {0.68f, 0.68f, 0.79f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Orlo Rotorcraft Bumblebee (1952), sized from the Sikorsky H-19.
    {
        HelicopterNumbers n;
        n.emptyKg = 2173.0f; n.maxKg = 3271.0f; n.powerKw = 450.0f; n.engines = 1; n.topSpeed = 45.2778f; // 163 km/h
        n.turbine = false; n.rpm = 0.0f; n.blades = 3; n.rotors = HelicopterNumbers::Rotors::One;
        n.hub = {0.0f, 2.78f, 0.0f}; n.radius = 8.09f;
        n.length = 12.2f; n.width = 3.47f; n.height = 3.68f; n.centreOfMass = {0.0f, 0.362f, 0.05f};
        n.fixedGear = true;
        AircraftDesign d = helicopter("orlo-bumblebee", "Orlo Rotorcraft", "Bumblebee", 1952, n);
        d.legs = {
            {"main_leg_L", "main_wheel_", {1.675f, -0.7554f, -1.9f}, 0.33f, 0.16f, 0.2246f, false, true, false},
            {"main_leg_R", "main_wheel_", {-1.675f, -0.7554f, -1.9f}, 0.33f, 0.16f, 0.2246f, false, true, false},
            {"front_gear_L", "front_wheel_", {0.66f, -0.8604f, 1.64f}, 0.225f, 0.16f, 0.2754f, true, false, false},
            {"front_gear_R", "front_wheel_", {-0.66f, -0.8604f, 1.64f}, 0.225f, 0.16f, 0.2754f, true, false, false},
        };
        d.door = "cabin_door_R";
        d.doorsWith = {"cockpit_window_R"};
        d.doorSill = {-0.55f, 1.25f, -0.13f};
        d.doorOutside = {-1.75f, -1.05f, -0.13f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_copilot";
        d.insideLo = {-0.92f, -0.18f, -2.5f};
        d.insideHi = {1.06f, 2.7f, 1.8f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.98f, -8.44f}, {0.32f, 0.5f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.76f, -6.93f}, {1.3f, 0.56f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.91f, -5.42f}, {0.29f, 0.35f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.85f, -3.92f}, {0.39f, 0.47f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.48f, -2.41f}, {1.21f, 1.18f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.59f, -0.9f}, {0.9f, 1.29f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.81f, 0.61f}, {0.9f, 1.44f, 0.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.53f, 2.12f}, {0.88f, 1.18f, 0.75f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Orlo Rotorcraft Carpenter Bee (1954), sized from the Sikorsky H-34.
    {
        HelicopterNumbers n;
        n.emptyKg = 3468.0f; n.maxKg = 6033.0f; n.powerKw = 1137.0f; n.engines = 1; n.topSpeed = 54.4444f; // 196 km/h
        n.turbine = false; n.rpm = 0.0f; n.blades = 4; n.rotors = HelicopterNumbers::Rotors::One;
        n.hub = {0.0f, 3.01f, 0.0f}; n.radius = 8.54f;
        n.length = 11.56f; n.width = 3.82f; n.height = 3.9f; n.centreOfMass = {0.0f, 0.454f, 0.05f};
        n.fixedGear = true;
        AircraftDesign d = helicopter("orlo-carpenter-bee", "Orlo Rotorcraft", "Carpenter Bee", 1954, n);
        d.legs = {
            {"main_leg_L", "main_wheel_", {1.83f, -0.6654f, 1.35f}, 0.42f, 0.16f, 0.4251f, false, true, false},
            {"main_leg_R", "main_wheel_", {-1.83f, -0.6654f, 1.35f}, 0.42f, 0.16f, 0.4251f, false, true, false},
            {"tail_gear", "tail_wheel", {0.0f, -0.8554f, -7.33f}, 0.23f, 0.16f, 0.1498f, true, false, false},
        };
        d.door = "cabin_door_R";
        d.doorsWith = {"cockpit_window_R"};
        d.doorSill = {-0.57f, 1.35f, -0.2f};
        d.doorOutside = {-1.77f, -1.05f, -0.2f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_copilot";
        d.insideLo = {-0.92f, -0.16f, -3.2f};
        d.insideHi = {1.08f, 2.8f, 2.6f};
        d.hull = {
            {H::Kind::Box, {0.0f, 0.29f, -6.96f}, {0.4f, 0.9f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.52f, -5.32f}, {0.57f, 0.86f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.6f, -3.68f}, {0.81f, 1.15f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.62f, -2.04f}, {0.91f, 1.25f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.93f, -0.4f}, {0.92f, 1.6f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.67f, 1.24f}, {1.57f, 1.37f, 0.82f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.67f, 2.88f}, {0.91f, 1.27f, 0.82f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    // Orlo Rotorcraft Titan Beetle (1955), sized from the Sikorsky CH-37.
    {
        HelicopterNumbers n;
        n.emptyKg = 9449.0f; n.maxKg = 14061.0f; n.powerKw = 3200.0f; n.engines = 2; n.topSpeed = 58.0556f; // 209 km/h
        n.turbine = false; n.rpm = 0.0f; n.blades = 5; n.rotors = HelicopterNumbers::Rotors::One;
        n.hub = {0.0f, 4.03f, 0.0f}; n.radius = 10.98f;
        n.length = 16.57f; n.width = 7.4f; n.height = 4.72f; n.centreOfMass = {0.0f, 0.862f, 0.05f};
        n.fixedGear = false;
        AircraftDesign d = helicopter("orlo-titan-beetle", "Orlo Rotorcraft", "Titan Beetle", 1955, n);
        d.legs = {
            {"main_leg_L", "main_wheel_", {2.75f, -0.6454f, 0.3f}, 0.44f, 0.16f, 0.4855f, false, true, false},
            {"main_leg_R", "main_wheel_", {-2.75f, -0.6454f, 0.3f}, 0.44f, 0.16f, 0.4855f, false, true, false},
            {"tail_gear", "tail_wheel", {0.0f, -0.7854f, -8.3f}, 0.3f, 0.16f, 0.0291f, true, false, false},
        };
        d.door = "cabin_door_R";
        d.doorsWith = {"cockpit_window_R"};
        d.doorSill = {-0.84f, 1.85f, 3.07f};
        d.doorOutside = {-2.04f, -1.05f, 3.07f};
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_copilot";
        d.insideLo = {-0.96f, -0.14f, -1.3f};
        d.insideHi = {1.3f, 3.3f, 4.52f};
        d.hull = {
            {H::Kind::Box, {0.0f, 1.88f, -10.09f}, {0.41f, 1.01f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.86f, -8.49f}, {0.55f, 1.36f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.23f, -6.89f}, {0.7f, 0.99f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.41f, -5.29f}, {0.91f, 1.39f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.0f, -3.69f}, {2.79f, 1.48f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.03f, -2.09f}, {3.28f, 1.54f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 1.4f, -0.5f}, {3.52f, 1.83f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.93f, 1.1f}, {3.37f, 1.1f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.96f, 2.7f}, {3.12f, 1.6f, 0.8f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 0.94f, 4.3f}, {1.16f, 1.6f, 0.8f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
}

} // namespace sandbox::aircraft
