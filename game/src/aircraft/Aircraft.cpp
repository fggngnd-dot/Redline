#include "aircraft/Aircraft.h"
#include "aircraft/Airship.h"
#include "aircraft/Helicopters.h"
#include "aircraft/Planes.h"
#include "aircraft/Rotorcraft.h"
#include "Island.h"

#include <redline/Log.h>

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/GroupFilterTable.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/TaperedCapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::aircraft {

using redline::physics::toGlm;
using redline::physics::toJolt;
namespace Layers = redline::physics::Layers;

namespace {

constexpr float kG = 9.81f;
constexpr float kStaticSquash = 0.22f; // m each leg sinks under its share of the weight at rest

std::vector<AircraftDesign> makeCatalogue()
{
    std::vector<AircraftDesign> c;
    {
        AircraftDesign d;
        d.slug = "kestren-solstice";
        d.name = "Kestren Aerospace Solstice";
        d.maker = "Kestren Aerospace";
        d.model = "Solstice";
        d.kind = AircraftKind::Airliner;
        d.year = 1989;
        d.flight = &solsticeFlight();
        // The 747's gear: a two-wheel nose leg, two four-wheel wing gear bogies and two four-wheel body gear
        // bogies (93% of the weight on the mains). Axles from the pack's pieces (bogie centres).
        d.legs = {
            {"nose_gear", "nose_wheels", {0.0f, -4.63f, 27.43f}, 0.62f, 0.45f, 0.07f, true, false},
            {"wing_gear_L", "wing_gear_", {5.50f, -4.63f, 5.03f}, 0.62f, 0.50f, 0.2325f, false, true},
            {"wing_gear_R", "wing_gear_", {-5.50f, -4.63f, 5.03f}, 0.62f, 0.50f, 0.2325f, false, true},
            {"body_gear_L", "body_gear_", {1.92f, -4.63f, 0.13f}, 0.62f, 0.50f, 0.2325f, false, true},
            {"body_gear_R", "body_gear_", {-1.92f, -4.63f, 0.13f}, 0.62f, 0.50f, 0.2325f, false, true},
        };
        d.doorSill = {2.35f, -0.445f, 28.18f};
        d.doorFace = 3.2f;   // the skin at door L1
        d.doorHeight = 1.93f;
        d.doorOutside = {3.95f, -0.445f, 28.18f};
        d.doorWidth = 1.1f;
        c.push_back(std::move(d));
    }
    {
        AircraftDesign d;
        d.slug = "kestren-zephyrine";
        d.name = "Kestren Aerospace Zephyrine";
        d.maker = "Kestren Aerospace";
        d.model = "Zephyrine";
        d.kind = AircraftKind::Jet;
        d.year = 1998;
        d.flight = &zephyrineFlight();
        // The Learjet 45's gear: a single steerable nosewheel and two-wheel trailing-link main legs (92% of the
        // weight on the mains). Axles from the pack's pieces.
        d.legs = {
            {"nose_gear", "nose_wheel", {0.0f, -1.475f, 6.18f}, 0.22f, 0.24f, 0.08f, true, false},
            {"main_gear_L", "main_wheels_", {1.425f, -1.425f, -1.5f}, 0.27f, 0.30f, 0.46f, false, true},
            {"main_gear_R", "main_wheels_", {-1.425f, -1.425f, -1.5f}, 0.27f, 0.30f, 0.46f, false, true},
        };
        // The two-part door at the front left: the upper half swings up, the lower one down onto the ground
        // with its own three steps.
        d.door = "door_lower";
        d.airstairs = false;
        d.doorSill = {0.45f, -0.6f, 3.84f};
        d.doorOutside = {1.9f, -1.6f, 3.84f};
        d.doorWidth = 0.6f;
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_copilot";
        // Its cabin is 1.5 m high inside (you stoop in a Learjet): sat in, not walked through.
        d.insideLo = {-0.78f, -0.95f, -2.6f};
        d.insideHi = {0.78f, 0.95f, 6.3f};
        using H = AircraftDesign::HullPart;
        d.hull = {
            {H::Kind::Capsule, {0.0f, 0.0f, -4.9f}, {0.0f, -0.05f, 7.45f}, 0.9f, 0.9f, 0.0f},  // the barrel and nose
            {H::Kind::Capsule, {0.0f, 0.05f, -4.9f}, {0.0f, 0.55f, -8.75f}, 0.85f, 0.28f, 0.0f}, // the tail cone, swept up
            {H::Kind::Box, {4.25f, -0.62f, -1.25f}, {3.4f, 0.14f, 0.85f}, 0.0f, 0.0f, 0.227f},   // wings: 13 deg of sweep
            {H::Kind::Box, {-4.25f, -0.62f, -1.25f}, {3.4f, 0.14f, 0.85f}, 0.0f, 0.0f, -0.227f},
            {H::Kind::Box, {0.0f, 1.55f, -7.8f}, {0.12f, 0.95f, 0.85f}, 0.0f, 0.0f, 0.0f},      // the fin
            {H::Kind::Box, {0.0f, 2.47f, -8.35f}, {2.6f, 0.08f, 0.6f}, 0.0f, 0.0f, 0.0f},       // the T-tail
            {H::Kind::Box, {1.43f, 0.46f, -4.45f}, {0.5f, 0.5f, 0.8f}, 0.0f, 0.0f, 0.0f},       // the engines
            {H::Kind::Box, {-1.43f, 0.46f, -4.45f}, {0.5f, 0.5f, 0.8f}, 0.0f, 0.0f, 0.0f},
        };
        c.push_back(std::move(d));
    }
    {
        AircraftDesign d;
        d.slug = "orlo-lacewing";
        d.name = "Orlo Rotorcraft Lacewing";
        d.maker = "Orlo Rotorcraft";
        d.model = "Lacewing";
        d.kind = AircraftKind::Helicopter;
        d.year = 2005;
        d.flight = &lacewingFlight();
        // The AW109's folding wheels: a castering nosewheel and two main legs, on short shock struts.
        d.legs = {
            {"nose_gear", "nose_wheel", {0.0f, -1.235f, 2.75f}, 0.19f, 0.16f, 0.25f, true, false},
            {"main_gear_L", "main_wheel_", {1.0f, -1.21f, -0.79f}, 0.19f, 0.16f, 0.375f, false, true},
            {"main_gear_R", "main_wheel_", {-1.0f, -1.21f, -0.79f}, 0.19f, 0.16f, 0.375f, false, true},
        };
        // In by the cockpit door at the front left (the cabin's sliding doors open with it).
        d.door = "door_front_L";
        d.airstairs = false;
        d.doorSill = {0.6f, -0.55f, 2.3f};
        d.doorOutside = {1.6f, -1.2f, 2.2f};
        d.doorWidth = 0.9f;
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_copilot";
        d.insideLo = {-0.8f, -0.75f, -1.2f};
        d.insideHi = {0.8f, 1.0f, 3.2f};
        using H = AircraftDesign::HullPart;
        d.hull = {
            {H::Kind::Capsule, {0.0f, -0.05f, -1.2f}, {0.0f, -0.15f, 2.6f}, 0.78f, 0.62f, 0.0f}, // the cabin and nose
            {H::Kind::Capsule, {0.0f, 0.35f, -1.6f}, {0.0f, 0.45f, -6.7f}, 0.5f, 0.15f, 0.0f},   // the tail boom
            {H::Kind::Box, {0.0f, 0.75f, -6.55f}, {0.07f, 0.65f, 0.45f}, 0.0f, 0.0f, 0.0f},     // the fin
            {H::Kind::Box, {0.0f, 1.15f, -0.4f}, {0.55f, 0.5f, 1.0f}, 0.0f, 0.0f, 0.0f},        // engines and mast
        };
        c.push_back(std::move(d));
    }
    {
        AircraftDesign d;
        d.slug = "vvslov-whinchat";
        d.name = "Vvslov Aircraft Whinchat";
        d.maker = "Vvslov Aircraft";
        d.model = "Whinchat";
        d.kind = AircraftKind::LightPlane;
        d.year = 1998;
        d.flight = &whinchatFlight();
        // A fixed tricycle: the steerable nose leg and two spring-steel main legs.
        d.legs = {
            {"nose_gear", "nose_wheel", {0.0f, -1.071f, 1.436f}, 0.19f, 0.3f, 0.15f, true, false},
            {"main_leg_L", "main_wheel_", {1.2765f, -1.029f, -0.215f}, 0.222f, 0.3f, 0.425f, false, true},
            {"main_leg_R", "main_wheel_", {-1.2765f, -1.029f, -0.215f}, 0.222f, 0.3f, 0.425f, false, true},
        };
        // In by the left door, under the wing, straight into the left seat.
        d.door = "door_L";
        d.airstairs = false;
        d.doorSill = {0.35f, -0.35f, 0.2f};
        d.doorOutside = {1.25f, -1.25f, 0.3f};
        d.doorWidth = 0.9f;
        d.captainSeat = "seat_1";
        d.firstOfficerSeat = "seat_2";
        d.insideLo = {-0.55f, -0.6f, -1.4f};
        d.insideHi = {0.55f, 0.75f, 0.6f};
        using H = AircraftDesign::HullPart;
        d.hull = {
            {H::Kind::Capsule, {0.0f, -0.05f, 1.9f}, {0.0f, 0.0f, -1.4f}, 0.5f, 0.6f, 0.0f},     // the cowl and cabin
            {H::Kind::Capsule, {0.0f, 0.05f, -1.4f}, {0.0f, 0.2f, -5.2f}, 0.55f, 0.14f, 0.0f},   // the tail cone
            {H::Kind::Box, {0.0f, 0.9f, -0.05f}, {5.45f, 0.08f, 0.75f}, 0.0f, 0.0f, 0.0f},      // the wing
            {H::Kind::Box, {0.0f, 0.24f, -5.0f}, {1.72f, 0.05f, 0.5f}, 0.0f, 0.0f, 0.0f},       // the tailplane
            {H::Kind::Box, {0.0f, 0.85f, -5.15f}, {0.05f, 0.65f, 0.5f}, 0.0f, 0.0f, 0.0f},      // the fin
        };
        c.push_back(std::move(d));
    }
    {
        AircraftDesign d;
        d.slug = "vvslov-goldcrest";
        d.name = "Vvslov Aircraft Goldcrest";
        d.maker = "Vvslov Aircraft";
        d.model = "Goldcrest";
        d.kind = AircraftKind::LightPlane;
        d.year = 2004;
        d.flight = &goldcrestFlight();
        // A taildragger: two main wheels on one springy composite arch, and a steerable tail wheel.
        d.legs = {
            {"main_wheel_L", "main_wheel_", {0.9f, -1.11f, 1.05f}, 0.18f, 0.3f, 0.45f, false, true},
            {"main_wheel_R", "main_wheel_", {-0.9f, -1.11f, 1.05f}, 0.18f, 0.3f, 0.45f, false, true},
            {"tail_wheel_fork", "tail_wheel", {0.0f, -0.42f, -4.4f}, 0.065f, 0.3f, 0.10f, true, false},
        };
        // In over the left wing root, under the side-hinged canopy; the pilot in command sits at the back.
        d.door = "canopy";
        d.airstairs = false;
        d.doorSill = {0.35f, 0.0f, -0.7f};
        d.doorOutside = {1.3f, -1.05f, -0.7f};
        d.doorWidth = 0.8f;
        d.captainSeat = "seat_rear";
        d.firstOfficerSeat = "seat_front";
        d.insideLo = {-0.45f, -0.45f, -1.8f};
        d.insideHi = {0.45f, 0.9f, 0.4f};
        using H = AircraftDesign::HullPart;
        d.hull = {
            {H::Kind::Capsule, {0.0f, 0.0f, 1.75f}, {0.0f, 0.0f, -1.6f}, 0.44f, 0.42f, 0.0f},    // the cowl and cockpit
            {H::Kind::Capsule, {0.0f, 0.0f, -1.6f}, {0.0f, 0.12f, -4.5f}, 0.42f, 0.1f, 0.0f},    // the tail cone
            {H::Kind::Box, {0.0f, -0.365f, 0.2f}, {4.0f, 0.07f, 0.68f}, 0.0f, 0.0f, 0.0f},      // the wing
            {H::Kind::Box, {0.0f, 0.045f, -3.6f}, {1.6f, 0.04f, 0.35f}, 0.0f, 0.0f, 0.0f},      // the tailplane
            {H::Kind::Box, {0.0f, 0.55f, -4.05f}, {0.04f, 0.5f, 0.4f}, 0.0f, 0.0f, 0.0f},       // the fin
        };
        c.push_back(std::move(d));
    }
    {
        AircraftDesign d;
        d.slug = "kestren-cumulus";
        d.name = "Kestren Aerospace Cumulus";
        d.maker = "Kestren Aerospace";
        d.model = "Cumulus";
        d.kind = AircraftKind::Airship;
        d.year = 2011;
        d.flight = &cumulusFlight();
        // One castering wheel under the gondola; it carries only what the ship is heavy by.
        d.legs = {{"wheel_leg", "landing_wheel", {0.0f, 0.3f, -1.88f}, 0.3f, 0.1f, 0.03f, false, true}};
        // In by the gondola's door on the left, up its folding step.
        d.door = "gondola_door";
        d.airstairs = false;
        d.doorSill = {0.7f, 1.5f, -0.6f};
        d.doorOutside = {1.9f, 0.0f, -0.9f};
        d.doorWidth = 0.8f;
        d.captainSeat = "seat_pilot";
        d.firstOfficerSeat = "seat_passenger";
        d.insideLo = {-1.0f, 1.3f, -3.2f};
        d.insideHi = {1.0f, 3.4f, 3.2f};
        using H = AircraftDesign::HullPart;
        d.hull = {
            {H::Kind::Capsule, {0.0f, 11.15f, 12.0f}, {0.0f, 11.15f, -2.0f}, 5.2f, 6.95f, 0.0f},   // the nose
            {H::Kind::Capsule, {0.0f, 11.15f, -2.0f}, {0.0f, 11.15f, -20.0f}, 6.95f, 6.8f, 0.0f},  // the middle
            {H::Kind::Capsule, {0.0f, 11.15f, -20.0f}, {0.0f, 11.15f, -37.0f}, 6.8f, 2.2f, 0.0f},  // the tail
            {H::Kind::Box, {0.0f, 11.15f, -34.5f}, {7.5f, 0.15f, 3.6f}, 0.0f, 0.0f, 0.0f},        // the level fins
            {H::Kind::Box, {0.0f, 11.15f, -34.5f}, {0.15f, 6.8f, 3.6f}, 0.0f, 0.0f, 0.0f},        // the upright fins
            {H::Kind::Box, {0.0f, 2.45f, -0.6f}, {1.05f, 1.1f, 3.4f}, 0.0f, 0.0f, 0.0f},          // the gondola
        };
        c.push_back(std::move(d));
    }
    {
        AircraftDesign d;
        d.slug = "kestren-leeward";
        d.name = "Kestren Aerospace Leeward";
        d.maker = "Kestren Aerospace";
        d.model = "Leeward";
        d.kind = AircraftKind::Airliner;
        d.year = 2014;
        d.flight = &leewardFlight();
        // A 737-sized single-aisle's gear: a two-wheel steerable nose leg and two two-wheel main legs under the
        // wing roots (94% of the weight on the mains). Axles from the pack's pieces.
        d.legs = {
            {"nose_gear", "nose_wheels", {0.0f, -3.357f, 14.98f}, 0.345f, 0.40f, 0.06f, true, false},
            {"main_gear_L", "main_wheels_", {2.89f, -3.135f, -0.69f}, 0.565f, 0.45f, 0.47f, false, true},
            {"main_gear_R", "main_wheels_", {-2.89f, -3.135f, -0.69f}, 0.565f, 0.45f, 0.47f, false, true},
        };
        // Door L1, at the front on the left: its sill on the cabin floor (2.6 m over the apron), a stair truck or a
        // jet bridge at it.
        d.doorSill = {1.25f, -0.91f, 13.99f};
        d.doorOutside = {2.6f, -0.91f, 13.99f};
        d.doorWidth = 0.85f;
        d.doorFace = 1.80f;  // the skin at door L1 (its jet bridge's cab meets it there)
        d.doorHeight = 1.83f;
        using H = AircraftDesign::HullPart;
        d.hull = {
            {H::Kind::Capsule, {0.0f, -0.25f, -11.5f}, {0.0f, -0.25f, 14.0f}, 1.95f, 1.95f, 0.0f}, // the barrel
            {H::Kind::Capsule, {0.0f, -0.25f, 14.0f}, {0.0f, -0.8f, 18.0f}, 1.95f, 0.75f, 0.0f},   // the nose
            {H::Kind::Capsule, {0.0f, -0.2f, -11.5f}, {0.0f, 0.9f, -19.0f}, 1.9f, 0.35f, 0.0f},    // the tail cone, swept up
            {H::Kind::Box, {9.0f, -1.25f, -2.2f}, {7.6f, 0.22f, 1.9f}, 0.0f, 0.0f, 0.436f},     // wings: 25 deg of sweep
            {H::Kind::Box, {-9.0f, -1.25f, -2.2f}, {7.6f, 0.22f, 1.9f}, 0.0f, 0.0f, -0.436f},
            {H::Kind::Box, {4.83f, -1.98f, 3.7f}, {0.95f, 0.95f, 1.75f}, 0.0f, 0.0f, 0.0f},     // the engines
            {H::Kind::Box, {-4.83f, -1.98f, 3.7f}, {0.95f, 0.95f, 1.75f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 4.6f, -17.6f}, {0.16f, 3.4f, 1.7f}, 0.0f, 0.0f, 0.0f},        // the fin
            {H::Kind::Box, {0.0f, 1.25f, -17.4f}, {6.6f, 0.15f, 1.4f}, 0.0f, 0.0f, 0.0f},       // the tailplane
        };
        c.push_back(std::move(d));
    }
    {
        AircraftDesign d;
        d.slug = "kestren-flurry";
        d.name = "Kestren Aerospace Flurry";
        d.maker = "Kestren Aerospace";
        d.model = "Flurry";
        d.kind = AircraftKind::Airliner;
        d.year = 2018;
        d.flight = &flurryFlight();
        // A regional jet's gear: a two-wheel steerable nose leg, two two-wheel main legs (93% on the mains).
        d.legs = {
            {"nose_gear", "nose_wheels", {0.0f, -3.245f, 11.87f}, 0.305f, 0.35f, 0.07f, true, false},
            {"main_gear_L", "main_wheels_", {2.57f, -3.067f, 0.40f}, 0.483f, 0.40f, 0.465f, false, true},
            {"main_gear_R", "main_wheels_", {-2.57f, -3.067f, 0.40f}, 0.483f, 0.40f, 0.465f, false, true},
        };
        // Door L1, front left: the sill on the cabin floor (about 2.3 m over the apron), a bridge or stairs at it.
        d.doorSill = {0.96f, -0.92f, 11.02f};
        d.doorOutside = {2.3f, -0.92f, 11.02f};
        d.doorWidth = 0.80f;
        d.doorFace = 1.51f;
        d.doorHeight = 1.80f;
        using H = AircraftDesign::HullPart;
        d.hull = {
            {H::Kind::Capsule, {0.0f, -0.4f, -8.5f}, {0.0f, -0.4f, 11.0f}, 1.5f, 1.5f, 0.0f},   // the barrel
            {H::Kind::Capsule, {0.0f, -0.4f, 11.0f}, {0.0f, -0.9f, 15.4f}, 1.5f, 0.55f, 0.0f},  // the nose
            {H::Kind::Capsule, {0.0f, -0.35f, -8.5f}, {0.0f, 0.3f, -15.0f}, 1.45f, 0.35f, 0.0f}, // the tail cone, swept up
            {H::Kind::Box, {7.5f, -0.9f, -0.5f}, {5.8f, 0.2f, 1.2f}, 0.0f, 0.0f, 0.436f},      // wings: 25 deg of sweep
            {H::Kind::Box, {-7.5f, -0.9f, -0.5f}, {5.8f, 0.2f, 1.2f}, 0.0f, 0.0f, -0.436f},
            {H::Kind::Box, {3.95f, -2.08f, 2.2f}, {0.82f, 0.82f, 2.9f}, 0.0f, 0.0f, 0.0f},     // the engines
            {H::Kind::Box, {-3.95f, -2.08f, 2.2f}, {0.82f, 0.82f, 2.9f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 3.8f, -13.3f}, {0.15f, 2.5f, 1.9f}, 0.0f, 0.0f, 0.0f},       // the fin
            {H::Kind::Box, {0.0f, 0.8f, -13.6f}, {5.0f, 0.15f, 1.9f}, 0.0f, 0.0f, 0.0f},       // the tailplane (low)
        };
        c.push_back(std::move(d));
    }
    {
        AircraftDesign d;
        d.slug = "kestren-brambling";
        // (Delivered as "Vvslov Brambling": vvslov asked for a real maker's name, and it's a Kestren.)
        d.name = "Kestren Aerospace Brambling";
        d.maker = "Kestren Aerospace";
        d.model = "Brambling";
        d.kind = AircraftKind::Airliner;
        d.year = 2016;
        d.flight = &bramblingFlight();
        // A high-wing turboprop's short gear: a two-wheel steerable nose leg, the mains in fuselage pods.
        d.legs = {
            {"nose_gear", "nose_wheels", {0.0f, -2.025f, 8.96f}, 0.225f, 0.25f, 0.08f, true, false},
            {"main_gear_L", "main_wheels_", {2.15f, -1.82f, 0.50f}, 0.43f, 0.35f, 0.46f, false, true},
            {"main_gear_R", "main_wheels_", {-2.15f, -1.82f, 0.50f}, 0.43f, 0.35f, 0.46f, false, true},
        };
        // Boarded at the back, as these are: door L2 behind the wing, its sill ~1.3 m over the apron.
        d.door = "door_L2";
        d.doorSill = {0.87f, -0.92f, -5.42f};
        d.doorOutside = {2.2f, -0.92f, -5.42f};
        d.doorWidth = 0.74f;
        d.doorFace = 1.42f;
        d.doorHeight = 1.75f;
        using H = AircraftDesign::HullPart;
        d.hull = {
            {H::Kind::Capsule, {0.0f, -0.25f, -6.0f}, {0.0f, -0.25f, 7.5f}, 1.38f, 1.38f, 0.0f},  // the barrel
            {H::Kind::Capsule, {0.0f, -0.25f, 7.5f}, {0.0f, -0.9f, 10.6f}, 1.38f, 0.4f, 0.0f},    // the nose
            {H::Kind::Capsule, {0.0f, -0.2f, -6.0f}, {0.0f, 1.0f, -11.4f}, 1.35f, 0.35f, 0.0f},   // the tail cone, swept up
            {H::Kind::Box, {6.9f, 1.5f, 0.3f}, {5.6f, 0.2f, 0.95f}, 0.0f, 0.0f, 0.0f},           // the high wing
            {H::Kind::Box, {-6.9f, 1.5f, 0.3f}, {5.6f, 0.2f, 0.95f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {4.05f, 0.7f, 1.0f}, {0.5f, 0.55f, 2.0f}, 0.0f, 0.0f, 0.0f},          // the nacelles
            {H::Kind::Box, {-4.05f, 0.7f, 1.0f}, {0.5f, 0.55f, 2.0f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 3.0f, -10.2f}, {0.15f, 1.9f, 1.5f}, 0.0f, 0.0f, 0.0f},         // the fin
            {H::Kind::Box, {0.0f, 5.0f, -10.5f}, {3.65f, 0.16f, 1.4f}, 0.0f, 0.0f, 0.0f},        // the T-tail
        };
        c.push_back(std::move(d));
    }
    {
        AircraftDesign d;
        d.slug = "kestren-cloudbreak";
        d.name = "Kestren Aerospace Cloudbreak";
        d.maker = "Kestren Aerospace";
        d.model = "Cloudbreak";
        d.kind = AircraftKind::Airliner;
        d.year = 2019;
        d.flight = &cloudbreakFlight();
        // A wide-body twin's gear: a two-wheel steerable nose leg and two four-wheel bogies (93% on the mains).
        d.legs = {
            {"nose_gear", "nose_wheels", {0.0f, -4.75f, 21.95f}, 0.47f, 0.45f, 0.07f, true, false},
            {"main_gear_L", "main_wheels_", {4.62f, -4.636f, 0.40f}, 0.584f, 0.45f, 0.465f, false, true},
            {"main_gear_R", "main_wheels_", {-4.62f, -4.636f, 0.40f}, 0.584f, 0.45f, 0.465f, false, true},
        };
        // The crew door L1, front left ahead of the crash wall: its sill on the main deck (about 4.3 m over the
        // apron), stairs at it. The big cargo door behind it opens with it, parked.
        d.doorSill = {1.7f, -0.92f, 21.8f};
        d.doorOutside = {3.1f, -0.92f, 21.8f};
        d.doorWidth = 0.80f;
        d.doorFace = 2.32f;
        d.doorHeight = 1.85f;
        using H = AircraftDesign::HullPart;
        d.hull = {
            {H::Kind::Capsule, {0.0f, -0.3f, -15.0f}, {0.0f, -0.3f, 18.0f}, 2.5f, 2.5f, 0.0f},   // the barrel
            {H::Kind::Capsule, {0.0f, -0.3f, 18.0f}, {0.0f, -1.0f, 25.5f}, 2.5f, 0.9f, 0.0f},    // the nose
            {H::Kind::Capsule, {0.0f, -0.2f, -15.0f}, {0.0f, 1.4f, -26.5f}, 2.45f, 0.45f, 0.0f},  // the tail cone, swept up
            {H::Kind::Box, {13.0f, -2.1f, -3.0f}, {10.5f, 0.3f, 2.6f}, 0.0f, 0.0f, 0.55f},        // wings: 31.5 deg of sweep
            {H::Kind::Box, {-13.0f, -2.1f, -3.0f}, {10.5f, 0.3f, 2.6f}, 0.0f, 0.0f, -0.55f},
            {H::Kind::Box, {7.92f, -3.1f, 5.0f}, {1.4f, 1.4f, 2.6f}, 0.0f, 0.0f, 0.0f},           // the engines
            {H::Kind::Box, {-7.92f, -3.1f, 5.0f}, {1.4f, 1.4f, 2.6f}, 0.0f, 0.0f, 0.0f},
            {H::Kind::Box, {0.0f, 5.8f, -24.2f}, {0.2f, 4.4f, 2.5f}, 0.0f, 0.0f, 0.0f},           // the fin
            {H::Kind::Box, {0.0f, 1.2f, -24.0f}, {8.5f, 0.18f, 2.2f}, 0.0f, 0.0f, 0.0f},          // the tailplane
        };
        c.push_back(std::move(d));
    }
    addHelicopters(c);
    addPlanesOne(c);
    return c;
}

JPH::Vec3 jv(const glm::vec3& v) { return toJolt(v); }

// Airstairs: a platform at the sill and a flight down to the ground, square off the fuselage (stair frame: +X
// away from the aircraft, +Y up, origin at the sill's outer edge on the floor's height).
constexpr float kStairWidth = AircraftSystem::kStairWidth, kPlatform = AircraftSystem::kStairPlatform,
                kRise = AircraftSystem::kStairStep, kTread = AircraftSystem::kStairTread;

} // namespace

const std::vector<AircraftDesign>& aircraftCatalogue()
{
    static const std::vector<AircraftDesign> c = makeCatalogue();
    return c;
}

int findAircraft(const std::string& s)
{
    const auto& c = aircraftCatalogue();
    for (size_t i = 0; i < c.size(); ++i)
        if (c[i].slug == s || c[i].name == s || c[i].model == s)
            return int(i);
    char* end = nullptr;
    const long n = std::strtol(s.c_str(), &end, 10);
    if (end && *end == '\0' && n >= 0 && size_t(n) < c.size())
        return int(n);
    return -1;
}

bool aircraftAvailable(int model)
{
    const auto& c = aircraftCatalogue();
    return model >= 0 && size_t(model) < c.size() && airPackInfo(c[size_t(model)].slug) != nullptr;
}

glm::mat4 Aircraft::transform() const { return glm::translate(glm::mat4(1.0f), position) * glm::mat4_cast(rotation); }

float Aircraft::speed() const { return glm::length(velocity); }

AircraftSystem::AircraftSystem(redline::physics::PhysicsWorld& physics) : m_physics(physics)
{
    // The airstairs: a platform and a ramp under the steps (people walk up a smooth slope; the steps are drawn),
    // with a rail on each side.
    JPH::StaticCompoundShapeSettings s;
    const float h = kStairRise; // up to the sill (the Solstice's)
    const float run = h / kRise * kTread;
    s.AddShape(JPH::Vec3(kPlatform * 0.5f, -0.06f, 0.0f), JPH::Quat::sIdentity(),
               new JPH::BoxShape(JPH::Vec3(kPlatform * 0.5f, 0.06f, kStairWidth * 0.5f)));
    const float slope = std::atan2(h, run), len = std::sqrt(h * h + run * run);
    const JPH::Quat tilt = JPH::Quat::sRotation(JPH::Vec3::sAxisZ(), -slope);
    s.AddShape(JPH::Vec3(kPlatform + run * 0.5f, -h * 0.5f - kRise * 0.5f - 0.07f, 0.0f), tilt, // (top along the treads' middles)
               new JPH::BoxShape(JPH::Vec3(len * 0.5f, 0.06f, kStairWidth * 0.5f)));
    for (int side = -1; side <= 1; side += 2) {
        s.AddShape(JPH::Vec3(kPlatform + run * 0.5f, -h * 0.5f + 0.9f, side * (kStairWidth * 0.5f + 0.03f)), tilt,
                   new JPH::BoxShape(JPH::Vec3(len * 0.5f, 0.55f, 0.03f)));
        s.AddShape(JPH::Vec3(kPlatform * 0.5f, 0.5f, side * (kStairWidth * 0.5f + 0.03f)), JPH::Quat::sIdentity(),
                   new JPH::BoxShape(JPH::Vec3(kPlatform * 0.5f, 0.55f, 0.03f)));
    }
    auto r = s.Create();
    if (r.IsValid())
        m_stairShape = r.Get();
    m_doorShape = new JPH::BoxShape(JPH::Vec3(0.08f, 1.0f, 0.6f));
}

AircraftSystem::~AircraftSystem() { clear(); }

void AircraftSystem::clear()
{
    JPH::BodyInterface& bi = m_physics.bodies();
    for (auto& a : m_aircraft)
        for (JPH::BodyID id : {a->body, a->cabin, a->doorBlock, a->stairs})
            if (!id.IsInvalid()) {
                bi.RemoveBody(id);
                bi.DestroyBody(id);
            }
    m_aircraft.clear();
    m_debris.clear();
    m_booms.clear();
}

void AircraftSystem::remove(uint32_t id)
{
    for (auto it = m_aircraft.begin(); it != m_aircraft.end(); ++it)
        if ((*it)->id == id) {
            JPH::BodyInterface& bi = m_physics.bodies();
            for (JPH::BodyID b : {(*it)->body, (*it)->cabin, (*it)->doorBlock, (*it)->stairs})
                if (!b.IsInvalid()) {
                    bi.RemoveBody(b);
                    bi.DestroyBody(b);
                }
            m_aircraft.erase(it);
            return;
        }
}

Aircraft* AircraftSystem::find(uint32_t id)
{
    for (auto& a : m_aircraft)
        if (a->id == id)
            return a.get();
    return nullptr;
}

const Aircraft* AircraftSystem::find(uint32_t id) const
{
    for (const auto& a : m_aircraft)
        if (a->id == id)
            return a.get();
    return nullptr;
}

const AirPackInfo* AircraftSystem::info(const Aircraft& a) const { return airPackInfo(design(a).slug); }

uint32_t AircraftSystem::cabinOf(JPH::BodyID body) const
{
    if (body.IsInvalid())
        return 0;
    for (const auto& a : m_aircraft)
        if (a->cabin == body || a->doorBlock == body)
            return a->id;
    return 0;
}

bool AircraftSystem::isHull(JPH::BodyID body) const
{
    for (const auto& a : m_aircraft)
        if (a->body == body)
            return true;
    return false;
}

bool AircraftSystem::insideCabin(const Aircraft& a, const glm::vec3& world, float margin) const
{
    const AirPackInfo* i = info(a);
    if (!i || !i->hasCabin)
        return false;
    const glm::vec3 l = a.toLocal(world);
    return std::abs(l.x) < i->cabinHalfWidth - 0.15f + margin && l.y > i->cabinLoY - 0.6f - margin &&
           l.y < i->cabinHiY + margin && l.z > i->cabinLoZ - margin && l.z < i->cabinHiZ + margin;
}

bool AircraftSystem::walkable(const Aircraft& a) const
{
    const AirPackInfo* i = info(a);
    return i && i->hasCabin;
}

std::string AircraftSystem::passengerSeat(const Aircraft& a) const
{
    const AirPackInfo* i = info(a);
    if (!i)
        return design(a).captainSeat;
    for (const char* best : {"seat_first", "seat_cabin_front", "seat_window", "seat_lounge"}) // (the Solstice's lounge point is mid-air by the DJ desk)
        if (i->point(best))
            return best;
    for (int pass = 0; pass < 2; ++pass) // (a seat facing forward first, then any)
        for (const auto& [name, p] : i->points)
            if (name.rfind("seat_", 0) == 0 && name != design(a).captainSeat && name != design(a).firstOfficerSeat &&
                (pass == 1 || seatYaw(a, name) == 0.0f))
                return name;
    if (i->point(design(a).firstOfficerSeat)) // (a gondola with one seat beside the pilot's)
        return design(a).firstOfficerSeat;
    return design(a).captainSeat;
}

bool AircraftSystem::insideHull(const Aircraft& a, const glm::vec3& world, float margin) const
{
    if (walkable(a))
        return insideCabin(a, world, margin);
    const AircraftDesign& d = design(a);
    const glm::vec3 l = a.toLocal(world);
    return d.insideHi.z > d.insideLo.z && l.x > d.insideLo.x - margin && l.x < d.insideHi.x + margin &&
           l.y > d.insideLo.y - margin && l.y < d.insideHi.y + margin && l.z > d.insideLo.z - margin &&
           l.z < d.insideHi.z + margin;
}

bool AircraftSystem::sheltered(const Aircraft& a, const glm::vec3& world) const
{
    if (insideHull(a, world, 0.3f))
        return true;
    const AirPackInfo* i = info(a);
    if (!i || !i->hasCabin)
        return false;
    // An upper deck: seats higher than the walkable box's floor, with headroom over them.
    float top = i->cabinHiY;
    for (const auto& [name, p] : i->points)
        if (name.rfind("seat_", 0) == 0)
            top = std::max(top, p.y + 2.4f);
    const glm::vec3 l = a.toLocal(world);
    return std::abs(l.x) < i->cabinHalfWidth + 0.3f && l.y > i->cabinLoY - 0.9f && l.y < top && l.z > i->cabinLoZ - 0.3f &&
           l.z < i->cabinHiZ + 0.3f;
}

glm::vec3 AircraftSystem::seatEye(const Aircraft& a, const std::string& seat) const
{
    const AirPackInfo* i = info(a);
    const glm::vec3* p = i ? i->point(seat) : nullptr;
    return a.toWorld(p ? *p : glm::vec3(0.0f));
}

namespace {

// Seats that don't face the nose, measured on each model: rays from the seat at chest height find its backrest (the
// near surface whose opposite side is open), and the seat faces away from it. +pi/2 faces left (+x), -pi/2 right.
struct SeatFacing {
    const char* slug;
    const char* seat;
    float yaw;
};
constexpr float kHalfTurn = 3.14159265f;
constexpr SeatFacing kSeatFacing[] = {
    {"orlo-cranefly", "seat_observer", kHalfTurn},          {"orlo-cranefly", "seat_rear_operator", kHalfTurn},
    {"orlo-hawkmoth", "seat_lounge_left", -0.5f * kHalfTurn}, // the divan along the left wall, facing across
    {"orlo-june-bug", "seat_side_left", 0.5f * kHalfTurn},     // the door seat, facing out of the door
    {"orlo-june-bug", "seat_troop_left", -0.5f * kHalfTurn},   {"kestren-wryneck", "seat_observer", kHalfTurn},
    {"orlo-bumblebee", "seat_bench_left", -0.5f * kHalfTurn},  {"orlo-carpenter-bee", "seat_bench_left", -0.5f * kHalfTurn},
    {"orlo-titan-beetle", "seat_troop", -0.5f * kHalfTurn},
    {"kestren-whimbrel", "seat_club_rear", 0.0f}, // (the club seating's rear pair face forward)
    {"kestren-afterglow", "seat_club_front", kHalfTurn}, // (its club seat faces aft, across from the rear one)
};

// How far below each seat's eye point its cushion is (m), measured off the models by casting rays straight down
// from around where the hips and thighs go (most marks sit an adult's eyes 5-30 cm low, a few high). A seated
// adult's eyes are 0.78 m over the cushion: 0.68 over the hip joints, which ride 0.10 over the seat. Seats not
// listed are within 3 cm of that.
struct SeatCushion {
    const char* slug;
    const char* seat;
    float drop;
    float back = 0.0f; // m the hips sit further back than the usual 0.08 behind the mark (to the backrest)
};
constexpr SeatCushion kSeatCushion[] = {
    {"kestren-shoebill", "seat_load_bay", 0.55f},  {"orlo-deathwatch", "seat_pilot", 0.89f},
    {"orlo-deathwatch", "seat_weapons_officer", 0.90f},  {"orlo-ladybird", "seat_copilot", 0.65f},
    {"orlo-ladybird", "seat_pilot", 0.65f},  {"orlo-ladybird", "seat_rear_left", 0.66f},
    {"orlo-ladybird", "seat_rear_right", 0.66f},  {"orlo-stonefly", "seat_copilot", 0.68f},
    {"orlo-stonefly", "seat_pilot", 0.68f},  {"orlo-stonefly", "seat_rear_left", 0.68f},
    {"orlo-stonefly", "seat_rear_right", 0.68f},  {"orlo-midge", "seat_pilot", 0.61f},
    {"orlo-goliath-beetle", "seat_gunner", 0.74f},  {"orlo-goliath-beetle", "seat_pilot", 0.73f},
    {"orlo-katydid", "seat_club_left", 0.63f},  {"orlo-katydid", "seat_club_right", 0.63f},
    {"orlo-katydid", "seat_copilot", 0.64f},  {"orlo-katydid", "seat_pilot", 0.64f},
    {"orlo-katydid", "seat_rear_left", 0.63f},  {"orlo-katydid", "seat_rear_right", 0.63f},
    {"orlo-june-bug", "seat_copilot", 0.56f},  {"orlo-june-bug", "seat_pilot", 0.56f},
    {"orlo-june-bug", "seat_side_left", 0.51f},  {"orlo-june-bug", "seat_troop_facing_back", 0.51f},
    {"orlo-luna-moth", "seat_cabin_front_left", 0.60f},
    {"orlo-luna-moth", "seat_cabin_middle", 0.61f},  {"orlo-luna-moth", "seat_copilot", 0.67f},
    {"orlo-luna-moth", "seat_pilot", 0.67f},  {"orlo-luna-moth", "seat_rear", 0.60f},
    {"kestren-wryneck", "seat_observer", 0.72f},  {"kestren-wryneck", "seat_pilot", 0.72f},
    {"kestren-dipper", "seat_pilot", 0.68f},  {"kestren-dipper", "seat_student", 0.68f},
    {"kestren-phalarope", "seat_bench_left", 0.58f},  {"kestren-phalarope", "seat_bench_right", 0.58f},
    {"kestren-phalarope", "seat_pilot", 0.72f},  {"orlo-carpenter-bee", "seat_bench_left", 0.50f},
    {"orlo-carpenter-bee", "seat_copilot", 0.71f},  {"orlo-carpenter-bee", "seat_pilot", 0.71f},
    {"orlo-carpenter-bee", "seat_rear", 0.49f},  {"orlo-cranefly", "seat_copilot", 0.98f},
    {"orlo-cranefly", "seat_observer", 0.75f},  {"orlo-cranefly", "seat_pilot", 0.98f},
    {"orlo-cranefly", "seat_rear_operator", 0.95f},  {"orlo-hawkmoth", "seat_copilot", 0.64f},
    {"orlo-hawkmoth", "seat_lounge_facing_back", 0.46f},  {"orlo-hawkmoth", "seat_lounge_left", 0.46f},
    {"orlo-hawkmoth", "seat_pilot", 0.64f},  {"orlo-hawkmoth", "seat_rear", 0.61f},
    {"orlo-bumblebee", "seat_bench_left", 0.49f},  {"orlo-bumblebee", "seat_copilot", 0.71f},
    {"orlo-bumblebee", "seat_pilot", 0.71f},  {"orlo-bumblebee", "seat_rear", 0.49f},
    {"orlo-titan-beetle", "seat_copilot", 0.71f},  {"orlo-titan-beetle", "seat_engineer", 0.72f},
    {"orlo-titan-beetle", "seat_pilot", 0.71f},  {"orlo-titan-beetle", "seat_troop", 0.88f},
    {"kestren-wheatear", "seat_pilot", 0.70f},  {"kestren-wheatear", "seat_copilot", 0.70f},
    {"kestren-wheatear", "seat_rear", 0.55f},  {"kestren-whimbrel", "seat_club_front", 0.74f},
    {"kestren-whimbrel", "seat_club_rear", 0.74f},  {"kestren-turnstone", "seat_pilot", 0.82f},
    {"kestren-turnstone", "seat_copilot", 0.82f},  {"kestren-turnstone", "seat_cabin", 0.75f},
    {"kestren-redstart", "seat_pilot", 0.71f},  {"kestren-sanderling", "seat_pilot", 0.74f},
    {"kestren-godwit", "seat_pilot", 0.53f},  {"kestren-godwit", "seat_passenger", 0.58f},
    {"kestren-dabchick", "seat_pilot", 0.62f},  {"kestren-dabchick", "seat_passenger", 0.62f},
    {"kestren-hoopoe", "seat_pilot", 0.75f},  {"kestren-hoopoe", "seat_copilot", 0.75f},
    {"kestren-hoopoe", "seat_cabin", 0.79f},  {"kestren-whitethroat", "seat_pilot", 0.82f},
    {"marrable-no1", "seat_pilot", 0.42f}, // (lying in the hip cradle: the eye that far above the wing's cloth)
    {"kestren-graupel", "seat_pilot", 0.76f},  {"kestren-graupel", "seat_rear_seat", 0.76f},
    {"kestren-foehn", "seat_pilot", 0.75f},
    {"kestren-hoarfrost", "seat_pilot", 0.74f},
    {"kestren-afterglow", "seat_pilot", 0.76f},  {"kestren-afterglow", "seat_copilot", 0.76f},
    {"kestren-afterglow", "seat_club_front", 0.78f},  {"kestren-afterglow", "seat_club_rear", 0.8f},
    {"kestren-overcast", "seat_captain", 0.85f},
    {"kestren-permafrost", "seat_pilot", 0.75f}, // (the rays found its armrest at 0.55)
    {"kestren-downburst", "seat_captain", 0.76f}, // (its ejection seat's side rails stop the rays at 0.49)
    // (Measured through the near model's triangles, REDLINE_AIR_ONLY=seatfit:SLUG in RedlineAircraftChecks: the
    // Solstice's first-class mark sits a metre over its cushion and well ahead of the backrest, so Teo floated.)
    {"kestren-solstice", "seat_first", 1.04f, 0.32f},
    {"kestren-brambling", "seat_captain", 0.76f, 0.20f},  {"kestren-brambling", "seat_first_officer", 0.76f, 0.20f},
    {"kestren-brambling", "seat_window", 0.77f, 0.32f},   {"orlo-june-bug", "seat_troop_left", 0.50f, 0.30f},
    {"kestren-zephyrine", "seat_cabin_aft", 0.69f, 0.12f}, {"kestren-zephyrine", "seat_cabin_front", 0.69f, 0.10f},
};

} // namespace

float AircraftSystem::seatYaw(const Aircraft& a, const std::string& seat) const
{
    const std::string& slug = design(a).slug;
    for (const SeatFacing& f : kSeatFacing)
        if (slug == f.slug && seat == f.seat)
            return f.yaw;
    const auto has = [&](const char* w) { return seat.find(w) != std::string::npos; };
    if (has("facing_back") || has("_aft") || has("club")) // (club seats face the pair behind them)
        return kHalfTurn;
    return 0.0f;
}

glm::quat AircraftSystem::seatRotation(const Aircraft& a, const std::string& seat) const
{
    return a.rotation * glm::angleAxis(seatYaw(a, seat), glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::vec3 AircraftSystem::seatHips(const Aircraft& a, const std::string& seat) const
{
    const AirPackInfo* i = info(a);
    const glm::vec3* p = i ? i->point(seat) : nullptr;
    // A seated adult's eyes are about 0.68 m over the hips and a little ahead of them (ahead the way the seat faces);
    // where the model's mark isn't at eye height, the hips go 0.10 m over its measured cushion instead.
    float down = 0.68f, further = 0.0f;
    const std::string& slug = design(a).slug;
    for (const SeatCushion& c : kSeatCushion)
        if (slug == c.slug && seat == c.seat)
            down = c.drop - 0.10f, further = c.back;
    const glm::vec3 back = glm::angleAxis(seatYaw(a, seat), glm::vec3(0.0f, 1.0f, 0.0f)) * glm::vec3(0.0f, -down, -0.08f - further);
    return a.toWorld((p ? *p : glm::vec3(0.0f)) + back);
}

// Each aircraft's own collision group: its hull (0), cabin (1), door blocker (2), stairs (3) and whoever rides in
// it (4: the walking capsule's rigid copy) never touch one another.
JPH::GroupFilterTable* AircraftSystem::groupTable()
{
    static JPH::Ref<JPH::GroupFilterTable> table = [] {
        JPH::Ref<JPH::GroupFilterTable> t = new JPH::GroupFilterTable(5);
        for (int i = 0; i < 5; ++i)
            for (int j = i + 1; j < 5; ++j)
                t->DisableCollision(JPH::CollisionGroup::SubGroupID(i), JPH::CollisionGroup::SubGroupID(j));
        return t;
    }();
    return table.GetPtr();
}

JPH::CollisionGroup AircraftSystem::riderGroup(const Aircraft& a) const
{
    return JPH::CollisionGroup(groupTable(), JPH::CollisionGroup::GroupID(a.id), 4);
}

JPH::RefConst<JPH::Shape> AircraftSystem::hullShape(const AircraftDesign& d, const AirPackInfo& info)
{
    // A few convex pieces, close to the outside: the fuselage, the upper deck's hump, both wings (swept), the
    // tailplane, the fin and the engines. Only for hitting things: the gear holds it up.
    JPH::StaticCompoundShapeSettings s;
    if (!d.hull.empty()) {
        // The design's own pieces.
        for (const AircraftDesign::HullPart& p : d.hull) {
            if (p.kind == AircraftDesign::HullPart::Kind::Box) {
                s.AddShape(jv(p.a), JPH::Quat::sRotation(JPH::Vec3::sAxisY(), p.yaw), new JPH::BoxShape(jv(p.b)));
                continue;
            }
            const glm::vec3 axis = p.b - p.a;
            const float half = std::max(0.05f, glm::length(axis) * 0.5f);
            // Jolt's capsules run along +Y (a tapered one: top radius at +Y): turn +Y onto the axis.
            const glm::vec3 dir = glm::normalize(axis);
            const glm::vec3 y(0.0f, 1.0f, 0.0f);
            const glm::vec3 c = glm::cross(y, dir);
            const float cl = glm::length(c);
            const JPH::Quat q = cl < 1e-5f ? (dir.y > 0.0f ? JPH::Quat::sIdentity() : JPH::Quat::sRotation(JPH::Vec3::sAxisX(), 3.14159265f))
                                           : JPH::Quat::sRotation(jv(c / cl), std::atan2(cl, glm::dot(y, dir)));
            if (std::abs(p.r0 - p.r1) < 1e-3f)
                s.AddShape(jv((p.a + p.b) * 0.5f), q, new JPH::CapsuleShape(std::max(0.05f, half - 0.0f), p.r0));
            else
                s.AddShape(jv((p.a + p.b) * 0.5f), q, JPH::TaperedCapsuleShapeSettings(half, p.r1, p.r0).Create().Get());
        }
        auto made = s.Create();
        JPH::RefConst<JPH::Shape> shape = made.IsValid() ? made.Get() : JPH::RefConst<JPH::Shape>(new JPH::BoxShape(JPH::Vec3(1.0f, 1.0f, 6.0f)));
        const glm::vec3 com = toGlm(shape->GetCenterOfMass());
        const glm::vec3 want = d.flight ? d.flight->centreOfMass : glm::vec3(0.0f);
        JPH::OffsetCenterOfMassShapeSettings off(jv(want - com), shape);
        auto o = off.Create();
        return o.IsValid() ? o.Get() : shape;
    }
    // The barrel from the nose back to where the underside starts sweeping up to the tail (z -15: in front of
    // that a fat capsule; behind it a tapering one along the upswept belly, so the tail clears the runway at
    // rotation the way the real one does, about 10 degrees nose up on squashed oleos).
    const float r = 3.15f;
    const float frontZ = info.boundsHi.z - 2.0f, sweepZ = -15.0f;
    s.AddShape(JPH::Vec3(0.0f, 0.0f, (frontZ + sweepZ) * 0.5f), JPH::Quat::sRotation(JPH::Vec3::sAxisX(), 1.5707963f),
               new JPH::CapsuleShape(std::max(1.0f, (frontZ - sweepZ) * 0.5f - r), r));
    {
        const glm::vec3 from(0.0f, 0.0f, sweepZ), to(0.0f, 1.4f, std::max(info.boundsLo.z + 3.0f, -32.0f));
        const glm::vec3 axis = to - from;
        const float half = glm::length(axis) * 0.5f;
        const float tilt = std::atan2(axis.z, axis.y); // +Y turned about X onto the axis
        s.AddShape(jv((from + to) * 0.5f), JPH::Quat::sRotation(JPH::Vec3::sAxisX(), tilt),
                   JPH::TaperedCapsuleShapeSettings(half, 1.2f, r).Create().Get());
    }
    s.AddShape(JPH::Vec3(0.0f, 2.6f, 22.0f), JPH::Quat::sIdentity(), new JPH::BoxShape(JPH::Vec3(2.2f, 1.6f, 7.5f)));
    const float span = std::max(info.boundsHi.x, -info.boundsLo.x);
    for (int side = -1; side <= 1; side += 2) {
        // A 747's wing: 37.5 deg of sweep, root chord ~14 m, tip ~4 m; one box along the quarter-chord line.
        const float sweep = 0.6545f;
        const JPH::Quat q = JPH::Quat::sRotation(JPH::Vec3::sAxisY(), side * sweep);
        const float half = (span - 3.0f) * 0.5f / std::cos(sweep);
        const float cx = side * (3.0f + (span - 3.0f) * 0.5f);
        s.AddShape(JPH::Vec3(cx, -1.4f, 2.0f - (span - 3.0f) * 0.5f * std::tan(sweep)), q,
                   new JPH::BoxShape(JPH::Vec3(half, 0.45f, 2.6f)));
        s.AddShape(JPH::Vec3(side * 8.5f, -0.4f, -31.0f), q, new JPH::BoxShape(JPH::Vec3(6.5f, 0.25f, 2.0f)));
    }
    s.AddShape(JPH::Vec3(0.0f, 8.0f, -31.0f), JPH::Quat::sRotation(JPH::Vec3::sAxisX(), -0.6f),
               new JPH::BoxShape(JPH::Vec3(0.35f, 5.0f, 3.0f)));
    if (const AirPiece* none = nullptr; none == nullptr)
        for (const AirPiece& p : info.pieces)
            if (p.name.rfind("engine_fan_", 0) == 0)
                s.AddShape(jv(p.pivot + glm::vec3(0.0f, 0.0f, -2.2f)), JPH::Quat::sIdentity(),
                           new JPH::BoxShape(JPH::Vec3(1.35f, 1.35f, 2.6f)));
    auto made = s.Create();
    if (!made.IsValid())
        return new JPH::BoxShape(JPH::Vec3(3.0f, 3.0f, 30.0f));
    // The centre of mass where the aircraft's is (not the pieces' middle).
    JPH::RefConst<JPH::Shape> shape = made.Get();
    const glm::vec3 com = toGlm(shape->GetCenterOfMass());
    const glm::vec3 want = d.flight ? d.flight->centreOfMass : glm::vec3(0.0f);
    JPH::OffsetCenterOfMassShapeSettings off(jv(want - com), shape);
    auto o = off.Create();
    return o.IsValid() ? o.Get() : shape;
}

Aircraft* AircraftSystem::add(int model, const glm::vec3& position, const glm::quat& rotation, const glm::vec3& velocity)
{
    if (!aircraftAvailable(model))
        return nullptr;
    const AircraftDesign& d = aircraftCatalogue()[size_t(model)];
    const AirPackInfo* inf = airPackInfo(d.slug);
    const FlightSpec& f = d.flight ? *d.flight : solsticeFlight();
    auto a = std::make_unique<Aircraft>();
    a->id = m_nextId++;
    a->model = model;
    a->position = a->previousPosition = position;
    a->rotation = a->previousRotation = rotation;
    a->velocity = velocity;
    a->legs.resize(d.legs.size());
    JPH::BodyCreationSettings s(hullShape(d, *inf), jv(position), toJolt(rotation), JPH::EMotionType::Dynamic, Layers::Moving);
    s.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
    s.mMassPropertiesOverride.mMass = f.mass;
    // Inertia about the aircraft frame's axes: x (left) is pitch, y (up) is yaw, z (nose) is roll.
    s.mMassPropertiesOverride.mInertia = JPH::Mat44::sScale(JPH::Vec3(f.inertia.y, f.inertia.z, f.inertia.x));
    s.mMassPropertiesOverride.mInertia.SetColumn4(3, JPH::Vec4(0, 0, 0, 1));
    s.mLinearDamping = 0.0f;
    s.mAngularDamping = 0.0f;
    s.mMaxLinearVelocity = 450.0f;
    s.mFriction = 0.5f;
    s.mRestitution = 0.05f;
    s.mGravityFactor = 1.0f;
    s.mAllowSleeping = false;
    s.mMotionQuality = JPH::EMotionQuality::LinearCast; // fast: no tunnelling through a building at 250 m/s
    s.mLinearVelocity = jv(velocity);
    s.mUserData = uint64_t(f.mass * 1000.0f);
    // Its own group: the hull never touches its own cabin, door or stairs.
    s.mCollisionGroup = JPH::CollisionGroup(groupTable(), JPH::CollisionGroup::GroupID(a->id), 0);
    a->body = m_physics.bodies().CreateAndAddBody(s, JPH::EActivation::Activate);
    a->state.n1.fill(0.0f);
    Aircraft* out = a.get();
    m_aircraft.push_back(std::move(a));
    return out;
}

Aircraft* AircraftSystem::spawnParked(int model, const glm::vec3& ground, float yaw)
{
    if (!aircraftAvailable(model))
        return nullptr;
    const AircraftDesign& d = aircraftCatalogue()[size_t(model)];
    const AirPackInfo* inf = airPackInfo(d.slug);
    const glm::quat rot = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::vec3 at = ground + glm::vec3(0.0f, inf->originAboveGround() - kStaticSquash, 0.0f);
    Aircraft* a = add(model, at, rot, glm::vec3(0.0f));
    if (!a)
        return nullptr;
    a->state.onGround = true;
    a->state.parkingBrake = true;
    a->state.gear = 1.0f;
    a->state.gearLeverDown = true;
    a->doorWanted = true;
    a->door = 1.0f;
    a->stairsAt = d.airstairs ? 1.0f : 0.0f;
    if (d.flight && d.flight->envelope.present) {
        a->moored = true;
        a->mast = a->toWorld(d.flight->envelope.nose);
    }
    for (auto& l : a->legs) {
        l.compression = kStaticSquash;
        l.touching = true;
    }
    return a;
}

Aircraft* AircraftSystem::spawnFlying(int model, const glm::vec3& position, float yaw, float speed)
{
    const glm::quat rot = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    // `speed` is through the air: the wind is added, or it starts with the wind on its side and swings into it.
    const glm::vec3 wind = windAt ? windAt(position) : glm::vec3(0.0f);
    Aircraft* a = add(model, position, rot, rot * glm::vec3(0.0f, 0.0f, speed) + wind);
    if (!a)
        return nullptr;
    a->spawnWind = wind;
    a->fitWind = true;
    a->state.onGround = false;
    a->snowLoad = 0.0f; // (blown clean)
    a->state.parkingBrake = false;
    // (Fixed gear stays down: started in the air with it "up", a Goldcrest could never lower it, and came
    // down on its wing.)
    const FlightSpec* fs = aircraftCatalogue()[size_t(model)].flight;
    const bool fixed = fs && fs->fixedGear;
    a->state.gear = fixed ? 1.0f : 0.0f;
    a->state.gearLeverDown = fixed;
    a->state.throttleLever = 0.72f;
    a->state.n1.fill(0.72f);
    a->state.airspeed = speed;
    a->doorWanted = false;
    a->door = 0.0f;
    a->stairsAt = 0.0f;
    // Trimmed for level flight: the elevator that holds this speed's angle of attack.
    const AircraftDesign& d = aircraftCatalogue()[size_t(model)];
    const FlightSpec& f = d.flight ? *d.flight : solsticeFlight();
    if (f.rotor.present) {
        // A helicopter: rotor at flying speed, engines running, the collective near a hover's.
        a->state.throttleLever = 1.0f;
        a->state.n1.fill(1.0f);
        a->state.rotorSpeed = 1.0f;
        a->state.collective = hoverCollective(f, position.y);
        return a;
    }
    if (f.envelope.present) {
        // An airship: engines at cruise power, level (it floats; the hull's lift isn't needed to hold it).
        a->state.throttleLever = 0.8f;
        a->state.n1.fill(0.8f);
        a->state.gear = 1.0f;
        a->state.gearLeverDown = true;
        return a;
    }
    const float qS = 0.5f * airDensity(position.y) * speed * speed * f.wingArea;
    const float cl = f.mass * kG / std::max(qS, 1.0f);
    const float alpha = (cl - f.CL0) / f.CLalpha;
    a->state.pitchTrim = std::clamp(-(f.Cm0 + f.Cmalpha * alpha) / f.Cmde, -0.3f, 0.3f);
    // The levers at what holds that speed level (the drag it flies against): at a flat 0.72 the Solstice climbed
    // 90 m in 20 s hands off, where a trimmed aeroplane let go in a bank should come down (12-31 PC check).
    {
        const float drag = qS * (f.CD0 + f.inducedK * cl * cl + (fixed ? f.gearCD : 0.0f));
        float lo = 0.05f, hi = 1.0f;
        for (int i = 0; i < 16; ++i) {
            const float mid = 0.5f * (lo + hi);
            a->state.throttleLever = mid;
            a->state.n1.fill(mid);
            (totalThrust(f, a->state, speed, position.y) < drag ? lo : hi) = mid;
        }
        a->state.throttleLever = 0.5f * (lo + hi);
        a->state.n1.fill(a->state.throttleLever);
    }
    // Its nose at that angle of attack, so it doesn't start by sinking.
    const glm::quat pitched = rot * glm::angleAxis(-alpha, glm::vec3(1.0f, 0.0f, 0.0f));
    a->rotation = a->previousRotation = pitched;
    m_physics.bodies().SetRotation(a->body, toJolt(pitched), JPH::EActivation::Activate);
    return a;
}

void AircraftSystem::stepGear(Aircraft& a, const AircraftDesign& d, float dt)
{
    const FlightSpec& f = d.flight ? *d.flight : solsticeFlight();
    JPH::BodyInterface& bi = m_physics.bodies();
    const glm::vec3 com = toGlm(bi.GetCenterOfMassPosition(a.body));
    const glm::vec3 up = a.rotation * glm::vec3(0.0f, 1.0f, 0.0f);
    bool any = false;
    float worstSink = 0.0f;
    for (size_t k = 0; k < d.legs.size(); ++k) {
        const AircraftDesign::Leg& leg = d.legs[k];
        Aircraft::LegState& ls = a.legs[k];
        ls.touching = false;
        if (a.state.gear < 0.98f && !leg.stays) { // folding or up: nothing to stand on
            ls.compression = 0.0f;
            ls.wheelSpeed *= std::exp(-dt * 0.8f);
            ls.wheelAngle += ls.wheelSpeed * dt;
            continue;
        }
        const glm::vec3 top = a.toWorld(leg.axle + glm::vec3(0.0f, leg.travel, 0.0f));
        const float reach = leg.travel + leg.radius;
        const glm::vec3 bottom = top - up * reach;
        // The ground: the solid world under the wheel, or the terrain where its collision isn't loaded.
        float hitY = -1e9f;
        glm::vec3 normal(0.0f, 1.0f, 0.0f);
        const redline::physics::RayHit h = m_physics.castRay(top + up * 0.5f, bottom - up * 0.05f);
        if (h.hit) {
            hitY = h.point.y;
            normal = h.normal;
        } else if (groundHeight) {
            hitY = groundHeight(bottom.x, bottom.z);
        }
        // How far the leg is squashed (along the leg).
        const float upDot = std::max(0.2f, up.y);
        const float gap = (bottom.y - hitY) / upDot;
        const float before = ls.compression;
        ls.compression = std::clamp(-gap, 0.0f, leg.travel + 0.15f);
        if (ls.compression <= 0.0f) {
            ls.wheelSpeed *= std::exp(-dt * 0.15f);
            ls.wheelAngle += ls.wheelSpeed * dt;
            continue;
        }
        ls.touching = true;
        any = true;
        const glm::vec3 contact = bottom + up * ls.compression;
        ls.contact = contact;
        // Oleo strut: spring plus a damper that's stiffer on the way in (oil through the orifice).
        const float share = leg.share * f.mass;
        const float spring = share * kG / kStaticSquash;
        const float c = 2.0f * 0.55f * std::sqrt(spring * share);
        const float rate = (ls.compression - before) / dt;
        if (rate > 0.0f && a.sinceGround > 0.5f)
            worstSink = std::max(worstSink, rate);
        float N = spring * ls.compression + c * rate * (rate > 0.0f ? 1.3f : 0.6f);
        if (ls.compression > leg.travel) // bottomed out: the stop
            N += spring * 12.0f * (ls.compression - leg.travel);
        N = std::max(0.0f, N);
        const glm::vec3 r = contact - com;
        const glm::vec3 v = a.velocity + glm::cross(a.angularVelocity, r);
        glm::vec3 n = glm::normalize(normal);
        // The wheel's own heading on the ground.
        // (A tail wheel turns the other way to swing the nose the same way.)
        float steer = leg.steers ? (leg.axle.z < 0.0f ? -a.state.nosewheel : a.state.nosewheel) : 0.0f;
        const glm::vec3 nose = a.rotation * glm::vec3(-std::sin(steer), 0.0f, std::cos(steer));
        glm::vec3 fwd = nose - n * glm::dot(nose, n);
        if (glm::length(fwd) < 1e-3f)
            fwd = a.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
        fwd = glm::normalize(fwd);
        const glm::vec3 side = glm::normalize(glm::cross(n, fwd));
        const float vl = glm::dot(v, fwd), vs = glm::dot(v, side);
        // Rolling and braking (anti-skid holds the best friction); near a stop the brakes hold it still.
        const float brake = leg.skid ? 1.0f : leg.brakes ? a.state.brakes : 0.0f;
        const float mu = (leg.skid ? 0.0f : f.rollingMu) + brake * f.brakeMu;
        float Fl = -mu * N * std::tanh(vl / 0.4f);
        if (std::abs(vl) < 0.4f && brake > 0.5f)
            Fl = std::clamp(-vl * share / dt * 0.5f, -f.brakeMu * N, f.brakeMu * N);
        // Side grip: the tyres' cornering force grows with the slip angle and saturates at ~0.75 of the load.
        const float slip = std::atan2(vs, std::abs(vl) + 0.8f);
        float Fs = -0.75f * N * std::tanh(slip * 7.0f);
        if (std::abs(vl) < 1.0f) // creeping: just stop it sliding sideways
            Fs = std::clamp(-vs * share / dt * 0.3f, -0.75f * N, 0.75f * N);
        // Stopped with the brakes on: the tyre's patch stays where it is (static friction, a stiff spring and
        // damper on where it stopped, up to what the brakes and the rubber can hold).
        if (brake > 0.5f && std::abs(vl) < 0.05f && std::abs(vs) < 0.05f) {
            if (!ls.held)
                ls.holdAt = contact;
            ls.held = true;
        } else if (brake <= 0.5f || std::abs(vl) > 0.3f) {
            ls.held = false;
        }
        if (ls.held) {
            const glm::vec3 off = contact - ls.holdAt;
            if (glm::length(off) > 0.08f) { // it's been dragged: the tyre lets go
                ls.held = false;
            } else {
                const float kHold = share * 40.0f, cHold = 2.0f * share * std::sqrt(40.0f);
                Fl = std::clamp(-kHold * glm::dot(off, fwd) - cHold * vl, -(f.brakeMu + f.rollingMu) * N, (f.brakeMu + f.rollingMu) * N);
                Fs = std::clamp(-kHold * glm::dot(off, side) - cHold * vs, -0.75f * N, 0.75f * N);
            }
        }
        // The pushback tug at the nose wheel: it pushes back at its own pace (up to a quarter of the
        // aircraft's weight: a tug's drawbar pull) and steers the nose wheel as it goes.
        if (leg.steers && a.input.tug > 0.0f && leg.axle.z > 0.0f) {
            ls.held = false;
            const float most = 0.25f * f.mass * kG;
            Fl = std::clamp(f.mass * 0.8f * (-a.input.tug - vl), -most, most);
        }
        const glm::vec3 F = n * N + fwd * Fl + side * Fs;
        bi.AddForce(a.body, jv(F), JPH::RVec3(jv(contact)));
        ls.wheelSpeed = leg.skid ? 0.0f : vl / leg.radius;
        ls.wheelAngle = std::fmod(ls.wheelAngle + ls.wheelSpeed * dt, 6.2831853f);
    }
    if (any && a.sinceGround > 0.5f)
        a.touchdownSink = worstSink;
    a.state.onGround = any;
    a.sinceGround = any ? 0.0f : a.sinceGround + dt;
    // (On its wheels, with them fitted, and still: where it's standing now.)
    if (any && a.state.gear > 0.98f && glm::length(a.velocity) < 0.2f) {
        a.stoodAt = a.position;
        a.stoodRotation = a.rotation;
        a.stood = true;
    }
}

void AircraftSystem::beforePhysics(float dt, float time)
{
    m_time = time;
    stepDebris(dt);
    JPH::BodyInterface& bi = m_physics.bodies();
    for (auto& ap : m_aircraft) {
        Aircraft& a = *ap;
        const AircraftDesign& d = design(a);
        const FlightSpec& f = d.flight ? *d.flight : solsticeFlight();
        if (a.body.IsInvalid())
            continue;
        a.previousPosition = a.position;
        a.previousRotation = a.rotation;
        if (!a.piloted && a.pilot.engaged() && !a.wrecked) {
            // The crew's pilot at the controls.
            a.pilot.step(a, f, groundHeight, dt, a.input);
            if (a.pilot.takeArrived()) {
                a.arrivedAt = a.pilot.plan().arrivalStand;
                m_arrivals.push_back({a.id, a.arrivedAt});
            }
        } else if (!a.piloted) {
            // Left alone: hands off the controls. On the ground the levers come back and the brakes go on once
            // it's slow; in the air the thrust stays where it was set (it flies on, trimmed, a while).
            a.input = FlightInput{};
            if (a.state.onGround) {
                if (a.speed() < 2.0f && !a.state.parkingBrake)
                    a.input.parkingBrake = true;
                a.state.throttleLever = 0.0f;
            }
        }
        if (f.rotor.present) {
            // A helicopter's engines run while someone flies it (the start is part of getting in).
            if (a.piloted || a.pilot.flying())
                a.state.throttleLever = 1.0f;
            else if (a.state.onGround)
                a.state.throttleLever = 0.0f; // shut down once it's parked
            stepRotorControls(f, a.input, a.state, dt);
        } else if (f.envelope.present) {
            stepAirshipControls(f, a.input, a.state, dt);
        } else {
            stepControls(f, a.input, a.state, dt);
        }
        a.input.gear = a.input.parkingBrake = a.input.spoilers = false;
        a.input.flaps = 0;
        // The airstairs go when it moves and come back when it's parked with its brakes on.
        const bool crewed = a.piloted || a.pilot.flying();
        const bool parked = (a.state.onGround && a.speed() < 0.3f && a.state.parkingBrake && !crewed) || (a.moored && !crewed);
        a.doorWanted = parked || (a.state.onGround && a.speed() < 0.3f && a.doorWanted && !crewed);
        stepDamageState(a);
        if (a.wrecked) {
            a.state.throttleLever = 0.0f;
            // Gone up in the air and come down: it hits the ground, and what fuel is left goes up there too.
            if (!a.impacted && a.lastKnown && glm::length(a.velocity - a.lastVelocity) > 12.0f) {
                a.impacted = true;
                const AirPackInfo* in = info(a);
                const float r = in ? std::clamp(5.0f + 0.25f * in->length(), 8.0f, 26.0f) : 10.0f;
                m_booms.push_back({a.position, r, 14.0f, m_time});
            }
            a.lastVelocity = a.velocity;
            a.lastKnown = true;
            continue;
        }
        // The wind it flies in: the weather's, eased over about 12 s. (The weather's field is made for the street:
        // at 900 m over Kaskaw it went 13 -> 43 -> 0 m/s across in half a minute's flying, and each jump slewed the
        // Solstice 8-14 deg sideways. The air up there changes over kilometres, not from block to block.)
        const glm::vec3 raw = windAt ? windAt(a.position) : glm::vec3(0.0f);
        if (a.fitWind) {
            a.fitWind = false;
            if (glm::length(raw - a.spawnWind) > 0.01f) {
                a.velocity += raw - a.spawnWind;
                m_physics.bodies().SetLinearVelocity(a.body, toJolt(a.velocity));
            }
            a.airWind = raw;
            a.airWindSet = true;
        }
        if (!a.airWindSet) {
            a.airWind = raw;
            a.airWindSet = true;
        }
        a.airWind += (raw - a.airWind) * std::min(dt / 12.0f, 1.0f);
        const glm::vec3 wind = a.airWind;
        a.state.wingAgl = groundHeight ? a.position.y - groundHeight(a.position.x, a.position.z) : 100.0f;
        if (f.rotor.present) {
            const glm::vec3 hub = a.toWorld(f.rotor.hub);
            a.state.hubAgl = groundHeight ? hub.y - groundHeight(hub.x, hub.z) : hub.y;
        }
        const AeroForces af = f.rotor.present
                                  ? rotorForces(f, a.state, a.rotation, a.velocity, a.angularVelocity, wind, a.position.y, dt)
                              : f.envelope.present
                                  ? airshipForces(f, a.state, a.rotation, a.velocity, a.angularVelocity, wind, a.position.y, dt)
                                  : aeroForces(f, a.state, a.rotation, a.velocity, a.angularVelocity, wind, a.position.y, dt);
        bi.AddForce(a.body, jv(af.force));
        bi.AddTorque(a.body, jv(af.torque));
        if (f.envelope.present) {
            // The mooring mast: parked with nobody flying it, the nose goes into the mast's cup where it stands and
            // the ship swings round it with the wind; the crew casts off as soon as anyone takes the controls.
            if (crewed) {
                a.moored = false;
            } else if (!a.moored && a.state.onGround && a.speed() < 1.0f) {
                // (Only down on its wheel: caught bobbing a few metres up, the mast held it there and nobody could
                // step down from the gondola.)
                a.moored = true;
                a.mast = a.toWorld(f.envelope.nose);
            }
            if (a.moored) {
                const glm::vec3 nosePt = a.toWorld(f.envelope.nose);
                const glm::vec3 com = toGlm(bi.GetCenterOfMassPosition(a.body));
                const glm::vec3 vn = a.velocity + glm::cross(a.angularVelocity, nosePt - com);
                const glm::vec3 hold = f.envelope.mastStiffness * (a.mast - nosePt) - f.envelope.mastDamping * vn;
                bi.AddForce(a.body, jv(hold), JPH::RVec3(jv(nosePt)));
            }
        }
        stepGear(a, d, dt);
        a.partyTime += dt;
        a.mirrorBall = std::fmod(a.mirrorBall + dt * 0.9f, 6.2831853f);
        a.door = std::clamp(a.door + (a.doorWanted ? dt : -dt) / 5.0f, 0.0f, 1.0f);
    }
}

std::vector<AircraftSystem::Carry> AircraftSystem::afterPhysics(float dt)
{
    std::vector<Carry> out;
    JPH::BodyInterface& bi = m_physics.bodies();
    for (auto& ap : m_aircraft) {
        Aircraft& a = *ap;
        if (a.body.IsInvalid())
            continue;
        JPH::RVec3 p;
        JPH::Quat q;
        bi.GetPositionAndRotation(a.body, p, q);
        a.position = toGlm(JPH::Vec3(p));
        a.rotation = glm::normalize(toGlm(q));
        a.velocity = toGlm(bi.GetLinearVelocity(a.body));
        a.angularVelocity = toGlm(bi.GetAngularVelocity(a.body));
        // A crash: a sudden stop (over 15 m/s gone in one step, ~90 g: no landing does that, the gear's springs
        // spread even a hard one over a tenth of a second), or into water fast (nothing holds it up there: the
        // lake would let it fall through to its bed). Torn apart: it flies no more, and nobody aboard lives.
        if (!a.wrecked && !a.moored && a.lastKnown) {
            const float stop = glm::length(a.velocity - a.lastVelocity);
            const float ground = groundHeight ? groundHeight(a.position.x, a.position.z) : -1e9f;
            const bool water = ground < kWaterLevel && a.position.y < kWaterLevel + 0.5f;
            const float speed = glm::length(a.velocity);
            if (stop > 15.0f || (water && std::max(speed, glm::length(a.lastVelocity)) > 30.0f)) {
                // (Into the water it breaks up without the fireball: the lake puts the fuel out.)
                if (water) {
                    a.wrecked = true;
                    a.wreckedAt = m_time;
                    a.wreckedBy = "into the water";
                    a.pilot.standDown();
                } else {
                    destroy(a, "into the ground");
                }
                a.impacted = true;
                char line[160];
                std::snprintf(line, sizeof(line), "Aircraft %u (%s) crashed %s at %.0f km/h (%.0f m/s gone in a step)", a.id,
                              design(a).name.c_str(), a.wreckedBy.c_str(), std::max(speed, glm::length(a.lastVelocity)) * 3.6f, stop);
                redline::log::info(line);
            }
        }
        a.lastVelocity = a.velocity;
        a.lastKnown = true;
        // Its snow: blown off above a fast taxi (most of it in the first few seconds of a take-off run), settling
        // again (over half an hour or so) while it stands still on the ground.
        {
            const float v = glm::length(a.velocity);
            if (v > 12.0f)
                a.snowLoad = std::max(0.0f, a.snowLoad - dt * (v - 12.0f) / 90.0f);
            else if (v < 0.3f && a.state.onGround)
                a.snowLoad = std::min(1.0f, a.snowLoad + dt / 1800.0f);
        }
        // Load factor: lift over weight.
        const float g = a.state.lift / (std::max(1.0f, design(a).flight ? design(a).flight->mass : 1.0f) * kG);
        a.maxG = std::max(g, a.maxG * std::exp(-dt * 0.5f));
        Carry c;
        c.aircraft = a.id;
        c.move = a.transform() * glm::inverse(glm::translate(glm::mat4(1.0f), a.previousPosition) * glm::mat4_cast(a.previousRotation));
        const glm::vec3 f0 = a.previousRotation * glm::vec3(0, 0, 1), f1 = a.rotation * glm::vec3(0, 0, 1);
        c.yaw = std::atan2(f1.x, f1.z) - std::atan2(f0.x, f0.z);
        if (c.yaw > 3.14159265f)
            c.yaw -= 6.2831853f;
        if (c.yaw < -3.14159265f)
            c.yaw += 6.2831853f;
        out.push_back(c);
        placeCabin(a);
        placeStairs(a, dt);
    }
    return out;
}

std::shared_future<JPH::RefConst<JPH::Shape>> AircraftSystem::cabinShape(int model)
{
    for (const CabinShape& c : m_cabinShapes)
        if (c.model == model)
            return c.shape;
    const std::string slug = aircraftCatalogue()[size_t(model)].slug;
    CabinShape c;
    c.model = model;
    c.shape = std::async(std::launch::async, [slug]() -> JPH::RefConst<JPH::Shape> {
                  const auto pack = readAirPack(slug, true);
                  for (const auto& e : pack) {
                      if (e.first != "collide@0")
                          continue;
                      JPH::VertexList verts;
                      verts.reserve(e.second.vertices.size());
                      for (const redline::Vertex& v : e.second.vertices)
                          verts.push_back(JPH::Float3(v.position.x, v.position.y, v.position.z));
                      JPH::IndexedTriangleList tris;
                      tris.reserve(e.second.indices.size() / 3);
                      for (size_t i = 0; i + 2 < e.second.indices.size(); i += 3)
                          tris.push_back(JPH::IndexedTriangle(e.second.indices[i], e.second.indices[i + 1], e.second.indices[i + 2], 0));
                      JPH::MeshShapeSettings s(std::move(verts), std::move(tris));
                      auto r = s.Create();
                      if (r.IsValid())
                          return r.Get();
                      redline::log::warn("Cabin collision for " + slug + ": " + std::string(r.GetError().c_str()));
                  }
                  return nullptr;
              }).share();
    m_cabinShapes.push_back(c);
    return c.shape;
}

bool AircraftSystem::ensureCabin(Aircraft& a)
{
    if (!a.cabin.IsInvalid())
        return true;
    const AirPackInfo* inf = info(a);
    if (!inf || !inf->hasCabin)
        return false;
    cabinShape(a.model).wait();
    prepareCabins(a.position);
    return !a.cabin.IsInvalid();
}

float AircraftSystem::cabinRay(const Aircraft& a, const glm::vec3& from, const glm::vec3& to) const
{
    if (a.cabin.IsInvalid())
        return 1.0f;
    const JPH::TransformedShape ts = m_physics.bodies().GetTransformedShape(a.cabin);
    const JPH::RRayCast ray{jv(from), jv(to - from)};
    JPH::RayCastSettings settings;
    settings.mBackFaceModeTriangles = JPH::EBackFaceMode::CollideWithBackFaces;
    JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> hit;
    ts.CastRay(ray, settings, hit);
    return hit.HadHit() ? std::clamp(hit.mHit.mFraction, 0.0f, 1.0f) : 1.0f;
}

float AircraftSystem::insideRay(const Aircraft& a, const glm::vec3& from, const glm::vec3& to) const
{
    const AircraftDesign& d = design(a);
    if (!(d.insideHi.z > d.insideLo.z) || !insideHull(a, from, 0.0f))
        return 1.0f;
    const glm::vec3 p = a.toLocal(from), q = a.toLocal(to), dir = q - p;
    float t = 1.0f;
    for (int k = 0; k < 3; ++k) {
        if (dir[k] > 1e-6f)
            t = std::min(t, (d.insideHi[k] - p[k]) / dir[k]);
        else if (dir[k] < -1e-6f)
            t = std::min(t, (d.insideLo[k] - p[k]) / dir[k]);
    }
    return std::clamp(t, 0.0f, 1.0f);
}

void AircraftSystem::prepareCabins(const glm::vec3& p)
{
    for (auto& ap : m_aircraft) {
        Aircraft& a = *ap;
        const AirPackInfo* inf = info(a);
        if (!inf || !inf->hasCabin || !a.cabin.IsInvalid())
            continue;
        if (glm::length(a.position - p) > 260.0f)
            continue;
        auto f = cabinShape(a.model);
        if (f.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            continue;
        JPH::RefConst<JPH::Shape> shape = f.get();
        if (!shape)
            continue;
        JPH::BodyCreationSettings s(shape, jv(a.position), toJolt(a.rotation), JPH::EMotionType::Kinematic, Layers::Moving);
        s.mFriction = 0.9f;
        s.mCollisionGroup = JPH::CollisionGroup(m_physics.bodies().GetCollisionGroup(a.body).GetGroupFilter(),
                                                JPH::CollisionGroup::GroupID(a.id), 1);
        a.cabin = m_physics.bodies().CreateAndAddBody(s, JPH::EActivation::Activate);
        JPH::BodyCreationSettings b(m_doorShape, jv(a.position), toJolt(a.rotation), JPH::EMotionType::Kinematic, Layers::Moving);
        b.mCollisionGroup = JPH::CollisionGroup(s.mCollisionGroup.GetGroupFilter(), JPH::CollisionGroup::GroupID(a.id), 2);
        a.doorBlock = m_physics.bodies().CreateAndAddBody(b, JPH::EActivation::Activate);
        a.cabinReady = true;
        placeCabin(a);
    }
}

void AircraftSystem::placeCabin(Aircraft& a)
{
    if (a.cabin.IsInvalid())
        return;
    JPH::BodyInterface& bi = m_physics.bodies();
    bi.SetPositionAndRotation(a.cabin, JPH::RVec3(jv(a.position)), toJolt(a.rotation), JPH::EActivation::DontActivate);
    // The doorway is open only while the door is (nearly) open.
    const AircraftDesign& d = design(a);
    const glm::vec3 doorAt = d.doorSill + glm::vec3(0.62f, 1.0f, 0.0f);
    const glm::vec3 w = a.door > 0.85f ? a.position + glm::vec3(0.0f, -500.0f, 0.0f) : a.toWorld(doorAt);
    bi.SetPositionAndRotation(a.doorBlock, JPH::RVec3(jv(w)), toJolt(a.rotation), JPH::EActivation::DontActivate);
}

AircraftSystem::DoorAt AircraftSystem::doorWorld(const Aircraft& a) const
{
    const AircraftDesign& d = design(a);
    DoorAt out;
    const float face = d.doorFace != 0.0f ? d.doorFace : d.doorSill.x + 0.55f;
    out.sill = a.toWorld({face, d.doorSill.y, d.doorSill.z});
    glm::vec3 o = a.rotation * glm::vec3(1.0f, 0.0f, 0.0f);
    o.y = 0.0f;
    out.outward = glm::length(o) > 1e-4f ? glm::normalize(o) : glm::vec3(1.0f, 0.0f, 0.0f);
    out.width = d.doorWidth;
    out.height = d.doorHeight;
    if (const AirPackInfo* inf = airPackInfo(d.slug))
        out.sillAboveGround = inf->originAboveGround() - kStaticSquash + d.doorSill.y;
    out.ownStairs = !d.airstairs && !walkable(a);
    out.open = a.door > 0.85f;
    return out;
}

glm::vec2 AircraftSystem::originForNoseWheel(int model, glm::vec2 noseWheel, glm::vec2 facing) const
{
    const AircraftDesign& d = aircraftCatalogue()[size_t(model)];
    glm::vec3 axle(0.0f);
    for (const auto& l : d.legs)
        if (l.steers && l.axle.z > 0.0f)
            axle = l.axle;
    const glm::vec2 f = glm::length(facing) > 1e-4f ? glm::normalize(facing) : glm::vec2(0.0f, 1.0f);
    const glm::quat rot = glm::angleAxis(std::atan2(f.x, f.y), glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::vec3 off = rot * glm::vec3(axle.x, 0.0f, axle.z);
    return noseWheel - glm::vec2(off.x, off.z);
}

float AircraftSystem::stairs(const Aircraft& a, glm::vec3& at, glm::quat& q) const
{
    // Square off the door, level, its top at the sill.
    const AircraftDesign& d = design(a);
    at = a.toWorld(d.doorOutside);
    const glm::vec3 out3 = a.rotation * glm::vec3(1.0f, 0.0f, 0.0f);
    const float yaw = std::atan2(-out3.z, out3.x); // turns the stair frame's +X onto `out`
    q = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    return a.stairsAt;
}

void AircraftSystem::placeStairs(Aircraft& a, float dt)
{
    const bool want = design(a).airstairs && a.doorWanted && a.state.onGround && a.speed() < 0.3f;
    // The stair truck drives up and away (here: it simply comes and goes, about 6 s).
    a.stairsAt = std::clamp(a.stairsAt + (want ? dt : -dt) / 6.0f, 0.0f, 1.0f);
    JPH::BodyInterface& bi = m_physics.bodies();
    if (a.stairsAt < 0.999f) {
        if (!a.stairs.IsInvalid()) {
            bi.RemoveBody(a.stairs);
            bi.DestroyBody(a.stairs);
            a.stairs = JPH::BodyID();
        }
        return;
    }
    if (!m_stairShape)
        return;
    glm::vec3 top;
    glm::quat q;
    stairs(a, top, q);
    if (a.stairs.IsInvalid()) {
        JPH::BodyCreationSettings s(m_stairShape, jv(top), toJolt(q), JPH::EMotionType::Static, Layers::Static);
        s.mFriction = 0.9f;
        a.stairs = bi.CreateAndAddBody(s, JPH::EActivation::DontActivate);
    }
}

} // namespace sandbox::aircraft
