#include "CarModels.h"
#include "vehicles/WalkIn.h"
#include "OneOffCars.h"
#include "NewSetCars.h"
#include "MeshPack.h"

#include <redline/MeshBuilder.h>

#include <redline/Log.h>
#include <redline/Textures.h>

#include <algorithm>
#include <unordered_map>
#include <mutex>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using redline::Material;
using redline::MeshData;
using redline::Vertex;

namespace {

constexpr float kPi = 3.14159265f;

// The seated driver's hip height (H-point). A saloon's is about 0.38 m over its clearance; a supercar's
// roof is so low that its seats sit on the floor: the hips stay ~0.84 m under the roof so a 1.8 m driver's
// head clears it (a real V12 wedge has its H-point ~0.3 m up). A big rig's cab floor is up over the engine.
float seatHipY(const CarDesign& d)
{
    if (d.livery == Livery::SemiTractor)
        return 1.75f;
    const float low = std::min(d.clearance + 0.38f, d.roofHeight - 0.84f);
    // Vans, pickups and medium-duty cabs (the rollback, the dump truck, the mixer...): the floor is up
    // over the frame and the driver sits high, his head well over the window sill. (From the floor he
    // sat with his head below it, out of sight behind the door: vvslov's 12-26 playtest.)
    return std::max(low, std::min(d.beltFront - 0.45f, d.roofHeight - 1.0f));
}
// Under this roof height there is no head room for a back row (a two-seat supercar).
constexpr float kBackSeatRoof = 1.25f;

float smooth01(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

float smoothstep(float a, float b, float x) { return smooth01((x - a) / (b - a)); }

glm::vec3 srgbToLinear(const glm::vec3& c) { return glm::pow(c, glm::vec3(2.2f)); }

// ---------------------------------------------------------------------------
// The catalogue

std::vector<glm::vec3> everydayPaints()
{
    return {{0.93f, 0.93f, 0.92f}, {0.05f, 0.05f, 0.055f}, {0.62f, 0.63f, 0.65f}, {0.30f, 0.31f, 0.33f},
            {0.08f, 0.14f, 0.30f}, {0.48f, 0.05f, 0.06f}, {0.75f, 0.74f, 0.70f}, {0.16f, 0.22f, 0.20f},
            {0.55f, 0.50f, 0.42f}, {0.20f, 0.30f, 0.48f}};
}

bool g_timeCar = false; // addTimeCarToCatalogue()

// The cars on Springfield's streets in the 1940s and 50s: made-up makes, drawn to real cars' published sizes,
// weights and engines (docs/springfield/SOURCES.md). The bodies are tools/cars/period; the lines here shape
// their collision hulls and crash structures. Torque is what reached the gearbox (makers quoted bare engines).
void addPeriodCars(std::vector<CarDesign>& list)
{
    CarDesign base;
    base.steelWheels = true;
    base.spokes = 0;
    base.metallicShare = 0.12f;
    base.rimRadius = 0.198f;
    base.planRoundness = 8.0f;
    base.chromeTrim = true;
    base.physics.drive = redline::physics::DriveLayout::RearWheel;
    base.physics.idleRpm = 500.0f;
    base.physics.redlineRpm = 4600.0f;
    base.physics.shiftUpRpm = 3500.0f;
    base.physics.shiftDownRpm = 1300.0f;
    base.physics.shiftTime = 0.55f; // a column shift and an unhurried clutch foot
    base.physics.gearRatios = {2.94f, 1.68f, 1.0f};
    base.physics.reverseRatio = -2.94f;
    base.physics.dragCoefficient = 0.50f;
    base.physics.frontalArea = 2.35f;
    base.physics.frontGrip = base.physics.rearGrip = 0.80f; // bias-ply tyres
    base.physics.frontSpringHz = 1.05f;                     // soft coils in front, leaves behind, a lot of lean
    base.physics.rearSpringHz = 1.20f;
    base.physics.damping = 0.32f;
    base.physics.antiRollStiffness = 9000.0f;
    base.physics.rearAntiRollShare = 0.0f;
    base.physics.suspensionTravel = 0.26f;
    base.physics.centerOfMassHeight = 0.56f;
    base.physics.centerOfMassForward = 0.12f;
    base.physics.brakeTorque = 1750.0f; // drums all round
    base.physics.handbrakeTorque = 2200.0f;
    base.sound = EngineSound::Inline6;
    base.cylinders = 6;

    // A 1955 full-size family car: 195.6 x 72.5 x 60.4 in on 115 in, a 235 cu in six (123 hp, 207 lb-ft).
    CarDesign sedan = base;
    sedan.make = "Garland";
    sedan.model = "Crestway";
    sedan.slug = "garland-crestway";
    sedan.madeFrom = 1955;
    sedan.madeTo = 1957;
    sedan.share = 1.55f;
    sedan.length = 4.968f; sedan.width = 1.842f; sedan.frontOverhang = 0.815f; sedan.wheelbase = 2.921f;
    sedan.wheelRadius = 0.352f; sedan.tyreWidth = 0.170f; sedan.frontTrack = 1.473f; sedan.rearTrack = 1.494f;
    sedan.whitewall = 0.055f;
    sedan.clearance = 0.225f; sedan.bumperFront = 0.34f; sedan.bumperRear = 0.34f;
    sedan.beltFront = 0.96f; sedan.beltRear = 0.96f; sedan.noseHeight = 0.92f; sedan.cowlHeight = 1.03f;
    sedan.deckHeight = 1.00f; sedan.tailHeight = 0.93f; sedan.roofHeight = 1.55f;
    sedan.windshieldBase = 1.62f; sedan.roofFront = 2.06f; sedan.roofBack = 3.58f; sedan.backlightBase = 4.05f;
    sedan.tumblehome = 0.68f; sedan.noseRake = 0.04f; sedan.tailRake = 0.03f;
    sedan.driverHips = {0.38f, 0.62f, -0.136f};
    sedan.rearHips = {0.38f, 0.62f, -0.986f};
    sedan.tailpipe = {-0.46f, 0.155f, -2.21f};
    // 1955's enamels: black, two greens, two blues, maroon, beige, ivory, grey, red, turquoise, coral, gold.
    sedan.paints = {{0.03f, 0.03f, 0.032f}, {0.60f, 0.70f, 0.58f}, {0.10f, 0.23f, 0.18f}, {0.45f, 0.60f, 0.72f}, {0.12f, 0.22f, 0.36f},
                    {0.27f, 0.07f, 0.07f},  {0.68f, 0.60f, 0.47f}, {0.82f, 0.78f, 0.64f}, {0.33f, 0.34f, 0.35f}, {0.62f, 0.07f, 0.05f},
                    {0.22f, 0.55f, 0.56f},  {0.80f, 0.42f, 0.34f}, {0.78f, 0.64f, 0.30f}};
    sedan.physics.mass = 1500.0f;
    sedan.physics.engineTorque = 240.0f;
    sedan.physics.finalDrive = 3.55f;
    sedan.vehicleClass = VehicleClass::Classic;
    list.push_back(sedan);

    // The two-door hardtop with the 265 V8 (162 hp, 257 lb-ft) and a two-speed automatic.
    CarDesign coupe = sedan;
    coupe.model = "Crestway Sport Coupe";
    coupe.slug = "garland-crestway-coupe";
    coupe.share = 0.55f;
    coupe.twoDoors = true;
    coupe.roofHeight = 1.525f;
    coupe.roofBack = 3.50f;
    // Every one is two-tone with an ivory roof and tail, so not ivory or beige below.
    coupe.paints = {{0.03f, 0.03f, 0.032f}, {0.10f, 0.23f, 0.18f}, {0.45f, 0.60f, 0.72f}, {0.62f, 0.07f, 0.05f},
                    {0.22f, 0.55f, 0.56f},  {0.80f, 0.42f, 0.34f}, {0.33f, 0.34f, 0.35f}, {0.60f, 0.70f, 0.58f}};
    coupe.physics.mass = 1480.0f;
    coupe.physics.engineTorque = 300.0f;
    coupe.physics.redlineRpm = 5000.0f;
    coupe.physics.gearRatios = {1.82f, 1.0f};
    coupe.physics.reverseRatio = -1.82f;
    coupe.physics.shiftUpRpm = 4200.0f;
    coupe.physics.finalDrive = 3.36f;
    coupe.sound = EngineSound::V8;
    coupe.cylinders = 8;
    coupe.vehicleClass = VehicleClass::Classic;
    list.push_back(coupe);

    // The station wagon: 197.1 in long.
    CarDesign wagon = sedan;
    wagon.model = "Crestway Estate";
    wagon.slug = "garland-crestway-estate";
    wagon.share = 0.28f;
    wagon.style = BodyStyle::Hatchback;
    wagon.length = 5.006f;
    wagon.beltRear = 0.97f; wagon.deckHeight = 0.98f; wagon.tailHeight = 0.97f; wagon.roofHeight = 1.565f;
    wagon.roofBack = 4.46f; wagon.backlightBase = 4.76f;
    wagon.driverHips.z = -0.117f;
    wagon.rearHips.z = -0.967f;
    wagon.tailpipe.z = -2.23f;
    wagon.physics.mass = 1580.0f;
    wagon.vehicleClass = VehicleClass::Classic;
    list.push_back(wagon);

    // A 1949-51 slab-sided sedan: 196.8 x 72.8 x 63.1 in on 114 in, a 239 cu in flathead V8 (100 hp).
    CarDesign slab = base;
    slab.make = "Halden";
    slab.model = "Custom";
    slab.slug = "halden-custom";
    slab.madeFrom = 1949;
    slab.madeTo = 1951;
    slab.share = 1.0f;
    slab.length = 4.999f; slab.width = 1.849f; slab.frontOverhang = 0.850f; slab.wheelbase = 2.896f;
    slab.wheelRadius = 0.352f; slab.tyreWidth = 0.165f; slab.frontTrack = 1.422f; slab.rearTrack = 1.422f;
    slab.clearance = 0.235f; slab.bumperFront = 0.35f; slab.bumperRear = 0.35f;
    slab.beltFront = 1.01f; slab.beltRear = 1.00f; slab.noseHeight = 0.96f; slab.cowlHeight = 1.11f;
    slab.deckHeight = 1.07f; slab.tailHeight = 0.93f; slab.roofHeight = 1.61f;
    slab.windshieldBase = 1.64f; slab.roofFront = 2.04f; slab.roofBack = 3.62f; slab.backlightBase = 4.05f;
    slab.tumblehome = 0.65f; slab.planRoundness = 6.0f; slab.noseRake = 0.05f; slab.tailRake = 0.06f;
    slab.driverHips = {0.36f, 0.66f, -0.121f};
    slab.rearHips = {0.36f, 0.67f, -0.981f};
    slab.tailpipe = {-0.44f, 0.165f, -2.22f};
    slab.paints = {{0.03f, 0.03f, 0.032f}, {0.10f, 0.13f, 0.22f}, {0.38f, 0.42f, 0.36f}, {0.29f, 0.29f, 0.27f},
                   {0.24f, 0.05f, 0.06f},  {0.20f, 0.29f, 0.24f}, {0.55f, 0.53f, 0.45f}, {0.27f, 0.36f, 0.45f}};
    slab.physics.mass = 1450.0f;
    slab.physics.engineTorque = 210.0f;
    slab.physics.redlineRpm = 4200.0f;
    slab.physics.shiftUpRpm = 3300.0f;
    slab.physics.gearRatios = {2.819f, 1.604f, 1.0f};
    slab.physics.reverseRatio = -3.625f;
    slab.physics.finalDrive = 3.73f;
    slab.sound = EngineSound::V8;
    slab.cylinders = 8;
    slab.vehicleClass = VehicleClass::Classic;
    list.push_back(slab);

    // A 1954 luxury sedan: 216.4 x 79.8 x 62.1 in on 129 in, a 331 cu in V8 (230 hp, 330 lb-ft), four-speed automatic.
    CarDesign grand = base;
    grand.make = "Regent";
    grand.model = "Sovereign";
    grand.slug = "regent-sovereign";
    grand.madeFrom = 1954;
    grand.madeTo = 1956;
    grand.share = 0.10f;
    grand.length = 5.497f; grand.width = 2.027f; grand.frontOverhang = 0.885f; grand.wheelbase = 3.277f;
    grand.wheelRadius = 0.368f; grand.tyreWidth = 0.203f; grand.frontTrack = 1.524f; grand.rearTrack = 1.603f;
    grand.whitewall = 0.065f;
    grand.clearance = 0.225f; grand.bumperFront = 0.35f; grand.bumperRear = 0.35f;
    grand.beltFront = 0.99f; grand.beltRear = 0.985f; grand.noseHeight = 0.95f; grand.cowlHeight = 1.07f;
    grand.deckHeight = 1.045f; grand.tailHeight = 0.97f; grand.roofHeight = 1.578f;
    grand.windshieldBase = 1.82f; grand.roofFront = 2.27f; grand.roofBack = 3.88f; grand.backlightBase = 4.35f;
    grand.tumblehome = 0.67f; grand.noseRake = 0.04f; grand.tailRake = 0.03f;
    grand.driverHips = {0.40f, 0.63f, -0.122f};
    grand.rearHips = {0.40f, 0.64f, -1.032f};
    grand.tailpipe = {-0.50f, 0.155f, -2.45f};
    grand.paints = {{0.03f, 0.03f, 0.032f}, {0.10f, 0.13f, 0.24f}, {0.55f, 0.63f, 0.68f}, {0.80f, 0.77f, 0.66f},
                    {0.27f, 0.07f, 0.07f},  {0.36f, 0.46f, 0.40f}, {0.42f, 0.42f, 0.43f}};
    grand.metallicShare = 0.3f;
    grand.physics.mass = 1990.0f;
    grand.physics.engineTorque = 390.0f;
    grand.physics.redlineRpm = 4800.0f;
    grand.physics.shiftUpRpm = 3900.0f;
    grand.physics.shiftTime = 0.4f;
    grand.physics.gearRatios = {3.89f, 2.634f, 1.45f, 1.0f};
    grand.physics.reverseRatio = -4.304f;
    grand.physics.finalDrive = 3.07f;
    grand.physics.frontalArea = 2.6f;
    grand.physics.brakeTorque = 2200.0f;
    grand.sound = EngineSound::V8;
    grand.cylinders = 8;
    grand.vehicleClass = VehicleClass::Classic;
    list.push_back(grand);

    // A 1941-48 four-door with separate fenders: 197.8 in on 116 in, 3,155 lb, a 216 cu in six (90 hp).
    CarDesign old = base;
    old.make = "Garland";
    old.model = "Fleetway";
    old.slug = "garland-fleetway";
    old.madeFrom = 1941; // hardly any were built between February 1942 and the end of 1945
    old.madeTo = 1948;
    old.share = 0.75f;
    old.length = 5.023f; old.width = 1.850f; old.frontOverhang = 0.840f; old.wheelbase = 2.946f;
    old.wheelRadius = 0.358f; old.tyreWidth = 0.152f; old.rimRadius = 0.208f; old.frontTrack = 1.463f; old.rearTrack = 1.524f;
    old.clearance = 0.275f; old.bumperFront = 0.42f; old.bumperRear = 0.42f;
    old.beltFront = 1.09f; old.beltRear = 1.08f; old.noseHeight = 1.02f; old.cowlHeight = 1.18f;
    old.deckHeight = 1.14f; old.tailHeight = 0.92f; old.roofHeight = 1.69f;
    old.windshieldBase = 1.76f; old.roofFront = 2.10f; old.roofBack = 3.64f; old.backlightBase = 4.02f;
    old.tumblehome = 0.60f; old.planRoundness = 4.0f; old.noseRake = 0.10f; old.tailRake = 0.10f;
    old.driverHips = {0.33f, 0.72f, -0.149f};
    old.rearHips = {0.33f, 0.73f, -0.959f};
    old.tailpipe = {-0.42f, 0.205f, -2.21f};
    old.paints = {{0.03f, 0.03f, 0.032f}, {0.09f, 0.12f, 0.20f}, {0.22f, 0.26f, 0.21f}, {0.28f, 0.28f, 0.26f},
                  {0.22f, 0.05f, 0.05f},  {0.33f, 0.29f, 0.23f}, {0.17f, 0.25f, 0.24f}};
    old.metallicShare = 0.0f;
    old.physics.mass = 1470.0f;
    old.physics.engineTorque = 200.0f;
    old.physics.redlineRpm = 3900.0f;
    old.physics.shiftUpRpm = 3000.0f;
    old.physics.finalDrive = 4.11f;
    old.physics.dragCoefficient = 0.55f;
    old.physics.centerOfMassHeight = 0.60f;
    old.physics.brakeTorque = 1600.0f;
    old.vehicleClass = VehicleClass::Classic;
    list.push_back(old);

    // The police's: the 1955 sedan with the 292 cu in V8 (188 hp) and short axle its maker's rivals sold as a
    // police package, and before it the prewar shape. Black with white front doors and roof.
    CarDesign patrol = sedan;
    patrol.model = "Crestway Patrol";
    patrol.slug = "garland-crestway-patrol";
    patrol.duty = Livery::Police;
    patrol.share = 0.0f; // not in everyday traffic
    patrol.whitewall = 0.0f;
    patrol.beacon = {0.0f, 1.545f, 0.5f * patrol.length - 2.72f};
    patrol.paints = {{0.03f, 0.03f, 0.032f}};
    patrol.metallicShare = 0.0f;
    patrol.physics.mass = 1600.0f;
    patrol.physics.engineTorque = 345.0f;
    patrol.physics.redlineRpm = 5000.0f;
    patrol.physics.shiftUpRpm = 4400.0f;
    patrol.physics.finalDrive = 3.73f;
    patrol.sound = EngineSound::V8;
    patrol.cylinders = 8;
    // Its body (assets/cars/garland-crestway-patrol) is drawn 5.084 m long, with its bumpers: the design's length follows it, its axles
    // where they were.
    patrol.frontOverhang += 0.5f * (5.084f - patrol.length);
    patrol.length = 5.084f;
    patrol.vehicleClass = VehicleClass::Emergency;
    list.push_back(patrol);

    CarDesign oldPatrol = old;
    oldPatrol.model = "Fleetway Patrol";
    oldPatrol.slug = "garland-fleetway-patrol";
    oldPatrol.duty = Livery::Police;
    oldPatrol.share = 0.0f;
    oldPatrol.beacon = {0.0f, 1.672f, 0.5f * oldPatrol.length - 2.75f};
    oldPatrol.paints = {{0.03f, 0.03f, 0.032f}};
    oldPatrol.physics.mass = 1540.0f;
    // Its body (assets/cars/garland-fleetway-patrol) is drawn 5.122 m long, with its bumpers: the design's length follows it, its axles
    // where they were.
    oldPatrol.frontOverhang += 0.5f * (5.122f - oldPatrol.length);
    oldPatrol.length = 5.122f;
    oldPatrol.width = 1.845f; // its body, 1.85 m over the fenders at the widest point
    oldPatrol.vehicleClass = VehicleClass::Emergency;
    list.push_back(oldPatrol);

    // The ambulance: the station wagon in white, as smaller towns bought them.
    CarDesign ambulance = wagon;
    ambulance.model = "Crestway Ambulance";
    ambulance.slug = "garland-crestway-ambulance";
    ambulance.duty = Livery::Ambulance;
    ambulance.share = 0.0f;
    ambulance.whitewall = 0.0f;
    ambulance.beacon = {0.0f, 1.545f, 0.5f * ambulance.length - 2.40f};
    ambulance.paints = {{0.86f, 0.86f, 0.83f}};
    ambulance.metallicShare = 0.0f;
    ambulance.physics.mass = 1700.0f;
    // Its body (assets/cars/garland-crestway-ambulance) is drawn 5.122 m long, with its bumpers: the design's length follows it, its axles
    // where they were.
    ambulance.frontOverhang += 0.5f * (5.122f - ambulance.length);
    ambulance.length = 5.122f;
    ambulance.vehicleClass = VehicleClass::Emergency;
    list.push_back(ambulance);

    // A 1955 half-ton stepside pickup: 185.7 in on 114 in, tracks 60.5 and 61 in, the car's six.
    CarDesign truck = base;
    truck.make = "Garland";
    truck.model = "Hauler";
    truck.slug = "garland-hauler";
    truck.style = BodyStyle::Pickup;
    truck.madeFrom = 1955;
    truck.madeTo = 1959;
    truck.share = 0.42f; // farm country: more trucks than the nation bought
    truck.bed = true;
    truck.twoDoors = true;
    truck.length = 4.717f; truck.width = 1.910f; truck.frontOverhang = 0.760f; truck.wheelbase = 2.896f;
    truck.wheelRadius = 0.362f; truck.tyreWidth = 0.170f; truck.frontTrack = 1.537f; truck.rearTrack = 1.549f;
    truck.clearance = 0.40f; truck.bumperFront = 0.48f; truck.bumperRear = 0.50f;
    truck.beltFront = 1.19f; truck.beltRear = 1.06f; truck.noseHeight = 1.11f; truck.cowlHeight = 1.24f;
    truck.deckHeight = 1.06f; truck.tailHeight = 1.06f; truck.roofHeight = 1.85f;
    truck.windshieldBase = 1.28f; truck.roofFront = 1.60f; truck.roofBack = 2.48f; truck.backlightBase = 2.62f;
    truck.tumblehome = 0.71f; truck.noseRake = 0.03f; truck.tailRake = 0.0f;
    truck.driverHips = {0.38f, 0.92f, 0.179f};
    truck.tailpipe = {-0.60f, 0.35f, -2.06f};
    truck.paints = {{0.16f, 0.27f, 0.19f}, {0.10f, 0.16f, 0.28f}, {0.50f, 0.06f, 0.05f}, {0.03f, 0.03f, 0.032f},
                    {0.36f, 0.48f, 0.56f}, {0.80f, 0.76f, 0.62f}, {0.26f, 0.45f, 0.43f}, {0.40f, 0.41f, 0.40f}};
    truck.metallicShare = 0.0f;
    truck.physics.mass = 1540.0f;
    truck.physics.engineTorque = 240.0f;
    truck.physics.shiftUpRpm = 3300.0f;
    truck.physics.finalDrive = 3.90f;
    truck.physics.dragCoefficient = 0.55f;
    truck.physics.frontalArea = 2.9f;
    truck.physics.centerOfMassHeight = 0.64f;
    truck.physics.centerOfMassForward = 0.28f;
    truck.physics.frontSpringHz = 1.35f; // leaves at both ends
    truck.physics.rearSpringHz = 1.65f;
    truck.vehicleClass = VehicleClass::Classic;
    list.push_back(truck);

    // Old Shy Town's squad car (timetravel/TimeCarEgg.h): a 1926 five-passenger sedan as the police bought them,
    // 179 in on a 120 in wheelbase, 6 ft 3 in tall on 31 x 5.25 balloons, a straight eight of about 85 hp, three
    // speeds. Black, POLICE in gold leaf on the doors, a bell siren on the fender and no roof beacon yet.
    CarDesign squad = old;
    squad.make = "Halden";
    squad.model = "Eight Police";
    squad.slug = "halden-eight-police";
    squad.duty = Livery::Police;
    squad.madeFrom = 1924;
    squad.madeTo = 1931;
    squad.share = 0.0f;
    squad.length = 4.55f; squad.width = 1.76f; squad.frontOverhang = 0.62f; squad.wheelbase = 3.05f;
    squad.wheelRadius = 0.395f; squad.tyreWidth = 0.135f; squad.rimRadius = 0.27f; squad.frontTrack = 1.42f; squad.rearTrack = 1.42f;
    squad.clearance = 0.30f; squad.bumperFront = 0.56f; squad.bumperRear = 0.56f;
    squad.beltFront = 1.30f; squad.beltRear = 1.30f; squad.noseHeight = 1.20f; squad.cowlHeight = 1.32f;
    squad.deckHeight = 1.33f; squad.tailHeight = 1.25f; squad.roofHeight = 1.84f;
    squad.windshieldBase = 1.80f; squad.roofFront = 1.84f; squad.roofBack = 4.05f; squad.backlightBase = 4.10f;
    squad.tumblehome = 0.92f; squad.planRoundness = 8.0f; squad.noseRake = 0.0f; squad.tailRake = 0.02f;
    squad.driverHips = {0.33f, 0.98f, 2.275f - 2.50f};
    squad.rearHips = {0.33f, 0.98f, 2.275f - 3.45f};
    squad.tailpipe = {-0.42f, 0.40f, -2.20f};
    squad.beacon = glm::vec3(0.0f);
    squad.paints = {{0.03f, 0.03f, 0.032f}};
    squad.metallicShare = 0.0f;
    squad.physics.mass = 1720.0f;
    squad.physics.engineTorque = 240.0f;
    squad.physics.redlineRpm = 3400.0f;
    squad.physics.shiftUpRpm = 2900.0f;
    squad.physics.shiftTime = 0.6f;
    squad.physics.gearRatios = {3.0f, 1.7f, 1.0f};
    squad.physics.reverseRatio = -3.6f;
    squad.physics.finalDrive = 4.4f;
    squad.physics.dragCoefficient = 0.78f;
    squad.physics.frontalArea = 2.7f;
    squad.physics.centerOfMassHeight = 0.72f;
    squad.physics.brakeTorque = 1100.0f; // drums on all four wheels, new that year
    squad.cylinders = 8;
    // Its body (assets/cars/halden-eight-police) is drawn 4.662 m long, with its bumpers: the design's length follows it, its axles
    // where they were.
    squad.frontOverhang += 0.5f * (4.662f - squad.length);
    squad.length = 4.662f;
    squad.vehicleClass = VehicleClass::Emergency;
    list.push_back(squad);
}

std::vector<CarDesign> makeCatalogue()
{
    using redline::physics::DriveLayout;
    std::vector<CarDesign> list;

    { // A family sedan: the most common car in Shy Town.
        CarDesign d;
        d.make = "Hoshida";
        d.model = "Serene";
        d.style = BodyStyle::Sedan;
        d.paints = everydayPaints();
        d.physics.mass = 1560.0f;
        d.physics.drive = DriveLayout::FrontWheel;
        d.physics.engineTorque = 250.0f;
        d.physics.redlineRpm = 6600.0f;
        d.physics.gearRatios = {3.3f, 2.1f, 1.45f, 1.1f, 0.87f, 0.69f};
        d.physics.finalDrive = 3.9f;
        d.physics.centerOfMassForward = 0.25f;
        d.sound = EngineSound::Inline4;
        d.cylinders = 4;
        d.slug = "toyoyo-calmly"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Sedan;
        list.push_back(d);
    }
    { // A small hatchback.
        CarDesign d;
        d.make = "Sorano";
        d.model = "Pace";
        d.style = BodyStyle::Hatchback;
        d.length = 4.40f; d.width = 1.80f; d.frontOverhang = 0.90f; d.wheelbase = 2.70f;
        d.wheelRadius = 0.32f; d.rimRadius = 0.22f; d.tyreWidth = 0.215f; d.frontTrack = 1.55f; d.rearTrack = 1.56f;
        d.clearance = 0.14f; d.bumperFront = 0.24f; d.bumperRear = 0.30f;
        d.beltFront = 0.90f; d.beltRear = 1.00f; d.noseHeight = 0.70f; d.cowlHeight = 0.95f;
        d.deckHeight = 1.00f; d.tailHeight = 0.98f; d.roofHeight = 1.43f;
        d.windshieldBase = 1.48f; d.roofFront = 2.28f; d.roofBack = 3.78f; d.backlightBase = 4.30f;
        d.tumblehome = 0.74f; d.planRoundness = 4.5f; d.noseRake = 0.14f; d.tailRake = 0.12f;
        d.spokes = 10;
        d.paints = everydayPaints();
        d.paints.push_back({0.75f, 0.12f, 0.06f});
        d.physics.mass = 1330.0f;
        d.physics.drive = DriveLayout::FrontWheel;
        d.physics.engineTorque = 190.0f;
        d.physics.redlineRpm = 7000.0f;
        d.physics.shiftUpRpm = 6200.0f;
        d.physics.gearRatios = {3.6f, 2.1f, 1.45f, 1.1f, 0.88f, 0.72f};
        d.physics.finalDrive = 4.1f;
        d.physics.centerOfMassForward = 0.22f;
        d.physics.frontalArea = 2.1f;
        d.sound = EngineSound::Inline4;
        d.slug = "hondont-civic-duty"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Compact;
        list.push_back(d);
    }
    { // A big American muscle sedan with a V8.
        CarDesign d;
        d.make = "Halden";
        d.model = "Brawler";
        d.style = BodyStyle::Muscle;
        d.length = 5.10f; d.width = 1.90f; d.frontOverhang = 0.98f; d.wheelbase = 3.05f;
        d.wheelRadius = 0.35f; d.rimRadius = 0.255f; d.tyreWidth = 0.245f; d.frontTrack = 1.62f; d.rearTrack = 1.63f;
        d.clearance = 0.13f; d.bumperFront = 0.24f; d.bumperRear = 0.30f;
        d.beltFront = 0.93f; d.beltRear = 0.97f; d.noseHeight = 0.82f; d.cowlHeight = 1.00f;
        d.deckHeight = 1.03f; d.tailHeight = 1.00f; d.roofHeight = 1.46f;
        d.windshieldBase = 1.98f; d.roofFront = 2.78f; d.roofBack = 3.55f; d.backlightBase = 4.22f;
        d.tumblehome = 0.74f; d.planRoundness = 8.0f; d.noseRake = 0.04f; d.tailRake = 0.03f;
        d.spokes = 5;
        d.rimColor = {0.16f, 0.16f, 0.17f};
        d.redCalipers = true;
        d.paints = {{0.05f, 0.05f, 0.055f}, {0.62f, 0.04f, 0.04f}, {0.93f, 0.93f, 0.92f}, {0.25f, 0.26f, 0.28f},
                    {0.06f, 0.18f, 0.45f}, {0.85f, 0.42f, 0.04f}, {0.22f, 0.30f, 0.18f}};
        d.physics.mass = 1950.0f;
        d.physics.drive = DriveLayout::RearWheel;
        d.physics.engineTorque = 640.0f;
        d.physics.redlineRpm = 6200.0f;
        d.physics.shiftUpRpm = 5600.0f;
        d.physics.gearRatios = {4.7f, 3.13f, 2.1f, 1.67f, 1.29f, 1.0f, 0.84f, 0.67f};
        d.physics.finalDrive = 2.62f;
        d.physics.centerOfMassForward = 0.20f;
        d.physics.rearGrip = 0.97f;
        d.physics.frontalArea = 2.35f;
        d.physics.brakeTorque = 2800.0f;
        d.sound = EngineSound::V8;
        d.cylinders = 8;
        d.slug = "dodgy-chargeback"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Muscle;
        list.push_back(d);
    }
    { // A full-size SUV (the city's police use it too, one day).
        CarDesign d;
        d.make = "Garland";
        d.model = "Trailmaster";
        d.style = BodyStyle::SUV;
        d.length = 5.05f; d.width = 2.00f; d.frontOverhang = 0.92f; d.wheelbase = 3.02f;
        d.wheelRadius = 0.38f; d.rimRadius = 0.25f; d.tyreWidth = 0.255f; d.frontTrack = 1.70f; d.rearTrack = 1.70f;
        d.clearance = 0.21f; d.bumperFront = 0.34f; d.bumperRear = 0.40f;
        d.beltFront = 1.12f; d.beltRear = 1.20f; d.noseHeight = 1.00f; d.cowlHeight = 1.20f;
        d.deckHeight = 1.17f; d.tailHeight = 1.13f; d.roofHeight = 1.78f;
        d.windshieldBase = 1.45f; d.roofFront = 2.22f; d.roofBack = 4.78f; d.backlightBase = 4.98f;
        d.tumblehome = 0.84f; d.planRoundness = 7.0f; d.noseRake = 0.10f; d.tailRake = 0.10f;
        d.blackCladding = true;
        d.spokes = 6;
        d.paints = everydayPaints();
        d.physics.mass = 2080.0f;
        d.physics.drive = DriveLayout::AllWheel;
        d.physics.engineTorque = 430.0f;
        d.physics.redlineRpm = 6200.0f;
        d.physics.gearRatios = {4.7f, 2.99f, 2.15f, 1.77f, 1.52f, 1.28f, 1.0f, 0.85f, 0.69f, 0.64f};
        d.physics.finalDrive = 3.58f;
        d.physics.centerOfMassHeight = 0.68f;
        d.physics.centerOfMassForward = 0.15f;
        d.physics.frontalArea = 2.9f;
        d.physics.dragCoefficient = 0.38f;
        d.physics.suspensionTravel = 0.28f;
        d.physics.antiRollStiffness = 20000.0f;
        d.physics.frontSpringHz = 1.3f;
        d.physics.rearSpringHz = 1.4f;
        d.physics.brakeTorque = 2900.0f;
        d.sound = EngineSound::V6;
        d.cylinders = 6;
        d.slug = "fraud-exploiter"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::OffRoad;
        list.push_back(d);
    }
    { // A full-size pickup truck.
        CarDesign d;
        d.make = "Garland";
        d.model = "G-1500";
        d.style = BodyStyle::Pickup;
        d.length = 5.90f; d.width = 2.03f; d.frontOverhang = 0.95f; d.wheelbase = 3.68f;
        d.wheelRadius = 0.40f; d.rimRadius = 0.255f; d.tyreWidth = 0.265f; d.frontTrack = 1.74f; d.rearTrack = 1.74f;
        d.clearance = 0.24f; d.bumperFront = 0.40f; d.bumperRear = 0.50f;
        d.beltFront = 1.24f; d.beltRear = 1.26f; d.noseHeight = 1.14f; d.cowlHeight = 1.30f;
        d.deckHeight = 1.24f; d.tailHeight = 1.24f; d.roofHeight = 1.95f;
        d.windshieldBase = 1.78f; d.roofFront = 2.42f; d.roofBack = 3.22f; d.backlightBase = 3.32f;
        d.tumblehome = 0.86f; d.planRoundness = 9.0f; d.noseRake = 0.04f; d.tailRake = 0.0f;
        d.blackCladding = true;
        d.chromeTrim = true;
        d.bed = true;
        d.spokes = 6;
        d.paints = everydayPaints();
        d.paints.push_back({0.45f, 0.06f, 0.05f});
        d.physics.mass = 2300.0f;
        d.physics.drive = DriveLayout::RearWheel;
        d.physics.engineTorque = 560.0f;
        d.physics.redlineRpm = 6000.0f;
        d.physics.shiftUpRpm = 5200.0f;
        d.physics.gearRatios = {4.7f, 2.99f, 2.15f, 1.77f, 1.52f, 1.28f, 1.0f, 0.85f, 0.69f, 0.64f};
        d.physics.finalDrive = 3.55f;
        d.physics.centerOfMassHeight = 0.72f;
        d.physics.centerOfMassForward = 0.55f;
        d.physics.frontalArea = 3.2f;
        d.physics.dragCoefficient = 0.42f;
        d.physics.suspensionTravel = 0.30f;
        d.physics.antiRollStiffness = 30000.0f;
        d.physics.rearAntiRollShare = 0.0f; // leaf springs out back and no bar: the empty bed's light enough already
        d.physics.frontSpringHz = 1.35f;
        d.physics.rearSpringHz = 1.6f;
        d.physics.rearGrip = 0.95f;
        d.physics.brakeTorque = 3000.0f;
        d.sound = EngineSound::V8;
        d.cylinders = 8;
        d.slug = "fraud-f-1500"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Pickup;
        list.push_back(d);
    }
    { // A rear-engined sports coupe.
        CarDesign d;
        d.make = "Albrecht";
        d.model = "920 Kestrel";
        d.style = BodyStyle::Coupe;
        d.length = 4.52f; d.width = 1.86f; d.frontOverhang = 0.95f; d.wheelbase = 2.45f;
        d.wheelRadius = 0.34f; d.rimRadius = 0.255f; d.tyreWidth = 0.265f; d.frontTrack = 1.58f; d.rearTrack = 1.56f;
        d.clearance = 0.11f; d.bumperFront = 0.18f; d.bumperRear = 0.26f;
        d.beltFront = 0.84f; d.beltRear = 0.92f; d.noseHeight = 0.60f; d.cowlHeight = 0.86f;
        d.deckHeight = 0.97f; d.tailHeight = 0.90f; d.roofHeight = 1.30f;
        d.windshieldBase = 1.42f; d.roofFront = 2.12f; d.roofBack = 2.62f; d.backlightBase = 3.80f;
        d.tumblehome = 0.70f; d.planRoundness = 3.6f; d.noseRake = 0.16f; d.tailRake = 0.10f;
        d.twoDoors = true;
        d.spokes = 5;
        d.rimColor = {0.55f, 0.56f, 0.58f};
        d.rimRoughness = 0.15f;
        d.redCalipers = true;
        d.paints = {{0.93f, 0.93f, 0.92f}, {0.05f, 0.05f, 0.055f}, {0.65f, 0.03f, 0.03f}, {0.62f, 0.63f, 0.65f},
                    {0.85f, 0.70f, 0.05f}, {0.10f, 0.25f, 0.55f}, {0.30f, 0.45f, 0.30f}};
        d.metallicShare = 0.7f;
        d.physics.mass = 1500.0f;
        d.physics.drive = DriveLayout::RearWheel;
        d.physics.engineTorque = 470.0f;
        d.physics.redlineRpm = 7500.0f;
        d.physics.shiftUpRpm = 7100.0f;
        d.physics.shiftDownRpm = 3600.0f;
        d.physics.gearRatios = {3.75f, 2.38f, 1.72f, 1.34f, 1.11f, 0.96f, 0.84f};
        d.physics.finalDrive = 3.44f;
        d.physics.centerOfMassHeight = 0.42f;
        d.physics.centerOfMassForward = -0.45f; // engine behind the rear axle line
        d.physics.frontGrip = 1.08f;
        d.physics.rearGrip = 1.12f;
        d.physics.frontalArea = 2.0f;
        d.physics.dragCoefficient = 0.30f;
        d.physics.suspensionTravel = 0.18f;
        d.physics.frontSpringHz = 1.9f;
        d.physics.rearSpringHz = 2.0f;
        d.physics.antiRollStiffness = 26000.0f;
        d.physics.brakeTorque = 3200.0f;
        d.sound = EngineSound::Flat6;
        d.cylinders = 6;
        d.slug = "porch-912-carrion"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Sports;
        list.push_back(d);
    }
    { // A German-style luxury sedan.
        CarDesign d;
        d.make = "Rhenwald";
        d.model = "R5";
        d.style = BodyStyle::Sedan;
        d.length = 4.96f; d.width = 1.87f; d.frontOverhang = 0.86f; d.wheelbase = 2.98f;
        d.wheelRadius = 0.34f; d.rimRadius = 0.24f; d.tyreWidth = 0.245f; d.frontTrack = 1.60f; d.rearTrack = 1.62f;
        d.clearance = 0.14f; d.bumperFront = 0.24f; d.bumperRear = 0.30f;
        d.beltFront = 0.95f; d.beltRear = 1.00f; d.noseHeight = 0.76f; d.cowlHeight = 1.00f;
        d.deckHeight = 1.05f; d.tailHeight = 0.99f; d.roofHeight = 1.47f;
        d.windshieldBase = 1.82f; d.roofFront = 2.58f; d.roofBack = 3.50f; d.backlightBase = 4.12f;
        d.tumblehome = 0.75f; d.planRoundness = 6.0f; d.noseRake = 0.09f; d.tailRake = 0.06f;
        d.chromeTrim = true;
        d.spokes = 10;
        d.paints = {{0.05f, 0.05f, 0.055f}, {0.93f, 0.93f, 0.92f}, {0.30f, 0.31f, 0.33f}, {0.05f, 0.10f, 0.25f},
                    {0.62f, 0.63f, 0.65f}, {0.32f, 0.08f, 0.10f}};
        d.metallicShare = 0.85f;
        d.physics.mass = 1800.0f;
        d.physics.drive = DriveLayout::RearWheel;
        d.physics.engineTorque = 450.0f;
        d.physics.redlineRpm = 6800.0f;
        d.physics.gearRatios = {5.0f, 3.2f, 2.14f, 1.72f, 1.31f, 1.0f, 0.82f, 0.64f};
        d.physics.finalDrive = 2.81f;
        d.physics.centerOfMassForward = 0.02f;
        d.physics.frontalArea = 2.25f;
        d.physics.dragCoefficient = 0.27f;
        d.sound = EngineSound::Inline6;
        d.cylinders = 6;
        d.slug = "bmv-5-serious"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Sedan;
        list.push_back(d);
    }
    { // An electric sedan: no grille, one gear, instant torque.
        CarDesign d;
        d.make = "Voltaic";
        // vvslov's handed-over saloon (NewSetCars.h). Not "Arc": the Collection's 2024 Voltaic is the Arc 2024.
        d.model = "Lumen";
        d.style = BodyStyle::Sedan;
        d.length = 4.72f; d.width = 1.85f; d.frontOverhang = 0.86f; d.wheelbase = 2.88f;
        d.wheelRadius = 0.34f; d.rimRadius = 0.24f; d.tyreWidth = 0.235f; d.frontTrack = 1.58f; d.rearTrack = 1.58f;
        d.clearance = 0.14f; d.bumperFront = 0.22f; d.bumperRear = 0.30f;
        d.beltFront = 0.92f; d.beltRear = 0.98f; d.noseHeight = 0.70f; d.cowlHeight = 0.96f;
        d.deckHeight = 1.02f; d.tailHeight = 0.98f; d.roofHeight = 1.44f;
        d.windshieldBase = 1.38f; d.roofFront = 2.30f; d.roofBack = 3.25f; d.backlightBase = 4.10f;
        d.tumblehome = 0.74f; d.planRoundness = 4.5f; d.noseRake = 0.16f; d.tailRake = 0.07f;
        d.grille = false;
        d.spokes = 5;
        d.rimColor = {0.2f, 0.2f, 0.21f};
        d.paints = {{0.93f, 0.93f, 0.92f}, {0.05f, 0.05f, 0.055f}, {0.62f, 0.63f, 0.65f}, {0.55f, 0.04f, 0.05f},
                    {0.07f, 0.16f, 0.42f}};
        d.physics.mass = 1850.0f;
        d.physics.drive = redline::physics::DriveLayout::AllWheel;
        d.physics.engineTorque = 470.0f;
        d.physics.idleRpm = 300.0f;
        d.physics.redlineRpm = 16000.0f;
        d.physics.gearRatios = {1.0f};
        d.physics.reverseRatio = -1.0f;
        d.physics.finalDrive = 9.0f;
        d.physics.shiftUpRpm = 17000.0f;
        d.physics.shiftDownRpm = 100.0f;
        d.physics.centerOfMassHeight = 0.42f; // batteries in the floor
        d.physics.centerOfMassForward = 0.0f;
        d.physics.frontalArea = 2.2f;
        d.physics.dragCoefficient = 0.23f;
        d.sound = EngineSound::Electric;
        d.cylinders = 0;
        d.slug = "tezla-model-ex"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Sedan;
        list.push_back(d);
    }

    // ---- The emergency services (after the everyday cars: traffic never picks these) ----
    { // Shy Town P.D.'s patrol car: the muscle sedan with a police package.
        CarDesign d = list[2];
        d.model = "Brawler Pursuit";
        d.livery = Livery::Police;
        d.paints = {{1.0f, 1.0f, 1.0f}};
        d.metallicShare = 0.0f;
        d.rimColor = {0.08f, 0.08f, 0.09f};
        d.spokes = 7;
        d.redCalipers = false;
        d.physics.engineTorque = 700.0f;
        d.physics.mass = 2050.0f;
        d.physics.frontGrip = 1.05f;
        d.physics.rearGrip = 1.02f;
        d.slug = "dodgy-chargeback-pursuit"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Emergency;
        list.push_back(d);
    }
    { // The ambulance: a box-bodied van (the box is the van's tall greenhouse, painted over behind the cab).
        CarDesign d;
        d.make = "Garland";
        d.model = "Haulmate Ambulance";
        d.style = BodyStyle::SUV;
        d.livery = Livery::Ambulance;
        d.length = 6.70f; d.width = 2.24f; d.frontOverhang = 0.98f; d.wheelbase = 4.05f;
        d.wheelRadius = 0.40f; d.rimRadius = 0.24f; d.tyreWidth = 0.245f; d.frontTrack = 1.80f; d.rearTrack = 1.84f;
        d.clearance = 0.22f; d.bumperFront = 0.42f; d.bumperRear = 0.55f;
        d.beltFront = 1.30f; d.beltRear = 1.32f; d.noseHeight = 1.15f; d.cowlHeight = 1.42f;
        d.deckHeight = 1.34f; d.tailHeight = 1.32f; d.roofHeight = 2.78f;
        d.windshieldBase = 1.30f; d.roofFront = 2.05f; d.roofBack = 6.55f; d.backlightBase = 6.66f;
        d.tumblehome = 0.97f; d.planRoundness = 12.0f; d.noseRake = 0.14f; d.tailRake = 0.0f;
        d.blackCladding = true;
        d.spokes = 8;
        d.rimColor = {0.75f, 0.76f, 0.78f};
        d.paints = {{1.0f, 1.0f, 1.0f}};
        d.metallicShare = 0.0f;
        d.physics.mass = 4600.0f;
        d.physics.drive = DriveLayout::RearWheel;
        d.physics.engineTorque = 950.0f;
        d.physics.redlineRpm = 5200.0f;
        d.physics.shiftUpRpm = 4600.0f;
        d.physics.gearRatios = {3.97f, 2.32f, 1.52f, 1.15f, 0.86f, 0.67f};
        d.physics.finalDrive = 4.1f;
        d.physics.centerOfMassHeight = 0.80f;
        d.physics.centerOfMassForward = 0.3f;
        d.physics.frontalArea = 5.4f;
        d.physics.dragCoefficient = 0.48f;
        d.physics.suspensionTravel = 0.24f;
        d.physics.antiRollStiffness = 45000.0f;
        d.physics.maxPitchRollDegrees = 40.0f;
        d.physics.frontSpringHz = 1.45f;
        d.physics.rearSpringHz = 1.65f;
        d.physics.brakeTorque = 6500.0f;
        d.physics.handbrakeTorque = 8000.0f;
        d.sound = EngineSound::V8;
        d.cylinders = 8;
        d.slug = "fraud-econo-lie-ambulance"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Emergency;
        list.push_back(d);
    }
    { // The fire engine: a cab-forward pumper with an equipment body and a ladder on top.
        CarDesign d;
        d.make = "Halberd";
        d.model = "Vanguard XT Pumper";
        d.style = BodyStyle::Pickup;
        d.livery = Livery::FireEngine;
        d.length = 9.60f; d.width = 2.50f; d.frontOverhang = 1.30f; d.wheelbase = 5.00f;
        d.wheelRadius = 0.54f; d.rimRadius = 0.31f; d.tyreWidth = 0.32f; d.frontTrack = 2.06f; d.rearTrack = 1.86f;
        d.clearance = 0.34f; d.bumperFront = 0.55f; d.bumperRear = 0.80f;
        d.beltFront = 1.95f; d.beltRear = 1.95f; d.noseHeight = 1.80f; d.cowlHeight = 1.95f;
        d.deckHeight = 1.90f; d.tailHeight = 1.90f; d.roofHeight = 3.00f;
        d.windshieldBase = 0.32f; d.roofFront = 0.80f; d.roofBack = 2.70f; d.backlightBase = 2.78f;
        d.tumblehome = 0.95f; d.planRoundness = 14.0f; d.noseRake = 0.04f; d.tailRake = 0.0f;
        d.chromeTrim = true;
        d.bed = true;
        d.spokes = 10;
        d.rimColor = {0.85f, 0.86f, 0.88f};
        d.rimRoughness = 0.12f;
        d.paints = {{1.0f, 1.0f, 1.0f}};
        d.metallicShare = 0.0f;
        d.physics.mass = 9500.0f;
        d.physics.drive = DriveLayout::RearWheel;
        d.physics.engineTorque = 2300.0f;
        d.physics.redlineRpm = 2800.0f;
        d.physics.idleRpm = 650.0f;
        d.physics.shiftUpRpm = 2400.0f;
        d.physics.shiftDownRpm = 1200.0f;
        d.physics.gearRatios = {3.49f, 1.86f, 1.41f, 1.0f, 0.75f, 0.65f};
        d.physics.finalDrive = 5.3f;
        // (Low and stiff: the tank, pump and frame sit low, and a game fire engine mustn't tip over in a swerve.)
        d.physics.centerOfMassHeight = 0.80f;
        d.physics.centerOfMassForward = 0.4f;
        d.physics.frontalArea = 7.5f;
        d.physics.dragCoefficient = 0.7f;
        d.physics.suspensionTravel = 0.22f;
        d.physics.antiRollStiffness = 90000.0f;
        d.physics.rearAntiRollShare = 0.8f;
        d.physics.maxPitchRollDegrees = 35.0f; // a game fire engine doesn't end up on its roof
        d.physics.frontSpringHz = 1.5f;
        d.physics.rearSpringHz = 1.7f;
        d.physics.maxSteerDegrees = 40.0f;
        d.physics.brakeTorque = 16000.0f;
        d.physics.handbrakeTorque = 18000.0f;
        d.sound = EngineSound::V8;
        d.cylinders = 6;
        d.slug = "pierced-arrogant-xt-pumper"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Emergency;
        list.push_back(d);
    }

    // ---- The city's trucks (city/): never in everyday traffic either ----
    const CarDesign pumper = list.back();
    { // Streets & Sanitation's garbage truck: a cab-forward rear-loading packer.
        CarDesign d = pumper;
        d.make = "Hollis";
        d.model = "Rear Packer";
        d.livery = Livery::Garbage;
        d.length = 10.20f; d.width = 2.50f; d.frontOverhang = 1.20f; d.wheelbase = 5.30f;
        d.frontTrack = 2.04f; d.rearTrack = 1.86f;
        d.roofHeight = 2.92f;
        d.chromeTrim = false;
        d.spokes = 10;
        d.rimColor = {0.80f, 0.81f, 0.83f};
        d.physics.mass = 13500.0f;
        d.physics.engineTorque = 2600.0f;
        d.physics.centerOfMassHeight = 0.85f;
        d.physics.centerOfMassForward = 0.0f;
        d.physics.frontalArea = 8.0f;
        d.physics.brakeTorque = 19000.0f;
        d.physics.handbrakeTorque = 21000.0f;
        d.slug = "autoscar-xpeditious-packer"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::CityService;
        list.push_back(d);
    }
    { // A street sweeper: short, tall, slow, brooms out front and a hopper behind the cab.
        CarDesign d = pumper;
        d.make = "Kessel";
        d.model = "S3 Sweeper";
        d.livery = Livery::Sweeper;
        d.length = 6.30f; d.width = 2.44f; d.frontOverhang = 1.05f; d.wheelbase = 3.45f;
        d.wheelRadius = 0.46f; d.rimRadius = 0.27f; d.tyreWidth = 0.28f; d.frontTrack = 1.96f; d.rearTrack = 1.84f;
        d.clearance = 0.26f; d.bumperFront = 0.45f; d.bumperRear = 0.60f;
        d.beltFront = 1.70f; d.beltRear = 1.70f; d.noseHeight = 1.50f; d.cowlHeight = 1.70f;
        d.deckHeight = 1.60f; d.tailHeight = 1.60f; d.roofHeight = 2.82f;
        d.windshieldBase = 0.30f; d.roofFront = 0.72f; d.roofBack = 2.15f; d.backlightBase = 2.22f;
        d.chromeTrim = false;
        d.spokes = 8;
        d.physics.mass = 8200.0f;
        d.physics.engineTorque = 1300.0f;
        d.physics.redlineRpm = 2600.0f;
        d.physics.shiftUpRpm = 2300.0f;
        d.physics.centerOfMassHeight = 0.75f;
        d.physics.centerOfMassForward = 0.2f;
        d.physics.frontalArea = 6.2f;
        d.physics.maxSteerDegrees = 45.0f;
        d.physics.brakeTorque = 11000.0f;
        d.physics.handbrakeTorque = 12000.0f;
        d.sound = EngineSound::V6;
        d.cylinders = 6;
        d.slug = "elgone-pelicant-sweeper"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::CityService;
        list.push_back(d);
    }
    { // Calder Road Towing's rollback: a medium-duty conventional cab and a flatbed.
        CarDesign d;
        d.make = "Garland";
        d.model = "G-650 Rollback";
        d.style = BodyStyle::Pickup;
        d.livery = Livery::TowTruck;
        d.length = 8.70f; d.width = 2.44f; d.frontOverhang = 1.05f; d.wheelbase = 4.80f;
        d.wheelRadius = 0.50f; d.rimRadius = 0.29f; d.tyreWidth = 0.29f; d.frontTrack = 2.02f; d.rearTrack = 1.84f;
        d.clearance = 0.30f; d.bumperFront = 0.50f; d.bumperRear = 0.70f;
        d.beltFront = 1.78f; d.beltRear = 1.80f; d.noseHeight = 1.58f; d.cowlHeight = 1.80f;
        d.deckHeight = 1.42f; d.tailHeight = 1.42f; d.roofHeight = 2.62f;
        d.windshieldBase = 1.62f; d.roofFront = 2.20f; d.roofBack = 3.05f; d.backlightBase = 3.12f;
        d.tumblehome = 0.92f; d.planRoundness = 11.0f; d.noseRake = 0.05f; d.tailRake = 0.0f;
        d.blackCladding = true;
        d.chromeTrim = true;
        d.bed = true;
        d.twoDoors = true;
        d.spokes = 10;
        d.rimColor = {0.82f, 0.83f, 0.85f};
        d.paints = {{1.0f, 1.0f, 1.0f}};
        d.metallicShare = 0.0f;
        d.physics.mass = 8800.0f;
        d.physics.drive = DriveLayout::RearWheel;
        d.physics.engineTorque = 1600.0f;
        d.physics.redlineRpm = 3200.0f;
        d.physics.idleRpm = 650.0f;
        d.physics.shiftUpRpm = 2800.0f;
        d.physics.shiftDownRpm = 1300.0f;
        d.physics.gearRatios = {3.49f, 1.86f, 1.41f, 1.0f, 0.75f, 0.65f};
        d.physics.finalDrive = 4.9f;
        d.physics.centerOfMassHeight = 0.75f; // low: a light truck mustn't lift a wheel in a hard turn
        d.physics.centerOfMassForward = 0.5f;
        d.physics.frontalArea = 6.0f;
        d.physics.dragCoefficient = 0.65f;
        d.physics.suspensionTravel = 0.22f;
        d.physics.antiRollStiffness = 80000.0f;
        d.physics.rearAntiRollShare = 0.8f;
        d.physics.maxPitchRollDegrees = 35.0f;
        d.physics.frontSpringHz = 1.5f;
        d.physics.rearSpringHz = 1.7f;
        d.physics.brakeTorque = 14000.0f;
        d.physics.handbrakeTorque = 16000.0f;
        d.sound = EngineSound::V8;
        d.cylinders = 8;
        d.slug = "fraud-f-650-rollback"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::CityService;
        list.push_back(d);
    }
    const CarDesign rollback = list.back();
    { // Dept. of Transportation's pothole truck: the same medium-duty cab with a short dump
      // body and an insulated asphalt hot box on it (the crew shovels hot patch out of its
      // back door), an arrow board folded up behind the cab.
        CarDesign d = rollback;
        d.make = "Northline";
        d.model = "WP Patcher";
        d.livery = Livery::RoadCrew;
        d.chromeTrim = false;
        d.physics.mass = 9600.0f;
        d.slug = "internationale-workstir-patcher"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::CityService;
        list.push_back(d);
    }
    { // Lakeshore Electric's line truck: the same medium-duty cab with a utility body (tool
      // compartments down both sides) and an articulating aerial device on a turret at the
      // back: two booms folded forward over the cab and a fibreglass bucket (the boom and
      // bucket are drawn by the game, city/CityView.cpp, so they can rise).
        CarDesign d = rollback;
        d.make = "Garland";
        d.model = "G-750 Bucket Truck";
        d.livery = Livery::Utility;
        d.chromeTrim = false;
        d.physics.mass = 9600.0f;
        d.slug = "fraud-f-750-halt-tek-bucket"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::CityService;
        list.push_back(d);
    }
    { // Animal Care & Control: a box van, kennel compartments down both sides of the box.
        CarDesign d;
        for (const CarDesign& e : list)
            if (e.livery == Livery::Ambulance)
                d = e;
        d.model = "Haulmate Kennel Van";
        d.livery = Livery::AnimalControl;
        d.length = 6.40f;
        d.roofHeight = 2.62f;
        d.roofBack = 6.25f; d.backlightBase = 6.36f;
        d.physics.mass = 4200.0f;
        d.slug = "fraud-econo-lie-kennel-van"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::CityService;
        list.push_back(d);
    }
    // The building contractors' trucks (city/ConstructionCrews.cpp): the same medium-duty chassis
    // (its handling is known good loaded), with their own bodies. What moves (the dump body, the
    // drum, the crane) is drawn by the game, city/CityView.cpp.
    { // A dump truck for hauling debris out and fill in: a tandem-axle look, a steel dump body.
        CarDesign d = rollback;
        d.make = "Ironhead";
        d.model = "Quarry Dump";
        d.livery = Livery::DumpTruck;
        d.chromeTrim = true;
        d.physics.mass = 9600.0f;
        d.slug = "mack-n-cheese-granite-dump"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Work;
        list.push_back(d);
    }
    { // A ready-mix concrete truck: the drum turning all the way from the plant.
        CarDesign d = rollback;
        d.make = "Stonebridge";
        d.model = "Mixer 10";
        d.livery = Livery::Mixer;
        d.chromeTrim = false;
        d.physics.mass = 9600.0f;
        d.slug = "mcneilus-bueller-bridgemaster-mixer"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Work;
        list.push_back(d);
    }
    { // A boom truck: a telescopic crane on a turret behind the cab, a flatbed for the load.
        CarDesign d = rollback;
        d.make = "Liftway";
        d.model = "40 Boom Truck";
        d.livery = Livery::BoomTruck;
        d.chromeTrim = false;
        d.physics.mass = 9600.0f;
        d.slug = "mani-tex-mex-40124-boom-truck"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Work;
        list.push_back(d);
    }
    { // The Crook County Medical Examiner's removal van: the kennel van's box van (the same chassis
      // and handling), dark, windowless behind the cab, a cot and body bags in the back.
        CarDesign d;
        for (const CarDesign& e : list)
            if (e.livery == Livery::AnimalControl)
                d = e;
        d.make = "Garrity";
        d.model = "3500 Removal Van";
        d.livery = Livery::Coroner;
        d.slug = "chevrolay-excess-3500-removal-van"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::CityService;
        list.push_back(d);
    }
    { // The U.S. Mail's delivery truck: a tall, short box van, the carrier's seat on
      // the right (the kennel van's chassis, cut down).
        CarDesign d;
        for (const CarDesign& e : list)
            if (e.livery == Livery::AnimalControl)
                d = e;
        d.make = "Postline";
        d.model = "NGV Mail Truck";
        d.livery = Livery::Mail;
        d.length = 5.60f; d.wheelbase = 3.55f;
        d.roofHeight = 2.55f;
        d.roofBack = 5.45f; d.backlightBase = 5.56f;
        d.slug = "oshgosh-next-gen-delay-vehicle"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::CityService;
        list.push_back(d);
    }
    { // A conventional (Type C) school bus: the medium-duty cab's hood and windshield with the
      // bus body over and behind it (the body's a kit, below). The line truck's chassis and handling.
        CarDesign d = rollback;
        d.make = "Prairie Coach";
        d.model = "Scholar School Bus";
        d.livery = Livery::SchoolBus;
        d.chromeTrim = false;
        d.physics.mass = 9600.0f;
        d.slug = "blue-bored-vision-school-bus"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Transit;
        list.push_back(d);
    }
    // ---- The Kaskaw National Guard (six stars only; after everything else so no model id moves) ----
    { // A troop truck: the medium-duty chassis, olive drab, a canvas-covered cargo body over
      // benches (the kit, below), big off-road tyres and a lot of torque.
        CarDesign d = rollback;
        d.make = "Ardent Defense";
        d.model = "Troop Carrier";
        d.livery = Livery::Army;
        d.chromeTrim = false;
        d.blackCladding = true;
        d.clearance = 0.42f;
        d.wheelRadius = 0.56f; d.rimRadius = 0.30f; d.tyreWidth = 0.36f;
        d.spokes = 6;
        d.rimColor = {0.16f, 0.18f, 0.12f};
        d.rimRoughness = 0.8f;
        d.physics.mass = 10400.0f;
        d.physics.engineTorque = 1900.0f;
        d.physics.drive = DriveLayout::AllWheel;
        d.sound = EngineSound::V8;
        d.slug = "am-general-ly-hum-drum-troop-carrier"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Military;
        list.push_back(d);
    }
    { // An armoured car: a short, tall, slab-sided box on a heavy 4x4 chassis, slit windows,
      // a turret with a heavy machine gun on the roof (the kit).
        CarDesign d = rollback;
        d.make = "Bastion";
        d.model = "Rampart Armoured Car";
        d.style = BodyStyle::SUV;
        d.livery = Livery::ArmyApc;
        d.twoDoors = false;
        d.bed = false;
        d.chromeTrim = false;
        d.blackCladding = true;
        d.length = 6.10f; d.width = 2.50f; d.frontOverhang = 1.00f; d.wheelbase = 3.70f;
        d.wheelRadius = 0.55f; d.rimRadius = 0.30f; d.tyreWidth = 0.36f; d.frontTrack = 2.06f; d.rearTrack = 2.06f;
        d.clearance = 0.40f; d.bumperFront = 0.58f; d.bumperRear = 0.62f;
        d.beltFront = 1.92f; d.beltRear = 1.98f; d.noseHeight = 1.55f; d.cowlHeight = 1.80f;
        d.deckHeight = 2.50f; d.tailHeight = 2.45f; d.roofHeight = 2.62f;
        d.windshieldBase = 1.35f; d.roofFront = 1.75f; d.roofBack = 5.95f; d.backlightBase = 6.02f;
        d.tumblehome = 0.96f; d.planRoundness = 16.0f; d.noseRake = 0.18f; d.tailRake = 0.02f;
        d.spokes = 6;
        d.rimColor = {0.16f, 0.18f, 0.12f};
        d.rimRoughness = 0.8f;
        d.physics.mass = 8800.0f;
        d.physics.engineTorque = 1700.0f;
        d.physics.drive = DriveLayout::AllWheel;
        d.physics.centerOfMassHeight = 0.85f;
        d.physics.frontalArea = 6.2f;
        d.physics.dragCoefficient = 0.8f;
        d.slug = "lenco-motive-barecat-armoured-car"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Military;
        list.push_back(d);
    }

    // ---- Semis (Cars.h CarSystem::spawnRig): a tractor and three trailers to put behind it ----
    // Sizes from the US federal limits and the common rigs on them: 102 in (2.59 m) wide, 13 ft 6 in
    // (4.11 m) tall, 53 ft (16.15 m) vans with the kingpin 36 in back and the tandem slid to 40 ft
    // kingpin-to-rear-axle, 80,000 lb (36.3 t) gross. Centre-of-mass heights after UMTRI's
    // rollover studies (loaded vans and tankers around 2 m up), which put the steady-turn tipping
    // point of a loaded rig near 0.35-0.45 g, a third of a car's: it rolls from its own weight.
    { // A long-nose sleeper tractor: 6x4 (steer axle + a driven tandem), a big-bore diesel.
        CarDesign d = rollback;
        d.make = "Overland";
        d.model = "590 Hauler";
        d.livery = Livery::SemiTractor;
        d.length = 8.10f; d.width = 2.50f; d.frontOverhang = 0.95f; d.wheelbase = 5.70f;
        d.wheelRadius = 0.52f; d.rimRadius = 0.29f; d.tyreWidth = 0.29f; d.frontTrack = 2.06f; d.rearTrack = 1.83f;
        d.clearance = 0.34f; d.bumperFront = 0.42f; d.bumperRear = 0.92f;
        d.beltFront = 2.08f; d.beltRear = 2.12f; d.noseHeight = 1.58f; d.cowlHeight = 2.00f;
        d.deckHeight = 1.06f; d.tailHeight = 1.06f; d.roofHeight = 3.55f;
        d.windshieldBase = 2.45f; d.roofFront = 2.98f; d.roofBack = 4.78f; d.backlightBase = 4.84f;
        d.tumblehome = 0.90f; d.planRoundness = 9.0f; d.noseRake = 0.18f; d.tailRake = 0.0f;
        d.chromeTrim = true;
        d.blackCladding = false;
        d.bed = true;
        d.twoDoors = true;
        d.spokes = 10;
        d.rimColor = {0.86f, 0.87f, 0.89f};
        d.rimRoughness = 0.10f;
        // Fleet and owner-operator colours: white, red, black, a midnight blue, a dark green, silver.
        d.paints = {{0.96f, 0.96f, 0.95f}, {0.62f, 0.05f, 0.04f}, {0.03f, 0.03f, 0.035f}, {0.06f, 0.10f, 0.28f},
                    {0.06f, 0.22f, 0.12f}, {0.70f, 0.71f, 0.73f}, {0.96f, 0.96f, 0.95f}};
        d.metallicShare = 0.4f;
        d.fifthWheelZ = -2.30f;     // just ahead of the tandem's middle (about 12 in of "slide")
        d.couplingHeight = 1.24f;   // the plate's top
        d.tandemSpread = 1.32f;     // 52 in between the drive axles
        d.duals = true;
        d.physics.mass = 8600.0f;   // a sleeper tractor with fuel and a driver (about 19,000 lb)
        d.physics.drive = DriveLayout::RearWheel;
        d.physics.engineTorque = 2500.0f; // 1,850 lb-ft, a 15 litre diesel
        d.physics.governedSpeed = 108.0f / 3.6f; // a fleet governor (67 mph), like the new set's heavy trucks
        d.physics.idleRpm = 600.0f;
        d.physics.redlineRpm = 2100.0f;
        d.physics.shiftUpRpm = 1750.0f;
        d.physics.shiftDownRpm = 1100.0f;
        d.physics.shiftTime = 0.45f;
        d.physics.clutchStrength = 24.0f;
        d.physics.wheelMass = 160.0f;          // 22.5 in steel wheels and 11R22.5 tyres, the drive axles' in pairs
        // Close-ratio steps like a real 10-18 speed, the crawler gears left out (no one starts in them unladen).
        d.physics.gearRatios = {6.2f, 4.4f, 3.1f, 2.2f, 1.6f, 1.2f, 0.92f, 0.74f};
        d.physics.reverseRatio = -13.0f;
        d.physics.finalDrive = 3.55f;
        d.physics.centerOfMassHeight = 1.10f;
        d.physics.centerOfMassForward = 0.75f; // most of a bare tractor's weight is on the steer axle
        d.physics.frontalArea = 9.5f;          // the whole rig's front (the trailer rides in its wake)
        d.physics.dragCoefficient = 0.62f;
        d.physics.suspensionTravel = 0.24f;
        d.physics.damping = 0.38f;
        d.physics.antiRollStiffness = 60000.0f;
        d.physics.rearAntiRollShare = 0.8f;
        d.physics.maxPitchRollDegrees = 180.0f; // a rig can roll all the way over
        d.physics.frontSpringHz = 1.6f;
        d.physics.rearSpringHz = 1.5f;         // air ride on the drive axles
        d.physics.rearAirRide = true;          // levelling valves: the bags pump up under a trailer's kingpin
        d.physics.maxSteerDegrees = 42.0f;
        d.physics.brakeTorque = 11000.0f;
        d.physics.handbrakeTorque = 26000.0f;  // the spring brakes
        d.sound = EngineSound::Diesel;         // a real big-rig six (sounds/engines/diesel)
        d.cylinders = 6;
        d.slug = "freightlurker-roadhog-590"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::SemiTractor;
        list.push_back(d);
    }
    // The trailers: a box of panels, rails and running gear (buildTrailerModel), not a lofted body.
    auto trailer = [](const char* make, const char* model, Livery livery, float length, float kingpinBack,
                      float tandemFromRear, float emptyMass, float cargo, float comHeight) {
        CarDesign d;
        d.make = make;
        d.model = model;
        d.style = BodyStyle::Pickup;
        d.livery = livery;
        d.length = length; d.width = 2.59f;
        d.wheelRadius = 0.51f; d.rimRadius = 0.29f; d.tyreWidth = 0.28f; d.frontTrack = 1.83f; d.rearTrack = 1.83f;
        d.wheelbase = 1.24f;  // the tandem's two axles, 49 in apart (its "front" and "rear" axle)
        d.frontOverhang = kingpinBack;
        d.fifthWheelZ = length * 0.5f - kingpinBack; // the kingpin
        d.couplingHeight = 1.24f;
        d.duals = true;
        d.spokes = 10;
        d.rimColor = {0.80f, 0.81f, 0.83f};
        d.rimRoughness = 0.2f;
        d.paints = {{0.95f, 0.95f, 0.94f}};
        d.metallicShare = 0.0f;
        d.cargoMass = cargo;
        // The tandem's middle, from the trailer's middle.
        const float tandemZ = -length * 0.5f + tandemFromRear;
        d.physics.trailer = true;
        d.physics.mass = emptyMass + cargo;
        d.physics.centerOfMassHeight = comHeight;
        d.physics.centerOfMassForward = 0.0f; // set from the load's middle below
        d.physics.axleCenter = tandemZ;
        d.physics.engineTorque = 1.0f;
        d.physics.frontalArea = 1.5f;   // what sticks out past the tractor's wake: the top of the nose, the gap
        d.physics.dragCoefficient = 0.8f;
        d.physics.suspensionTravel = 0.22f;
        d.physics.damping = 0.38f;
        d.physics.antiRollStiffness = 90000.0f; // a rigid axle on wide-set air springs
        d.physics.rearAntiRollShare = 0.8f;
        d.physics.maxPitchRollDegrees = 180.0f;
        d.physics.frontSpringHz = 1.5f;
        d.physics.rearSpringHz = 1.5f;
        d.physics.maxSteerDegrees = 0.0f;
        d.physics.brakeTorque = 15000.0f;
        d.physics.handbrakeTorque = 18000.0f;
        d.physics.wheelMass = 180.0f;
        d.sound = EngineSound::Electric; // silent: nothing to hear but the tyres
        d.cylinders = 0;
        return d;
    };
    { // A 53 ft dry van, loaded with general freight (pallets to the roof: the centre of mass sits high).
        CarDesign d = trailer("Tollgate", "Longbox 53", Livery::DryVan, 16.15f, 0.91f, 3.10f, 6800.0f, 16000.0f, 2.05f);
        d.paints = {{0.95f, 0.95f, 0.94f}, {0.95f, 0.95f, 0.94f}, {0.80f, 0.81f, 0.82f}, {0.62f, 0.05f, 0.04f}, {0.06f, 0.14f, 0.40f}};
        d.physics.centerOfMassForward = 0.55f - d.physics.axleCenter; // the load a little ahead of the middle
        d.slug = "great-drain-everlast-53-dry-van"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Trailer;
        list.push_back(d);
    }
    { // A 9,000 gallon gasoline tanker, part full (a delivery's worth gone): the load sloshes.
        CarDesign d = trailer("Tollgate", "Vessel 9000", Livery::Tanker, 12.80f, 0.91f, 1.55f, 4800.0f, 15200.0f, 1.82f);
        d.tankFill = 0.6f;
        d.physics.centerOfMassForward = 0.2f - d.physics.axleCenter;
        d.slug = "heil-mary-petrolia-9200-tanker"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Trailer;
        list.push_back(d);
    }
    { // A 48 ft flatbed: lumber bundles stacked two high, strapped down.
        CarDesign d = trailer("Tollgate", "Plank 48", Livery::Flatbed, 14.63f, 0.91f, 1.70f, 4700.0f, 18000.0f, 2.00f);
        d.paints = {{0.10f, 0.10f, 0.11f}};
        d.physics.centerOfMassForward = 0.3f - d.physics.axleCenter;
        d.slug = "fontainebleh-revoltin-48-flatbed"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Trailer;
        list.push_back(d);
    }
    // A trailer's springs carry only the tandem's share of its weight (the kingpin takes the rest):
    // rate them for that, by levers about the kingpin.
    for (CarDesign& d : list) {
        if (!d.physics.trailer)
            continue;
        const float comZ = d.physics.axleCenter + d.physics.centerOfMassForward;
        const float share = std::clamp((d.fifthWheelZ - comZ) / (d.fifthWheelZ - d.physics.axleCenter), 0.2f, 1.0f);
        d.physics.frontWheelLoad = d.physics.rearWheelLoad = d.physics.mass * share * 0.25f;
    }
    // ---- Winter (S4): Snow Command (after everything else so no model id moves) ----
    { // A Streets & Sanitation plow: the medium-duty cab (its handling is known good loaded),
      // an orange V-box spreader full of rock salt, a reversible blade on a push frame.
        CarDesign d = rollback;
        d.make = "Northline";
        d.model = "7400 Plow";
        d.livery = Livery::SnowPlow;
        d.chromeTrim = false;
        d.physics.mass = 9600.0f; // a full salt box and the blade (the handling file has the same figure)
        d.slug = "internationale-snowstir-7400-plow"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::CityService;
        list.push_back(d);
    }
    // ---- The roster (vehicle V5), after everything else so no model id moves ----
    { // A V12 hybrid supercar: a wedge a hand's width over 1.1 m tall, scissor doors, a carbon
      // splitter, side intakes the size of a suitcase, a diffuser and a wing out back.
      // Measurements from the class (about 4.95 x 2.03 x 1.16 m, 2.78 m wheelbase, ~1,770 kg, a
      // mid-mounted naturally aspirated V12 with three motors, eight-speed twin-clutch, all-drive).
        CarDesign d;
        d.make = "Varenna";
        d.model = "Fulmine";
        d.style = BodyStyle::Coupe;
        d.length = 4.95f; d.width = 2.03f; d.frontOverhang = 1.05f; d.wheelbase = 2.78f;
        d.wheelRadius = 0.355f; d.rimRadius = 0.27f; d.tyreWidth = 0.31f; d.frontTrack = 1.72f; d.rearTrack = 1.70f;
        d.clearance = 0.10f; d.bumperFront = 0.13f; d.bumperRear = 0.22f;
        d.beltFront = 0.76f; d.beltRear = 0.86f; d.noseHeight = 0.50f; d.cowlHeight = 0.80f;
        d.deckHeight = 0.98f; d.tailHeight = 0.90f; d.roofHeight = 1.16f;
        d.windshieldBase = 1.30f; d.roofFront = 2.28f; d.roofBack = 2.72f; d.backlightBase = 4.10f;
        d.tumblehome = 0.62f; d.planRoundness = 5.5f; d.noseRake = 0.30f; d.tailRake = 0.04f;
        d.twoDoors = true;
        d.scissorDoors = true;
        d.spokes = 10;
        d.rimColor = {0.08f, 0.08f, 0.09f};
        d.rimRoughness = 0.25f;
        d.redCalipers = true;
        d.paints = {{0.90f, 0.55f, 0.02f}, {0.30f, 0.62f, 0.10f}, {0.05f, 0.05f, 0.055f}, {0.93f, 0.93f, 0.92f},
                    {0.62f, 0.03f, 0.03f}, {0.10f, 0.25f, 0.62f}, {0.55f, 0.56f, 0.58f}};
        d.metallicShare = 0.6f;
        d.physics.mass = 1770.0f;
        d.physics.drive = DriveLayout::AllWheel;
        d.physics.engineTorque = 900.0f;      // the V12's 725 Nm and the front motors' shove off the line
        d.physics.idleRpm = 1000.0f;
        d.physics.redlineRpm = 9500.0f;
        d.physics.shiftUpRpm = 9200.0f;
        d.physics.shiftDownRpm = 5200.0f;
        d.physics.shiftTime = 0.08f;          // a twin-clutch: next gear's already in
        d.physics.gearRatios = {3.42f, 2.39f, 1.85f, 1.48f, 1.21f, 1.0f, 0.83f, 0.66f};
        d.physics.finalDrive = 3.9f;
        d.physics.centerOfMassHeight = 0.40f;
        d.physics.centerOfMassForward = -0.25f; // the V12 behind the seats
        d.physics.frontGrip = 1.18f;
        d.physics.rearGrip = 1.22f;
        d.physics.frontalArea = 2.05f;
        d.physics.dragCoefficient = 0.37f;    // the wing and the intakes cost it
        d.physics.suspensionTravel = 0.14f;
        d.physics.frontSpringHz = 2.3f;
        d.physics.rearSpringHz = 2.4f;
        d.physics.antiRollStiffness = 42000.0f;
        d.physics.brakeTorque = 4600.0f;      // carbon-ceramic discs
        d.physics.maxSteerDegrees = 30.0f;
        d.sound = EngineSound::V8;            // (becomes the real V12 recording at the end of makeCatalogue)
        d.cylinders = 12;
        d.slug = "lambo-not-revulto"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::Supercar;
        list.push_back(d);
    }
    // ---- Street vendors (after everything else so no model id moves) ----
    { // Mister Melty's ice cream truck: the mail truck's tall, short step van (the kennel van's
      // chassis), white with pastel stripes, a serving window on the kerb side and a cone on the roof.
        CarDesign d;
        for (const CarDesign& e : list)
            if (e.livery == Livery::Mail)
                d = e;
        d.make = "Mister Melty";
        d.model = "Soft-Serve Step Van";
        d.livery = Livery::IceCream;
        d.slug = "mister-melty-soft-serve-step-van"; // its id for good (asset folder, saves), whatever it is called
        d.vehicleClass = VehicleClass::CityService;
        list.push_back(d);
    }
    // ---- TV news live trucks (city/NewsCrews.cpp), one per station ----
    { // The medical examiner's box van (the kennel van's chassis and handling) built up as an
      // ENG live truck: equipment racks and a generator in the box, the mast inside behind the
      // cab, a roof rack. KTV 32's is a satellite truck instead: the dish on the roof.
        CarDesign base;
        for (const CarDesign& e : list)
            if (e.livery == Livery::Coroner)
                base = e;
        const char* models[4] = {"3500 Live Truck (Channel 9)", "3500 Live Truck (Action 7)",
                                 "3500 Live Truck (News 5)", "3500 SNG Truck (KTV 32)"};
        const char* slugs[4] = {"chevrolay-excess-3500-live-truck-wgn-ope-9", "chevrolay-excess-3500-live-truck-eyewitless-7",
                                "chevrolay-excess-3500-live-truck-nbsee-5", "chevrolay-excess-3500-sng-truck-faux-32"}; // ids for good
        for (int i = 0; i < 4; ++i) {
            CarDesign d = base;
            d.model = models[i];
            d.livery = Livery::NewsVan;
            d.liveryVariant = i;
            d.slug = slugs[i];
            d.vehicleClass = VehicleClass::CityService;
            list.push_back(d);
        }
    }
    // ---- The roster, part 2 (vehicle V5): appended so no model id moves ----
    { // The F-1500 built for the dunes: a factory off-road pickup. Long-travel suspension lifts it
      // ~15 cm, 35-inch mud-terrain tyres on a track 12 cm wider each side, black fender flares
      // over them, a steel winch bumper, rock sliders, an LED bar over the windscreen and a sport
      // bar in the bed. Measurements from the class (about 5.9 x 2.2 x 2.0 m, ~2,600 kg, a
      // twin-turbo V6 at ~610 Nm, ten-speed, four-wheel drive).
        CarDesign d;
        for (const CarDesign& e : list)
            if (e.slug == "fraud-f-1500")
                d = e;
        d.model = d.model + " Ridgeback";
        d.slug = "fraud-f-1500-ridgeback"; // its id for good (asset folder, saves), whatever it is called
        const float lift = 0.15f;
        d.width = 2.20f;
        d.wheelRadius = 0.445f; d.rimRadius = 0.215f; d.tyreWidth = 0.315f; d.frontTrack = 1.86f; d.rearTrack = 1.86f;
        d.clearance += lift; d.bumperFront += lift; d.bumperRear += lift;
        d.beltFront += lift; d.beltRear += lift; d.noseHeight += lift; d.cowlHeight += lift;
        d.deckHeight += lift; d.tailHeight += lift; d.roofHeight += lift;
        d.mudTyres = true;
        d.chromeTrim = false; // black-out trim
        d.spokes = 6;
        d.rimColor = {0.06f, 0.06f, 0.065f};
        d.rimRoughness = 0.45f;
        d.paints = {{0.08f, 0.09f, 0.10f}, {0.86f, 0.86f, 0.84f}, {0.55f, 0.36f, 0.08f}, {0.20f, 0.30f, 0.44f},
                    {0.42f, 0.44f, 0.40f}, {0.56f, 0.07f, 0.05f}};
        d.metallicShare = 0.35f;
        d.physics.mass = 2620.0f;
        d.physics.drive = DriveLayout::AllWheel;
        d.physics.engineTorque = 700.0f;      // the twin-turbo V6's 610 Nm, through a low first gear
        d.physics.redlineRpm = 6000.0f;
        d.physics.shiftUpRpm = 5400.0f;
        d.physics.finalDrive = 4.1f;
        d.physics.centerOfMassHeight = 0.86f; // up on the lift: it rolls over sooner than the stock truck
        d.physics.frontalArea = 3.6f;
        d.physics.dragCoefficient = 0.50f;
        d.physics.suspensionTravel = 0.42f;   // long-travel: droops a wheel into every hole
        d.physics.frontSpringHz = 1.05f;
        d.physics.rearSpringHz = 1.2f;
        d.physics.antiRollStiffness = 16000.0f;
        d.physics.frontGrip = 0.92f;          // big blocks squirm on tarmac
        d.physics.rearGrip = 0.9f;
        d.physics.brakeTorque = 3400.0f;
        d.sound = EngineSound::V6;
        d.cylinders = 6;
        d.vehicleClass = VehicleClass::Pickup;
        list.push_back(d);
    }
    if (g_timeCar) {
        addPeriodCars(list);
        // AEON: a mid-engined electric hypercar of the sort General Motors' UK studio showed in 2025
        // (4.67 x 2.18 x 1.03 m, 22 and 23 inch wheels), with a time machine and a reactor behind the
        // seats. The sizes are its model's (assets/cars/aeon/aeon.json); the lines here only shape its
        // collision hull and crash structure.
        CarDesign d;
        for (const CarDesign& e : list)
            if (e.scissorDoors)
                d = e; // the supercar's brakes, springs and grip
        d.make = "Aeon";
        d.model = "One";
        d.slug = "aeon";
        d.length = 4.644f; d.width = 2.156f; d.frontOverhang = 0.837f; d.wheelbase = 2.76f;
        // Staggered wheels as on its model (700 x 265 mm front, 756 x 315 mm rear), tucked 42.5 mm a side
        // under the fender lips, and the body 30 mm up on them (tools/cars/aeon/lower.py RIDE_LIFT):
        // the concept's tracks and 66 mm left the tyres standing proud and hitting the arches on a bump.
        d.wheelRadius = 0.35f; d.rimRadius = 0.279f; d.tyreWidth = 0.265f; d.frontTrack = 1.765f; d.rearTrack = 1.745f;
        d.rearWheelRadius = 0.378f; d.rearTyreWidth = 0.315f;
        d.clearance = 0.096f; d.bumperFront = 0.13f; d.bumperRear = 0.23f;
        d.beltFront = 0.73f; d.beltRear = 0.79f; d.noseHeight = 0.45f; d.cowlHeight = 0.73f;
        d.deckHeight = 0.91f; d.tailHeight = 0.83f; d.roofHeight = 1.065f;
        d.windshieldBase = 1.15f; d.roofFront = 2.05f; d.roofBack = 2.75f; d.backlightBase = 3.85f;
        d.paints = {{0.86f, 0.87f, 0.88f}};
        d.metallicShare = 0.0f;
        d.driverHips = {0.365f, 0.292f, 0.07f};
        d.physics.mass = 1650.0f;             // the reactor weighs what a battery pack would
        d.physics.engineTorque = 950.0f;      // two motors, one on each axle
        d.physics.idleRpm = 0.0f;
        d.physics.redlineRpm = 16500.0f;
        d.physics.shiftUpRpm = 16000.0f;
        d.physics.shiftDownRpm = 100.0f;
        d.physics.shiftTime = 0.02f;
        d.physics.gearRatios = {2.0f};
        d.physics.finalDrive = 3.2f;          // one gear: 220 mph at the motors' limit
        d.physics.centerOfMassHeight = 0.36f;
        d.physics.centerOfMassForward = -0.12f;
        d.physics.dragCoefficient = 0.28f;
        d.physics.frontalArea = 1.85f;
        // Short, stiff travel: 35 mm of bump, what its wheel tubs clear at full lock (check_wheels.py aeon).
        d.physics.suspensionTravel = 0.067f;
        d.physics.frontSpringHz = 2.8f;
        d.physics.rearSpringHz = 2.9f;
        d.physics.maxSteerDegrees = 30.0f;
        d.sound = EngineSound::Electric;
        d.cylinders = 0;
        d.vehicleClass = VehicleClass::Special;
        list.push_back(d);
    }
    // vvslov's new set, handed over whole (NewSetCars.h): where a car's packs are in, its body, sizes and
    // seats are the handed-over car's.
    for (CarDesign& d : list)
        applyNewSetCar(d);
    addOneOffCars(list); // The Collection (OneOffCars.h): last, so every other model keeps its number
    addSupercars(list);  // vvslov's supercars (NewSetCars.h): after The Collection, so its numbers hold too
    addCityCars(list);   // vvslov's city service cars (NewSetCars.h): after the supercars
    addRealisticCars(list); // vvslov's realistic set (NewSetCars.h): after the city cars
    addTrueToLifeCars(list); // vvslov's true-to-life cars (NewSetCars.h): numbers 133-152
    // Ten- and twelve-cylinder cars (and the W16 and flat-twelves, nearest a V12) play their own real V10
    // and V12 recordings rather than a V8's.
    const auto bigEngines = [&list](size_t from) {
        for (size_t k = from; k < list.size(); ++k) {
            CarDesign& d = list[k];
            if (d.sound != EngineSound::V8 && d.sound != EngineSound::Flat6)
                continue;
            if (d.cylinders == 10)
                d.sound = EngineSound::V10;
            else if (d.cylinders >= 12)
                d.sound = EngineSound::V12;
        }
    };
    bigEngines(0);
    addSmallVehicles(list); // vvslov's trike, quads and side-by-side (NewSetCars.h): numbers 165-169
    addCityServiceVehicles(list); // vvslov's city service set (NewSetCars.h): numbers 170-179
    const size_t luxury = list.size();
    addLuxuryCars(list);          // vvslov's luxury pack (NewSetCars.h): numbers 220-239
    addTrueToLifeCars2(list);     // vvslov's true-to-life cars, group 2 (NewSetCars.h): numbers 280-299
    addTrueToLifeCars3(list);     // vvslov's true-to-life cars, group 3 (NewSetCars.h): numbers 300-319
    addAirportSetCars(list);      // vvslov's airport set, its cars (NewSetCars.h): numbers 320-324
    addAirportSetMachines(list);  // and its ground machines: numbers 325-334
    addAnyKindVehicles(list);     // vvslov's "any kind" cars and buses: numbers 340-345
    addRvs(list);                 // vvslov's RVs and campers: numbers 360-379
    addAnyKindMachines(list);     // vvslov's "any kind" machines, trucks, snow and military vehicles: 380-409
    bigEngines(luxury);
    return list;
}

// ---------------------------------------------------------------------------
// Body generation

// Centripetal Catmull-Rom between p1 and p2 (smooth, never overshoots into loops).
glm::vec2 catmullRom(glm::vec2 p0, glm::vec2 p1, glm::vec2 p2, glm::vec2 p3, float t)
{
    auto knot = [](float ti, glm::vec2 a, glm::vec2 b) { return ti + std::sqrt(std::max(glm::length(b - a), 1e-4f)); };
    const float t0 = 0.0f, t1 = knot(t0, p0, p1), t2 = knot(t1, p1, p2), t3 = knot(t2, p2, p3);
    const float u = t1 + (t2 - t1) * t;
    const glm::vec2 a1 = (t1 - u) / (t1 - t0) * p0 + (u - t0) / (t1 - t0) * p1;
    const glm::vec2 a2 = (t2 - u) / (t2 - t1) * p1 + (u - t1) / (t2 - t1) * p2;
    const glm::vec2 a3 = (t3 - u) / (t3 - t2) * p2 + (u - t2) / (t3 - t2) * p3;
    const glm::vec2 b1 = (t2 - u) / (t2 - t0) * a1 + (u - t0) / (t2 - t0) * a2;
    const glm::vec2 b2 = (t3 - u) / (t3 - t1) * a2 + (u - t1) / (t3 - t1) * a3;
    return (t2 - u) / (t2 - t1) * b1 + (u - t1) / (t2 - t1) * b2;
}

// The body's outline at one station along its length.
struct Station {
    float t = 0.0f;       // 0 = tail, 1 = nose
    float z = 0.0f;       // metres (car frame)
    float halfWidth = 0.0f;
    float bottom = 0.0f;  // underside (wheel arches lift it)
    float belt = 0.0f;
    float top = 0.0f;
    float cabin = 0.0f;   // 0 = hood or trunk here, 1 = greenhouse (windows) here
    float roofHalf = 0.0f;
};

// Where along a section each control segment starts, so every quad knows
// which part of the body it's on.
enum Segment { SegUnder = 0, SegSill = 1, SegLowerSide = 2, SegUpperSide = 3, SegGreenhouse = 4, SegTop = 5, SegCount = 6 };

struct BodyGrid {
    int stations = 0, ring = 0;                 // ring = points around one closed section
    std::vector<glm::vec3> pos, nrm;            // [station * ring + j]
    std::vector<Station> st;
    std::vector<int> segOf;                     // segment of each ring point (and of the quad starting there)
    std::vector<float> segParam;                // 0..1 within the segment
};

class BodyBuilder {
public:
    explicit BodyBuilder(const CarDesign& d) : m_d(d)
    {
        m_halfLen = d.length * 0.5f;
        m_frontAxleZ = m_halfLen - d.frontOverhang;
        m_rearAxleZ = m_frontAxleZ - d.wheelbase;
    }

    float tFromFront(float metres) const { return 1.0f - metres / m_d.length; }
    float zOf(float t) const { return (t - 0.5f) * m_d.length; }
    float frontAxleZ() const { return m_frontAxleZ; }
    float rearAxleZ() const { return m_rearAxleZ; }
    float archRadius() const { return m_d.wheelRadius + 0.055f; }

    Station station(float t) const
    {
        const CarDesign& d = m_d;
        Station s;
        s.t = t;
        s.z = zOf(t);
        const float W = d.width * 0.5f;
        const float e = std::abs(2.0f * t - 1.0f);
        const float n = d.planRoundness;
        s.halfWidth = W * std::pow(std::max(1.0f - std::pow(e, n), 0.0f), 1.0f / n);
        // Fender flares over the wheels.
        for (float az : {m_frontAxleZ, m_rearAxleZ}) {
            const float dz = std::abs(s.z - az) / (archRadius() * 1.6f);
            if (dz < 1.0f)
                s.halfWidth += 0.014f * (1.0f - dz * dz) * std::min(1.0f, s.halfWidth / (W * 0.8f));
        }

        // Underside: lifts toward the bumpers, and up and over the wheels.
        const float tFA = (m_frontAxleZ / d.length) + 0.5f, tRA = (m_rearAxleZ / d.length) + 0.5f;
        s.bottom = d.clearance;
        s.bottom = std::max(s.bottom, d.clearance + (d.bumperFront - d.clearance) * smoothstep(tFA + 0.05f, 1.0f, t));
        s.bottom = std::max(s.bottom, d.clearance + (d.bumperRear - d.clearance) * smoothstep(tRA - 0.05f, 0.0f, t));
        for (float az : {m_frontAxleZ, m_rearAxleZ}) {
            const float dz = std::abs(s.z - az);
            const float R = archRadius();
            if (dz < R)
                s.bottom = std::max(s.bottom, d.wheelRadius + std::sqrt(R * R - dz * dz));
        }
        return s;
    }

    // The top line along the car (hood, windscreen, roof, back window, trunk), before smoothing.
    float rawTop(float t) const
    {
        const CarDesign& d = m_d;
        const float tWB = tFromFront(d.windshieldBase), tRF = tFromFront(d.roofFront);
        const float tRB = tFromFront(d.roofBack), tBB = tFromFront(d.backlightBase);
        if (t >= tWB) { // hood
            const float u = (t - tWB) / std::max(1.0f - tWB, 1e-3f);
            return d.cowlHeight + (d.noseHeight - d.cowlHeight) * std::pow(u, 1.7f);
        }
        if (t >= tRF) { // windscreen (a slight curve)
            const float u = (t - tRF) / std::max(tWB - tRF, 1e-3f);
            return d.roofHeight + (d.cowlHeight - d.roofHeight) * std::pow(u, 1.12f);
        }
        if (t >= tRB) { // roof, a gentle arch
            const float u = (t - tRB) / std::max(tRF - tRB, 1e-3f);
            return d.roofHeight - 0.02f * (2.0f * u - 1.0f) * (2.0f * u - 1.0f) + 0.01f;
        }
        if (t >= tBB) { // back window
            const float u = (t - tBB) / std::max(tRB - tBB, 1e-3f);
            return d.deckHeight + (d.roofHeight - d.deckHeight) * std::pow(u, d.style == BodyStyle::Coupe ? 0.75f : 0.9f);
        }
        const float u = (tBB - t) / std::max(tBB, 1e-3f); // trunk / bed / tailgate
        return d.deckHeight + (d.tailHeight - d.deckHeight) * u * u;
    }

    // `extra`: stations (t) to add on top of the even spacing, so that thin
    // features (panel gaps) get edges exactly where they belong.
    BodyGrid build(int stations, const int (&perSeg)[SegCount], const std::vector<float>& extra = {}) const
    {
        const CarDesign& d = m_d;
        BodyGrid g;
        std::vector<float> ts;
        for (int i = 0; i < stations; ++i)
            ts.push_back(float(i) / float(stations - 1));
        for (float t : extra)
            if (t > 0.002f && t < 0.998f)
                ts.push_back(t);
        std::sort(ts.begin(), ts.end());
        {
            std::vector<float> kept;
            for (float t : ts)
                if (kept.empty() || t - kept.back() > 2e-4f)
                    kept.push_back(t);
                else if (std::find(extra.begin(), extra.end(), t) != extra.end())
                    kept.back() = t; // an exact feature edge wins over an even station
            if (kept.back() < 1.0f)
                kept.back() = 1.0f;
            ts = kept;
        }
        stations = int(ts.size());
        g.stations = stations;
        int half = 1;
        for (int k = 0; k < SegCount; ++k)
            half += perSeg[k];
        g.ring = 2 * (half - 1); // closed loop: bottom centre .. top centre .. back to bottom centre

        // Top line, smoothed so the windscreen and roof meet in rounded corners.
        const int fine = 600;
        std::vector<float> top(fine + 1);
        for (int i = 0; i <= fine; ++i)
            top[size_t(i)] = rawTop(float(i) / float(fine));
        std::vector<float> smoothTop(top);
        const int k = std::max(1, int(0.07f / d.length * float(fine))); // ~7 cm rounding
        for (int i = 0; i <= fine; ++i) {
            float sum = 0.0f, wsum = 0.0f;
            for (int j = -k; j <= k; ++j) {
                const int idx = std::clamp(i + j, 0, fine);
                const float w = 1.0f - std::abs(float(j)) / float(k + 1);
                sum += top[size_t(idx)] * w;
                wsum += w;
            }
            smoothTop[size_t(i)] = sum / wsum;
        }
        auto topAt = [&](float t) {
            const float f = std::clamp(t, 0.0f, 1.0f) * float(fine);
            const int i = std::min(int(f), fine - 1);
            return smoothTop[size_t(i)] + (smoothTop[size_t(i + 1)] - smoothTop[size_t(i)]) * (f - float(i));
        };

        g.pos.resize(size_t(stations * g.ring));
        g.st.resize(size_t(stations));
        g.segOf.resize(size_t(g.ring));
        g.segParam.resize(size_t(g.ring));
        for (int i = 0; i < stations; ++i) {
            const float t = ts[size_t(i)];
            Station s = station(t);
            s.top = topAt(t);
            s.belt = d.beltRear + (d.beltFront - d.beltRear) * t;
            s.cabin = std::clamp((s.top - s.belt - 0.06f) / 0.16f, 0.0f, 1.0f);
            const float W = s.halfWidth;
            s.roofHalf = W * (0.9f + (d.tumblehome - 0.9f) * s.cabin);
            // Keep the outline in order from bottom to top.
            const float crown = 0.03f + 0.02f * s.cabin;
            const float shoulder = std::min(s.belt, s.top - crown - 0.03f);
            const float bottom = std::min(s.bottom, shoulder - 0.08f);
            g.st[size_t(i)] = s;

            const glm::vec2 P[7] = {
                {0.0f, bottom},
                {W * 0.86f, bottom},
                {W * 0.975f, bottom + std::min(0.07f, (shoulder - bottom) * 0.25f)},
                {W, bottom + (shoulder - bottom) * 0.55f},
                {W * 0.985f, shoulder},
                {s.roofHalf, s.top - crown},
                {0.0f, s.top},
            };
            // Ghost points past each end mirror across the centre line, so the loop is smooth there.
            const glm::vec2 before{-P[1].x, P[1].y}, after{-P[5].x, P[5].y};
            std::vector<glm::vec2> halfPts;
            std::vector<int> segs;
            std::vector<float> params;
            for (int sgi = 0; sgi < SegCount; ++sgi) {
                const glm::vec2 p0 = sgi == 0 ? before : P[sgi - 1];
                const glm::vec2 p3 = sgi == SegCount - 1 ? after : P[sgi + 2];
                for (int q = 0; q < perSeg[sgi]; ++q) {
                    const float u = float(q) / float(perSeg[sgi]);
                    halfPts.push_back(W < 1e-4f ? glm::vec2(0.0f, P[sgi].y + (P[sgi + 1].y - P[sgi].y) * u)
                                                : catmullRom(p0, P[sgi], P[sgi + 1], p3, u));
                    segs.push_back(sgi);
                    params.push_back(u);
                }
            }
            halfPts.push_back(P[6]);
            segs.push_back(SegTop);
            params.push_back(1.0f);

            // Ends lean back at the top (a raked nose and tail).
            auto rake = [&](const glm::vec2& p) {
                const float h = std::clamp((p.y - bottom) / std::max(s.top - bottom, 0.05f), 0.0f, 1.0f);
                float dz = 0.0f;
                dz -= d.noseRake * smoothstep(0.80f, 1.0f, t) * std::pow(h, 1.6f);
                dz += d.tailRake * smoothstep(0.20f, 0.0f, t) * std::pow(h, 1.6f);
                return dz;
            };
            // Right side (+X here is the car's left; the body is symmetric) going up, then down the other side.
            for (int j = 0; j < half; ++j) {
                const glm::vec2 p = halfPts[size_t(j)];
                g.pos[size_t(i * g.ring + j)] = {p.x, p.y, s.z + rake(p)};
                if (i == 0) {
                    g.segOf[size_t(j)] = segs[size_t(j)];
                    g.segParam[size_t(j)] = params[size_t(j)];
                }
            }
            for (int j = half; j < g.ring; ++j) {
                const int m = g.ring - j; // mirror of point m on the first side
                const glm::vec2 p = halfPts[size_t(m)];
                g.pos[size_t(i * g.ring + j)] = {-p.x, p.y, s.z + rake(p)};
                if (i == 0) {
                    // Quads going down the second side belong to the segment below them.
                    g.segOf[size_t(j)] = segs[size_t(m - 1)];
                    g.segParam[size_t(j)] = params[size_t(m - 1)];
                }
            }
        }

        // Smooth normals from the grid. The grid is one continuous surface,
        // so one sign (checked on the roof, which must face up) fits all.
        g.nrm.resize(g.pos.size());
        auto rawNormal = [&](int i, int j) {
            const glm::vec3& a = g.pos[size_t(std::min(i + 1, stations - 1) * g.ring + j)];
            const glm::vec3& b = g.pos[size_t(std::max(i - 1, 0) * g.ring + j)];
            const glm::vec3& c = g.pos[size_t(i * g.ring + (j + 1) % g.ring)];
            const glm::vec3& e = g.pos[size_t(i * g.ring + (j - 1 + g.ring) % g.ring)];
            const glm::vec3 n = glm::cross(c - e, a - b);
            return glm::length(n) < 1e-9f ? glm::vec3(0.0f) : glm::normalize(n);
        };
        const float sign = rawNormal(stations / 2, half - 1).y >= 0.0f ? 1.0f : -1.0f;
        for (int i = 0; i < stations; ++i)
            for (int j = 0; j < g.ring; ++j)
                g.nrm[size_t(i * g.ring + j)] = rawNormal(i, j) * sign;
        // The very ends collapse to a line: borrow the next station's
        // normals, mirrored so the two sides meet facing straight out.
        for (int i : {0, stations - 1}) {
            const int from = i == 0 ? 1 : stations - 2;
            for (int j = 0; j < g.ring; ++j) {
                const glm::vec3 a = g.nrm[size_t(from * g.ring + j)];
                const glm::vec3 b = g.nrm[size_t(from * g.ring + (g.ring - j) % g.ring)];
                glm::vec3 n = a + glm::vec3(-b.x, b.y, b.z);
                n.x = 0.0f;
                n.z += i == 0 ? -0.3f : 0.3f;
                g.nrm[size_t(i * g.ring + j)] = glm::normalize(n);
            }
        }
        return g;
    }

private:
    const CarDesign& m_d;
    float m_halfLen = 0.0f, m_frontAxleZ = 0.0f, m_rearAxleZ = 0.0f;
};

// What a little piece of the body is: paint, glass, a light, trim...
struct Look {
    Material material = Material::Paint;
    glm::vec3 color{1.0f}; // paint: white = the car's own colour
    float uvx = 0.0f;      // Metal: roughness; Lamp: kind
};

const Look kPaint{Material::Paint, {1.0f, 1.0f, 1.0f}, 0.0f};
const Look kGlass{Material::CarGlass, {0.02f, 0.02f, 0.02f}, 0.0f};
const Look kBlackTrim{Material::Plain, {0.025f, 0.025f, 0.028f}, 0.0f};
const Look kUnderbody{Material::Plain, {0.035f, 0.035f, 0.035f}, 0.0f};
const Look kCladding{Material::Plain, {0.045f, 0.045f, 0.048f}, 0.0f};
const Look kChrome{Material::Metal, {0.85f, 0.86f, 0.88f}, 0.06f};
const Look kGrille{Material::Metal, {0.05f, 0.05f, 0.055f}, 0.35f};
const Look kSeam{Material::Paint, {0.22f, 0.22f, 0.22f}, 0.0f};
const Look kGap{Material::Plain, {0.012f, 0.012f, 0.013f}, 0.0f}; // a real shut line: dark, a few mm wide
const Look kPlate{Material::Plain, {0.86f, 0.86f, 0.82f}, 0.0f};
const Look kPlateBand{Material::Plain, {0.10f, 0.20f, 0.45f}, 0.0f};

Look lamp(float kind) { return {Material::Lamp, {1.0f, 1.0f, 1.0f}, kind}; }

class BodyDresser {
public:
    BodyDresser(const CarDesign& d, const BodyBuilder& b) : m_d(d), m_b(b)
    {
        m_tWB = b.tFromFront(d.windshieldBase);
        m_tRF = b.tFromFront(d.roofFront);
        m_tRB = b.tFromFront(d.roofBack);
        m_tBB = b.tFromFront(d.backlightBase);
        const float archT = b.archRadius() / d.length;
        m_tFrontArch = (b.frontAxleZ() / d.length) + 0.5f;
        m_tRearArch = (b.rearAxleZ() / d.length) + 0.5f;
        m_seamFront = m_tFrontArch - archT - 0.012f;           // front edge of the front door
        m_seamRear = m_tRearArch + archT + 0.014f;             // rear edge of the rear door
        m_seamMiddle = d.twoDoors ? m_seamFront - 1.15f / d.length : 0.5f * (m_seamFront + m_seamRear) + 0.01f;
        if (d.style == BodyStyle::Pickup)
            m_seamRear = m_tBB + 0.012f;
        m_pillarB = d.twoDoors ? m_seamMiddle + 0.01f : m_seamMiddle + 0.004f;
        m_gapHalf = 0.003f / d.length; // a 6 mm shut line
        m_flank = 0.011f / d.length;
    }

    Look look(const BodyGrid& g, int i, int j, const glm::vec3& c, const glm::vec3& n) const
    {
        const CarDesign& d = m_d;
        const Station& s = g.st[size_t(i)];
        const float t = s.t;
        const int seg = g.segOf[size_t(j)];
        const float u = g.segParam[size_t(j)];
        const float W = d.width * 0.5f;
        const float ax = std::abs(c.x) / W;
        // The quad runs from this station to the next: test against its middle.
        const float tNext = g.st[size_t(std::min(i + 1, g.stations - 1))].t;
        const float localStep = std::max(tNext - t, 1e-5f);
        const float tc = 0.5f * (t + tNext);
        auto near = [&](float tt, float width) { return std::abs(tc - tt) < width * 0.5f + localStep * 0.5f; };
        // A panel gap: in the detailed body it has stations of its own, a few millimetres apart.
        auto gap = [&](float tt, float width) {
            return m_fine ? std::abs(tc - tt) < m_gapHalf * 1.01f && localStep < m_gapHalf * 2.5f : near(tt, width);
        };
        // Either side of a gap the panel edges roll away from the light: a soft, darker shoulder.
        auto shoulder = [&](float tt) { return m_fine && std::abs(tc - tt) < m_flank && std::abs(tc - tt) > m_gapHalf; };
        const Look seam = m_fine ? kGap : kSeam;
        const Look rolled{Material::Paint, {0.62f, 0.62f, 0.62f}, 0.0f};

        if (seg == SegUnder)
            return kUnderbody;

        // --- Glass ---
        const bool cabinHere = s.cabin > 0.5f && t > m_tBB + 0.004f && t < m_tWB - 0.004f;
        if (seg == SegGreenhouse && cabinHere) {
            if (u < 0.10f)
                return d.chromeTrim ? kChrome : kBlackTrim; // waistline trim along the bottom of the windows
            if (u > 0.93f)
                return kBlackTrim; // seal along the top
            const bool pillarA = t > m_tWB - 0.035f, pillarC = t < m_tRB - 0.01f && d.style != BodyStyle::SUV && !d.bed;
            if (near(m_pillarB, 0.022f))
                return kBlackTrim;
            if (pillarC && d.style != BodyStyle::Hatchback)
                return kPaint;
            if (pillarA && u > 0.2f)
                return kBlackTrim;
            if (d.style == BodyStyle::SUV && near(m_tRB + 0.004f, 0.03f))
                return kBlackTrim; // D-pillar
            return kGlass;
        }
        if (seg == SegTop && s.cabin > 0.6f) {
            const float roofEdge = std::abs(c.x) / std::max(s.roofHalf, 0.05f);
            if (t > m_tRF + 0.006f && t < m_tWB - 0.006f && roofEdge < 0.88f)
                return kGlass; // windscreen
            if (t > m_tBB + 0.008f && t < m_tRB - 0.006f && roofEdge < 0.9f)
                return kGlass; // back window
        }
        // Pickup bed: a black tonneau cover over it.
        if (d.bed && seg == SegTop && t < m_tBB - 0.01f && t > 0.015f)
            return std::abs(c.x) < s.halfWidth * 0.86f ? kBlackTrim : kPaint;

        // --- Lights ---
        const float beltHere = s.belt;
        if (!m_fine) {
        if (n.z > 0.3f && c.y > beltHere - 0.15f && c.y < beltHere - 0.015f && ax > 0.40f && ax < 0.94f && t > 0.9f)
            return lamp(0.0f);
        if (n.z > 0.3f && c.y > beltHere - 0.19f && c.y <= beltHere - 0.15f && ax > 0.55f && ax < 0.9f && t > 0.9f)
            return lamp(3.0f);
        if (n.z < -0.3f && c.y > beltHere - 0.17f && c.y < beltHere - 0.02f && t < 0.1f) {
            if (ax > 0.50f && ax < 0.97f)
                return lamp(1.0f);
            if (ax > 0.40f && ax <= 0.50f)
                return lamp(2.0f);
        }
        // Grille and air intakes.
        if (d.grille && n.z > 0.55f && t > 0.9f) {
            if (ax < 0.40f && c.y > s.bottom + 0.13f && c.y < beltHere - 0.05f) {
                if (ax > 0.36f || c.y > beltHere - 0.075f)
                    return d.chromeTrim || d.style == BodyStyle::Pickup ? kChrome : kBlackTrim;
                return kGrille;
            }
        }
        if (n.z > 0.45f && t > 0.9f && c.y < s.bottom + 0.11f && ax < 0.72f)
            return kGrille;
        // Number plates.
        const float plateY = d.style == BodyStyle::Pickup ? s.bottom + 0.15f : beltHere - 0.30f;
        if (n.z < -0.55f && std::abs(c.x) < 0.26f && std::abs(c.y - plateY) < 0.075f && t < 0.1f)
            return c.y > plateY + 0.05f ? kPlateBand : kPlate;
        if (n.z > 0.55f && std::abs(c.x) < 0.26f && std::abs(c.y - (s.bottom + 0.16f)) < 0.065f && t > 0.9f)
            return c.y > s.bottom + 0.16f + 0.04f ? kPlateBand : kPlate;
        // Rear diffuser / lower bumper.
        } // !m_fine: the detailed body gets its lights, grille and plates laid on top (addFrontAndRear)
        if (n.z < -0.4f && c.y < s.bottom + 0.09f && t < 0.1f)
            return kBlackTrim;

        // --- Body details ---
        if (seg == SegSill || (d.blackCladding && seg == SegLowerSide && u < 0.35f))
            return d.blackCladding ? kCladding : kPaint;
        if (d.blackCladding && s.bottom > d.clearance + 0.05f && c.y < s.bottom + 0.06f && std::abs(n.z) < 0.6f)
            return kCladding; // wheel arch trim
        const bool side = seg == SegLowerSide || seg == SegUpperSide || (seg == SegGreenhouse && s.cabin <= 0.5f);
        if (side) {
            const bool onDoor = c.y > s.bottom + 0.02f && c.y < s.belt + 0.03f;
            if (onDoor && (gap(m_seamFront, 0.005f) || gap(m_seamMiddle, 0.005f) ||
                           (!d.twoDoors && gap(m_seamRear, 0.005f))))
                return seam;
            if (onDoor && (shoulder(m_seamFront) || shoulder(m_seamMiddle) || (!d.twoDoors && shoulder(m_seamRear))))
                return rolled;
            // Door handles, just in front of each door's rear edge.
            const float handleY = s.belt - 0.09f;
            const bool handleT = near(m_seamMiddle + 0.035f, 0.035f) || (!d.twoDoors && near(m_seamRear + 0.035f, 0.035f));
            if (!m_fine && handleT && std::abs(c.y - handleY) < 0.022f)
                return d.chromeTrim ? kChrome : Look{Material::Paint, {0.7f, 0.7f, 0.7f}, 0.0f};
        }
        if (seg == SegTop && s.cabin < 0.5f) {
            if (near(m_tWB + 0.03f, 0.004f) && t > m_tWB)
                return kBlackTrim; // cowl / wiper gap
            if (trunkLid() && gap(m_tBB - 0.025f, 0.004f) && t < m_tBB)
                return seam; // trunk lid
            if (trunkLid() && shoulder(m_tBB - 0.025f) && t < m_tBB)
                return rolled;
        }
        return kPaint;
    }

    float tWB() const { return m_tWB; }
    float tRF() const { return m_tRF; }
    float tRB() const { return m_tRB; }
    float tBB() const { return m_tBB; }
    float seamFront() const { return m_seamFront; }
    float seamMiddle() const { return m_seamMiddle; }
    float seamRear() const { return m_seamRear; }
    bool trunkLid() const
    {
        return !m_d.bed && m_d.style != BodyStyle::Hatchback && m_d.style != BodyStyle::SUV;
    }

    // Detailed mode: panel gaps a few millimetres wide (on their own
    // stations, see gapStations) and no lights or grille painted onto the
    // body's own quads, since they're laid on top as separate parts.
    void setFine(bool fine) { m_fine = fine; }
    std::vector<float> gapStations() const
    {
        std::vector<float> seams = {m_seamFront, m_seamMiddle};
        if (!m_d.twoDoors)
            seams.push_back(m_seamRear);
        if (trunkLid())
            seams.push_back(m_tBB - 0.025f);
        std::vector<float> out;
        for (float tt : seams) {
            for (float h : {m_gapHalf, m_flank}) {
                out.push_back(tt - h);
                out.push_back(tt + h);
            }
        }
        return out;
    }

private:
    const CarDesign& m_d;
    const BodyBuilder& m_b;
    bool m_fine = false;
    float m_gapHalf = 0.0f, m_flank = 0.0f;
    float m_tWB, m_tRF, m_tRB, m_tBB;
    float m_tFrontArch, m_tRearArch;
    float m_seamFront, m_seamRear, m_seamMiddle, m_pillarB;
};

// glassOut: if given, the glass goes there instead (both faces), to be drawn see-through.
void emitGrid(redline::MeshBuilder& mb, const BodyGrid& g, const BodyDresser& dress,
              redline::MeshBuilder* glassOut = nullptr)
{
    for (int i = 0; i + 1 < g.stations; ++i)
        for (int j = 0; j < g.ring; ++j) {
            const int j1 = (j + 1) % g.ring;
            const size_t a = size_t(i * g.ring + j), b = size_t((i + 1) * g.ring + j);
            const size_t c = size_t((i + 1) * g.ring + j1), e = size_t(i * g.ring + j1);
            const glm::vec3 centre = (g.pos[a] + g.pos[b] + g.pos[c] + g.pos[e]) * 0.25f;
            const glm::vec3 n = glm::normalize(g.nrm[a] + g.nrm[b] + g.nrm[c] + g.nrm[e] + glm::vec3(1e-6f));
            const Look lk = dress.look(g, i, j, centre, n);
            const float mat = float(lk.material);
            if (glassOut && lk.material == Material::CarGlass) {
                for (float side : {1.0f, -1.0f}) {
                    const auto gb = uint32_t(glassOut->vertexCount());
                    for (size_t k : {a, b, c, e})
                        glassOut->vertex(Vertex{g.pos[k], g.nrm[k] * side, lk.color, mat, {0.0f, 0.0f}, -1.0f});
                    glassOut->data().indices.insert(glassOut->data().indices.end(), {gb, gb + 1, gb + 2, gb, gb + 2, gb + 3});
                }
                continue;
            }
            const auto base = uint32_t(mb.vertexCount());
            for (size_t k : {a, b, c, e})
                mb.vertex(Vertex{g.pos[k], g.nrm[k], lk.color, mat, {lk.uvx, 0.0f}, -1.0f});
            // Wind so the front face points outward.
            const glm::vec3 fn = glm::cross(g.pos[b] - g.pos[a], g.pos[c] - g.pos[a]);
            if (glm::dot(fn, n) >= 0.0f)
                mb.data().indices.insert(mb.data().indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
            else
                mb.data().indices.insert(mb.data().indices.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
        }
}

// A rounded shape for small parts (mirrors, exhaust tips), lofted along +Z.
void addLoftZ(redline::MeshBuilder& mb, const std::vector<redline::LoftRing>& rings, Material m, int segments,
              const glm::vec3& color, float uvx)
{
    const size_t first = mb.vertexCount();
    std::vector<redline::LoftRing> rs = rings;
    for (auto& r : rs)
        r.color = color;
    mb.loft(rs, {1, 0, 0}, {0, 1, 0}, segments, m, true, true);
    for (size_t v = first; v < mb.vertexCount(); ++v)
        mb.data().vertices[v].uv = {uvx, 0.0f};
}

void addMirrors(redline::MeshBuilder& mb, const CarDesign& d, const BodyBuilder& b, const BodyDresser& dress, bool far)
{
    const float t = dress.tWB() - 0.03f;
    const Station s = b.station(t);
    const float belt = d.beltRear + (d.beltFront - d.beltRear) * t;
    const float z = s.z;
    for (float side : {1.0f, -1.0f}) {
        const float x0 = s.halfWidth * 0.97f;
        // Stalk.
        mb.box({std::min(side * x0, side * (x0 + 0.1f)), belt + 0.02f, z - 0.03f},
               {std::max(side * x0, side * (x0 + 0.1f)), belt + 0.05f, z + 0.03f}, {0.03f, 0.03f, 0.03f}, Material::Plain);
        // Housing: painted, rounded at the front.
        const glm::vec3 c{side * (x0 + 0.14f), belt + 0.10f, z};
        std::vector<redline::LoftRing> rings = {
            {c + glm::vec3(0, 0, -0.045f), 0.10f, 0.065f, {}}, {c + glm::vec3(0, 0, -0.03f), 0.105f, 0.068f, {}},
            {c + glm::vec3(0, 0, 0.02f), 0.095f, 0.062f, {}}, {c + glm::vec3(0, 0, 0.06f), 0.06f, 0.04f, {}},
            {c + glm::vec3(0, 0, 0.075f), 0.01f, 0.01f, {}}};
        addLoftZ(mb, rings, Material::Paint, far ? 8 : 16, {1, 1, 1}, 0.0f);
        // The mirror glass on the back.
        if (!far) {
            const float s2 = side * 0.09f;
            const glm::vec3 q[4] = {c + glm::vec3(s2, -0.055f, -0.047f), c + glm::vec3(-s2, -0.055f, -0.047f),
                                    c + glm::vec3(-s2, 0.055f, -0.047f), c + glm::vec3(s2, 0.055f, -0.047f)};
            const size_t first = mb.vertexCount();
            if (side > 0.0f)
                mb.quad(q[0], q[1], q[2], q[3], {0.8f, 0.82f, 0.85f}, Material::Metal);
            else
                mb.quad(q[3], q[2], q[1], q[0], {0.8f, 0.82f, 0.85f}, Material::Metal);
            for (size_t v = first; v < mb.vertexCount(); ++v)
                mb.data().vertices[v].uv = {0.02f, 0.0f}; // a real mirror
        }
    }
}

void addExhausts(redline::MeshBuilder& mb, const CarDesign& d, const BodyBuilder& b, std::vector<glm::vec3>* tips = nullptr)
{
    if (d.sound == EngineSound::Electric)
        return;
    const Station s = b.station(0.012f);
    const float z = -d.length * 0.5f + 0.06f;
    const int pipes = d.cylinders >= 6 ? 2 : 1;
    for (int k = 0; k < pipes; ++k) {
        const float x = pipes == 2 ? (k == 0 ? 0.55f : -0.55f) : -0.45f;
        const glm::vec3 c{x * d.width * 0.5f, s.bottom + 0.06f, z};
        if (tips)
            tips->push_back(c + glm::vec3(0.0f, 0.0f, -0.04f));
        std::vector<redline::LoftRing> rings = {{c + glm::vec3(0, 0, -0.04f), 0.045f, 0.045f, {}},
                                                {c + glm::vec3(0, 0, 0.18f), 0.045f, 0.045f, {}}};
        addLoftZ(mb, rings, Material::Metal, 12, {0.7f, 0.7f, 0.72f}, 0.2f);
        rings = {{c + glm::vec3(0, 0, -0.035f), 0.034f, 0.034f, {}}, {c + glm::vec3(0, 0, 0.05f), 0.034f, 0.034f, {}}};
        addLoftZ(mb, rings, Material::Plain, 12, {0.02f, 0.02f, 0.02f}, 0.0f);
    }
}

// Wipers lying at the bottom of the windscreen.
void addWipers(redline::MeshBuilder& mb, const CarDesign& d, const BodyBuilder& b, const BodyDresser& dress)
{
    const float t = dress.tWB() - 0.012f;
    const Station s = b.station(t);
    const float y = d.cowlHeight + 0.025f;
    for (float x0 : {-0.05f, 0.62f}) {
        const glm::vec3 a{x0 * s.halfWidth, y, s.z + 0.01f}, e{x0 * s.halfWidth - 0.62f, y + 0.015f, s.z - 0.02f};
        const glm::vec3 dir = glm::normalize(e - a);
        const glm::vec3 up{0, 1, 0};
        const glm::vec3 side = glm::normalize(glm::cross(up, dir)) * 0.008f;
        mb.quad(a - side, e - side, e + side, a + side, {0.02f, 0.02f, 0.02f}, Material::Plain);
        mb.quad(a + side, e + side, e - side, a - side, {0.02f, 0.02f, 0.02f}, Material::Plain);
    }
}

// ---------------------------------------------------------------------------
// Wheels

// Revolves a profile (x along the axle, r = radius) around the X axis.
void revolve(redline::MeshBuilder& mb, const std::vector<glm::vec2>& profile, int segments, const glm::vec3& color,
             Material m, float uvx, bool smooth = true)
{
    const auto base = uint32_t(mb.vertexCount());
    const int n = int(profile.size());
    for (int s = 0; s <= segments; ++s) {
        const float a = 2.0f * kPi * float(s) / float(segments);
        const float ca = std::cos(a), sa = std::sin(a);
        for (int k = 0; k < n; ++k) {
            const glm::vec2 p = profile[size_t(k)];
            // Profile normal (perpendicular to the curve in the x-r plane).
            const glm::vec2 prev = profile[size_t(std::max(k - 1, 0))], next = profile[size_t(std::min(k + 1, n - 1))];
            glm::vec2 tan = next - prev;
            if (glm::length(tan) < 1e-6f) tan = {1, 0};
            tan = glm::normalize(tan);
            const glm::vec2 pn{-tan.y, tan.x}; // (dx, dr)
            const glm::vec3 pos{p.x, p.y * ca, p.y * sa};
            glm::vec3 nrm = glm::normalize(glm::vec3(pn.x, pn.y * ca, pn.y * sa));
            if (!smooth)
                nrm = glm::normalize(glm::vec3(pn.x, pn.y * ca, pn.y * sa));
            mb.vertex(Vertex{pos, nrm, color, float(m), {uvx, 0.0f}, -1.0f});
        }
    }
    for (int s = 0; s < segments; ++s)
        for (int k = 0; k + 1 < n; ++k) {
            const uint32_t a = base + uint32_t(s * n + k), b = base + uint32_t((s + 1) * n + k);
            const uint32_t c = b + 1, d = a + 1;
            mb.data().indices.insert(mb.data().indices.end(), {a, d, c, a, c, b});
        }
}

void fixWinding(MeshData& m, size_t firstIndex)
{
    // Make each triangle face the way its vertices' normals point.
    for (size_t i = firstIndex; i + 2 < m.indices.size(); i += 3) {
        const Vertex& a = m.vertices[m.indices[i]];
        const Vertex& b = m.vertices[m.indices[i + 1]];
        const Vertex& c = m.vertices[m.indices[i + 2]];
        const glm::vec3 fn = glm::cross(b.position - a.position, c.position - a.position);
        if (glm::dot(fn, a.normal + b.normal + c.normal) < 0.0f)
            std::swap(m.indices[i + 1], m.indices[i + 2]);
    }
}

// --- Tyre tread -----------------------------------------------------------------------------
// Real tread is blocks of rubber standing up from the carcass: ribs running round the tyre,
// split by circumferential grooves, cut across by lateral grooves and fine sipes. Each pattern
// is built here as solid blocks (top, walls) over a groove floor, with the pitch lengths varied
// the way tyre makers sequence them (so the tread doesn't hum at one note).
enum class TreadPattern { Street, Performance, AllTerrain, Rib, MudTerrain };

namespace {
struct TreadRib {
    float u0, u1;          // across the crown, -1 (inside) .. 1 (outside)
    float cut = 0.0f;      // lateral groove width (m); 0: a continuous rib
    float slant = 0.0f;    // the lateral grooves' lean (metres along per metre across)
    float phase = 0.0f;    // where in each pitch the groove falls (0..1)
    float vee = 0.0f;      // directional: the slant flips sign across the centre (a chevron)
    int sipes = 0;         // fine slits per block
    float sipeSlant = 0.0f;
    int every = 1;         // a lateral groove every N pitches (long blocks)
};

void emitQuad(redline::MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
              const glm::vec3& outward, const glm::vec3& color)
{
    glm::vec3 n = glm::cross(b - a, c - a);
    if (glm::length(n) < 1e-12f)
        n = glm::cross(c - a, d - a);
    if (glm::length(n) < 1e-12f)
        return;
    n = glm::normalize(n);
    const bool flip = glm::dot(n, outward) < 0.0f;
    if (flip)
        n = -n;
    const uint32_t i0 = mb.vertex(Vertex{a, n, color, float(Material::Plain), {0.0f, 0.0f}, -1.0f});
    const uint32_t i1 = mb.vertex(Vertex{b, n, color, float(Material::Plain), {0.0f, 0.0f}, -1.0f});
    const uint32_t i2 = mb.vertex(Vertex{c, n, color, float(Material::Plain), {0.0f, 0.0f}, -1.0f});
    const uint32_t i3 = mb.vertex(Vertex{d, n, color, float(Material::Plain), {0.0f, 0.0f}, -1.0f});
    auto& ix = mb.data().indices;
    if (flip)
        ix.insert(ix.end(), {i0, i2, i1, i0, i3, i2});
    else
        ix.insert(ix.end(), {i0, i1, i2, i0, i2, i3});
}
} // namespace

TreadPattern treadFor(const CarDesign& d)
{
    if (d.steelWheels)
        return TreadPattern::Rib; // straight ribs: every car tyre of the 1940s and 50s
    if (d.livery == Livery::SemiTractor || d.livery == Livery::SchoolBus || d.livery == Livery::Garbage ||
        d.livery == Livery::FireEngine || d.livery == Livery::Mixer || d.livery == Livery::DumpTruck ||
        d.livery == Livery::TowTruck || d.livery == Livery::Sweeper || d.livery == Livery::RoadCrew ||
        d.livery == Livery::Utility || d.livery == Livery::BoomTruck || trailerLivery(d.livery))
        return TreadPattern::Rib;
    const bool emergencyTruck = d.livery == Livery::Ambulance || d.livery == Livery::AnimalControl || d.livery == Livery::Coroner ||
                                d.livery == Livery::Mail;
    if (d.mudTyres)
        return TreadPattern::MudTerrain;
    if (d.style == BodyStyle::Muscle || d.style == BodyStyle::Coupe)
        return TreadPattern::Performance;
    if ((d.style == BodyStyle::SUV || d.style == BodyStyle::Pickup) && !emergencyTruck)
        return TreadPattern::AllTerrain;
    return TreadPattern::Street;
}

// Adds the tread blocks of a tyre of outer radius R, the crown running x0..x1. `floorR`: the
// bottom of the grooves (the carcass), which the tyre's own profile draws.
void addTread(redline::MeshBuilder& mb, TreadPattern pattern, float R, float x0, float x1, float floorR, const glm::vec3& rubber)
{
    const float halfW = 0.5f * (x1 - x0), xc = 0.5f * (x0 + x1);
    std::vector<TreadRib> ribs;
    float pitch = 0.032f;
    switch (pattern) {
    case TreadPattern::Street: // all-season touring: four grooves, five ribs, sipes everywhere
        pitch = 0.031f;
        ribs = {{-1.00f, -0.64f, 0.0045f, 0.00f, 0.0f, 0.0f, 2, 0.05f},
                {-0.54f, -0.14f, 0.0035f, 0.35f, 0.45f, 0.0f, 2, 0.45f},
                {-0.06f, 0.06f, 0.0f, 0.0f, 0.0f, 0.0f, 3, 0.30f},
                {0.14f, 0.54f, 0.0035f, 0.85f, -0.45f, 0.0f, 2, -0.45f},
                {0.64f, 1.00f, 0.0045f, 0.50f, 0.0f, 0.0f, 2, -0.05f}};
        break;
    case TreadPattern::Performance: // asymmetric summer tyre: a solid outer shoulder for cornering, open inside for water
        pitch = 0.036f;
        ribs = {{-1.00f, -0.68f, 0.0050f, 0.00f, 0.30f, 0.0f, 0},
                {-0.58f, -0.20f, 0.0040f, 0.40f, 0.70f, 0.0f, 1, 0.70f},
                {-0.10f, 0.28f, 0.0030f, 0.75f, 0.90f, 0.0f, 0, 0.0f, 2},
                {0.38f, 1.00f, 0.0030f, 0.20f, 0.12f, 0.0f, 0, 0.0f, 2}};
        break;
    case TreadPattern::AllTerrain: // chunky staggered blocks, wide voids, scalloped shoulders
        pitch = 0.046f;
        ribs = {{-1.00f, -0.58f, 0.0110f, 0.00f, 0.18f, 0.0f, 1, 0.1f},
                {-0.46f, -0.06f, 0.0090f, 0.50f, -0.30f, 0.0f, 1, -0.3f},
                {0.06f, 0.46f, 0.0090f, 0.00f, 0.30f, 0.0f, 1, 0.3f},
                {0.58f, 1.00f, 0.0110f, 0.50f, -0.18f, 0.0f, 1, -0.1f}};
        break;
    case TreadPattern::MudTerrain: // big staggered lugs with voids as wide as the blocks, stepped shoulder scoops
        pitch = 0.072f;
        ribs = {{-1.00f, -0.52f, 0.0300f, 0.00f, 0.25f, 0.0f, 0, 0.0f},
                {-0.40f, -0.04f, 0.0260f, 0.50f, -0.55f, 0.0f, 0, 0.0f},
                {0.04f, 0.40f, 0.0260f, 0.00f, 0.55f, 0.0f, 0, 0.0f},
                {0.52f, 1.00f, 0.0300f, 0.50f, -0.25f, 0.0f, 0, 0.0f}};
        break;
    case TreadPattern::Rib: // highway truck tyre: straight ribs with sipes, no lateral grooves
        pitch = 0.028f;
        ribs = {{-1.00f, -0.66f, 0.0f, 0.0f, 0.0f, 0.0f, 1, 0.2f},
                {-0.56f, -0.22f, 0.0f, 0.0f, 0.0f, 0.0f, 1, 0.2f},
                {-0.12f, 0.12f, 0.0f, 0.0f, 0.0f, 0.0f, 1, 0.2f},
                {0.22f, 0.56f, 0.0f, 0.0f, 0.0f, 0.0f, 1, 0.2f},
                {0.66f, 1.00f, 0.0f, 0.0f, 0.0f, 0.0f, 1, 0.2f}};
        break;
    }
    // Pitch sequencing: three lengths (0.87, 1, 1.13 of the base) in a fixed irregular order,
    // fitted to whole pitches round the tyre.
    const float circ = 2.0f * kPi * R;
    static const float kSeq[] = {1.0f, 0.87f, 1.13f, 1.0f, 1.13f, 0.87f, 0.87f, 1.0f, 1.13f, 1.13f, 1.0f, 0.87f, 1.0f};
    std::vector<float> starts;
    {
        std::vector<float> lens;
        float total = 0.0f;
        for (size_t k = 0; total < circ - 0.5f * pitch; ++k) {
            lens.push_back(pitch * kSeq[k % (sizeof kSeq / sizeof kSeq[0])]);
            total += lens.back();
        }
        float s = 0.0f;
        for (float l : lens) {
            starts.push_back(s);
            s += l * circ / total;
        }
        starts.push_back(circ);
    }
    const int pitches = int(starts.size()) - 1;
    const glm::vec3 top = rubber * 1.25f, wall = rubber * 0.75f, sipeDark = rubber * 0.35f;

    // Radius of a block's top across the crown: a slight crown, rounding off at the shoulders.
    auto topR = [&](float x) {
        const float u = std::clamp((x - xc) / halfW, -1.0f, 1.0f);
        const float edge = std::max(0.0f, std::abs(u) - 0.82f) / 0.18f;
        return R - 0.0022f * u * u - (R - floorR) * 0.55f * edge * edge;
    };
    auto at = [&](float x, float s, float r) {
        const float a = s / R;
        return glm::vec3(x, r * std::cos(a), r * std::sin(a));
    };
    auto radial = [&](float s) {
        const float a = s / R;
        return glm::vec3(0.0f, std::cos(a), std::sin(a));
    };
    auto along = [&](float s) {
        const float a = s / R;
        return glm::vec3(0.0f, -std::sin(a), std::cos(a));
    };

    // One block: corners (xa, sa0) (xb, sb0) (xb, sb1) (xa, sa1), walls on every side.
    auto block = [&](float xa, float xb, float sa0, float sb0, float sa1, float sb1, float floorAt) {
        const int nu = std::max(2, int(std::ceil((xb - xa) / 0.012f)));
        const int nv = std::max(1, int(std::ceil(std::max(sa1 - sa0, sb1 - sb0) / 0.010f)));
        auto corner = [&](float fu, float fv) {
            const float x = xa + (xb - xa) * fu;
            const float s0 = sa0 + (sb0 - sa0) * fu, s1 = sa1 + (sb1 - sa1) * fu;
            const float s = s0 + (s1 - s0) * fv;
            return std::pair<float, float>{x, s};
        };
        for (int i = 0; i < nu; ++i)
            for (int j = 0; j < nv; ++j) {
                auto p00 = corner(float(i) / nu, float(j) / nv), p10 = corner(float(i + 1) / nu, float(j) / nv);
                auto p11 = corner(float(i + 1) / nu, float(j + 1) / nv), p01 = corner(float(i) / nu, float(j + 1) / nv);
                emitQuad(mb, at(p00.first, p00.second, topR(p00.first)), at(p10.first, p10.second, topR(p10.first)),
                         at(p11.first, p11.second, topR(p11.first)), at(p01.first, p01.second, topR(p01.first)),
                         radial(0.5f * (p00.second + p11.second)), top);
            }
        // Walls, each sampled like the top so it meets it edge to edge.
        auto wallStrip = [&](float fu0, float fv0, float fu1, float fv1, int n, const glm::vec3& out2d /* (x, s) */) {
            for (int k = 0; k < n; ++k) {
                const float t0 = float(k) / n, t1 = float(k + 1) / n;
                auto a = corner(fu0 + (fu1 - fu0) * t0, fv0 + (fv1 - fv0) * t0);
                auto b = corner(fu0 + (fu1 - fu0) * t1, fv0 + (fv1 - fv0) * t1);
                const float sm = 0.5f * (a.second + b.second);
                const glm::vec3 outward = glm::vec3(out2d.x, 0.0f, 0.0f) + along(sm) * out2d.y;
                emitQuad(mb, at(a.first, a.second, topR(a.first)), at(b.first, b.second, topR(b.first)),
                         at(b.first, b.second, floorAt), at(a.first, a.second, floorAt), outward, wall);
            }
        };
        // Outward directions in (x, s) for each edge, from the block's shape.
        const float dsA = sa1 - sa0, dsB = sb1 - sb0;
        (void)dsA;
        (void)dsB;
        const glm::vec2 e0{xb - xa, sb0 - sa0}, e1{xb - xa, sb1 - sa1};
        wallStrip(0, 0, 1, 0, nu, glm::vec3(glm::normalize(glm::vec2(e0.y, -e0.x)), 0.0f)); // leading edge (low s)
        wallStrip(0, 1, 1, 1, nu, glm::vec3(glm::normalize(glm::vec2(-e1.y, e1.x)), 0.0f)); // trailing edge
        wallStrip(0, 0, 0, 1, nv, glm::vec3(-1.0f, 0.0f, 0.0f));                          // inside edge
        wallStrip(1, 0, 1, 1, nv, glm::vec3(1.0f, 0.0f, 0.0f));                           // outside edge
    };
    // A sipe: a fine dark slit across a block (drawn as its dark floor just below the top).
    auto sipe = [&](float xa, float xb, float s, float slant, float width) {
        const float sa = s + slant * (xa - xc) * 0.0f, sx = slant * (xb - xa);
        const float r = 0.0f;
        (void)r;
        const glm::vec3 a = at(xa, sa - 0.5f * width, topR(xa) + 0.0004f), b = at(xb, sa + sx - 0.5f * width, topR(xb) + 0.0004f);
        const glm::vec3 c = at(xb, sa + sx + 0.5f * width, topR(xb) + 0.0004f), dd = at(xa, sa + 0.5f * width, topR(xa) + 0.0004f);
        emitQuad(mb, a, b, c, dd, radial(sa), sipeDark);
    };

    for (const TreadRib& rib : ribs) {
        float xa = xc + rib.u0 * halfW, xb = xc + rib.u1 * halfW;
        const float ribMid = 0.5f * (xa + xb);
        // The lean of this rib's lateral grooves (a chevron flips it across the centre).
        const float slant = rib.slant + (ribMid < xc ? -rib.vee : rib.vee);
        if (rib.cut <= 0.0f) {
            // Continuous rib: one block per pitch, butted end to end (no cut walls between them:
            // draw the rib as one long block split only for curvature), sipes across it.
            for (int p = 0; p < pitches; ++p) {
                const float s0 = starts[size_t(p)], s1 = starts[size_t(p) + 1];
                const int nu = std::max(2, int(std::ceil((xb - xa) / 0.012f)));
                for (int i = 0; i < nu; ++i) {
                    const float xA = xa + (xb - xa) * float(i) / nu, xB = xa + (xb - xa) * float(i + 1) / nu;
                    emitQuad(mb, at(xA, s0, topR(xA)), at(xB, s0, topR(xB)), at(xB, s1, topR(xB)), at(xA, s1, topR(xA)), radial(0.5f * (s0 + s1)),
                             top);
                }
                emitQuad(mb, at(xa, s0, topR(xa)), at(xa, s1, topR(xa)), at(xa, s1, floorR), at(xa, s0, floorR), glm::vec3(-1, 0, 0), wall);
                emitQuad(mb, at(xb, s0, topR(xb)), at(xb, s1, topR(xb)), at(xb, s1, floorR), at(xb, s0, floorR), glm::vec3(1, 0, 0), wall);
                for (int k = 0; k < rib.sipes; ++k)
                    sipe(xa + 0.002f, xb - 0.002f, s0 + (s1 - s0) * (float(k) + 0.5f) / float(rib.sipes), rib.sipeSlant, 0.0012f);
            }
            continue;
        }
        // Blocks between lateral grooves.
        const int every = std::max(1, rib.every);
        for (int p = 0; p < pitches; p += every) {
            const int q = std::min(p + every, pitches);
            const float g0 = starts[size_t(p)] + (starts[size_t(std::min(p + 1, pitches))] - starts[size_t(p)]) * rib.phase;
            const float g1 = q < pitches ? starts[size_t(q)] + (starts[size_t(std::min(q + 1, pitches))] - starts[size_t(q)]) * rib.phase
                                         : circ + (starts[1] - starts[0]) * rib.phase;
            // Groove centre line s = g + slant * (x - ribMid); the block runs from one groove's
            // trailing wall to the next one's leading wall.
            const float h = 0.5f * rib.cut;
            const float sa0 = g0 + slant * (xa - ribMid) + h, sb0 = g0 + slant * (xb - ribMid) + h;
            const float sa1 = g1 + slant * (xa - ribMid) - h, sb1 = g1 + slant * (xb - ribMid) - h;
            if (sa1 - sa0 < 0.004f || sb1 - sb0 < 0.004f)
                continue;
            block(xa, xb, sa0, sb0, sa1, sb1, floorR);
            for (int k = 0; k < rib.sipes; ++k) {
                const float f = (float(k) + 1.0f) / float(rib.sipes + 1);
                const float sm = sa0 + (sa1 - sa0) * f;
                sipe(xa + 0.002f, xb - 0.002f, sm, rib.sipeSlant + (sb0 - sa0) / std::max(xb - xa, 1e-4f) * 0.0f + slant, 0.0012f);
            }
        }
    }
}

// --- Wheels in detail --------------------------------------------------------------------------
// The parts a real wheel corner shows through its spokes and on its tyre: chamfered, dished
// spokes (split twin-spokes on most modern alloys), lug nuts sitting in pockets on the mounting
// face, a centre cap, the valve stem, a drop-centre barrel; behind them a vented brake disc on
// its hat (cross-drilled on sports cars) and the caliper straddling it, or a drum on a truck;
// and the maker, model and size moulded into the sidewall in raised letters.
namespace {
// 5 x 7 capitals, digits and a few marks for moulded and stamped lettering. Rows top to bottom,
// bit 4 = the left column.
const uint8_t* glyph5x7(char c)
{
    struct G { char c; uint8_t rows[7]; };
    static const G kGlyphs[] = {
        {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}}, {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
        {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}}, {'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}},
        {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}}, {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
        {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}}, {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
        {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}}, {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
        {'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}}, {'B', {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}},
        {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}}, {'D', {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}},
        {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}}, {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
        {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}}, {'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
        {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}}, {'J', {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}},
        {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}}, {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
        {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}}, {'N', {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11}},
        {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}}, {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
        {'Q', {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}}, {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
        {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}}, {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
        {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}}, {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
        {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A}}, {'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
        {'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}}, {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
        {'/', {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10}}, {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}},
        {'+', {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}}, {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}},
    };
    for (const G& g : kGlyphs)
        if (g.c == c)
            return g.rows;
    return nullptr; // a space
}

// A flat-shaded polygon (a fan from its first point), facing `outward`.
void emitPoly(redline::MeshBuilder& mb, const std::vector<glm::vec3>& p, const glm::vec3& outward, const glm::vec3& color,
              Material m, float uvx)
{
    if (p.size() < 3)
        return;
    glm::vec3 n{0.0f};
    for (size_t i = 1; i + 1 < p.size(); ++i)
        n += glm::cross(p[i] - p[0], p[i + 1] - p[0]);
    if (glm::length(n) < 1e-14f)
        return;
    n = glm::normalize(n);
    const bool flip = glm::dot(n, outward) < 0.0f;
    if (flip)
        n = -n;
    const uint32_t base = uint32_t(mb.vertexCount());
    for (const glm::vec3& q : p)
        mb.vertex(Vertex{q, n, color, float(m), {uvx, 0.0f}, -1.0f});
    for (uint32_t i = 1; i + 1 < uint32_t(p.size()); ++i) {
        if (flip)
            mb.addTriangle(base, base + i + 1, base + i);
        else
            mb.addTriangle(base, base + i, base + i + 1);
    }
}

struct Facet {
    float shade = 1.0f; // times the part's colour
    float uvx = 0.3f;   // Metal: roughness
};

// Joins cross-sections (closed loops, the same number of points each) into a solid: one flat
// facet per edge per step, both ends capped. `facets[j]`: how the face along edge j..j+1 looks.
void sweepSolid(redline::MeshBuilder& mb, const std::vector<std::vector<glm::vec3>>& secs, const std::vector<Facet>& facets,
                const glm::vec3& color, Material m, bool caps = true)
{
    if (secs.size() < 2)
        return;
    const size_t n = secs[0].size();
    auto centroid = [](const std::vector<glm::vec3>& s) {
        glm::vec3 c{0.0f};
        for (const glm::vec3& p : s)
            c += p;
        return c / float(s.size());
    };
    // Each facet's flat normal per step, pointing away from the solid's middle; the vertices
    // then share the average of the steps either side, so a long curved part (a dished spoke)
    // shades smoothly along its length while keeping crisp edges between facets.
    const size_t steps = secs.size() - 1;
    std::vector<glm::vec3> fn(steps * n, glm::vec3(0.0f));
    for (size_t i = 0; i < steps; ++i) {
        const glm::vec3 mid = 0.5f * (centroid(secs[i]) + centroid(secs[i + 1]));
        for (size_t j = 0; j < n; ++j) {
            const size_t k = (j + 1) % n;
            const glm::vec3 a = secs[i][j], b = secs[i][k], c = secs[i + 1][k], d = secs[i + 1][j];
            glm::vec3 q = glm::cross(c - a, d - b);
            if (glm::length(q) < 1e-14f)
                continue;
            q = glm::normalize(q);
            if (glm::dot(q, 0.25f * (a + b + c + d) - mid) < 0.0f)
                q = -q;
            fn[i * n + j] = q;
        }
    }
    auto nrmAt = [&](size_t i, size_t j) { // at section i, facet j
        glm::vec3 v{0.0f};
        if (i > 0)
            v += fn[(i - 1) * n + j];
        if (i < steps)
            v += fn[i * n + j];
        return glm::length(v) > 1e-9f ? glm::normalize(v) : glm::vec3(1.0f, 0.0f, 0.0f);
    };
    for (size_t i = 0; i < steps; ++i)
        for (size_t j = 0; j < n; ++j) {
            const glm::vec3 q = fn[i * n + j];
            if (glm::length(q) < 0.5f)
                continue;
            const size_t k = (j + 1) % n;
            const Facet f = j < facets.size() ? facets[j] : Facet{};
            const glm::vec3 pts[4] = {secs[i][j], secs[i][k], secs[i + 1][k], secs[i + 1][j]};
            const glm::vec3 nr[4] = {nrmAt(i, j), nrmAt(i, j), nrmAt(i + 1, j), nrmAt(i + 1, j)};
            const uint32_t base = uint32_t(mb.vertexCount());
            for (int v = 0; v < 4; ++v)
                mb.vertex(Vertex{pts[v], nr[v], color * f.shade, float(m), {f.uvx, 0.0f}, -1.0f});
            const bool flip = glm::dot(glm::cross(pts[1] - pts[0], pts[2] - pts[0]), q) < 0.0f;
            if (flip) {
                mb.addTriangle(base, base + 2, base + 1);
                mb.addTriangle(base, base + 3, base + 2);
            } else {
                mb.addTriangle(base, base + 1, base + 2);
                mb.addTriangle(base, base + 2, base + 3);
            }
        }
    if (caps) {
        const Facet f = facets.empty() ? Facet{} : facets[0];
        const glm::vec3 c0 = centroid(secs.front()), c1 = centroid(secs[1]);
        emitPoly(mb, secs.front(), c0 - c1, color * f.shade, m, f.uvx);
        const glm::vec3 e0 = centroid(secs.back()), e1 = centroid(secs[secs.size() - 2]);
        emitPoly(mb, secs.back(), e0 - e1, color * f.shade, m, f.uvx);
    }
}

// The wheel's radial frame at angle a (around the axle, X): out along the spoke, and across it.
glm::vec3 radialAt(float a) { return {0.0f, std::cos(a), std::sin(a)}; }
glm::vec3 acrossAt(float a) { return {0.0f, -std::sin(a), std::cos(a)}; }

// Heavy trucks and trailers ride on steel (or polished aluminium) disc wheels with hand holes,
// ten studs on a 285.75 mm circle, and drum brakes.
bool discWheel(const CarDesign& d) { return treadFor(d) == TreadPattern::Rib || d.duals; }

struct LugPattern {
    int count;
    float circle; // the bolt circle's radius
    float nut;    // the hex's circumradius
};
LugPattern lugsFor(const CarDesign& d)
{
    if (discWheel(d))
        return {10, 0.1429f, 0.0185f};             // 10 x 285.75, 33 mm nuts
    if (d.style == BodyStyle::Pickup || d.style == BodyStyle::SUV || heavyLivery(d.livery))
        return {d.rimRadius > 0.26f ? 8 : 6, d.rimRadius > 0.26f ? 0.0825f : 0.0699f, 0.0125f}; // 8 x 165.1 / 6 x 139.7
    return {5, 0.05715f, 0.0110f};                 // 5 x 114.3, 19-21 mm nuts
}

// The outer sidewall's surface (x) at radius r, matching the tyre profile in buildWheel.
float sidewallX(float r, float R, float rr, float hw)
{
    const float u = std::clamp((r - (rr + 0.012f)) / std::max(R - 0.03f - rr - 0.012f, 1e-3f), 0.0f, 1.0f);
    return hw - 0.01f + std::sin(u * kPi) * 0.018f + 0.004f - 0.012f * (1.0f - u);
}

// Raised lettering moulded into the outer sidewall: `text` centred at angle `at` (0 = the top as
// you face the wheel, positive clockwise), letters `h` tall with their middle at radius rc.
void sidewallText(redline::MeshBuilder& mb, const std::string& text, float at, float rc, float h, float R, float rr, float hw,
                  const glm::vec3& color)
{
    const float px = h / 7.0f, adv = 6.0f * px;
    const float total = adv * float(text.size()) - px;
    const float raise = std::clamp(h * 0.08f, 0.0006f, 0.0016f);
    auto P = [&](float gx, float gy, float lift) {
        // gx along the arc (clockwise), gy outward from rc.
        const float phi = at + gx / rc;
        const float r = rc + gy;
        return glm::vec3(sidewallX(r, R, rr, hw) + lift, r * std::cos(phi), -r * std::sin(phi));
    };
    for (size_t k = 0; k < text.size(); ++k) {
        const uint8_t* rows = glyph5x7(char(std::toupper(static_cast<unsigned char>(text[k]))));
        if (!rows)
            continue;
        const float x0 = -0.5f * total + float(k) * adv;
        for (int ri = 0; ri < 7; ++ri) {
            int c = 0;
            while (c < 5) {
                if (!(rows[ri] & (0x10 >> c))) {
                    ++c;
                    continue;
                }
                int e = c;
                while (e < 5 && (rows[ri] & (0x10 >> e)))
                    ++e;
                const float gx0 = x0 + float(c) * px, gx1 = x0 + float(e) * px;
                const float gy1 = 0.5f * h - float(ri) * px, gy0 = gy1 - px;
                const glm::vec3 b[4] = {P(gx0, gy0, -0.0004f), P(gx1, gy0, -0.0004f), P(gx1, gy1, -0.0004f), P(gx0, gy1, -0.0004f)};
                const glm::vec3 t[4] = {P(gx0, gy0, raise), P(gx1, gy0, raise), P(gx1, gy1, raise), P(gx0, gy1, raise)};
                const glm::vec3 mid = 0.125f * (b[0] + b[1] + b[2] + b[3] + t[0] + t[1] + t[2] + t[3]);
                emitPoly(mb, {t[0], t[1], t[2], t[3]}, {1.0f, 0.0f, 0.0f}, color, Material::Plain, 0.0f);
                for (int s = 0; s < 4; ++s) {
                    const int n2 = (s + 1) % 4;
                    emitPoly(mb, {b[s], b[n2], t[n2], t[s]}, 0.25f * (b[s] + b[n2] + t[n2] + t[s]) - mid, color * 0.8f,
                             Material::Plain, 0.0f);
                }
                c = e;
            }
        }
    }
}

// What's written on the tyre: a made-up maker and line for each kind of tyre, its size code.
void addSidewallLettering(redline::MeshBuilder& mb, const CarDesign& d, TreadPattern pattern, float R, float rr, float hw,
                          const glm::vec3& rubber)
{
    if (d.steelWheels) { // bias-ply: the size in inches and the plies, and not much else
        const float a = rr + 0.012f, b = R - 0.03f, big = std::clamp((b - a) * 0.20f, 0.012f, 0.022f);
        const float at = d.whitewall > 0.0f ? a + (b - a) * 0.80f : a + (b - a) * 0.62f;
        char size[32];
        std::snprintf(size, sizeof(size), "%.2f-%d  4 PLY", double(std::round(d.tyreWidth / 0.0254f * 10.0f) / 10.0f), rr > 0.203f ? 16 : 15);
        const glm::vec3 c = rubber * 2.4f;
        sidewallText(mb, "HAULWELL", 0.0f, at, big, R, rr, hw, c);
        sidewallText(mb, "HAULWELL", kPi, at, big, R, rr, hw, c);
        sidewallText(mb, size, 0.5f * kPi, at, big * 0.7f, R, rr, hw, c);
        sidewallText(mb, size, -0.5f * kPi, at, big * 0.7f, R, rr, hw, c);
        return;
    }
    const char* maker = "ROADWEARY";
    const char* line = "ALL SEASON TOURING";
    switch (pattern) {
    case TreadPattern::Performance: maker = "GRIPLOCK"; line = "SUPERSTICK MAX"; break;
    case TreadPattern::AllTerrain: maker = "MUDSLINGER"; line = "ALL TERRAIN M+S"; break;
    case TreadPattern::MudTerrain: maker = "MUDSLINGER"; line = "BOGHOG M/T  LT  3-PLY"; break;
    case TreadPattern::Rib: maker = "HAULWELL"; line = "LONGHAUL REGIONAL"; break;
    default: break;
    }
    // The size code: section width (mm) / aspect ratio (%) R rim diameter (in), as moulded.
    const int width = int(std::lround(d.tyreWidth * 1000.0f / 5.0f)) * 5;
    const int aspect = std::clamp(int(std::lround((R - rr) / d.tyreWidth * 100.0f / 5.0f)) * 5, 25, 95);
    const float rimIn = rr * 2.0f / 0.0254f;
    char size[48];
    if (pattern == TreadPattern::Rib)
        std::snprintf(size, sizeof(size), "%d/%dR22.5 LOAD RANGE G", width, aspect);
    else
        std::snprintf(size, sizeof(size), "%d/%dR%d %s", width, aspect, int(std::lround(rimIn)),
                      pattern == TreadPattern::AllTerrain ? "116T" : pattern == TreadPattern::Performance ? "98Y" : "94V");
    const float band0 = rr + 0.012f, band1 = R - 0.03f;
    const float big = std::clamp((band1 - band0) * 0.30f, 0.012f, 0.03f);
    const float small = big * 0.42f;
    const float rcBig = band0 + (band1 - band0) * 0.58f;
    const float rcSmall = band0 + (band1 - band0) * 0.30f;
    const glm::vec3 c = rubber * 2.6f; // moulded letters: a duller, greyer finish than the sidewall
    sidewallText(mb, maker, 0.0f, rcBig, big, R, rr, hw, c);
    sidewallText(mb, maker, kPi, rcBig, big, R, rr, hw, c);
    sidewallText(mb, line, 0.5f * kPi, rcBig, big * 0.55f, R, rr, hw, c);
    sidewallText(mb, size, -0.5f * kPi, rcBig, big * 0.55f, R, rr, hw, c);
    sidewallText(mb, "TUBELESS RADIAL", 0.0f, rcSmall, small, R, rr, hw, c);
    sidewallText(mb, "MAX PRESS 350 KPA 51 PSI", 0.95f * kPi, rcSmall, small, R, rr, hw, c);
    sidewallText(mb, "DOT KX7R 4826", -0.55f * kPi, rcSmall, small, R, rr, hw, c);
}

// One spoke from the mounting face out to the barrel: a chamfered section, dished (the face
// rises from the hub to the rim), widening as it nears the rim. `twist`: how far it swings round
// on the way out (a twin-spoke's legs splay apart).
void addSpoke(redline::MeshBuilder& mb, float a, float twist, float r0, float r1, float x0, float x1, float w0, float w1,
              float d0, float d1, const glm::vec3& color, float rough, int steps, bool chamfer)
{
    std::vector<std::vector<glm::vec3>> secs;
    for (int s = 0; s <= steps; ++s) {
        const float t = float(s) / float(steps);
        const float ang = a + twist * t;
        const glm::vec3 er = radialAt(ang), et = acrossAt(ang);
        const float r = r0 + (r1 - r0) * t;
        const float x = x0 + (x1 - x0) * (1.0f - (1.0f - t) * (1.0f - t)); // concave dish
        const float flare = 0.35f * w1 * glm::smoothstep(0.78f, 1.0f, t);   // the fillet into the barrel
        const float w = w0 + (w1 - w0) * t + flare;
        const float dep = d0 + (d1 - d0) * t;
        const float ch = chamfer ? std::min(0.004f, 0.3f * w) : 0.0f;
        const glm::vec3 c = er * r;
        const glm::vec3 X{1.0f, 0.0f, 0.0f};
        std::vector<glm::vec3> sec;
        if (chamfer)
            sec = {c + et * -w + X * (x - dep), c + et * -w + X * (x - ch), c + et * (-w + ch) + X * x,
                   c + et * (w - ch) + X * x,  c + et * w + X * (x - ch),   c + et * w + X * (x - dep)};
        else
            sec = {c + et * -w + X * (x - dep), c + et * -w + X * x, c + et * w + X * x, c + et * w + X * (x - dep)};
        secs.push_back(sec);
    }
    // The face machined bright, the chamfers polished, the sides cast (duller, a shade darker).
    std::vector<Facet> facets;
    if (chamfer)
        facets = {{0.78f, rough + 0.25f}, {1.12f, std::max(0.04f, rough - 0.1f)}, {1.0f, rough},
                  {1.12f, std::max(0.04f, rough - 0.1f)}, {0.78f, rough + 0.25f}, {0.45f, 0.6f}};
    else
        facets = {{0.78f, rough + 0.2f}, {1.0f, rough}, {0.78f, rough + 0.2f}, {0.45f, 0.6f}};
    sweepSolid(mb, secs, facets, color, Material::Metal);
}

// A hex nut (or a lug bolt's head) standing up from x0 along +X, with a rounded crown.
void addNut(redline::MeshBuilder& mb, const glm::vec3& at, float rc, float len, const glm::vec3& color, float rough)
{
    std::vector<std::vector<glm::vec3>> secs;
    auto hex = [&](float x, float s) {
        std::vector<glm::vec3> h;
        for (int k = 0; k < 6; ++k) {
            const float a = kPi / 6.0f + float(k) * kPi / 3.0f;
            h.push_back(at + glm::vec3(x, std::cos(a) * rc * s, std::sin(a) * rc * s));
        }
        return h;
    };
    secs.push_back(hex(0.0f, 1.0f));
    secs.push_back(hex(len * 0.78f, 1.0f));
    secs.push_back(hex(len * 0.92f, 0.82f));
    secs.push_back(hex(len, 0.5f));
    sweepSolid(mb, secs, std::vector<Facet>(6, Facet{1.0f, rough}), color, Material::Metal);
}

// A flat disc of `sides` (e.g. a dark lug pocket or a drilled hole) at x, facing +X or -X.
void addDisc(redline::MeshBuilder& mb, const glm::vec3& centre, float r, int sides, float facing, const glm::vec3& color,
             Material m = Material::Plain, float uvx = 0.0f)
{
    std::vector<glm::vec3> p;
    for (int k = 0; k < sides; ++k) {
        const float a = 2.0f * kPi * float(k) / float(sides);
        p.push_back(centre + glm::vec3(0.0f, std::cos(a) * r, std::sin(a) * r));
    }
    emitPoly(mb, p, {facing, 0.0f, 0.0f}, color, m, uvx);
}

// The disc's place in the wheel: its middle plane and radii (shared by the spinning disc in
// buildWheel and the still caliper in buildCaliper).
struct RotorSize {
    float x;     // the middle plane
    float outer; // outer radius
    float inner; // the friction band's inner edge
    float half;  // half its thickness
};
RotorSize rotorFor(const CarDesign& d)
{
    const float rr = d.rimRadius;
    RotorSize s;
    s.x = -0.035f;
    s.outer = rr - 0.055f;
    s.inner = s.outer - std::min(0.052f, s.outer * 0.36f);
    s.half = heavyLivery(d.livery) || d.style == BodyStyle::Pickup || d.style == BodyStyle::SUV ? 0.016f : 0.013f;
    return s;
}
} // namespace

// A 1950s wheel inside its tyre: a pressed steel disc in the car's own colour, slotted for the drum's air, a
// chrome hubcap snapped over the nuts, and the whitewall band vulcanised onto the tyre.
void addSteelWheel(redline::MeshBuilder& mb, const CarDesign& d, bool far)
{
    const float R = d.wheelRadius, rr = d.rimRadius, hw = d.tyreWidth * 0.5f, face = hw - 0.012f;
    const glm::vec3 white{0.80f, 0.79f, 0.74f}, chrome{0.86f, 0.87f, 0.89f}, own(1.0f);
    const int seg = far ? 20 : 72;
    auto turn = [&](const std::vector<glm::vec2>& profile, int n, const glm::vec3& c, Material m, float u) {
        const size_t first = mb.data().indices.size();
        revolve(mb, profile, n, c, m, u);
        fixWinding(mb.data(), first);
    };
    if (d.whitewall > 0.0f) {
        const float r0 = rr + 0.018f, r1 = std::min(r0 + d.whitewall, R - 0.036f);
        std::vector<glm::vec2> band;
        const int n = far ? 2 : 6;
        for (int k = 0; k <= n; ++k) {
            const float r = r0 + (r1 - r0) * float(k) / float(n);
            band.push_back({sidewallX(r, R, rr, hw) + (k == 0 || k == n ? -0.0004f : 0.0012f), r});
        }
        turn(band, seg, white, Material::Plain, 0.0f);
    }
    // The rim's rolled flange and the drop into its well, then the disc dished in to the drum.
    turn({{face - 0.040f, rr + 0.010f}, {face - 0.002f, rr + 0.013f}, {face + 0.006f, rr + 0.009f}, {face + 0.007f, rr + 0.001f},
          {face - 0.002f, rr - 0.008f}, {face - 0.020f, rr - 0.012f}, {face - 0.030f, rr - 0.022f}, {face - 0.032f, rr - 0.036f},
          {face - 0.022f, rr - 0.052f}, {face - 0.018f, 0.112f}, {face - 0.024f, 0.094f}, {face - 0.024f, 0.030f}},
         seg, own, Material::Paint, 0.0f);
    turn({{face - 0.030f, rr - 0.030f}, {-hw + 0.055f, rr - 0.034f}, {-hw + 0.020f, rr - 0.012f}, {-hw + 0.012f, rr + 0.010f}},
         far ? 12 : 48, glm::vec3(0.05f), Material::Plain, 0.0f);
    // The hubcap: a full dome with a pressed step and a raised middle.
    turn({{face - 0.020f, 0.126f}, {face - 0.010f, 0.128f}, {face - 0.002f, 0.122f}, {face + 0.004f, 0.110f}, {face + 0.007f, 0.092f},
          {face + 0.006f, 0.080f}, {face + 0.012f, 0.066f}, {face + 0.021f, 0.040f}, {face + 0.024f, 0.018f}, {face + 0.0245f, 0.0f}},
         far ? 14 : 56, chrome, Material::Metal, 0.05f);
    if (far)
        return;
    // Slots round the disc, between the hubcap and the rim; the valve stem.
    const float rh = rr - 0.046f;
    for (int k = 0; k < 8; ++k) {
        const float a = 2.0f * kPi * (float(k) + 0.5f) / 8.0f;
        std::vector<glm::vec3> hole;
        for (int s = 0; s < 14; ++s) {
            const float t = 2.0f * kPi * float(s) / 14.0f;
            hole.push_back(radialAt(a) * (rh + std::sin(t) * 0.0065f) + acrossAt(a) * (std::cos(t) * 0.019f) + glm::vec3(face - 0.0212f, 0.0f, 0.0f));
        }
        emitPoly(mb, hole, {1.0f, 0.0f, 0.0f}, glm::vec3(0.012f), Material::Plain, 0.0f);
    }
    turn({{-hw + 0.02f, rr - 0.045f}, {face - 0.050f, rr - 0.045f}, {face - 0.046f, rr - 0.055f}, {face - 0.046f, 0.08f}}, 48,
         glm::vec3(0.26f, 0.19f, 0.15f), Material::Metal, 0.75f); // the brake drum
}

MeshData buildWheel(const CarDesign& d, bool far)
{
    redline::MeshBuilder mb;
    const float R = d.wheelRadius, w = d.tyreWidth, rr = d.rimRadius;
    const float hw = w * 0.5f;
    const glm::vec3 rubber{0.035f, 0.035f, 0.037f};

    // --- Tyre: sidewalls bulging out, rounded shoulders, a tread with grooves ---
    std::vector<glm::vec2> tyre;
    auto sidewall = [&](float side, bool outward) {
        // From the rim out to the shoulder (or back), along one side.
        const int n = far ? 3 : 7;
        for (int k = 0; k <= n; ++k) {
            const float u = outward ? float(k) / float(n) : 1.0f - float(k) / float(n);
            const float r = rr + 0.012f + (R - 0.03f - rr - 0.012f) * u;
            const float bulge = std::sin(u * kPi) * 0.018f + 0.004f;
            tyre.push_back({side * (hw - 0.01f + bulge - 0.012f * (1.0f - u)), r});
        }
    };
    // New tread is about 8.5 mm deep on a car, 12 on a light truck's all-terrain, 15 on a truck's.
    const TreadPattern pattern = treadFor(d);
    const float treadDepth = d.steelWheels ? 0.0085f : pattern == TreadPattern::Rib ? 0.015f : pattern == TreadPattern::AllTerrain ? 0.012f : 0.0085f;
    const float floorR = R - treadDepth;
    sidewall(-1.0f, true);
    if (far) {
        tyre.push_back({-hw + 0.012f, R - 0.008f});
        tyre.push_back({hw - 0.012f, R - 0.008f});
    } else {
        // The carcass under the tread: the grooves' floor, from shoulder to shoulder.
        tyre.push_back({-hw + 0.012f, floorR});
        tyre.push_back({hw - 0.012f, floorR});
    }
    sidewall(1.0f, false);
    const size_t firstTyreIndex = mb.data().indices.size();
    const size_t firstTyreVertex = mb.vertexCount();
    const int tyreSegments = far ? 18 : 96;
    revolve(mb, tyre, tyreSegments, rubber, Material::Plain, 0.0f);
    fixWinding(mb.data(), firstTyreIndex);
    if (!far) {
        // The groove floor in shadow; the sidewall a shade lighter (worn rubber).
        for (size_t v = firstTyreVertex; v < mb.vertexCount(); ++v) {
            Vertex& vx = mb.data().vertices[v];
            const float r = glm::length(glm::vec2(vx.position.y, vx.position.z));
            if (r > floorR - 0.004f)
                vx.color = rubber * 0.55f;
            else
                vx.color = rubber * 1.3f;
        }
        addTread(mb, pattern, R, -hw + 0.012f, hw - 0.012f, floorR, rubber);
        addSidewallLettering(mb, d, pattern, R, rr, hw, rubber);
    }

    if (d.steelWheels) {
        addSteelWheel(mb, d, far);
        return std::move(mb.data());
    }

    // --- Rim ---
    const glm::vec3 rim = d.rimColor;
    const float rough = d.rimRoughness;
    const float faceX = hw - 0.012f;
    const bool disc = discWheel(d);
    const LugPattern lugs = lugsFor(d);
    const size_t firstRim = mb.data().indices.size();
    // The outer lip: the flange the bead seats against, curled over and polished, then down the
    // inside of the face to where the spokes meet it.
    std::vector<glm::vec2> lip = {{faceX - 0.045f, rr + 0.010f}, {faceX - 0.006f, rr + 0.013f}, {faceX + 0.003f, rr + 0.012f},
                                  {faceX + 0.008f, rr + 0.006f}, {faceX + 0.009f, rr - 0.002f}, {faceX + 0.006f, rr - 0.010f},
                                  {faceX - 0.002f, rr - 0.016f}, {faceX - 0.014f, rr - 0.019f}};
    revolve(mb, lip, far ? 18 : 72, rim, Material::Metal, std::max(0.04f, rough - 0.05f));
    // The barrel, seen through the spokes: the drop centre (where the bead drops in to mount the
    // tyre), the inner bead seat and the inner flange. Cast, unpolished, in shadow.
    std::vector<glm::vec2> barrel = {{faceX - 0.014f, rr - 0.019f}, {faceX - 0.030f, rr - 0.022f}, {faceX - 0.042f, rr - 0.036f},
                                     {-hw + 0.065f, rr - 0.036f},   {-hw + 0.050f, rr - 0.022f}, {-hw + 0.022f, rr - 0.019f},
                                     {-hw + 0.012f, rr - 0.008f},   {-hw + 0.012f, rr + 0.010f}};
    revolve(mb, barrel, far ? 12 : 48, rim * 0.5f, Material::Metal, 0.5f);
    fixWinding(mb.data(), firstRim);

    const float hubR = std::max(0.075f, lugs.circle + lugs.nut + 0.016f);
    const float hubX = faceX - (disc ? 0.035f : 0.055f);
    const float spokeEnd = rr - 0.016f;
    const glm::vec3 chrome{0.80f, 0.80f, 0.82f};

    if (disc) {
        // A dished steel (or polished aluminium) disc: the mounting face, a raised ring, then out
        // to the barrel, with ten hand holes round it.
        std::vector<glm::vec2> plate = {{faceX - 0.012f, spokeEnd + 0.004f}, {faceX - 0.018f, spokeEnd - 0.022f},
                                        {hubX + 0.012f, hubR + 0.050f},      {hubX + 0.006f, hubR + 0.022f},
                                        {hubX + 0.002f, hubR},               {hubX + 0.002f, 0.072f}};
        const size_t first = mb.data().indices.size();
        revolve(mb, plate, far ? 18 : 72, rim, Material::Metal, rough);
        fixWinding(mb.data(), first);
        auto plateX = [&](float r) {
            for (size_t k = 0; k + 1 < plate.size(); ++k) {
                const glm::vec2 a = plate[k], b = plate[k + 1];
                if ((r - a.y) * (r - b.y) <= 0.0f && std::abs(a.y - b.y) > 1e-5f)
                    return a.x + (b.x - a.x) * (r - a.y) / (b.y - a.y);
            }
            return hubX + 0.002f;
        };
        if (!far) {
            const float rh = 0.5f * (hubR + 0.03f + spokeEnd - 0.03f);
            for (int k = 0; k < 10; ++k) {
                const float a = 2.0f * kPi * (float(k) + 0.5f) / 10.0f;
                std::vector<glm::vec3> hole;
                for (int s = 0; s < 16; ++s) {
                    const float t = 2.0f * kPi * float(s) / 16.0f;
                    const glm::vec3 p = radialAt(a) * (rh + std::sin(t) * 0.028f) + acrossAt(a) * (std::cos(t) * 0.042f);
                    const float r = glm::length(glm::vec2(p.y, p.z));
                    hole.push_back(p + glm::vec3(plateX(r) + 0.0008f, 0.0f, 0.0f));
                }
                emitPoly(mb, hole, {1.0f, 0.0f, 0.0f}, glm::vec3(0.015f), Material::Plain, 0.0f);
            }
        }
        // The axle's hub and its domed cap.
        std::vector<glm::vec2> cap = {{hubX - 0.004f, 0.074f}, {hubX + 0.028f, 0.071f}, {hubX + 0.046f, 0.055f},
                                      {hubX + 0.054f, 0.030f}, {hubX + 0.056f, 0.0f}};
        const size_t firstCap = mb.data().indices.size();
        revolve(mb, cap, far ? 10 : 40, chrome, Material::Metal, 0.1f);
        fixWinding(mb.data(), firstCap);
    } else {
        // The mounting face the nuts clamp: a thick disc the spokes grow out of, the centre bore
        // stepped down to the cap.
        std::vector<glm::vec2> face = {{hubX - 0.030f, hubR + 0.012f}, {hubX - 0.002f, hubR + 0.012f}, {hubX + 0.002f, hubR + 0.007f},
                                       {hubX + 0.002f, 0.040f},        {hubX - 0.006f, 0.036f},        {hubX - 0.006f, 0.0f}};
        const size_t firstFace = mb.data().indices.size();
        revolve(mb, face, far ? 12 : 48, rim, Material::Metal, rough);
        fixWinding(mb.data(), firstFace);

        // Spokes. Ten-spoke designs are built the way most modern alloys are: five split
        // twin-spokes, each pair joined at the hub and splaying apart to the rim.
        const int n = far ? std::min(d.spokes, 5) : d.spokes;
        const bool twin = !far && d.spokes == 10;
        const float r0 = hubR - 0.010f, x0 = hubX + 0.002f, x1 = faceX - 0.007f;
        const int steps = far ? 2 : 12;
        if (twin) {
            const float pitch = 2.0f * kPi * spokeEnd / 5.0f;
            const float w1 = 0.075f * pitch, w0 = w1 * 0.85f;
            for (int k = 0; k < 5; ++k) {
                const float a = 2.0f * kPi * float(k) / 5.0f;
                for (float leg : {-1.0f, 1.0f}) {
                    const float start = leg * 0.95f * w0 / r0;
                    const float end = leg * 1.75f * w1 / spokeEnd;
                    addSpoke(mb, a + start, end - start, r0, spokeEnd, x0, x1, w0, w1, 0.030f, 0.020f, rim, rough, steps, true);
                }
            }
        } else {
            const float pitch = 2.0f * kPi * spokeEnd / float(n);
            const float ratio = n <= 6 ? 0.21f : n <= 8 ? 0.16f : 0.12f;
            const float w1 = ratio * pitch, w0 = w1 * 0.72f;
            for (int k = 0; k < n; ++k)
                addSpoke(mb, 2.0f * kPi * float(k) / float(n), 0.0f, r0, spokeEnd, x0, x1, w0, w1, 0.030f, 0.020f, rim, rough,
                         steps, !far);
        }

        // The centre cap: a small dark dome with the maker's chrome ring.
        std::vector<glm::vec2> cap = {{hubX - 0.004f, 0.031f}, {hubX + 0.003f, 0.0305f}, {hubX + 0.007f, 0.025f},
                                      {hubX + 0.009f, 0.012f}, {hubX + 0.0095f, 0.0f}};
        const size_t firstCap = mb.data().indices.size();
        revolve(mb, cap, far ? 10 : 32, glm::vec3(0.035f, 0.035f, 0.04f), Material::Metal, 0.25f);
        if (!far) {
            std::vector<glm::vec2> ring = {{hubX + 0.0090f, 0.0175f}, {hubX + 0.0104f, 0.0160f}, {hubX + 0.0108f, 0.0125f},
                                           {hubX + 0.0098f, 0.0110f}};
            revolve(mb, ring, 32, chrome, Material::Metal, 0.06f);
        }
        fixWinding(mb.data(), firstCap);
    }

    if (!far) {
        // Lug nuts, each in its pocket on the mounting face.
        const float nutLen = disc ? 0.030f : 0.016f;
        for (int k = 0; k < lugs.count; ++k) {
            const float a = 2.0f * kPi * (float(k) + 0.5f) / float(lugs.count);
            const glm::vec3 at = radialAt(a) * lugs.circle;
            addDisc(mb, at + glm::vec3(hubX + 0.0022f, 0.0f, 0.0f), lugs.nut * 1.3f, 16, 1.0f, glm::vec3(0.025f));
            addNut(mb, at + glm::vec3(hubX - 0.003f, 0.0f, 0.0f), lugs.nut, nutLen, chrome, 0.12f);
        }
        // The valve stem, between two spokes, angled out from under the lip: rubber, a metal cap.
        {
            const int between = disc ? 10 : (d.spokes == 10 ? 5 : std::max(d.spokes, 1));
            const float a = kPi / float(between) + (disc ? 0.08f : 0.0f);
            const glm::vec3 er = radialAt(a);
            const glm::vec3 base = er * (rr - 0.018f) + glm::vec3(faceX - 0.016f, 0.0f, 0.0f);
            const glm::vec3 X = glm::normalize(glm::vec3(1.0f, 0.0f, 0.0f) + er * 0.45f);
            const glm::vec3 Y = glm::normalize(er - glm::dot(er, X) * X), Z = glm::cross(X, Y);
            redline::MeshBuilder nb;
            std::vector<glm::vec2> stem = {{0.0f, 0.0062f}, {0.010f, 0.0050f}, {0.016f, 0.0042f}, {0.017f, 0.0f}};
            revolve(nb, stem, 12, glm::vec3(0.02f), Material::Plain, 0.0f);
            std::vector<glm::vec2> capv = {{0.015f, 0.0043f}, {0.026f, 0.0043f}, {0.027f, 0.0030f}, {0.0275f, 0.0f}};
            revolve(nb, capv, 12, glm::vec3(0.55f), Material::Metal, 0.3f);
            fixWinding(nb.data(), 0);
            mb.append(nb.data(), glm::mat3(X, Y, Z), base);
        }
    }

    // --- Brakes (the spinning part: disc and hat, or a drum) ---
    if (disc) {
        std::vector<glm::vec2> drum = {{-hw + 0.02f, rr - 0.045f}, {hubX - 0.034f, rr - 0.045f}, {hubX - 0.030f, rr - 0.055f},
                                       {hubX - 0.030f, 0.08f}};
        const size_t first = mb.data().indices.size();
        revolve(mb, drum, far ? 12 : 48, glm::vec3(0.26f, 0.19f, 0.15f), Material::Metal, 0.75f);
        fixWinding(mb.data(), first);
    } else {
        const RotorSize rs = rotorFor(d);
        const float xo = rs.x + rs.half, xi = rs.x - rs.half, plateT = 0.0075f;
        const glm::vec3 iron{0.46f, 0.45f, 0.44f}, rust{0.30f, 0.20f, 0.15f};
        const size_t first = mb.data().indices.size();
        const int seg = far ? 20 : 72;
        // The friction faces: bright machined iron where the pads sweep it, a rusty lip outside.
        std::vector<glm::vec2> faceOut, faceIn;
        for (int k = 0; k <= 4; ++k) {
            const float r = rs.outer - 0.003f - (rs.outer - 0.003f - rs.inner) * float(k) / 4.0f;
            faceOut.push_back({xo, r});
        }
        revolve(mb, faceOut, seg, iron, Material::Metal, 0.32f);
        for (int k = 0; k <= 1; ++k)
            faceIn.push_back({xi, rs.inner + (rs.outer - rs.inner) * float(k)});
        revolve(mb, faceIn, far ? 12 : 48, iron, Material::Metal, 0.32f);
        std::vector<glm::vec2> lipOut = {{xo, rs.outer - 0.003f}, {xo - 0.001f, rs.outer}, {xo - plateT, rs.outer}};
        revolve(mb, lipOut, seg, rust, Material::Metal, 0.8f);
        if (far) {
            std::vector<glm::vec2> edge = {{xi, rs.outer}, {xo - plateT, rs.outer}};
            revolve(mb, edge, 12, rust, Material::Metal, 0.8f);
        } else {
            std::vector<glm::vec2> lipIn = {{xi, rs.outer}, {xi + plateT, rs.outer}};
            revolve(mb, lipIn, seg, rust, Material::Metal, 0.8f);
            // The cooling vanes between the two plates, and the dark core behind them.
            std::vector<glm::vec2> core = {{xi + plateT, rs.inner + 0.006f}, {xo - plateT, rs.inner + 0.006f}};
            revolve(mb, core, 36, glm::vec3(0.05f), Material::Plain, 0.0f);
            const int vanes = 36;
            for (int k = 0; k < vanes; ++k) {
                const float a = 2.0f * kPi * float(k) / float(vanes);
                std::vector<std::vector<glm::vec3>> secs;
                for (float r : {rs.inner + 0.004f, rs.outer - 0.0005f}) {
                    const glm::vec3 c = radialAt(a + (r - rs.inner) * 0.6f) * r, t = acrossAt(a + (r - rs.inner) * 0.6f);
                    secs.push_back({c + t * -0.002f + glm::vec3(xi + plateT, 0, 0), c + t * 0.002f + glm::vec3(xi + plateT, 0, 0),
                                    c + t * 0.002f + glm::vec3(xo - plateT, 0, 0), c + t * -0.002f + glm::vec3(xo - plateT, 0, 0)});
                }
                sweepSolid(mb, secs, std::vector<Facet>(4, Facet{1.0f, 0.8f}), rust, Material::Metal, false);
            }
            // Sports cars' discs are cross-drilled: rows of holes swept in a spiral.
            if (d.redCalipers || treadFor(d) == TreadPattern::Performance) {
                const float bw = rs.outer - 0.003f - rs.inner;
                for (int g = 0; g < 24; ++g)
                    for (int h = 0; h < 3; ++h) {
                        const float a = 2.0f * kPi * float(g) / 24.0f + float(h) * 0.07f;
                        const float r = rs.inner + bw * (0.25f + 0.25f * float(h));
                        addDisc(mb, radialAt(a) * r + glm::vec3(xo + 0.0003f, 0.0f, 0.0f), 0.0032f, 8, 1.0f, glm::vec3(0.02f));
                    }
            }
        }
        // The hat: from the friction ring up to the hub face, which the wheel bolts against.
        const float hatR = rs.inner - 0.004f, hatX = hubX - 0.032f;
        std::vector<glm::vec2> hat = {{xo - 0.002f, hatR}, {hatX - 0.003f, hatR}, {hatX, hatR - 0.004f}, {hatX, 0.034f}};
        revolve(mb, hat, far ? 12 : 48, glm::vec3(0.27f, 0.25f, 0.24f), Material::Metal, 0.6f);
        fixWinding(mb.data(), first);
    }
    return std::move(mb.data());
}

// Splits a wheel into its rim (everything metal) and its tyre, and folds the
// tyre into a flat: below the axle the carcass sags most of the way down to
// the rim and bulges out sideways, the way a flat looks parked or rolling.
void splitTyre(const MeshData& wheel, const CarDesign& d, MeshData& rimOnly, MeshData& flat)
{
    rimOnly = {};
    flat = {};
    rimOnly.origin = flat.origin = wheel.origin;
    const float R = d.wheelRadius, rr = d.rimRadius;
    const float keep = 0.25f; // how much of the sidewall's height is left at the bottom
    auto isTyre = [&](const Vertex& v) {
        return redline::Material(int(v.material + 0.5f)) == Material::Plain &&
               glm::length(glm::vec2(v.position.y, v.position.z)) > rr + 0.004f;
    };
    std::vector<int32_t> mapRim(wheel.vertices.size(), -1), mapFlat(wheel.vertices.size(), -1);
    for (size_t i = 0; i + 2 < wheel.indices.size(); i += 3) {
        const uint32_t a = wheel.indices[i], b = wheel.indices[i + 1], c = wheel.indices[i + 2];
        const bool tyre = isTyre(wheel.vertices[a]) && isTyre(wheel.vertices[b]) && isTyre(wheel.vertices[c]);
        MeshData& out = tyre ? flat : rimOnly;
        std::vector<int32_t>& map = tyre ? mapFlat : mapRim;
        for (uint32_t o : {a, b, c}) {
            if (map[o] < 0) {
                map[o] = int32_t(out.vertices.size());
                Vertex v = wheel.vertices[o];
                if (tyre) {
                    const float r = glm::length(glm::vec2(v.position.y, v.position.z));
                    const float down = r > 1e-4f ? std::max(0.0f, -v.position.y / r) : 0.0f;
                    const float sag = down * down;
                    const float nr = rr + (r - rr) * (1.0f - sag * (1.0f - keep));
                    const float s = r > 1e-4f ? nr / r : 1.0f;
                    v.position.y *= s;
                    v.position.z *= s;
                    v.position.x *= 1.0f + 0.3f * sag * std::clamp((r - rr) / std::max(R - rr, 1e-3f), 0.0f, 1.0f);
                    v.color *= 0.9f;
                }
                out.vertices.push_back(v);
            }
            out.indices.push_back(uint32_t(map[o]));
        }
    }
    for (MeshData* m : {&rimOnly, &flat}) {
        m->bounds = {};
        for (const Vertex& v : m->vertices)
            m->bounds.include(v.position + m->origin);
    }
}


MeshData buildCaliper(const CarDesign& d)
{
    redline::MeshBuilder mb;
    const float rr = d.rimRadius, hw = d.tyreWidth * 0.5f;
    auto P = [](float r, float a, float x) { return glm::vec3(x, std::sin(a) * r, std::cos(a) * r); };
    if (discWheel(d)) {
        // Drum brakes: all that shows is the backing plate (dust shield) behind the drum.
        std::vector<glm::vec2> shield = {{-hw + 0.012f, 0.10f}, {-hw + 0.012f, rr - 0.035f}, {-hw + 0.03f, rr - 0.035f}};
        revolve(mb, shield, 40, glm::vec3(0.07f, 0.07f, 0.075f), Material::Metal, 0.7f);
        fixWinding(mb.data(), 0);
        return std::move(mb.data());
    }
    // A caliper straddling the top-rear of the disc: the outboard half (the one you see through
    // the spokes), a bridge over the disc's edge, the inboard half with the pistons, the pads
    // pressed either side of the disc, and the two bolts that hold the halves together.
    const RotorSize rs = rotorFor(d);
    const bool red = d.redCalipers;
    const glm::vec3 col = red ? glm::vec3(0.62f, 0.05f, 0.03f) : glm::vec3(0.24f, 0.23f, 0.22f);
    const Material mat = red ? Material::Metal : Material::Plain;
    const float rough = red ? 0.30f : 0.0f;
    const float ac = 2.35f, span = red ? 0.46f : 0.36f; // a sports car's four-piston caliper is longer
    // A rounded block swept round the arc: its section (x0..x1 across, r0..r1 out) eased in at
    // both ends so they come out rounded, not cut off square.
    auto block = [&](float x0, float x1, float r0, float r1, float halfSpan, const glm::vec3& c, Material m, float u) {
        const float ch = std::min({0.004f, 0.3f * (x1 - x0), 0.3f * (r1 - r0)});
        std::vector<std::vector<glm::vec3>> secs;
        const int steps = 14;
        for (int s = 0; s <= steps; ++s) {
            const float t = float(s) / float(steps);
            const float e = std::abs(2.0f * t - 1.0f);
            const float k = 1.0f - 0.32f * std::pow(e, 6.0f);
            const float a = ac - halfSpan + 2.0f * halfSpan * t;
            const float xm = 0.5f * (x0 + x1), rm = 0.5f * (r0 + r1);
            const float hx = 0.5f * (x1 - x0) * k, hr = 0.5f * (r1 - r0) * k;
            const float cc = ch * k;
            secs.push_back({P(rm - hr, a, xm - hx + cc), P(rm - hr, a, xm + hx - cc), P(rm - hr + cc, a, xm + hx),
                            P(rm + hr - cc, a, xm + hx), P(rm + hr, a, xm + hx - cc), P(rm + hr, a, xm - hx + cc),
                            P(rm + hr - cc, a, xm - hx), P(rm - hr + cc, a, xm - hx)});
        }
        std::vector<Facet> f = {{0.7f, u}, {0.9f, u}, {1.0f, u}, {0.9f, u}, {0.85f, u}, {0.9f, u}, {0.7f, u}, {0.8f, u}};
        sweepSolid(mb, secs, f, c, m);
    };
    const float xo = rs.x + rs.half, xi = rs.x - rs.half;
    block(xo + 0.0028f, xo + 0.027f, rs.inner - 0.006f, rs.outer + 0.009f, span, col, mat, rough);       // outboard half
    block(xi - 0.014f, xo + 0.014f, rs.outer + 0.004f, rs.outer + 0.017f, span * 0.82f, col, mat, rough); // the bridge
    block(xi - 0.030f, xi - 0.0028f, rs.inner - 0.006f, rs.outer + 0.009f, span, col, mat, rough);       // inboard half
    const glm::vec3 pad{0.07f, 0.07f, 0.07f};
    block(xo + 0.0003f, xo + 0.0030f, rs.inner + 0.004f, rs.outer - 0.003f, span * 0.82f, pad, Material::Plain, 0.0f);
    block(xi - 0.0030f, xi - 0.0003f, rs.inner + 0.004f, rs.outer - 0.003f, span * 0.82f, pad, Material::Plain, 0.0f);
    // The bridge bolts' heads on the outboard face, near either end.
    for (float e : {-0.72f, 0.72f}) {
        const float a = ac + e * span;
        const glm::vec3 at = P(rs.outer + 0.001f, a, xo + 0.026f);
        addNut(mb, at, 0.0055f, 0.005f, glm::vec3(0.55f, 0.55f, 0.57f), 0.3f);
    }
    // The bleed nipple on the inboard half's top.
    addNut(mb, P(rs.outer + 0.004f, ac - 0.5f * span, xi - 0.030f) - glm::vec3(0.006f, 0.0f, 0.0f), 0.0035f, 0.008f,
           glm::vec3(0.6f, 0.55f, 0.4f), 0.3f);
    return std::move(mb.data());
}

// ---------------------------------------------------------------------------
// Close-up detail. Lights, grilles, plates and door handles are laid onto the
// detailed body as thin layers that follow its surface (so their outlines are
// crisp curves, not the body's grid), and the cabin behind the see-through
// glass gets a lining, seats, a dashboard and a steering wheel.

// Where the body's surface is, seen along one axis (from the front, the back
// or a side), so that parts can be laid onto it.
class SurfaceProbe {
public:
    // axis 2 = look along Z (plane coordinates x, y); axis 0 = along X (plane z, y).
    // positive: take the surface furthest toward +axis (the nose, the left side), else -axis.
    SurfaceProbe(const BodyGrid& g, int axis, bool positive, float tMin, float tMax)
        : m_g(g), m_axis(axis), m_sign(positive ? 1.0f : -1.0f)
    {
        for (int i = 0; i + 1 < g.stations; ++i) {
            if (g.st[size_t(i + 1)].t < tMin || g.st[size_t(i)].t > tMax)
                continue;
            for (int j = 0; j < g.ring; ++j) {
                const int j1 = (j + 1) % g.ring;
                const auto a = uint32_t(i * g.ring + j), b = uint32_t((i + 1) * g.ring + j);
                const auto c = uint32_t((i + 1) * g.ring + j1), e = uint32_t(i * g.ring + j1);
                m_tris.push_back({a, b, c});
                m_tris.push_back({a, c, e});
            }
        }
        m_lo = glm::vec2(1e9f);
        glm::vec2 hi(-1e9f);
        for (const auto& t : m_tris)
            for (uint32_t v : t) {
                m_lo = glm::min(m_lo, plane(g.pos[v]));
                hi = glm::max(hi, plane(g.pos[v]));
            }
        m_nx = std::max(1, int((hi.x - m_lo.x) / kCell) + 1);
        m_ny = std::max(1, int((hi.y - m_lo.y) / kCell) + 1);
        m_bins.resize(size_t(m_nx * m_ny));
        for (size_t k = 0; k < m_tris.size(); ++k) {
            glm::vec2 a(1e9f), b(-1e9f);
            for (uint32_t v : m_tris[k]) {
                a = glm::min(a, plane(g.pos[v]));
                b = glm::max(b, plane(g.pos[v]));
            }
            const glm::ivec2 c0 = cellOf(a), c1 = cellOf(b);
            for (int y = c0.y; y <= c1.y; ++y)
                for (int x = c0.x; x <= c1.x; ++x)
                    m_bins[size_t(y * m_nx + x)].push_back(uint32_t(k));
        }
    }

    glm::vec2 plane(const glm::vec3& p) const { return m_axis == 2 ? glm::vec2(p.x, p.y) : glm::vec2(p.z, p.y); }

    // The outermost surface point at plane position q, with its normal.
    bool hit(const glm::vec2& q, glm::vec3& pos, glm::vec3& nrm) const
    {
        if (q.x < m_lo.x || q.y < m_lo.y)
            return false;
        const glm::ivec2 c = cellOf(q);
        if (c.x >= m_nx - 0 || c.y >= m_ny - 0)
            return false;
        float best = -1e9f;
        bool found = false;
        for (uint32_t k : m_bins[size_t(c.y * m_nx + c.x)]) {
            const auto& t = m_tris[k];
            const glm::vec2 a = plane(m_g.pos[t[0]]), b = plane(m_g.pos[t[1]]), e = plane(m_g.pos[t[2]]);
            const glm::vec2 v0 = b - a, v1 = e - a, v2 = q - a;
            const float den = v0.x * v1.y - v1.x * v0.y;
            if (std::abs(den) < 1e-12f)
                continue;
            const float w1 = (v2.x * v1.y - v1.x * v2.y) / den;
            const float w2 = (v0.x * v2.y - v2.x * v0.y) / den;
            const float w0 = 1.0f - w1 - w2;
            if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f)
                continue;
            const glm::vec3 p = m_g.pos[t[0]] * w0 + m_g.pos[t[1]] * w1 + m_g.pos[t[2]] * w2;
            const float along = m_sign * p[m_axis];
            if (along > best) {
                best = along;
                pos = p;
                nrm = m_g.nrm[t[0]] * w0 + m_g.nrm[t[1]] * w1 + m_g.nrm[t[2]] * w2;
                found = true;
            }
        }
        if (found)
            nrm = glm::normalize(nrm + glm::vec3(1e-7f));
        return found;
    }

private:
    static constexpr float kCell = 0.02f;
    glm::ivec2 cellOf(const glm::vec2& p) const
    {
        return {std::clamp(int((p.x - m_lo.x) / kCell), 0, m_nx - 1), std::clamp(int((p.y - m_lo.y) / kCell), 0, m_ny - 1)};
    }
    const BodyGrid& m_g;
    int m_axis;
    float m_sign;
    std::vector<std::array<uint32_t, 3>> m_tris;
    std::vector<std::vector<uint32_t>> m_bins;
    glm::vec2 m_lo{0.0f};
    int m_nx = 1, m_ny = 1;
};

// A rounded convex outline (a lamp, a grille, a plate) as a signed distance:
// negative inside, in metres.
class Outline {
public:
    Outline(std::vector<glm::vec2> corners, float rounding) : m_r(rounding)
    {
        float area = 0.0f;
        for (size_t i = 0; i < corners.size(); ++i) {
            const glm::vec2 a = corners[i], b = corners[(i + 1) % corners.size()];
            area += a.x * b.y - b.x * a.y;
        }
        if (area < 0.0f)
            std::reverse(corners.begin(), corners.end());
        // Pull every edge in by the rounding radius; the distance to that
        // smaller outline, less the radius, has round corners.
        const size_t n = corners.size();
        std::vector<glm::vec2> p0(n), dir(n);
        for (size_t i = 0; i < n; ++i) {
            const glm::vec2 a = corners[i], b = corners[(i + 1) % n];
            dir[i] = glm::normalize(b - a);
            p0[i] = a + glm::vec2(-dir[i].y, dir[i].x) * rounding;
        }
        for (size_t i = 0; i < n; ++i) {
            const size_t k = (i + n - 1) % n; // edges k and i meet at corner i
            const float den = dir[k].x * dir[i].y - dir[k].y * dir[i].x;
            if (std::abs(den) < 1e-6f) {
                m_poly.push_back(p0[i]);
                continue;
            }
            const glm::vec2 w = p0[i] - p0[k];
            const float s = (w.x * dir[i].y - w.y * dir[i].x) / den;
            m_poly.push_back(p0[k] + dir[k] * s);
        }
    }

    float distance(const glm::vec2& p) const
    {
        const auto& v = m_poly;
        float d = glm::dot(p - v[0], p - v[0]);
        float s = 1.0f;
        for (size_t i = 0, j = v.size() - 1; i < v.size(); j = i, ++i) {
            const glm::vec2 e = v[j] - v[i], w = p - v[i];
            const glm::vec2 b = w - e * std::clamp(glm::dot(w, e) / glm::dot(e, e), 0.0f, 1.0f);
            d = std::min(d, glm::dot(b, b));
            const bool c1 = p.y >= v[i].y, c2 = p.y < v[j].y, c3 = e.x * w.y > e.y * w.x;
            if ((c1 && c2 && c3) || (!c1 && !c2 && !c3))
                s = -s;
        }
        return s * std::sqrt(d) - m_r;
    }

private:
    std::vector<glm::vec2> m_poly;
    float m_r;
};

// Distance to the nearest wall of a honeycomb mesh (cells `size` across).
float honeycombEdge(glm::vec2 p, float size)
{
    p /= size;
    const glm::vec2 r{1.0f, 1.7320508f}, h = r * 0.5f;
    auto wrap = [&](glm::vec2 q) { return q - r * glm::floor(q / r) - h; };
    const glm::vec2 a = wrap(p), b = wrap(p - h);
    const glm::vec2 gv = glm::dot(a, a) < glm::dot(b, b) ? a : b;
    const glm::vec2 ag = glm::abs(gv);
    const float hex = std::max(glm::dot(ag, glm::normalize(glm::vec2(1.0f, 1.7320508f))), ag.x);
    return (0.5f - hex) * size;
}

bool sameLook(const Look& a, const Look& b)
{
    return a.material == b.material && a.color == b.color && a.uvx == b.uvx;
}

// Lays a pattern onto the surface: a grid of small cells over [lo, hi] in
// the probe's plane, each cell coloured by `pattern` (false = leave the body
// showing), lifted `lift` metres off the paint. `facing`: the surface must
// face this way (dot > minFacing), so a front lamp never spills onto the hood.
template <typename Pattern>
void layOnto(redline::MeshBuilder& mb, const SurfaceProbe& probe, glm::vec2 lo, glm::vec2 hi, float cell, float lift,
             const glm::vec3& facing, float minFacing, const Pattern& pattern)
{
    const int nx = std::max(1, int(std::ceil((hi.x - lo.x) / cell)));
    const int ny = std::max(1, int(std::ceil((hi.y - lo.y) / cell)));
    std::vector<glm::vec3> P(size_t((nx + 1) * (ny + 1))), N(P.size());
    std::vector<char> ok(P.size(), 0);
    for (int y = 0; y <= ny; ++y)
        for (int x = 0; x <= nx; ++x) {
            const size_t k = size_t(y * (nx + 1) + x);
            ok[k] = probe.hit(lo + glm::vec2(float(x), float(y)) * cell, P[k], N[k]) && glm::dot(N[k], facing) > minFacing;
        }
    auto corner = [&](int x, int y) { return size_t(y * (nx + 1) + x); };
    for (int y = 0; y < ny; ++y) {
        int x = 0;
        while (x < nx) {
            Look lk;
            const glm::vec2 c = lo + (glm::vec2(float(x), float(y)) + 0.5f) * cell;
            if (!ok[corner(x, y)] || !ok[corner(x + 1, y)] || !ok[corner(x, y + 1)] || !ok[corner(x + 1, y + 1)] ||
                !pattern(c, lk)) {
                ++x;
                continue;
            }
            // Run along the row while the look stays the same (fewer, longer quads).
            int x1 = x + 1;
            while (x1 < nx && x1 - x < 4 && ok[corner(x1 + 1, y)] && ok[corner(x1 + 1, y + 1)]) {
                Look next;
                const glm::vec2 cn = lo + (glm::vec2(float(x1), float(y)) + 0.5f) * cell;
                if (!pattern(cn, next) || !sameLook(next, lk))
                    break;
                ++x1;
            }
            const auto base = uint32_t(mb.vertexCount());
            for (size_t k : {corner(x, y), corner(x1, y), corner(x1, y + 1), corner(x, y + 1)})
                mb.vertex(Vertex{P[k] + N[k] * lift, N[k], lk.color, float(lk.material), {lk.uvx, 0.0f}, -1.0f});
            mb.data().indices.insert(mb.data().indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
            x = x1;
        }
    }
}

uint32_t hashBits(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

const Look kHousing{Material::Metal, {0.10f, 0.10f, 0.11f}, 0.2f};   // dark lamp housing behind the lens
const Look kGlossBlack{Material::Metal, {0.03f, 0.03f, 0.032f}, 0.12f}; // piano-black trim
const Look kBowl{Material::Metal, {0.86f, 0.87f, 0.9f}, 0.05f};       // chrome reflector
const Look kRedLens{Material::Metal, {0.30f, 0.012f, 0.01f}, 0.08f};  // tail lens, unlit
const Look kAmberLens{Material::Metal, {0.55f, 0.24f, 0.015f}, 0.08f}; // indicator lens, unlit
const Look kHole{Material::Plain, {0.008f, 0.008f, 0.009f}, 0.0f};    // looking into the grille

// A number plate: white, a blue band, dark "characters" (a different plate for every car model).
void addPlate(redline::MeshBuilder& mb, const SurfaceProbe& probe, glm::vec2 centre, const glm::vec3& facing, uint32_t seed)
{
    const float w = 0.31f, h = 0.155f;
    const Outline plate({{centre.x - w * 0.5f, centre.y - h * 0.5f}, {centre.x + w * 0.5f, centre.y - h * 0.5f},
                         {centre.x + w * 0.5f, centre.y + h * 0.5f}, {centre.x - w * 0.5f, centre.y + h * 0.5f}},
                        0.012f);
    const float sideSign = facing.z > 0.0f ? 1.0f : -1.0f; // seen from the back, x runs the other way
    layOnto(mb, probe, centre - glm::vec2(w, h) * 0.5f - 0.004f, centre + glm::vec2(w, h) * 0.5f + 0.004f, 0.003f, 0.006f,
            facing, 0.3f, [&](glm::vec2 q, Look& out) {
                const float d = plate.distance(q);
                if (d > 0.0f)
                    return false;
                const float u = (q.x - centre.x) * sideSign / w + 0.5f, v = (q.y - centre.y) / h + 0.5f;
                out = kPlate;
                if (d > -0.004f)
                    out = Look{Material::Metal, {0.6f, 0.6f, 0.62f}, 0.25f}; // the frame
                else if (v > 0.8f)
                    out = kPlateBand;
                else if (v > 0.22f && v < 0.7f && u > 0.1f && u < 0.9f) {
                    // Seven characters, five by seven dots each.
                    const float cu = (u - 0.1f) / 0.8f * 7.0f;
                    const int ch = int(cu);
                    const float fu = cu - float(ch);
                    if (fu > 0.12f && fu < 0.88f) {
                        const int px = int((fu - 0.12f) / 0.76f * 5.0f), py = int((v - 0.22f) / 0.48f * 7.0f);
                        const uint32_t bits = hashBits(seed * 131u + uint32_t(ch) * 7919u + uint32_t(py));
                        const bool on = px == 0 || px == 4 ? (bits & 1u) : ((bits >> px) & 1u) || py == 0 || py == 6;
                        if (on)
                            out = Look{Material::Plain, {0.05f, 0.07f, 0.22f}, 0.0f};
                    }
                }
                return true;
            });
}

// Headlights, grille, intake and plate on the nose; tail lights and plate on the tail.
void addFrontAndRear(redline::MeshBuilder& mb, const CarDesign& d, const BodyGrid& g, uint32_t seed)
{
    const float W = d.width * 0.5f;
    // Only the nose and the tail: a lamp must never land on the hood or the trunk lid.
    const SurfaceProbe front(g, 2, true, 0.9f, 1.0f), rear(g, 2, false, 0.0f, 0.1f);
    const float belt = d.beltFront, beltR = d.beltRear;
    const float bottomF = d.bumperFront, bottomR = d.bumperRear;
    const glm::vec3 fwd{0, 0, 1}, back{0, 0, -1};

    // --- Headlights: a swept housing with two projector bowls and an LED strip along its lower edge ---
    {
        // Along the top of the nose (which sits below the belt line on most cars).
        const float yt = std::min(belt - 0.015f, d.noseHeight - 0.01f), yb = yt - 0.13f;
        const float x0 = 0.40f * W, x1 = 0.94f * W;
        const Outline shape({{x0, yb + 0.035f}, {x1 - 0.015f, yb}, {x1, yt - 0.005f}, {x0 + 0.02f, yt - 0.05f}}, 0.024f);
        const float midY = 0.5f * (yb + yt) - 0.012f;
        const glm::vec2 bowls[2] = {{x0 + 0.36f * (x1 - x0), midY + 0.004f}, {x0 + 0.66f * (x1 - x0), midY + 0.012f}};
        const float bowlR = std::min(0.036f, (yt - yb) * 0.3f);
        for (float side : {1.0f, -1.0f})
            layOnto(mb, front, {side > 0 ? x0 - 0.01f : -x1 - 0.01f, yb - 0.01f}, {side > 0 ? x1 + 0.01f : -x0 + 0.01f, yt + 0.01f},
                    0.005f, 0.003f, fwd, 0.25f, [&](glm::vec2 q, Look& out) {
                        const glm::vec2 p{std::abs(q.x), q.y};
                        const float dd = shape.distance(p);
                        if (dd > 0.0f)
                            return false;
                        out = kHousing;
                        if (dd > -0.006f)
                            out = kGlossBlack;
                        else if (dd > -0.016f && (p.y < midY || p.x > x1 - 0.06f))
                            out = lamp(0.0f); // the LED light guide
                        else if (p.x > x1 - 0.075f && p.y > midY)
                            out = kAmberLens; // amber indicator
                        else
                            for (const glm::vec2& c : bowls) {
                                const float r = glm::length(p - c);
                                if (r < bowlR * 0.62f) {
                                    out = lamp(0.0f);
                                    break;
                                }
                                if (r < bowlR) {
                                    out = kBowl;
                                    break;
                                }
                                if (r < bowlR + 0.005f) {
                                    out = kGlossBlack;
                                    break;
                                }
                            }
                        return true;
                    });
    }

    // --- Grille: a framed opening with slats (chrome cars, trucks) or a honeycomb mesh, and a badge ---
    const float gyb = bottomF + 0.13f, gyt = std::max(gyb + 0.12f, std::min(belt - 0.05f, d.noseHeight - 0.04f));
    if (d.grille) {
        const float gw = 0.36f * W;
        const Outline shape({{-gw, gyb}, {gw, gyb}, {gw + 0.04f * W, gyt}, {-gw - 0.04f * W, gyt}}, 0.03f);
        const bool slats = d.chromeTrim || d.style == BodyStyle::Pickup;
        const Look frame = slats ? kChrome : kGlossBlack;
        const glm::vec2 badge{0.0f, 0.5f * (gyb + gyt) + 0.01f};
        layOnto(mb, front, {-gw - 0.05f * W, gyb - 0.01f}, {gw + 0.05f * W, gyt + 0.01f}, 0.005f, 0.003f, fwd, 0.25f,
                [&](glm::vec2 q, Look& out) {
                    const float dd = shape.distance(q);
                    if (dd > 0.0f)
                        return false;
                    const glm::vec2 e = (q - badge) / glm::vec2(0.06f, 0.035f);
                    const float be = glm::length(e);
                    if (be < 1.0f) {
                        out = be > 0.78f ? kChrome : Look{Material::Metal, {0.12f, 0.16f, 0.34f}, 0.1f};
                        return true;
                    }
                    if (dd > -0.012f)
                        out = frame;
                    else if (slats)
                        out = std::fmod(q.y - gyb + 10.0f, 0.036f) < 0.013f ? kChrome : kHole;
                    else
                        out = honeycombEdge(q, 0.024f) < 0.0022f ? kGlossBlack : kHole;
                    return true;
                });
    }
    // --- Lower intake across the bumper ---
    {
        const float iw = 0.62f * W, yb = bottomF + 0.025f, yt = bottomF + 0.105f;
        const Outline shape({{-iw, yb}, {iw, yb}, {iw + 0.08f * W, yt}, {-iw - 0.08f * W, yt}}, 0.025f);
        layOnto(mb, front, {-iw - 0.1f * W, yb - 0.01f}, {iw + 0.1f * W, yt + 0.01f}, 0.005f, 0.003f, fwd, 0.3f,
                [&](glm::vec2 q, Look& out) {
                    const float dd = shape.distance(q);
                    if (dd > 0.0f)
                        return false;
                    out = dd > -0.008f ? kGlossBlack : (honeycombEdge(q, 0.02f) < 0.002f ? kBlackTrim : kHole);
                    return true;
                });
    }
    addPlate(mb, front, {0.0f, d.bumperFront + 0.165f}, fwd, seed);

    // --- Tail lights: a red lens with a glowing outline and bar, the reverse light and indicator inboard ---
    {
        const float x0 = 0.50f * W, x1 = 0.985f * W, yb = beltR - 0.17f, yt = beltR - 0.02f;
        const Outline shape({{x0, yb + 0.02f}, {x1 - 0.01f, yb}, {x1, yt}, {x0, yt - 0.02f}}, 0.02f);
        const float midY = 0.5f * (yb + yt);
        for (float side : {1.0f, -1.0f})
            layOnto(mb, rear, {side > 0 ? x0 - 0.01f : -x1 - 0.01f, yb - 0.01f}, {side > 0 ? x1 + 0.01f : -x0 + 0.01f, yt + 0.01f},
                    0.005f, 0.003f, back, 0.2f, [&](glm::vec2 q, Look& out) {
                        const glm::vec2 p{std::abs(q.x), q.y};
                        const float dd = shape.distance(p);
                        if (dd > 0.0f)
                            return false;
                        out = kRedLens;
                        if (dd > -0.005f)
                            out = kGlossBlack;
                        else if (p.x < x0 + 0.085f)
                            out = p.y > midY + 0.004f ? kAmberLens : (p.y < midY - 0.004f ? lamp(2.0f) : kGlossBlack);
                        else if (dd > -0.017f || std::abs(p.y - midY) < 0.007f)
                            out = lamp(1.0f);
                        return true;
                    });
    }
    const float plateY = d.style == BodyStyle::Pickup ? bottomR + 0.15f : beltR - 0.30f;
    addPlate(mb, rear, {0.0f, plateY}, back, seed + 1u);
}

// Door handles: a darker recess in the door with a rounded pull in front of it.
void addDoorHandles(redline::MeshBuilder& mb, const CarDesign& d, const BodyBuilder& b, const BodyDresser& dress,
                    const BodyGrid& g)
{
    std::vector<float> ts = {dress.seamMiddle() + 0.035f};
    if (!d.twoDoors)
        ts.push_back(dress.seamRear() + 0.035f);
    for (float side : {1.0f, -1.0f}) {
        const SurfaceProbe probe(g, 0, side > 0.0f, 0.05f, 0.95f);
        for (float t : ts) {
            const float z = b.zOf(t);
            const float belt = d.beltRear + (d.beltFront - d.beltRear) * t;
            const float y = belt - 0.09f;
            const glm::vec3 facing{side, 0.0f, 0.0f};
            layOnto(mb, probe, {z - 0.11f, y - 0.03f}, {z + 0.11f, y + 0.03f}, 0.004f, 0.0015f, facing, 0.4f,
                    [&](glm::vec2 q, Look& out) {
                        const glm::vec2 e = (q - glm::vec2(z, y)) / glm::vec2(0.1f, 0.024f);
                        if (glm::dot(e, e) > 1.0f)
                            return false;
                        out = Look{Material::Paint, {0.3f, 0.3f, 0.3f}, 0.0f};
                        return true;
                    });
            std::vector<redline::LoftRing> rings;
            for (float u : {-1.0f, -0.92f, -0.6f, 0.0f, 0.6f, 0.92f, 1.0f}) {
                glm::vec3 p, n;
                if (!probe.hit({z + u * 0.085f, y}, p, n))
                    continue;
                const float k = std::sqrt(std::max(0.0f, 1.0f - u * u * 0.85f));
                rings.push_back({p + glm::vec3(side * (0.004f + 0.006f * k), 0.0f, 0.0f), 0.009f * k + 0.002f, 0.013f * k + 0.003f, {}});
            }
            if (rings.size() >= 3)
                addLoftZ(mb, rings, d.chromeTrim ? Material::Metal : Material::Paint, 12,
                         d.chromeTrim ? kChrome.color : glm::vec3(1.0f), d.chromeTrim ? kChrome.uvx : 0.0f);
        }
    }
}

// The cabin seen through the glass: a lining inside the shell, seats, a
// dashboard with its instrument hood, a steering wheel and a centre console.
void addInterior(redline::MeshBuilder& mb, const CarDesign& d, const BodyBuilder& b, const BodyDresser& dress,
                 uint32_t seed)
{
    static const glm::vec3 kTrims[] = {{0.052f, 0.052f, 0.056f}, {0.14f, 0.14f, 0.15f}, {0.36f, 0.27f, 0.18f}, {0.30f, 0.05f, 0.04f}};
    int pick = int(seed % 3u);
    if ((d.style == BodyStyle::Muscle || d.style == BodyStyle::Coupe) && (seed / 3u) % 3u == 0u)
        pick = 3;
    if (d.livery != Livery::None)
        pick = 0;
    const glm::vec3 trim = kTrims[pick];
    const glm::vec3 dark{0.045f, 0.045f, 0.048f}, headliner{0.42f, 0.41f, 0.38f}, carpet{0.04f, 0.04f, 0.042f};

    // Lining: a coarser copy of the body, 2.5 cm inside it, facing in, with holes where the glass is.
    const int seg[SegCount] = {3, 1, 3, 3, 5, 5};
    const BodyGrid g = b.build(std::max(60, int(d.length / 0.05f)), seg);
    const float tLo = (d.style == BodyStyle::SUV || d.style == BodyStyle::Hatchback) ? 0.0f : dress.tBB() - 0.04f;
    const float tHi = dress.tWB() + 0.10f;
    for (int i = 0; i + 1 < g.stations; ++i) {
        if (g.st[size_t(i + 1)].t < tLo || g.st[size_t(i)].t > tHi)
            continue;
        for (int j = 0; j < g.ring; ++j) {
            const int j1 = (j + 1) % g.ring;
            const size_t a = size_t(i * g.ring + j), bb = size_t((i + 1) * g.ring + j);
            const size_t c = size_t((i + 1) * g.ring + j1), e = size_t(i * g.ring + j1);
            const glm::vec3 centre = (g.pos[a] + g.pos[bb] + g.pos[c] + g.pos[e]) * 0.25f;
            const glm::vec3 n = glm::normalize(g.nrm[a] + g.nrm[bb] + g.nrm[c] + g.nrm[e] + glm::vec3(1e-6f));
            const Look lk = dress.look(g, i, j, centre, n);
            if (lk.material == Material::CarGlass)
                continue;
            const int sgi = g.segOf[size_t(j)];
            const glm::vec3 col = sgi == SegUnder ? carpet : (sgi == SegTop ? headliner : trim);
            const auto base = uint32_t(mb.vertexCount());
            for (size_t k : {a, bb, c, e})
                mb.vertex(Vertex{g.pos[k] - g.nrm[k] * 0.025f, -g.nrm[k], col, float(Material::Plain), {0.0f, 0.0f}, -1.0f});
            mb.data().indices.insert(mb.data().indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        }
    }

    const float W = d.width * 0.5f;
    const float zWB = b.zOf(dress.tWB());
    const float seatZ = zWB - 0.75f;
    // (A big rig's cab floor is up over the engine: the H-point ~1.75 m, as CarModelData::seats.)
    const float hipY = seatHipY(d);
    const float floorY = hipY - 0.30f;

    // Seats: a cushion, a reclined back with side bolsters, a headrest.
    auto seat = [&](float x, float z, float halfW, bool headrest) {
        std::vector<redline::LoftRing> cushion;
        for (float u : {0.0f, 0.06f, 0.3f, 0.7f, 0.94f, 1.0f}) {
            const float k = u < 0.06f || u > 0.94f ? 0.75f : 1.0f;
            cushion.push_back({{x, hipY - 0.07f + 0.02f * u, z - 0.1f + 0.5f * u}, halfW * k, 0.065f * k, trim});
        }
        mb.loft(cushion, {1, 0, 0}, {0, 1, 0}, 16, Material::Plain);
        // The base under it.
        mb.box({x - halfW * 0.8f, floorY, z - 0.05f}, {x + halfW * 0.8f, hipY - 0.1f, z + 0.35f}, dark, Material::Plain);
        const glm::vec3 up = glm::normalize(glm::vec3(0.0f, 1.0f, -0.28f));
        const glm::vec3 backNormal = glm::normalize(glm::cross(glm::vec3(1, 0, 0), up));
        std::vector<redline::LoftRing> back;
        const glm::vec3 base{x, hipY - 0.02f, z - 0.16f};
        for (float u : {0.0f, 0.05f, 0.3f, 0.65f, 0.95f, 1.0f}) {
            const float k = u < 0.05f || u > 0.95f ? 0.7f : 1.0f;
            back.push_back({base + up * (0.62f * u), halfW * k * (1.0f - 0.12f * u), 0.07f * k, trim});
        }
        mb.loft(back, {1, 0, 0}, backNormal, 16, Material::Plain);
        if (headrest)
            mb.ellipsoid(base + up * 0.72f - backNormal * 0.01f, {halfW * 0.55f, 0.085f, 0.055f}, trim, Material::Plain, 14, 10);
    };
    seat(0.37f, seatZ, 0.25f, true);
    seat(-0.37f, seatZ, 0.25f, true);
    const float rearZ = seatZ - 0.88f;
    const bool rearRow = rearZ - 0.25f > b.zOf(dress.tBB()) && !(d.style == BodyStyle::Pickup && d.twoDoors) && d.roofHeight >= kBackSeatRoof;
    if (rearRow) {
        seat(0.38f, rearZ, 0.24f, d.style != BodyStyle::Coupe);
        seat(-0.38f, rearZ, 0.24f, d.style != BodyStyle::Coupe);
        seat(0.0f, rearZ + 0.02f, 0.15f, false);
    }
    // Parcel shelf under a sedan's back window.
    if (dress.trunkLid()) {
        const float zb = b.zOf(dress.tBB());
        mb.box({-W + 0.12f, d.deckHeight - 0.06f, zb - 0.02f}, {W - 0.12f, d.deckHeight - 0.035f, zb + 0.35f}, dark, Material::Plain);
    }

    // Dashboard: a rounded slab across the car under the windscreen, an instrument hood, vents.
    {
        std::vector<redline::LoftRing> dash;
        const float y = d.cowlHeight - 0.13f;
        for (float u : {-1.0f, -0.97f, -0.6f, 0.0f, 0.6f, 0.97f, 1.0f}) {
            const float k = std::abs(u) > 0.96f ? 0.85f : 1.0f;
            dash.push_back({{u * (W - 0.1f), y, zWB - 0.08f}, 0.24f * k, 0.13f * k, dark});
        }
        mb.loft(dash, {0, 0, 1}, {0, 1, 0}, 18, Material::Plain);
        // Instrument hood in front of the driver, and the screen in the middle.
        mb.ellipsoid({0.37f, y + 0.12f, zWB - 0.26f}, {0.17f, 0.05f, 0.09f}, dark, Material::Plain, 16, 8);
        mb.box({-0.12f, y + 0.02f, zWB - 0.33f}, {0.12f, y + 0.15f, zWB - 0.31f}, {0.01f, 0.012f, 0.016f}, Material::CarGlass);
        // Vents: chrome-edged slots.
        for (float x : {-W + 0.22f, -0.2f, 0.2f, W - 0.22f})
            mb.box({x - 0.06f, y - 0.03f, zWB - 0.33f}, {x + 0.06f, y + 0.01f, zWB - 0.315f}, {0.5f, 0.5f, 0.52f}, Material::Metal);
    }
    // Centre console between the front seats, with the shifter.
    mb.box({-0.11f, floorY, seatZ - 0.15f}, {0.11f, hipY + 0.02f, zWB - 0.3f}, dark, Material::Plain);
    mb.box({-0.15f, floorY, zWB - 0.45f}, {0.15f, d.cowlHeight - 0.25f, zWB - 0.25f}, dark, Material::Plain);
    mb.ellipsoid({0.0f, hipY + 0.1f, seatZ + 0.38f}, {0.022f, 0.03f, 0.022f}, {0.06f, 0.06f, 0.06f}, Material::Plain, 10, 6);
    mb.cylinder({0.0f, hipY + 0.02f, seatZ + 0.38f}, 0.008f, 0.07f, {0.4f, 0.4f, 0.42f}, Material::Metal, 8);

    // Steering wheel: a rim, three spokes, a hub, on a column, tilted toward the driver.
    {
        const glm::vec3 centre{0.37f, hipY + 0.36f, seatZ + 0.44f};
        const glm::vec3 axis = glm::normalize(glm::vec3(0.0f, 0.42f, -1.0f)); // toward the driver
        const glm::vec3 right{1, 0, 0}, upW = glm::normalize(glm::cross(right, axis));
        redline::MeshBuilder wb;
        std::vector<glm::vec2> torus;
        for (int k = 0; k <= 12; ++k) {
            const float a = 2.0f * kPi * float(k) / 12.0f;
            torus.push_back({0.016f * std::cos(a), 0.185f + 0.016f * std::sin(a)});
        }
        revolve(wb, torus, 40, {0.045f, 0.045f, 0.048f}, Material::Plain, 0.0f);
        fixWinding(wb.data(), 0);
        // Spokes along the wheel's own plane (x = 0 in wheel space: the plane is y-z there).
        wb.box({-0.012f, -0.012f, -0.18f}, {0.012f, 0.012f, 0.18f}, {0.05f, 0.05f, 0.055f}, Material::Plain, false);
        wb.box({-0.012f, -0.18f, -0.02f}, {0.012f, 0.0f, 0.02f}, {0.05f, 0.05f, 0.055f}, Material::Plain, false);
        std::vector<glm::vec2> hub = {{-0.03f, 0.055f}, {0.02f, 0.06f}, {0.035f, 0.04f}, {0.04f, 0.0f}};
        revolve(wb, hub, 20, {0.045f, 0.045f, 0.05f}, Material::Plain, 0.0f);
        // Wheel space: X = the axis (toward the driver), Y = up the wheel, Z = across.
        const glm::mat3 rot{axis, upW, glm::cross(axis, upW)};
        mb.append(wb.data(), rot, centre);
        mb.loft({{centre - axis * 0.02f, 0.03f, 0.03f, dark}, {centre - axis * 0.32f, 0.045f, 0.045f, dark}}, right, upW, 10,
                Material::Plain);
    }
}

// Fixes the winding of loose triangles (mirror glass, etc.) against their own normals.
void orientAll(MeshData& m) { fixWinding(m, 0); }

} // namespace

void addTimeCarToCatalogue() { g_timeCar = true; }
bool everydayCar(const CarDesign& d)
{
    // (duty: a modern car in service, such as the Trailmaster Pursuit, isn't for sale or civilian traffic either.)
    return d.livery == Livery::None && d.duty == Livery::None && d.madeFrom == 0 && d.slug != "aeon";
}

int periodCarModel(int year, float r)
{
    const auto& list = carCatalogue();
    // Roughly how many of each are left: what was sold each year it was made, worn out along a curve that
    // halves a year's cars by the time they are 12 (Americans scrapped a car at 10 to 14 in the 1950s).
    std::vector<float> weight(list.size(), 0.0f);
    float total = 0.0f;
    const bool modern = year == 0 || year >= 1980;
    if (year == 0)
        year = 2026; // today
    for (size_t i = 0; i < list.size(); ++i) {
        const CarDesign& d = list[i];
        if (d.madeFrom == 0)
            continue;
        for (int y = d.madeFrom; y <= std::min(d.madeTo, year); ++y) {
            if (y >= 1943 && y <= 1945)
                continue; // the war: no cars for sale
            const float age = float(year - y);
            const float made = d.madeFrom == 1941 && y > 1941 && y < 1946 ? 0.2f : 1.0f;
            weight[i] += d.share * made / (1.0f + std::pow(age / 12.0f, 4.0f));
        }
        total += weight[i];
    }
    if (modern) {
        // Today's cars, as the crime game mixes them, and one in a hundred somebody has kept.
        static const float today[] = {5.0f, 4.0f, 1.9f, 3.2f, 2.3f, 0.3f, 1.4f, 1.1f};
        const float old = total;
        float now = 0.0f;
        for (size_t i = 0; i < std::size(today) && i < list.size(); ++i)
            now += today[i];
        for (float& w : weight)
            w *= old > 0.0f ? 0.01f * now / old : 0.0f;
        for (size_t i = 0; i < std::size(today) && i < list.size(); ++i)
            weight[i] = today[i];
        total = now * (old > 0.0f ? 1.01f : 1.0f);
    }
    if (total <= 0.0f)
        return -1;
    float at = std::clamp(r, 0.0f, 0.9999f) * total;
    int last = -1;
    for (size_t i = 0; i < weight.size(); ++i) {
        if (weight[i] <= 0.0f)
            continue;
        last = int(i);
        if (at < weight[i])
            return last;
        at -= weight[i];
    }
    return last;
}

const char* vehicleClassName(VehicleClass c)
{
    switch (c) {
    case VehicleClass::None: return "";
    case VehicleClass::Compact: return "Compacts";
    case VehicleClass::Sedan: return "Sedans & wagons";
    case VehicleClass::Sports: return "Sports cars";
    case VehicleClass::Muscle: return "Muscle";
    case VehicleClass::Supercar: return "Supercars";
    case VehicleClass::Classic: return "Classics";
    case VehicleClass::Luxury: return "Luxury";
    case VehicleClass::OffRoad: return "SUVs & off-road";
    case VehicleClass::Pickup: return "Pickups";
    case VehicleClass::Van: return "Vans";
    case VehicleClass::Emergency: return "Emergency";
    case VehicleClass::Transit: return "Taxis & buses";
    case VehicleClass::CityService: return "City & service";
    case VehicleClass::Work: return "Construction & work";
    case VehicleClass::Military: return "Military";
    case VehicleClass::SemiTractor: return "Semi trucks";
    case VehicleClass::Trailer: return "Trailers";
    case VehicleClass::Collection: return "The Collection";
    case VehicleClass::Motorcycle: return "Motorcycles";
    case VehicleClass::Quad: return "Quads & side-by-sides";
    case VehicleClass::Aircraft: return "Aircraft";
    case VehicleClass::Special: return "Special";
    case VehicleClass::Airport: return "Airport ground machines";
    case VehicleClass::Camper: return "RVs & campers";
    case VehicleClass::Count: break;
    }
    return "";
}

const std::vector<CarDesign>& carCatalogue()
{
    static const std::vector<CarDesign> list = makeCatalogue();
    return list;
}

CarPaint carPaint(const CarDesign& d, uint32_t pick)
{
    CarPaint p;
    if (d.paints.empty())
        return p;
    const glm::vec3 c = d.paints[pick % d.paints.size()];
    p.linear = srgbToLinear(c);
    p.metallic = float((pick / 7u) % 100u) / 100.0f < d.metallicShare;
    return p;
}

// ---- Emergency liveries ---------------------------------------------------------

namespace {

glm::vec3 liveryBase(Livery l)
{
    if (l == Livery::DumpTruck)
        return {0.50f, 0.05f, 0.045f}; // a deep red cab
    if (l == Livery::SchoolBus)
        return {0.95f, 0.58f, 0.02f}; // National School Bus Glossy Yellow
    if (l == Livery::Coroner)
        return {0.035f, 0.045f, 0.075f}; // near-black navy
    if (armyLivery(l))
        return {0.135f, 0.15f, 0.085f}; // olive drab, flat
    return l == Livery::FireEngine ? glm::vec3(0.62f, 0.035f, 0.03f) : glm::vec3(0.96f, 0.96f, 0.95f);
}

// Streets & Sanitation blue, sweeper orange, tow-truck red.
const glm::vec3 kSanBlue{0.06f, 0.22f, 0.52f}, kSweepOrange{0.95f, 0.38f, 0.04f}, kTowRed{0.70f, 0.05f, 0.04f};
// DOT orange, Animal Care & Control green.
const glm::vec3 kDotOrange{0.93f, 0.42f, 0.05f}, kAnimalGreen{0.10f, 0.38f, 0.20f};
// ComEdy navy.
const glm::vec3 kComEdyNavy{0.05f, 0.12f, 0.30f};
// Construction yellow (the boom truck's band and crane), the mixer's red stripe.
const glm::vec3 kBuildYellow{0.93f, 0.68f, 0.05f}, kMixRed{0.72f, 0.06f, 0.05f};
// The medical examiner's silver band; the mail truck's stripes.
const glm::vec3 kExamSilver{0.62f, 0.64f, 0.67f}, kMailBlue{0.07f, 0.16f, 0.42f}, kMailRed{0.78f, 0.08f, 0.10f};
// Mister Melty's pastels.
const glm::vec3 kMeltyPink{0.95f, 0.55f, 0.68f}, kMeltyBlue{0.45f, 0.72f, 0.92f}, kMeltyCone{0.85f, 0.62f, 0.32f};
// The TV stations' colours.
const glm::vec3 kNewsNavy{0.04f, 0.09f, 0.28f}, kNewsRed{0.80f, 0.06f, 0.06f}, kNewsBlue{0.05f, 0.24f, 0.62f}, kNewsGold{0.92f, 0.70f, 0.12f};

// A big numeral on a van's side, built from bars like a station's on-screen bug: `digit` 0-9,
// on the side at x (facing out along `out`, +1 or -1), its lower-front corner at (y, z), `h` tall.
void numeral(redline::MeshBuilder& mb, int digit, float x, float out, float y, float z, float h, const glm::vec3& c)
{
    // Segments a (top), b (top right), c (bottom right), d (bottom), e (bottom left), f (top left), g (middle).
    static const uint8_t kSegs[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    const float w = h * 0.55f, t = h * 0.15f; // width, bar thickness
    // "Right" on the numeral as seen from outside: toward the front on the left side (+X),
    // toward the back on the right side (-X).
    const float dir = out > 0.0f ? -1.0f : 1.0f;
    auto bar = [&](float u0, float v0, float u1, float v1) {
        const float za = z + dir * u0, zb = z + dir * u1;
        mb.box({x - 0.004f, y + v0, std::min(za, zb)}, {x + 0.004f, y + v1, std::max(za, zb)}, c, Material::Plain);
    };
    const uint8_t m = kSegs[size_t(std::clamp(digit, 0, 9))];
    if (m & 0x01) bar(0.0f, h - t, w, h);
    if (m & 0x02) bar(w - t, h * 0.5f, w, h);
    if (m & 0x04) bar(w - t, 0.0f, w, h * 0.5f);
    if (m & 0x08) bar(0.0f, 0.0f, w, t);
    if (m & 0x10) bar(0.0f, 0.0f, t, h * 0.5f);
    if (m & 0x20) bar(0.0f, h * 0.5f, t, h);
    if (m & 0x40) bar(0.0f, h * 0.5f - t * 0.5f, w, h * 0.5f + t * 0.5f);
}

// Paints the scheme into the body's own vertices (paint is the vertex colour
// times the instance's paint, which is white for these).
void paintLivery(MeshData& m, const CarDesign& d)
{
    if (d.livery == Livery::None || d.livery == Livery::SemiTractor)
        return; // a tractor wears its owner's colour
    const float half = d.length * 0.5f;
    const float belt = 0.5f * (d.beltFront + d.beltRear);
    const glm::vec3 base = liveryBase(d.livery);
    const glm::vec3 navy{0.05f, 0.09f, 0.32f}, white{0.96f, 0.96f, 0.95f}, red{0.78f, 0.06f, 0.05f};
    for (Vertex& v : m.vertices) {
        const glm::vec3 p = v.position;
        Material mat = Material(uint32_t(v.material + 0.5f));
        const bool apcBox = d.livery == Livery::ArmyApc && mat == Material::CarGlass &&
                            (p.z < half - 2.2f || p.y > d.beltFront + 0.38f); // armour: slit windows up front only
        if (apcBox || ((d.livery == Livery::Ambulance || d.livery == Livery::AnimalControl || d.livery == Livery::Coroner ||
             d.livery == Livery::Mail || d.livery == Livery::IceCream || d.livery == Livery::NewsVan) &&
            mat == Material::CarGlass && p.z < half - 2.75f)) {
            // The patient box behind the cab: painted panels, not glass.
            v.material = float(uint32_t(Material::Paint));
            v.color = glm::vec3(1.0f);
            v.uv = {0.0f, 0.0f};
            mat = Material::Paint;
        }
        if (mat != Material::Paint || v.color.r < 0.9f)
            continue; // seams, trim and grilles keep their colour
        glm::vec3 c = base;
        const bool side = std::abs(v.normal.x) > 0.55f;
        switch (d.livery) {
        case Livery::Police:
            // The checkered band along the doors.
            if (side && p.y > belt - 0.44f && p.y < belt - 0.14f && p.z < half - 0.9f && p.z > -half + 0.7f) {
                const int cx = int(std::floor(p.z / 0.17f)), cy = int(std::floor((p.y - (belt - 0.44f)) / 0.15f));
                c = ((cx + cy) & 1) ? navy : white;
            }
            // A black hood and roof edge would be too much: just blue pillars of the band at the ends.
            break;
        case Livery::Ambulance:
            if (side && p.y > belt - 0.36f && p.y < belt - 0.12f)
                c = red;
            else if (side && p.y > belt + 0.95f && p.y < belt + 1.05f && p.z < half - 2.75f)
                c = red;
            else if (std::abs(v.normal.z) > 0.6f && v.normal.z < 0.0f && p.y > belt - 0.36f && p.y < belt - 0.12f)
                c = red; // round the back
            break;
        case Livery::FireEngine:
            if (side && p.y > belt - 0.3f && p.y < belt - 0.12f)
                c = white;
            break;
        case Livery::Garbage:
        case Livery::SnowPlow:
            if (side && p.y > belt - 0.34f && p.y < belt - 0.16f)
                c = kSanBlue; // a blue band round the white cab
            break;
        case Livery::Sweeper:
            if (side && p.y > belt - 0.36f && p.y < belt - 0.14f)
                c = kSweepOrange;
            break;
        case Livery::TowTruck:
            if (side && p.y > belt - 0.40f && p.y < belt - 0.22f)
                c = kTowRed;
            break;
        case Livery::RoadCrew:
            if (side && p.y > belt - 0.40f && p.y < belt - 0.18f)
                c = kDotOrange;
            break;
        case Livery::Utility:
            if (side && p.y > belt - 0.30f && p.y < belt - 0.20f)
                c = kComEdyNavy;
            break;
        case Livery::Coroner:
            if (side && p.y > belt - 0.24f && p.y < belt - 0.20f)
                c = kExamSilver;
            break;
        case Livery::SchoolBus:
            // A black rub rail along the hood line.
            if (side && p.y > belt - 0.12f && p.y < belt - 0.05f)
                c = glm::vec3(0.03f);
            break;
        case Livery::NewsVan: {
            // The stations' colours (city/NewsCrews.cpp): see newsColours.
            const bool round = side || std::abs(v.normal.z) > 0.6f;
            switch (d.liveryVariant) {
            case 0: // Channel 9: navy below the belt, a red pinstripe on it, white above
                if (round && p.y < belt - 0.06f)
                    c = kNewsNavy;
                else if (round && p.y < belt + 0.0f)
                    c = kNewsRed;
                break;
            case 1: // Action 7: white, a blue band low down
                if (round && p.y > 0.5f && p.y < belt - 0.12f)
                    c = kNewsBlue;
                break;
            case 2: // News 5: white, a thin gold rocker line
                if (round && p.y > 0.5f && p.y < 0.6f)
                    c = kNewsGold;
                break;
            default: // KTV 32: black all over, a red band at the belt
                c = glm::vec3(0.03f, 0.03f, 0.035f);
                if (round && p.y > belt - 0.32f && p.y < belt - 0.1f)
                    c = kNewsRed;
                break;
            }
            break;
        }
        case Livery::IceCream:
            // A pastel pink band low down, a sky blue one over it, all the way round.
            if ((side || std::abs(v.normal.z) > 0.6f) && p.y > 0.55f && p.y < 0.95f)
                c = p.y > 0.78f ? kMeltyBlue : kMeltyPink;
            break;
        case Livery::Mail:
            // A red stripe over a blue one, low down the sides and round the back.
            if ((side || (std::abs(v.normal.z) > 0.6f && v.normal.z < 0.0f)) && p.y > 0.62f && p.y < 0.80f)
                c = p.y > 0.71f ? kMailRed : kMailBlue;
            break;
        case Livery::BoomTruck:
            if (side && p.y > belt - 0.32f && p.y < belt - 0.18f)
                c = kBuildYellow;
            break;
        case Livery::Mixer:
            if (side && p.y > belt - 0.28f && p.y < belt - 0.20f)
                c = kMixRed;
            break;
        case Livery::AnimalControl:
            if (side && p.y > belt - 0.36f && p.y < belt - 0.10f)
                c = kAnimalGreen;
            else if (std::abs(v.normal.z) > 0.6f && v.normal.z < 0.0f && p.y > belt - 0.36f && p.y < belt - 0.10f)
                c = kAnimalGreen; // round the back
            break;
        default:
            break;
        }
        v.color = c;
    }
}

// The kit bolted on: light bar housing, push bar, the fire engine's equipment body and ladder.
void addTractorKit(redline::MeshBuilder& mb, const CarDesign& d, CarModelData& out, bool far);

void addEmergencyKit(redline::MeshBuilder& mb, const CarDesign& d, CarModelData& out, bool far)
{
    if (d.livery == Livery::None || trailerLivery(d.livery))
        return;
    if (d.livery == Livery::SemiTractor) {
        addTractorKit(mb, d, out, far);
        return;
    }
    const float half = d.length * 0.5f, hw = d.width * 0.5f;
    const glm::vec3 black{0.03f, 0.03f, 0.035f}, alloy{0.7f, 0.71f, 0.73f};
    if (d.livery == Livery::NewsVan) {
        // A TV live truck: the station's numerals and bug on both sides of the box, a roof rack
        // with a ladder up the back, the mast's collar (or the satellite dish's cradle), GPS and
        // cellular bonding domes, the generator's louvred door low on the kerb side, a cable reel
        // and the stabiliser jacks' feet. No light bar.
        const float boxFront = half - 2.75f, roof = d.roofHeight;
        const glm::vec3 white{0.95f, 0.95f, 0.94f}, steel{0.68f, 0.69f, 0.71f}, dark{0.05f, 0.05f, 0.055f};
        const int st = d.liveryVariant;
        for (float s : {1.0f, -1.0f}) {
            const float x = s * (hw + 0.008f);
            // The station's mark, toward the back of the box, and a smaller one on the cab door.
            switch (st) {
            case 0: // Channel 9: a white 9 on the navy, a red bar under the "Channel 9" block above it
                numeral(mb, 9, x, s, 0.62f, s > 0 ? -half + 0.55f : -half + 1.55f, 1.0f, white);
                mb.box({x - 0.004f, 1.78f, -half + 0.5f}, {x + 0.004f, 1.98f, -half + 2.3f}, kNewsNavy, Material::Plain);
                for (int k = 0; k < 6; ++k) // the call letters as blocks
                    mb.box({x - 0.006f, 1.82f, -half + 0.6f + float(k) * 0.28f}, {x + 0.006f, 1.94f, -half + 0.78f + float(k) * 0.28f}, white, Material::Plain);
                break;
            case 1: { // Action 7: a red 7 on a blue tile, "ACTION NEWS" as a white bar under it
                const float z0 = -half + 0.5f;
                mb.box({x - 0.004f, 0.95f, z0}, {x + 0.004f, 2.0f, z0 + 1.05f}, kNewsBlue, Material::Plain);
                numeral(mb, 7, x + s * 0.004f, s, 1.05f, s > 0 ? z0 + 0.25f : z0 + 0.8f, 0.85f, kNewsRed);
                mb.box({x - 0.006f, 0.8f, z0}, {x + 0.006f, 0.9f, z0 + 2.2f}, kNewsBlue, Material::Plain);
                break;
            }
            case 2: { // News 5: a fan of six coloured feathers and a gold 5
                const glm::vec3 fan[6] = {{0.95f, 0.75f, 0.05f}, {0.95f, 0.45f, 0.05f}, {0.85f, 0.1f, 0.15f},
                                          {0.45f, 0.15f, 0.55f}, {0.05f, 0.35f, 0.75f}, {0.15f, 0.6f, 0.2f}};
                const float cz = -half + 1.3f, cy = 0.9f;
                for (int k = 0; k < 6; ++k) {
                    const float a = -1.2f + float(k) * 0.48f;
                    const glm::vec2 dir{std::sin(a), std::cos(a)};
                    for (int j = 1; j < 5; ++j) { // each feather a short run of tiles out from the hub
                        const float r = 0.1f + float(j) * 0.17f;
                        const float zz = cz + dir.x * r * s, yy = cy + dir.y * r;
                        mb.box({x - 0.004f, yy - 0.07f, zz - 0.07f}, {x + 0.004f, yy + 0.07f, zz + 0.07f}, fan[k], Material::Plain);
                    }
                }
                numeral(mb, 5, x + s * 0.003f, s, 0.65f, s > 0 ? -half + 2.0f : -half + 2.6f, 0.7f, kNewsGold);
                break;
            }
            default: // KTV 32: white 3 and 2, a red bug over them
                numeral(mb, 3, x, s, 0.9f, s > 0 ? -half + 0.5f : -half + 1.95f, 0.95f, white);
                numeral(mb, 2, x, s, 0.9f, s > 0 ? -half + 1.15f : -half + 1.3f, 0.95f, white);
                mb.box({x - 0.004f, 1.95f, -half + 0.45f}, {x + 0.004f, 2.08f, -half + 2.0f}, kNewsRed, Material::Plain);
                break;
            }
            // The cab door's small bug: the station's colour.
            const glm::vec3 bug = st == 0 ? kNewsNavy : st == 1 ? kNewsBlue : st == 2 ? kNewsGold : kNewsRed;
            mb.box({x - 0.004f, 1.15f, half - 2.25f}, {x + 0.004f, 1.42f, half - 1.75f}, bug, Material::Plain);
            // Stabiliser jacks' feet tucked up under the box corners.
            for (float z : {-half + 0.45f, boxFront - 0.3f})
                mb.box({s * (hw - 0.18f) - 0.07f, 0.3f, z - 0.07f}, {s * (hw - 0.18f) + 0.07f, 0.55f, z + 0.07f}, dark, Material::Metal);
        }
        // The generator's louvred door low on the kerb side (-X), its exhaust under it.
        if (!far) {
            const float xs = -hw - 0.01f;
            mb.box({xs, 0.55f, boxFront - 1.2f}, {xs + 0.008f, 1.05f, boxFront - 0.5f}, steel, Material::Metal);
            for (int k = 0; k < 6; ++k)
                mb.box({xs - 0.012f, 0.6f + float(k) * 0.075f, boxFront - 1.15f}, {xs, 0.63f + float(k) * 0.075f, boxFront - 0.55f}, dark, Material::Plain);
            mb.cylinder({-hw + 0.1f, 0.32f, boxFront - 0.85f}, 0.035f, 0.12f, steel, Material::Metal, 8);
        }
        // The roof rack: two rails, cross bars, a ladder down the back doors.
        for (float s : {-1.0f, 1.0f})
            mb.box({s * (hw - 0.12f) - 0.025f, roof + 0.05f, -half + 0.15f}, {s * (hw - 0.12f) + 0.025f, roof + 0.1f, boxFront - 0.1f}, steel, Material::Metal);
        for (int k = 0; k < 5; ++k) {
            const float z = -half + 0.25f + float(k) * (boxFront - 0.3f + half - 0.25f) / 4.0f;
            mb.box({-hw + 0.12f, roof + 0.02f, z - 0.02f}, {hw - 0.12f, roof + 0.06f, z + 0.02f}, steel, Material::Metal);
        }
        for (float s : {-1.0f, 1.0f})
            mb.box({s * 0.25f - 0.02f, 0.75f, -half - 0.06f}, {s * 0.25f + 0.02f, roof + 0.08f, -half - 0.02f}, steel, Material::Metal);
        for (int k = 0; k < 7; ++k) {
            const float y = 0.9f + float(k) * (roof - 0.95f) / 6.0f;
            mb.box({-0.25f, y - 0.015f, -half - 0.06f}, {0.25f, y + 0.015f, -half - 0.03f}, steel, Material::Metal);
        }
        if (d.liveryVariant == 3) {
            // The satellite dish's cradle and its hinge at the back of the roof (the dish is the game's).
            mb.box({-0.6f, roof + 0.02f, -half + 0.5f}, {0.6f, roof + 0.22f, -half + 0.75f}, dark, Material::Metal);
            mb.box({-0.5f, roof + 0.02f, -half + 2.1f}, {0.5f, roof + 0.18f, -half + 2.3f}, dark, Material::Metal);
        } else {
            // The mast's collar where it comes up through the roof, a quarter of the way back
            // from the box front, and a rubber-lined cradle at the back for the head to rest in.
            mb.cylinder({0.0f, roof - 0.02f, boxFront - 0.65f}, 0.2f, 0.16f, dark, Material::Metal, 16);
            mb.box({-0.35f, roof + 0.02f, -half + 0.35f}, {0.35f, roof + 0.3f, -half + 0.5f}, dark, Material::Plain);
        }
        // An air conditioner on the cab end of the roof, GPS and cellular domes, a whip antenna.
        mb.box({-0.45f, roof + 0.02f, boxFront - 0.05f}, {0.45f, roof + 0.25f, boxFront + 0.55f}, white, Material::Plain);
        if (!far) {
            mb.box({-0.4f, roof + 0.25f, boxFront + 0.05f}, {0.4f, roof + 0.26f, boxFront + 0.45f}, dark, Material::Plain);
            for (int k = 0; k < 4; ++k)
                mb.ellipsoid({-0.55f + float(k) * 0.36f, roof + 0.07f, boxFront - 1.35f}, {0.08f, 0.05f, 0.08f}, white, Material::Plain, 10, 6);
            mb.cylinder({hw - 0.3f, roof, boxFront - 0.3f}, 0.008f, 0.9f, dark, Material::Plain, 6);
            // A cable reel on the back bumper and the box's rear door handles.
            mb.cylinder({0.55f, 0.55f, -half - 0.2f}, 0.22f, 0.12f, glm::vec3(0.75f, 0.12f, 0.08f), Material::Plain, 14);
            mb.cylinder({0.55f, 0.55f, -half - 0.2f}, 0.12f, 0.13f, dark, Material::Plain, 10);
            for (float s : {-1.0f, 1.0f})
                mb.box({s * 0.08f - 0.015f, 1.1f, -half - 0.03f}, {s * 0.08f + 0.015f, 1.35f, -half - 0.005f}, steel, Material::Metal);
        }
        return;
    }
    if (d.livery == Livery::IceCream) {
        // Mister Melty: the serving window on the kerb side of the box (+X is the truck's left,
        // so the kerb is -X), its awning and counter, the menu board round it, a loudspeaker
        // horn and a giant soft-serve cone on the roof. No light bar.
        const float boxFront = half - 2.75f, roof = d.roofHeight;
        const float wz0 = boxFront - 2.1f, wz1 = boxFront - 0.35f, wy0 = 1.25f, wy1 = 2.05f, xs = -hw - 0.012f;
        const glm::vec3 dark{0.04f, 0.04f, 0.05f}, steel{0.72f, 0.73f, 0.75f};
        mb.box({xs, wy0, wz0}, {-hw + 0.01f, wy1, wz1}, dark, Material::Plain);                       // the window, open
        mb.box({xs - 0.01f, wy0 - 0.05f, wz0 - 0.05f}, {xs + 0.005f, wy0, wz1 + 0.05f}, steel, Material::Metal);
        mb.box({xs - 0.01f, wy1, wz0 - 0.05f}, {xs + 0.005f, wy1 + 0.05f, wz1 + 0.05f}, steel, Material::Metal);
        mb.box({xs - 0.32f, wy0 - 0.06f, wz0}, {xs, wy0 - 0.02f, wz1}, steel, Material::Metal);        // the counter shelf
        for (int i = 0; i < 6; ++i) {                                                                   // the striped awning
            const float z0 = wz0 - 0.1f + float(i) * (wz1 - wz0 + 0.2f) / 6.0f, z1 = z0 + (wz1 - wz0 + 0.2f) / 6.0f;
            mb.box({xs - 0.45f, wy1 + 0.12f, z0}, {xs, wy1 + 0.2f, z1}, (i & 1) ? glm::vec3(0.96f) : kMeltyPink, Material::Plain);
        }
        if (!far) {
            // The menu board: pictures of the bars, cones and sno-cones in rows round the window.
            const glm::vec3 treats[6] = {{0.55f, 0.32f, 0.16f}, {0.98f, 0.62f, 0.12f}, {0.92f, 0.3f, 0.5f},
                                         {0.35f, 0.6f, 0.95f}, {0.95f, 0.9f, 0.8f}, {0.5f, 0.8f, 0.35f}};
            for (int row = 0; row < 2; ++row)
                for (int k = 0; k < 6; ++k) {
                    const float z0 = -half + 0.35f + float(k) * 0.42f, y0 = 1.15f + float(row) * 0.48f;
                    if (z0 + 0.34f > wz0 - 0.1f)
                        continue;
                    mb.box({xs - 0.004f, y0, z0}, {xs + 0.004f, y0 + 0.38f, z0 + 0.34f}, glm::vec3(0.97f), Material::Plain);
                    mb.box({xs - 0.008f, y0 + 0.06f, z0 + 0.06f}, {xs, y0 + 0.32f, z0 + 0.28f}, treats[size_t((k + row * 3) % 6)], Material::Plain);
                }
            for (int k = 0; k < 5; ++k) { // the other side too (the street side): bigger pictures
                const float z0 = -half + 0.4f + float(k) * 0.62f;
                if (z0 + 0.5f > boxFront - 0.2f)
                    continue;
                mb.box({hw - 0.004f, 1.2f, z0}, {hw + 0.008f, 1.75f, z0 + 0.5f}, glm::vec3(0.97f), Material::Plain);
                mb.box({hw + 0.008f, 1.28f, z0 + 0.06f}, {hw + 0.012f, 1.68f, z0 + 0.44f}, treats[size_t(k % 6)], Material::Plain);
            }
            // The loudspeaker horn over the cab.
            mb.box({-0.12f, roof + 0.02f, boxFront - 0.2f}, {0.12f, roof + 0.2f, boxFront + 0.05f}, steel, Material::Metal);
            mb.cylinder({0.0f, roof + 0.02f, boxFront + 0.1f}, 0.14f, 0.1f, steel, Material::Metal, 12);
            // The freezer's compressor grille low at the back.
            mb.box({-0.5f, 0.6f, -half - 0.02f}, {0.5f, 0.95f, -half + 0.01f}, dark, Material::Plain);
        }
        // The cone on the roof: a waffle cone and a swirl of soft serve, tipped back a little.
        const float cz = -half + 1.1f;
        mb.cylinder({0.0f, roof + 0.02f, cz}, 0.16f, 0.12f, steel, Material::Metal, 10);   // its mount
        for (int i = 0; i < 6; ++i) {
            const float t = float(i) / 6.0f, r = 0.08f + 0.27f * t;
            mb.cylinder({0.0f, roof + 0.14f + t * 0.9f, cz}, r, 0.15f, kMeltyCone * (0.85f + 0.15f * float(i & 1)), Material::Plain, 14);
        }
        for (int i = 0; i < 4; ++i) {
            const float r = 0.4f - float(i) * 0.09f;
            mb.ellipsoid({0.0f, roof + 1.15f + float(i) * 0.2f, cz}, {r, 0.13f, r}, glm::vec3(0.97f, 0.95f, 0.9f), Material::Plain, far ? 8 : 16, far ? 4 : 8);
        }
        mb.ellipsoid({0.0f, roof + 1.85f, cz}, {0.08f, 0.12f, 0.08f}, glm::vec3(0.97f, 0.95f, 0.9f), Material::Plain, 8, 6);
        return;
    }
    if (armyLivery(d.livery)) {
        // The National Guard: no light bar. A troop truck's canvas-covered cargo body; an
        // armoured car's turret and heavy machine gun.
        const glm::vec3 olive = liveryBase(d.livery), canvas{0.20f, 0.21f, 0.13f}, gunmetal{0.08f, 0.085f, 0.08f};
        // A heavy brush guard on the nose either way.
        mb.box({-hw + 0.25f, 0.45f, half - 0.02f}, {hw - 0.25f, 0.62f, half + 0.16f}, black, Material::Plain);
        mb.box({-hw + 0.25f, 0.95f, half - 0.02f}, {hw - 0.25f, 1.05f, half + 0.12f}, black, Material::Plain);
        for (float sx : {-1.0f, 1.0f})
            mb.box({sx * (hw - 0.35f) - 0.05f, 0.45f, half}, {sx * (hw - 0.35f) + 0.05f, 1.05f, half + 0.16f}, black, Material::Plain);
        if (d.livery == Livery::Army) {
            const float zFront = half - d.backlightBase - 0.2f, zBack = -half + 0.05f;
            const float floorY = 1.40f, sideY = 1.95f, topY = 3.15f;
            mb.box({-hw + 0.03f, floorY - 0.14f, zBack}, {hw - 0.03f, floorY, zFront}, olive * 0.8f, Material::Paint);
            for (float sx : {-1.0f, 1.0f}) // drop sides
                mb.box({sx > 0 ? hw - 0.08f : -hw + 0.03f, floorY, zBack}, {sx > 0 ? hw - 0.03f : -hw + 0.08f, sideY, zFront}, olive,
                       Material::Paint);
            mb.box({-hw + 0.03f, floorY, zFront - 0.08f}, {hw - 0.03f, sideY, zFront}, olive, Material::Paint);
            // The canvas: sides and roof over five bows, open at the back.
            for (float sx : {-1.0f, 1.0f})
                mb.box({sx > 0 ? hw - 0.07f : -hw + 0.03f, sideY, zBack + 0.05f}, {sx > 0 ? hw - 0.03f : -hw + 0.07f, topY - 0.1f, zFront},
                       canvas, Material::Plain);
            mb.box({-hw + 0.03f, topY - 0.12f, zBack + 0.05f}, {hw - 0.03f, topY, zFront}, canvas, Material::Plain);
            mb.box({-hw + 0.03f, sideY, zFront - 0.06f}, {hw - 0.03f, topY - 0.1f, zFront}, canvas, Material::Plain);
            if (!far) {
                for (int i = 0; i < 5; ++i) {
                    const float z = zBack + 0.1f + float(i) * (zFront - zBack - 0.2f) / 4.0f;
                    mb.box({-hw + 0.01f, topY - 0.02f, z - 0.03f}, {hw - 0.01f, topY + 0.02f, z + 0.03f}, canvas * 0.7f, Material::Plain);
                }
                // Benches down both sides inside, seen through the open back; the tailgate.
                for (float sx : {-1.0f, 1.0f})
                    mb.box({sx > 0 ? hw - 0.5f : -hw + 0.1f, floorY + 0.42f, zBack + 0.2f}, {sx > 0 ? hw - 0.1f : -hw + 0.5f, floorY + 0.48f, zFront - 0.2f},
                           olive * 0.6f, Material::Plain);
                mb.box({-hw + 0.03f, floorY - 0.2f, zBack - 0.06f}, {hw - 0.03f, floorY + 0.45f, zBack}, olive, Material::Paint);
                // Spare wheel behind the cab, jerry cans.
                mb.box({-0.5f, floorY + 0.1f, zFront + 0.02f}, {0.5f, floorY + 1.1f, zFront + 0.3f}, black, Material::Plain);
            }
            for (float x : {-hw, hw})
                for (float z : {zBack, zFront})
                    out.physics.hullPoints.push_back({x, topY, z});
        } else {
            // The turret ring on the roof, the turret, the gun pointing forward and its shield.
            const float roofZ = half - 0.5f * (d.roofFront + d.roofBack) + 0.4f;
            const float y = d.roofHeight;
            mb.cylinder({0.0f, y, roofZ}, 0.62f, 0.14f, olive * 0.85f, Material::Paint, 16);
            mb.box({-0.48f, y + 0.14f, roofZ - 0.45f}, {0.48f, y + 0.55f, roofZ + 0.40f}, olive, Material::Paint);
            mb.box({-0.55f, y + 0.14f, roofZ + 0.40f}, {0.55f, y + 0.75f, roofZ + 0.48f}, olive * 0.9f, Material::Paint); // shield
            mb.box({-0.05f, y + 0.40f, roofZ + 0.48f}, {0.05f, y + 0.50f, roofZ + 1.65f}, gunmetal, Material::Metal);     // barrel
            mb.box({-0.10f, y + 0.36f, roofZ + 0.30f}, {0.10f, y + 0.56f, roofZ + 0.70f}, gunmetal, Material::Metal);     // receiver
            if (!far) {
                // Armour plates bolted down the sides, the rear door, the antenna.
                for (float sx : {-1.0f, 1.0f})
                    for (int i = 0; i < 3; ++i) {
                        const float z0 = -half + 0.6f + float(i) * 1.5f;
                        mb.box({sx > 0 ? hw - 0.01f : -hw - 0.02f, 0.85f, z0}, {sx > 0 ? hw + 0.02f : -hw + 0.01f, 1.75f, z0 + 1.3f},
                               olive * 0.92f, Material::Paint);
                    }
                mb.box({-0.55f, 0.75f, -half - 0.03f}, {0.55f, 2.15f, -half + 0.01f}, olive * 0.9f, Material::Paint);
                mb.box({hw - 0.25f, y, -half + 0.4f}, {hw - 0.22f, y + 1.6f, -half + 0.43f}, black, Material::Plain);
            }
            for (float x : {-0.55f, 0.55f})
                for (float z : {roofZ - 0.45f, roofZ + 0.48f})
                    out.physics.hullPoints.push_back({x, y + 0.75f, z});
        }
        return; // (no light bar: hasLightBar stays false)
    }
    // Light bar on the roof (its lenses are drawn by the game, flashing).
    glm::vec3 bar{0.0f, d.roofHeight + 0.015f, 0.0f};
    float barHalf = hw * 0.62f;
    if (d.livery == Livery::Police)
        bar.z = half - 0.5f * (d.roofFront + d.roofBack) * 1.0f + 0.25f;
    else if (d.livery == Livery::Ambulance)
        bar.z = half - d.roofFront - 0.45f;
    else
        bar.z = half - 0.5f * (d.roofFront + d.roofBack);
    if (d.livery == Livery::FireEngine)
        barHalf = hw * 0.78f;
    mb.box({-barHalf - 0.03f, bar.y - 0.02f, bar.z - 0.17f}, {barHalf + 0.03f, bar.y + 0.05f, bar.z + 0.17f}, black, Material::Plain);
    out.hasLightBar = true;
    out.lightBar = bar + glm::vec3(0.0f, 0.05f, 0.0f);
    out.lightBarHalfWidth = barHalf;
    if (d.livery == Livery::Police) {
        // Push bar on the nose.
        const float z0 = half - 0.02f, z1 = half + 0.13f;
        mb.box({-0.48f, 0.22f, z0}, {-0.40f, 0.86f, z1}, black, Material::Plain);
        mb.box({0.40f, 0.22f, z0}, {0.48f, 0.86f, z1}, black, Material::Plain);
        mb.box({-0.48f, 0.74f, z1 - 0.06f}, {0.48f, 0.82f, z1 + 0.01f}, black, Material::Plain);
        mb.box({-0.48f, 0.34f, z1 - 0.06f}, {0.48f, 0.42f, z1 + 0.01f}, black, Material::Plain);
        // Spotlight by the driver's mirror.
        mb.box({hw - 0.05f, d.beltFront + 0.38f, half - d.windshieldBase - 0.35f},
               {hw + 0.06f, d.beltFront + 0.5f, half - d.windshieldBase - 0.15f}, alloy, Material::Metal);
    }
    if (d.livery == Livery::Garbage) {
        // The packer body: a tall blue box behind the cab, a hopper at the back
        // (its mouth low, where the carts are tipped in) and the tipper bar.
        const float zFront = half - d.roofBack - 0.15f, zBack = -half + 1.35f;
        const float yLo = 1.05f, yHi = 3.55f;
        mb.box({-hw + 0.02f, yLo, zBack}, {hw - 0.02f, yHi, zFront}, kSanBlue, Material::Paint);
        // A white band along the body (where the department's name goes).
        mb.box({-hw + 0.012f, 2.45f, zBack + 0.1f}, {hw - 0.012f, 2.75f, zFront - 0.1f}, {0.95f, 0.95f, 0.94f}, Material::Paint);
        // The hopper (tailgate): leans back from the body's rear, open at the bottom back.
        const float tz = -half - 0.15f;
        mb.box({-hw + 0.05f, 1.55f, tz + 0.25f}, {hw - 0.05f, 3.40f, zBack}, kSanBlue * 0.92f, Material::Paint);
        mb.box({-hw + 0.05f, 0.95f, tz}, {-hw + 0.25f, 1.55f, zBack}, kSanBlue * 0.9f, Material::Paint);
        mb.box({hw - 0.25f, 0.95f, tz}, {hw - 0.05f, 1.55f, zBack}, kSanBlue * 0.9f, Material::Paint);
        mb.box({-hw + 0.25f, 0.70f, tz + 0.05f}, {hw - 0.25f, 0.95f, zBack}, black, Material::Plain); // hopper sill
        if (!far) {
            // The hopper's dark mouth and the packer blade inside it.
            mb.box({-hw + 0.25f, 0.95f, tz + 0.3f}, {hw - 0.25f, 1.55f, tz + 0.35f}, {0.02f, 0.02f, 0.02f}, Material::Plain);
            // Tipper bar and arms (carts hook on here), riding steps and grab handles both sides.
            mb.box({-0.75f, 0.62f, tz - 0.12f}, {0.75f, 0.70f, tz - 0.02f}, alloy, Material::Metal);
            for (float sx : {-1.0f, 1.0f}) {
                mb.box({sx * hw - 0.45f * sx - 0.25f, 0.42f, tz - 0.32f}, {sx * hw - 0.45f * sx + 0.25f, 0.48f, tz + 0.02f}, alloy,
                       Material::Metal);
                const float x = sx * (hw - 0.12f);
                mb.box({x - 0.02f, 1.1f, tz - 0.06f}, {x + 0.02f, 2.2f, tz - 0.02f}, alloy, Material::Metal);
            }
            // Ribs down the body sides.
            for (int i = 1; i < 6; ++i) {
                const float z = zBack + (zFront - zBack) * float(i) / 6.0f;
                for (float sx : {-1.0f, 1.0f})
                    mb.box({sx > 0 ? hw - 0.03f : -hw - 0.005f, yLo + 0.05f, z - 0.04f},
                           {sx > 0 ? hw + 0.005f : -hw + 0.03f, yHi - 0.05f, z + 0.04f}, kSanBlue * 0.8f, Material::Paint);
            }
        }
        for (float x : {-hw, hw})
            for (float y : {yLo, yHi})
                for (float z : {tz, zFront})
                    out.physics.hullPoints.push_back({x, y, z});
    }
    if (d.livery == Livery::Sweeper) {
        // The debris hopper behind the cab, the main broom's housing under the middle,
        // the water tank, and the two gutter-broom arms reaching out in front (the
        // brooms themselves are drawn by the game, spinning).
        const float zFront = half - d.roofBack - 0.1f, zBack = -half + 0.05f;
        const glm::vec3 white{0.96f, 0.96f, 0.95f};
        mb.box({-hw + 0.02f, 1.0f, zBack}, {hw - 0.02f, 2.62f, zFront}, white, Material::Paint);
        mb.box({-hw + 0.01f, 1.62f, zBack + 0.05f}, {hw - 0.01f, 1.84f, zFront - 0.05f}, kSweepOrange, Material::Paint);
        mb.box({-hw + 0.3f, 2.62f, zBack + 0.3f}, {hw - 0.3f, 2.78f, zFront - 0.3f}, white * 0.85f, Material::Paint);
        // Main broom housing between the axles.
        const float zMid = half - d.frontOverhang - d.wheelbase * 0.55f;
        mb.box({-hw + 0.25f, 0.18f, zMid - 0.45f}, {hw - 0.25f, 0.70f, zMid + 0.45f}, black, Material::Plain);
        if (!far)
            for (float sx : {-1.0f, 1.0f}) {
                const float x = sx * (hw - 0.15f);
                mb.box({std::min(x, x + sx * 0.5f), 0.35f, half - 0.3f}, {std::max(x, x + sx * 0.5f), 0.45f, half + 0.25f}, black,
                       Material::Plain);
            }
        for (float x : {-hw, hw})
            for (float y : {1.0f, 2.78f})
                for (float z : {zBack, zFront})
                    out.physics.hullPoints.push_back({x, y, z});
    }
    if (d.livery == Livery::TowTruck) {
        // The flatbed: a steel deck behind the cab (it tilts and slides back to winch a car
        // on; the game draws the car riding on it), the headboard and the wheel-lift.
        const float zFront = half - d.backlightBase - 0.2f, zBack = -half - 0.05f;
        const float deck = 1.38f;
        const glm::vec3 deckCol{0.10f, 0.10f, 0.11f};
        mb.box({-hw + 0.05f, deck - 0.12f, zBack}, {hw - 0.05f, deck, zFront}, deckCol, Material::Metal);
        // Side rails.
        for (float sx : {-1.0f, 1.0f})
            mb.box({sx > 0 ? hw - 0.12f : -hw + 0.05f, deck, zBack}, {sx > 0 ? hw - 0.05f : -hw + 0.12f, deck + 0.10f, zFront},
                   kTowRed, Material::Paint);
        // Headboard with its light bar mount.
        mb.box({-hw + 0.05f, deck, zFront - 0.12f}, {hw - 0.05f, deck + 1.05f, zFront}, deckCol, Material::Metal);
        if (!far) {
            for (int i = 0; i < 5; ++i) {
                const float x = -hw + 0.25f + float(i) * (2.0f * hw - 0.5f) / 4.0f;
                mb.box({x - 0.02f, deck + 0.05f, zFront - 0.14f}, {x + 0.02f, deck + 1.0f, zFront - 0.12f}, alloy, Material::Metal);
            }
            // Winch drum and the wheel-lift under the tail.
            mb.box({-0.32f, deck + 0.12f, zFront - 0.48f}, {0.32f, deck + 0.38f, zFront - 0.22f}, deckCol, Material::Metal);
            mb.box({-0.9f, 0.45f, zBack - 0.45f}, {0.9f, 0.6f, zBack - 0.2f}, black, Material::Plain);
            mb.box({-0.08f, 0.45f, zBack - 0.2f}, {0.08f, 0.6f, zBack + 0.6f}, black, Material::Plain);
        }
        for (float x : {-hw, hw})
            for (float z : {zBack, zFront})
                out.physics.hullPoints.push_back({x, deck, z});
    }
    if (d.livery == Livery::RoadCrew) {
        // A short orange dump body, the asphalt hot box sitting in it (dull steel, its
        // burner door and chute at the back, where the crew shovels from), and the
        // arrow board folded up on the headboard.
        const float zFront = half - d.backlightBase - 0.2f, zBack = -half - 0.02f;
        const float floorY = 1.25f, wallY = 2.05f;
        mb.box({-hw + 0.04f, floorY - 0.12f, zBack}, {hw - 0.04f, floorY, zFront}, kDotOrange * 0.8f, Material::Paint);
        for (float sx : {-1.0f, 1.0f})
            mb.box({sx > 0 ? hw - 0.10f : -hw + 0.04f, floorY, zBack}, {sx > 0 ? hw - 0.04f : -hw + 0.10f, wallY, zFront}, kDotOrange,
                   Material::Paint);
        mb.box({-hw + 0.04f, floorY, zFront - 0.10f}, {hw - 0.04f, wallY + 0.35f, zFront}, kDotOrange, Material::Paint);
        const glm::vec3 steel{0.30f, 0.30f, 0.31f};
        const float hz0 = zBack + 0.15f, hz1 = zFront - 0.25f;
        mb.box({-hw + 0.22f, floorY, hz0}, {hw - 0.22f, wallY + 0.25f, hz1}, steel, Material::Metal);
        if (!far) {
            // Burner flue, the back door and chute, the arrow board (its lamps are drawn by the game).
            mb.box({hw - 0.45f, wallY + 0.25f, hz1 - 0.35f}, {hw - 0.33f, wallY + 0.75f, hz1 - 0.23f}, black, Material::Plain);
            mb.box({-0.45f, floorY + 0.15f, hz0 - 0.04f}, {0.45f, floorY + 0.75f, hz0}, black, Material::Plain);
            mb.box({-0.30f, floorY - 0.05f, zBack - 0.35f}, {0.30f, floorY + 0.05f, hz0}, steel * 0.8f, Material::Metal);
            mb.box({-0.95f, wallY + 0.35f, zFront - 0.12f}, {0.95f, wallY + 1.05f, zFront - 0.04f}, black, Material::Plain);
            // Tool rack: shovels and a rake up the side.
            for (float x : {-hw - 0.01f})
                for (int i = 0; i < 3; ++i) {
                    const float z = zBack + 0.6f + float(i) * 0.35f;
                    mb.box({x - 0.03f, floorY + 0.1f, z - 0.02f}, {x, wallY + 0.1f, z + 0.02f}, {0.35f, 0.25f, 0.15f}, Material::Plain);
                }
        }
        for (float x : {-hw, hw})
            for (float z : {zBack, zFront})
                out.physics.hullPoints.push_back({x, wallY, z});
    }
    if (d.livery == Livery::SnowPlow) {
        // The V-box spreader: an orange steel hopper, wide at the top and narrowing to the
        // conveyor in its floor; the conveyor runs out the back to a chute over the spinner
        // (the game spins the spinner and throws the salt). A screen grate over the top, a
        // ladder up the side, amber strobes on the headboard.
        const float zFront = half - d.backlightBase - 0.2f, zBack = -half + 0.25f;
        const glm::vec3 snowOrange{0.93f, 0.40f, 0.03f}, steel{0.30f, 0.30f, 0.31f}, salt{0.80f, 0.78f, 0.74f};
        mb.box({-0.55f, 0.62f, zBack - 0.2f}, {0.55f, 0.92f, zFront}, black, Material::Plain); // frame rails
        // The V: three courses, each wider than the one under it.
        const float y0 = 1.05f, y1 = 1.45f, y2 = 1.85f, y3 = 2.30f;
        mb.box({-0.45f, y0, zBack}, {0.45f, y1, zFront - 0.05f}, snowOrange * 0.85f, Material::Paint);
        mb.box({-0.85f, y1, zBack}, {0.85f, y2, zFront - 0.05f}, snowOrange * 0.92f, Material::Paint);
        mb.box({-hw + 0.06f, y2, zBack}, {hw - 0.06f, y3, zFront - 0.05f}, snowOrange, Material::Paint);
        // The load: a heap of salt showing under the grate.
        mb.box({-hw + 0.12f, y3 - 0.06f, zBack + 0.1f}, {hw - 0.12f, y3 + 0.02f, zFront - 0.15f}, salt, Material::Plain);
        // Headboard with its strobes' bases, and the top rails of the grate.
        mb.box({-hw + 0.06f, y3, zFront - 0.12f}, {hw - 0.06f, y3 + 0.35f, zFront - 0.05f}, snowOrange, Material::Paint);
        if (!far) {
            for (int i = 0; i < 7; ++i) {
                const float z = zBack + 0.15f + float(i) * (zFront - zBack - 0.35f) / 6.0f;
                mb.box({-hw + 0.06f, y3 + 0.02f, z - 0.025f}, {hw - 0.06f, y3 + 0.06f, z + 0.025f}, steel, Material::Metal);
            }
            for (float x : {-hw + 0.06f, hw - 0.1f}) // the grate's side rails
                mb.box({x, y3 + 0.02f, zBack}, {x + 0.04f, y3 + 0.06f, zFront - 0.1f}, steel, Material::Metal);
            for (float x : {-hw - 0.01f}) // ladder
                for (int i = 0; i < 5; ++i)
                    mb.box({x - 0.04f, 0.95f + float(i) * 0.3f, zBack + 0.5f}, {x, 0.98f + float(i) * 0.3f, zBack + 0.9f}, alloy,
                           Material::Metal);
            // Conveyor housing out the back, the drop chute, the spinner's motor.
            mb.box({-0.32f, y0 - 0.05f, zBack - 0.55f}, {0.32f, y0 + 0.25f, zBack}, steel, Material::Metal);
            mb.box({-0.22f, 0.75f, zBack - 0.62f}, {0.22f, y0, zBack - 0.42f}, steel, Material::Metal);
            mb.box({-0.08f, 0.62f, zBack - 0.58f}, {0.08f, 0.75f, zBack - 0.46f}, black, Material::Plain);
            // Tail lights and a chequered back panel.
            for (float sx : {-1.0f, 1.0f})
                mb.box({sx * (hw - 0.3f) - 0.12f, 0.80f, zBack - 0.04f}, {sx * (hw - 0.3f) + 0.12f, 0.92f, zBack - 0.01f},
                       {0.75f, 0.05f, 0.04f}, Material::Plain);
        }
        // Rear fenders and mud flaps.
        for (float sx : {-1.0f, 1.0f}) {
            const float x0 = sx > 0 ? hw - 0.42f : -hw, x1 = sx > 0 ? hw : -hw + 0.42f;
            mb.box({x0, 1.05f, -half + 0.9f}, {x1, 1.12f, -half + 2.7f}, black, Material::Plain);
            mb.box({x0 + sx * 0.02f, 0.25f, -half + 0.1f}, {x1, 0.95f, -half + 0.13f}, black, Material::Plain);
        }
        // The blade: a curved moldboard (three facets leaning back, the bottom one near vertical),
        // a steel cutting edge, angled ~30 degrees to throw the snow to the right (the kerb), on a
        // push frame bolted to the front of the chassis.
        {
            const size_t first = mb.vertexCount();
            const float bw = 1.65f; // half its width: 3.3 m
            mb.box({-bw, 0.08f, -0.05f}, {bw, 0.40f, 0.06f}, snowOrange, Material::Paint);
            mb.box({-bw, 0.40f, -0.12f}, {bw, 0.78f, -0.01f}, snowOrange, Material::Paint);
            mb.box({-bw, 0.78f, -0.26f}, {bw, 1.10f, -0.12f}, snowOrange, Material::Paint);
            mb.box({-bw, 1.10f, -0.36f}, {bw, 1.22f, -0.22f}, snowOrange * 0.9f, Material::Paint);
            mb.box({-bw, 0.02f, 0.00f}, {bw, 0.10f, 0.08f}, steel, Material::Metal); // cutting edge
            if (!far) {
                for (float x : {-bw + 0.1f, bw - 0.1f}) // marker rods on the ends
                    mb.box({x - 0.015f, 1.1f, -0.3f}, {x + 0.015f, 1.75f, -0.27f}, {0.9f, 0.1f, 0.05f}, Material::Plain);
                for (int i = -2; i <= 2; ++i) // ribs on the back
                    mb.box({float(i) * 0.7f - 0.04f, 0.15f, -0.38f}, {float(i) * 0.7f + 0.04f, 1.15f, -0.26f}, steel, Material::Metal);
            }
            const float angle = glm::radians(-28.0f); // the right end swept back (throws to the right)
            const glm::mat3 turn = glm::mat3_cast(glm::angleAxis(angle, glm::vec3(0, 1, 0)));
            mb.transformFrom(first, turn, {0.0f, 0.0f, half + 1.05f});
            // The push frame: two arms from the bumper to the blade's back and the hydraulic ram.
            for (float x : {-0.45f, 0.45f})
                mb.box({x - 0.06f, 0.35f, half - 0.05f}, {x + 0.06f, 0.5f, half + 0.85f}, black, Material::Plain);
            mb.box({-0.05f, 0.5f, half}, {0.05f, 0.62f, half + 0.75f}, steel, Material::Metal);
        }
        // Same hull as the other medium-duty bodies (the blade is drawn, not collided:
        // a forward hull point would change how the truck sits and slides).
        for (float x : {-hw, hw})
            for (float z : {-half + 0.25f, zFront})
                out.physics.hullPoints.push_back({x, 2.05f, z});
    }
    if (d.livery == Livery::Utility) {
        // The utility body: white tool compartments down both sides, a flat deck between them,
        // the boom's turret pedestal at the back and its rest over the cab.
        const float zFront = half - d.backlightBase - 0.2f, zBack = -half - 0.02f;
        const float floorY = 1.20f, boxY = 2.05f;
        const glm::vec3 white{0.95f, 0.95f, 0.94f}, steel{0.30f, 0.30f, 0.31f};
        mb.box({-hw + 0.04f, floorY - 0.12f, zBack}, {hw - 0.04f, floorY, zFront}, steel, Material::Metal);
        for (float sx : {-1.0f, 1.0f}) {
            const float x0 = sx > 0 ? hw - 0.55f : -hw + 0.02f, x1 = sx > 0 ? hw - 0.02f : -hw + 0.55f;
            mb.box({x0, 0.62f, zBack + 0.05f}, {x1, boxY, zFront}, white, Material::Paint);
            if (!far)
                for (int i = 0; i < 4; ++i) {
                    // Compartment doors: alloy handles and seams.
                    const float z0 = zBack + 0.15f + float(i) * (zFront - zBack - 0.2f) / 4.0f;
                    const float xs = sx * (hw - 0.005f);
                    mb.box({std::min(xs, xs + sx * 0.012f), 0.7f, z0}, {std::max(xs, xs + sx * 0.012f), boxY - 0.08f, z0 + 0.025f},
                           black, Material::Plain);
                    mb.box({std::min(xs, xs + sx * 0.03f), 1.45f, z0 + 0.3f}, {std::max(xs, xs + sx * 0.03f), 1.5f, z0 + 0.5f}, alloy,
                           Material::Metal);
                }
        }
        // Turret pedestal (the game draws the turret, booms and bucket on top of it).
        const float tz = zBack + 1.3f;
        mb.box({-0.45f, floorY, tz - 0.45f}, {0.45f, 2.55f, tz + 0.45f}, white, Material::Paint);
        // The boom rest over the cab, and the outrigger housings under the back.
        mb.box({-0.08f, 2.05f, zFront - 0.10f}, {0.08f, 3.05f, zFront + 0.05f}, steel, Material::Metal);
        mb.box({-0.35f, 2.95f, zFront - 0.10f}, {0.35f, 3.05f, zFront + 0.05f}, steel, Material::Metal);
        mb.box({-hw + 0.1f, 0.45f, zBack + 0.35f}, {hw - 0.1f, 0.65f, zBack + 0.75f}, black, Material::Plain);
        for (float x : {-hw, hw})
            for (float z : {zBack, zFront})
                out.physics.hullPoints.push_back({x, boxY, z});
    }
    if (d.livery == Livery::DumpTruck || d.livery == Livery::Mixer || d.livery == Livery::BoomTruck) {
        // Behind the cab: frame rails, rear fenders over the wheels, mud flaps, and the fixed part of
        // each body (the dump hoist's foot, the drum's stands and chute, the crane's pedestal and deck).
        const float zFront = half - d.backlightBase - 0.2f, zBack = -half + 0.05f;
        const glm::vec3 steel{0.28f, 0.28f, 0.29f}, white{0.95f, 0.95f, 0.94f}, yellow = kBuildYellow;
        mb.box({-0.55f, 0.62f, zBack}, {0.55f, 0.92f, zFront}, black, Material::Plain); // frame rails
        for (float sx : {-1.0f, 1.0f}) {
            const float x0 = sx > 0 ? hw - 0.42f : -hw, x1 = sx > 0 ? hw : -hw + 0.42f;
            mb.box({x0, 1.05f, -half + 0.9f}, {x1, 1.12f, -half + 2.7f}, black, Material::Plain); // fender over the tandem
            mb.box({x0 + sx * 0.02f, 0.25f, zBack + 0.02f}, {x1, 0.95f, zBack + 0.05f}, black, Material::Plain); // mud flap
        }
        if (d.livery == Livery::DumpTruck) {
            // The hoist's foot just behind the cab, the hinge at the back (the body sits on top).
            mb.box({-0.25f, 0.92f, zFront - 0.6f}, {0.25f, 1.22f, zFront - 0.1f}, steel, Material::Metal);
            mb.box({-hw + 0.25f, 0.92f, zBack + 0.05f}, {hw - 0.25f, 1.10f, zBack + 0.35f}, steel, Material::Metal);
            // Tail lights on the bumper.
            for (float sx : {-1.0f, 1.0f})
                mb.box({sx * (hw - 0.3f) - 0.12f, 0.75f, zBack - 0.02f}, {sx * (hw - 0.3f) + 0.12f, 0.85f, zBack + 0.01f},
                       {0.75f, 0.05f, 0.04f}, Material::Plain);
        }
        if (d.livery == Livery::Mixer) {
            // The drum's front pedestal (a steel A-frame) and rear roller stand, the water tank, the
            // charging hopper and the folded discharge chute at the back.
            const float drumFront = zFront - 0.25f, drumBack = zBack + 0.55f;
            mb.box({-0.55f, 0.92f, drumFront - 0.25f}, {0.55f, 2.45f, drumFront}, steel, Material::Metal);
            mb.box({-0.75f, 0.92f, drumBack - 0.2f}, {0.75f, 2.3f, drumBack + 0.15f}, steel, Material::Metal);
            mb.cylinder({hw - 0.45f, 1.0f, drumFront - 1.0f}, 0.32f, 0.9f, white, Material::Paint, 12); // water tank
            mb.box({-0.45f, 3.0f, zBack + 0.15f}, {0.45f, 3.45f, zBack + 0.75f}, steel, Material::Metal); // hopper
            mb.box({-0.3f, 2.2f, zBack - 0.35f}, {0.3f, 2.35f, zBack + 0.2f}, steel, Material::Metal);    // chute, folded
            mb.box({-0.12f, 1.0f, zBack - 0.3f}, {0.12f, 2.2f, zBack - 0.15f}, black, Material::Plain);   // its post
            for (float x : {-hw + 0.15f, hw - 0.15f}) // ladder up to the hopper
                mb.box({x - 0.02f, 1.0f, zBack + 0.05f}, {x + 0.02f, 3.0f, zBack + 0.09f}, alloy, Material::Metal);
        }
        if (d.livery == Livery::BoomTruck) {
            // A steel flatbed, the crane's pedestal behind the cab with an outrigger box under it, the
            // boom rest at the very back (the game draws the turret and boom on the pedestal).
            mb.box({-hw + 0.02f, 1.12f, zBack}, {hw - 0.02f, 1.24f, zFront - 1.1f}, steel, Material::Metal);
            mb.box({-0.6f, 0.92f, zFront - 1.0f}, {0.6f, 1.75f, zFront - 0.05f}, yellow, Material::Paint);
            mb.box({-hw + 0.05f, 0.45f, zFront - 0.95f}, {hw - 0.05f, 0.75f, zFront - 0.25f}, black, Material::Plain);
            mb.box({-0.08f, 1.24f, zBack + 0.2f}, {0.08f, 2.35f, zBack + 0.35f}, yellow, Material::Paint);
            mb.box({-0.35f, 2.25f, zBack + 0.2f}, {0.35f, 2.35f, zBack + 0.35f}, yellow, Material::Paint);
            // Dunnage on the deck: a few timber bearers.
            if (!far)
                for (int i = 0; i < 3; ++i) {
                    const float z = zBack + 0.8f + float(i) * 1.1f;
                    mb.box({-hw + 0.1f, 1.24f, z}, {hw - 0.1f, 1.34f, z + 0.12f}, {0.45f, 0.33f, 0.2f}, Material::Plain);
                }
        }
        // The body's hull, as the line truck's (the same chassis and handling).
        for (float x : {-hw, hw})
            for (float z : {-half - 0.02f, zFront})
                out.physics.hullPoints.push_back({x, 2.05f, z});
    }
    if (d.livery == Livery::SchoolBus) {
        // The bus body over the cab and behind it: school bus yellow, a band of windows each side
        // with yellow posts between, black rub rails, the entry door at the front on the curb side,
        // the emergency door at the back, the 8-way lights' housings (the game lights them) and the
        // "SCHOOL BUS" sign plate over the windshield.
        const glm::vec3 yellow = liveryBase(Livery::SchoolBus), glassTint{0.05f, 0.06f, 0.07f}, red{0.55f, 0.04f, 0.03f},
                        amber{0.60f, 0.32f, 0.02f};
        const float zF = half - d.roofFront + 0.1f, zB = -half + 0.08f, y0 = 1.05f, y1 = 3.0f, wy0 = 1.95f, wy1 = 2.62f;
        mb.box({-hw, y0, zB}, {hw, y1, zF}, yellow, Material::Paint);
        mb.box({-hw + 0.05f, y1, zB + 0.05f}, {hw - 0.05f, y1 + 0.06f, zF - 0.05f}, yellow * 0.95f, Material::Paint); // roof cap
        mb.box({-hw + 0.02f, 0.55f, zB}, {hw - 0.02f, y0, zB + 0.25f}, glm::vec3(0.03f), Material::Plain);             // rear bumper
        for (float sx : {-1.0f, 1.0f}) {
            const float xs = sx * (hw + 0.004f);
            auto skin = [&](float z0, float z1, float ya, float yb, const glm::vec3& c, Material m, float out = 0.0f) {
                const float x = xs + sx * out;
                mb.box({std::min(x, x + sx * 0.012f), ya, z0}, {std::max(x, x + sx * 0.012f), yb, z1}, c, m);
            };
            if (!far) {
                skin(zB + 0.35f, zF - (sx < 0 ? 1.0f : 0.15f), wy0, wy1, glassTint, Material::CarGlass);
                for (float z = zB + 0.35f; z < zF - 0.2f; z += 0.82f)
                    skin(z, z + 0.09f, wy0 - 0.02f, wy1 + 0.02f, yellow, Material::Paint, 0.004f); // window posts
                for (float y : {1.28f, 1.62f, wy0 - 0.08f})
                    skin(zB, zF, y, y + 0.06f, glm::vec3(0.03f), Material::Plain, 0.004f);           // rub rails
            }
        }
        // The entry door (curb side, -X), two glass leaves.
        mb.box({-hw - 0.02f, 0.62f, zF - 0.95f}, {-hw + 0.01f, 2.62f, zF - 0.12f}, glassTint, Material::CarGlass);
        mb.box({-hw - 0.03f, 0.62f, zF - 0.55f}, {-hw + 0.01f, 2.62f, zF - 0.51f}, glm::vec3(0.03f), Material::Plain);
        // The front cap over the windshield: the sign plate and the 8-way lights' housings.
        mb.box({-0.75f, 2.68f, zF - 0.02f}, {0.75f, 2.95f, zF + 0.03f}, glm::vec3(0.03f), Material::Plain);
        mb.box({-0.7f, 2.71f, zF + 0.03f}, {0.7f, 2.92f, zF + 0.04f}, yellow, Material::Paint);
        for (float zEnd : {zF + 0.04f, zB - 0.04f})
            for (float sx : {-1.0f, 1.0f}) {
                mb.box({sx * (hw - 0.30f) - 0.13f, 2.72f, std::min(zEnd, zEnd - 0.02f)}, {sx * (hw - 0.30f) + 0.13f, 2.95f, std::max(zEnd, zEnd + 0.02f)},
                       red, Material::Plain);
                mb.box({sx * (hw - 0.62f) - 0.13f, 2.72f, std::min(zEnd, zEnd - 0.02f)}, {sx * (hw - 0.62f) + 0.13f, 2.95f, std::max(zEnd, zEnd + 0.02f)},
                       amber, Material::Plain);
            }
        // The emergency door at the back: its window, the tail lights.
        mb.box({-0.45f, 1.95f, zB - 0.03f}, {0.45f, 2.65f, zB}, glassTint, Material::CarGlass);
        for (float sx : {-1.0f, 1.0f})
            mb.box({sx * (hw - 0.25f) - 0.1f, 1.1f, zB - 0.03f}, {sx * (hw - 0.25f) + 0.1f, 1.45f, zB}, red, Material::Plain);
        // The hull: as the line truck's (the same chassis and handling).
        const float zFront = half - d.backlightBase - 0.2f;
        for (float x : {-hw, hw})
            for (float z : {-half - 0.02f, zFront})
                out.physics.hullPoints.push_back({x, 2.05f, z});
    }
    if (d.livery == Livery::AnimalControl && !far) {
        // Kennel doors down both sides of the box: louvred aluminium hatches.
        const glm::vec3 alu{0.78f, 0.79f, 0.80f};
        const float boxFrom = half - 2.75f, boxTo = -half + 0.3f;
        for (float sx : {-1.0f, 1.0f})
            for (int i = 0; i < 3; ++i) {
                const float z1 = boxFrom - 0.15f - float(i) * (boxFrom - boxTo) / 3.0f;
                const float z0 = z1 - (boxFrom - boxTo) / 3.0f + 0.12f;
                for (int row = 0; row < 2; ++row) {
                    const float y0 = 1.0f + float(row) * 0.72f, y1 = y0 + 0.62f;
                    const float x = sx * (hw * 0.97f);
                    mb.box({std::min(x, x + sx * 0.03f), y0, z0}, {std::max(x, x + sx * 0.03f), y1, z1}, alu, Material::Metal);
                    for (int l = 0; l < 4; ++l) {
                        const float y = y0 + 0.12f + float(l) * 0.12f;
                        mb.box({std::min(x, x + sx * 0.04f), y, z0 + 0.08f}, {std::max(x, x + sx * 0.04f), y + 0.03f, z1 - 0.08f},
                               black, Material::Plain);
                    }
                }
            }
    }
    if (d.livery == Livery::FireEngine) {
        const glm::vec3 red = liveryBase(Livery::FireEngine), white{0.96f, 0.96f, 0.95f};
        const float zFront = half - d.roofBack - 0.12f, zBack = -half + 0.05f;
        const float yLo = 1.12f, yHi = 2.78f;
        // The equipment body: compartments down both sides behind the cab.
        mb.box({-hw + 0.01f, yLo, zBack}, {hw - 0.01f, yHi, zFront}, red, Material::Paint);
        mb.box({-hw - 0.005f, 1.83f, zBack + 0.02f}, {hw + 0.005f, 1.98f, zFront - 0.02f}, white, Material::Paint);
        if (!far) {
            // Roll-up compartment doors: bright alloy edges.
            const int doors = 4;
            for (int i = 0; i <= doors; ++i) {
                const float z = zBack + (zFront - zBack) * float(i) / float(doors);
                for (float sx : {-1.0f, 1.0f}) {
                    const float x0 = sx * (hw + 0.012f), x1 = sx * (hw - 0.02f);
                    mb.box({std::min(x0, x1), yLo + 0.05f, z - 0.025f}, {std::max(x0, x1), yHi - 0.05f, z + 0.025f}, alloy,
                           Material::Metal);
                }
            }
            // Running boards and the rear step.
            mb.box({-hw, yLo - 0.08f, zBack - 0.35f}, {hw, yLo, zBack}, alloy, Material::Metal);
        }
        // The ladder on top: two rails and rungs.
        const float lz0 = zBack + 0.1f, lz1 = half - 0.6f, ly = d.roofHeight + 0.14f;
        mb.box({-0.55f, ly, lz0}, {-0.47f, ly + 0.1f, lz1}, alloy, Material::Metal);
        mb.box({0.47f, ly, lz0}, {0.55f, ly + 0.1f, lz1}, alloy, Material::Metal);
        if (!far)
            for (float z = lz0 + 0.2f; z < lz1; z += 0.35f)
                mb.box({-0.47f, ly + 0.03f, z - 0.02f}, {0.47f, ly + 0.07f, z + 0.02f}, alloy, Material::Metal);
        // Ladder rack posts.
        for (float z : {lz0 + 0.3f, zFront - 0.3f})
            for (float x : {-0.51f, 0.51f})
                mb.box({x - 0.03f, yHi, z - 0.03f}, {x + 0.03f, ly, z + 0.03f}, black, Material::Plain);
        // Hose bed on top of the body.
        mb.box({-hw + 0.1f, yHi, zBack + 0.05f}, {-0.62f, yHi + 0.12f, zFront - 0.3f}, black, Material::Plain);
        mb.box({0.62f, yHi, zBack + 0.05f}, {hw - 0.1f, yHi + 0.12f, zFront - 0.3f}, black, Material::Plain);
        // The hull covers the box too.
        for (float x : {-hw, hw})
            for (float y : {yLo, yHi})
                for (float z : {zBack, zFront})
                    out.physics.hullPoints.push_back({x, y, z});
    }
}

} // namespace

int carModelWithLivery(Livery livery)
{
    const auto& list = carCatalogue();
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].livery == livery)
            return int(i);
    return -1;
}

int towPartner(int model)
{
    const auto& list = carCatalogue();
    if (model < 0 || size_t(model) >= list.size() || list[size_t(model)].hitch == 0)
        return -1;
    // (A half-ton pickup with the tow package: rated for about 6 t, the heaviest of them laden.)
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].slug == "fraud-f-1500" && !list[i].hidden)
            return int(i);
    return -1;
}

glm::vec3 towPoint(const CarModelData& tower, const CarModelData& trailer)
{
    if (tower.physics.trailer && tower.rearPin.z != 0.0f)
        return tower.rearPin; // (a cart pulling the next by the pin at its tail)
    if (trailer.hitch == 0 || tower.coupling.z != 0.0f)
        return tower.coupling;
    if (trailer.hitch == 2) {
        const float rearAxle = tower.physics.axleCenter - 0.5f * tower.physics.wheelbase;
        return {0.0f, trailer.coupling.y, rearAxle + 0.12f};
    }
    return {0.0f, trailer.coupling.y, tower.center.z - tower.halfExtents.z - 0.16f};
}

int drawbarPartner(int model)
{
    if (const int pickup = towPartner(model); pickup >= 0)
        return pickup; // (a caravan comes with its pickup: the same as the tug's cart)
    const auto& list = carCatalogue();
    if (model < 0 || size_t(model) >= list.size() || !list[size_t(model)].drawbar)
        return -1;
    const bool cart = list[size_t(model)].physics.trailer;
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].drawbar && list[i].physics.trailer != cart && !list[i].hidden)
            return int(i);
    return -1;
}

Livery serviceOf(const CarDesign& design) { return design.duty != Livery::None ? design.duty : design.livery; }

int serviceCarModel(Livery service, int year)
{
    // The newest one on sale by then, or the oldest there is for the years before it.
    int best = -1;
    if (year > 0 && year < 1980) {
        const auto& list = carCatalogue();
        for (size_t i = 0; i < list.size(); ++i) {
            if (list[i].duty != service)
                continue;
            const int from = list[i].madeFrom;
            const int had = best < 0 ? 0 : list[size_t(best)].madeFrom;
            if (best < 0 || (from <= year ? had > year || from > had : had > year && from < had))
                best = int(i);
        }
    }
    return best >= 0 ? best : carModelWithLivery(service);
}

CarSection CarShape::at(float z) const
{
    if (sections.empty())
        return {};
    if (z <= sections.front().z)
        return sections.front();
    if (z >= sections.back().z)
        return sections.back();
    size_t i = 1;
    while (i + 1 < sections.size() && sections[i].z < z)
        ++i;
    const CarSection& a = sections[i - 1];
    const CarSection& b = sections[i];
    const float f = (z - a.z) / std::max(b.z - a.z, 1e-5f);
    auto mix = [f](float x, float y) { return x + (y - x) * f; };
    return {z, mix(a.halfWidth, b.halfWidth), mix(a.bottom, b.bottom), mix(a.belt, b.belt), mix(a.top, b.top),
            mix(a.cabin, b.cabin), mix(a.roofHalf, b.roofHalf)};
}


namespace {

// ---- Semi-trailers: built from panels, rails and running gear (no lofted body) ----
// Car frame as everywhere: +Z forward, +X to the left, y = 0 at the ground.
struct TrailerKit {
    redline::MeshBuilder& mb;
    // A box with one look all over (uv.x: metal roughness, lamp kind, paint flake).
    void part(const glm::vec3& lo, const glm::vec3& hi, const glm::vec3& c, Material m, float u = 0.0f, bool bottom = false)
    {
        const size_t first = mb.vertexCount();
        mb.box(lo, hi, c, m, !bottom);
        for (size_t i = first; i < mb.vertexCount(); ++i)
            mb.data().vertices[i].uv = {u, 0.0f};
    }
    void setU(size_t first, float u)
    {
        for (size_t i = first; i < mb.vertexCount(); ++i)
            mb.data().vertices[i].uv = {u, 0.0f};
    }
};

const glm::vec3 kTrBlack{0.035f, 0.035f, 0.04f}, kTrSteel{0.30f, 0.30f, 0.31f}, kTrAlloy{0.80f, 0.81f, 0.83f},
    kTrRubber{0.02f, 0.02f, 0.022f}, kTrTapeRed{0.78f, 0.05f, 0.04f}, kTrTapeWhite{0.93f, 0.93f, 0.92f},
    kTrLamp{1.0f, 1.0f, 1.0f};

// What every trailer has under it: the landing gear, the tandem's slider and axles, fenders or
// flaps, the rear underride guard with the lights on it, the kingpin plate.
void addRunningGear(TrailerKit& k, const CarDesign& d, float floorY, bool far, bool fenders)
{
    const float half = d.length * 0.5f, hw = d.width * 0.5f;
    const float kingZ = d.fifthWheelZ, tandemZ = d.physics.axleCenter, r = d.wheelRadius;
    // Upper coupler: the plate the kingpin hangs from.
    k.part({-hw + 0.12f, floorY - 0.08f, kingZ - 1.2f}, {hw - 0.12f, floorY + 0.01f, half - 0.05f}, kTrSteel, Material::Metal, 0.55f);
    if (!far)
        k.mb.cylinder({0.0f, floorY - 0.17f, kingZ}, 0.045f, 0.09f, kTrSteel, Material::Metal, 10);
    // Main rails from the coupler back to the slider.
    for (float x : {-0.5f, 0.5f})
        k.part({x - 0.04f, floorY - 0.3f, tandemZ + 1.0f}, {x + 0.04f, floorY - 0.01f, kingZ - 1.1f}, kTrBlack, Material::Plain);
    // Landing gear: two legs a couple of metres behind the kingpin, braced, with sand shoes; the
    // crank on the curb side (the right, -X).
    const float gz = kingZ - 2.1f;
    for (float x : {-0.62f, 0.62f}) {
        k.part({x - 0.07f, 0.55f, gz - 0.07f}, {x + 0.07f, floorY - 0.05f, gz + 0.07f}, kTrBlack, Material::Plain);
        // Cranked up for the road: the sand shoes ride a foot off the ground.
        k.part({x - 0.05f, 0.4f, gz - 0.05f}, {x + 0.05f, 0.58f, gz + 0.05f}, kTrSteel, Material::Metal, 0.6f);
        k.part({x - 0.16f, 0.32f, gz - 0.16f}, {x + 0.16f, 0.4f, gz + 0.16f}, kTrBlack, Material::Plain, 0.0f, true);
    }
    k.part({-0.62f, 0.78f, gz - 0.03f}, {0.62f, 0.86f, gz + 0.03f}, kTrBlack, Material::Plain); // cross brace
    if (!far) {
        k.part({-0.62f, 0.9f, gz + 0.03f}, {-0.55f, floorY - 0.05f, gz + 0.9f}, kTrBlack, Material::Plain); // diagonal bracing (as struts)
        k.part({0.55f, 0.9f, gz + 0.03f}, {0.62f, floorY - 0.05f, gz + 0.9f}, kTrBlack, Material::Plain);
        k.part({-0.98f, 0.86f, gz - 0.05f}, {-0.69f, 0.94f, gz + 0.05f}, kTrSteel, Material::Metal, 0.5f); // crank
        k.part({-0.98f, 0.62f, gz - 0.02f}, {-0.94f, 0.9f, gz + 0.02f}, kTrSteel, Material::Metal, 0.5f);
    }
    // The slider box over the tandem, and the axles.
    k.part({-0.56f, r + 0.02f, tandemZ - 1.25f}, {0.56f, floorY - 0.02f, tandemZ + 1.25f}, kTrBlack, Material::Plain);
    for (float az : {tandemZ - 0.5f * d.wheelbase, tandemZ + 0.5f * d.wheelbase})
        k.part({-0.92f, r - 0.06f, az - 0.06f}, {0.92f, r + 0.06f, az + 0.06f}, kTrBlack, Material::Plain);
    // Fenders over the duals (flatbeds and tankers; a van's floor covers them), mud flaps behind.
    const float zFlap = tandemZ - 0.5f * d.wheelbase - r - 0.12f;
    for (float sx : {-1.0f, 1.0f}) {
        const float x0 = sx > 0 ? 0.58f : -hw + 0.01f, x1 = sx > 0 ? hw - 0.01f : -0.58f;
        if (fenders)
            k.part({x0, 2.0f * r + 0.04f, tandemZ - 0.5f * d.wheelbase - r - 0.05f},
                   {x1, 2.0f * r + 0.08f, tandemZ + 0.5f * d.wheelbase + r + 0.05f}, kTrBlack, Material::Plain);
        k.part({x0, 0.22f, zFlap - 0.012f}, {x1, std::min(floorY - 0.05f, 2.0f * r + 0.1f), zFlap}, kTrRubber, Material::Plain);
    }
    // The rear underride guard (the "ICC bar"): two posts and a bar, red and white tape on it.
    const float zb = -half + 0.32f;
    for (float x : {-0.78f, 0.78f})
        k.part({x - 0.05f, 0.5f, zb - 0.05f}, {x + 0.05f, floorY - 0.02f, zb + 0.05f}, kTrBlack, Material::Plain);
    k.part({-1.2f, 0.42f, zb - 0.1f}, {1.2f, 0.58f, zb + 0.02f}, kTrBlack, Material::Plain);
    if (!far)
        for (int i = 0; i < 8; ++i) {
            const float x = -1.2f + 0.3f * float(i);
            k.part({x, 0.44f, zb - 0.104f}, {x + 0.3f, 0.56f, zb - 0.1f}, (i & 1) ? kTrTapeWhite : kTrTapeRed, Material::Plain);
        }
    // Mud flap hanger and the light bar across the back: stop/tail lamps, reversing lamps, plate light.
    k.part({-hw + 0.02f, floorY - 0.26f, -half + 0.02f}, {hw - 0.02f, floorY + 0.02f, -half + 0.18f}, kTrSteel, Material::Metal, 0.5f);
    for (float x : {-1.02f, -0.78f, 0.78f, 1.02f})
        k.part({x - 0.09f, floorY - 0.21f, -half - 0.005f}, {x + 0.09f, floorY - 0.05f, -half + 0.02f}, kTrLamp, Material::Lamp, 1.0f);
    for (float x : {-0.55f, 0.55f})
        k.part({x - 0.06f, floorY - 0.19f, -half - 0.005f}, {x + 0.06f, floorY - 0.07f, -half + 0.02f}, kTrLamp, Material::Lamp, 2.0f);
}

// Red-and-white reflective tape (DOT-C2) along a side, at height y, from z0 to z1, at x (outward sign sx).
void addTape(TrailerKit& k, float x, float sx, float y, float z0, float z1)
{
    int i = 0;
    for (float z = z0; z + 0.3f <= z1; z += 0.3f, ++i) {
        const float a = sx > 0 ? x : x - 0.004f, b = sx > 0 ? x + 0.004f : x;
        k.part({a, y, z}, {b, y + 0.05f, z + 0.3f}, (i & 1) ? kTrTapeWhite : kTrTapeRed, Material::Plain);
    }
}

redline::MeshData buildDryVan(const CarDesign& d, bool far, std::vector<glm::vec3>* hull)
{
    redline::MeshBuilder mb;
    TrailerKit k{mb};
    const float half = d.length * 0.5f, hw = d.width * 0.5f;
    const float floorY = d.couplingHeight - 0.02f, topY = 4.11f;
    const glm::vec3 paint{1.0f};
    // The box: sheet aluminium (painted), the roof, the front wall.
    k.part({-hw + 0.012f, floorY, -half + 0.06f}, {hw - 0.012f, topY - 0.03f, half - 0.01f}, paint, Material::Paint);
    // Top and bottom rails, the front corner posts, the rear frame.
    for (float sx : {-1.0f, 1.0f}) {
        const float x0 = sx > 0 ? hw - 0.03f : -hw, x1 = sx > 0 ? hw : -hw + 0.03f;
        k.part({x0, topY - 0.13f, -half}, {x1, topY, half}, kTrAlloy, Material::Metal, 0.3f);
        k.part({x0, floorY - 0.03f, -half}, {x1, floorY + 0.2f, half}, kTrAlloy, Material::Metal, 0.3f);
        k.part({x0 - sx * 0.02f, floorY, half - 0.08f}, {x1, topY, half + 0.005f}, kTrAlloy, Material::Metal, 0.3f);
        k.part({sx > 0 ? hw - 0.15f : -hw, floorY - 0.03f, -half}, {sx > 0 ? hw : -hw + 0.15f, topY, -half + 0.07f}, kTrSteel,
               Material::Metal, 0.5f);
        if (!far) {
            // Logistics posts down the sides every 2 ft, and the reflective tape along the bottom rail.
            for (float z = -half + 0.45f; z < half - 0.3f; z += 0.61f)
                k.part({sx > 0 ? hw - 0.005f : -hw - 0.01f, floorY + 0.2f, z - 0.025f},
                       {sx > 0 ? hw + 0.01f : -hw + 0.005f, topY - 0.13f, z + 0.025f}, kTrAlloy, Material::Metal, 0.35f);
            addTape(k, sx > 0 ? hw + 0.01f : -hw - 0.01f, sx, floorY + 0.06f, -half + 0.2f, half - 0.3f);
        }
    }
    k.part({-hw, topY - 0.15f, -half}, {hw, topY, -half + 0.08f}, kTrSteel, Material::Metal, 0.5f); // rear header
    k.part({-hw, topY - 0.11f, half - 0.06f}, {hw, topY, half + 0.005f}, kTrAlloy, Material::Metal, 0.3f); // front cap
    // The swing doors: the centre seam, lock rods, hinges.
    k.part({-0.012f, floorY + 0.05f, -half + 0.045f}, {0.012f, topY - 0.15f, -half + 0.062f}, kTrBlack, Material::Plain);
    if (!far) {
        for (float x : {-0.98f, -0.38f, 0.38f, 0.98f}) {
            k.part({x - 0.018f, floorY + 0.15f, -half + 0.03f}, {x + 0.018f, topY - 0.2f, -half + 0.06f}, kTrSteel, Material::Metal, 0.25f);
            k.part({x - 0.05f, floorY + 1.0f, -half + 0.025f}, {x + 0.05f, floorY + 1.08f, -half + 0.06f}, kTrSteel, Material::Metal, 0.3f);
        }
        for (float sx : {-1.0f, 1.0f})
            for (float y : {floorY + 0.35f, floorY + 1.1f, floorY + 1.85f, topY - 0.45f})
                k.part({sx * (hw - 0.2f) - 0.06f, y, -half + 0.02f}, {sx * (hw - 0.2f) + 0.06f, y + 0.12f, -half + 0.065f}, kTrBlack,
                       Material::Plain);
        // Tape on the doors' top corners and along the bottom.
        for (int i = 0; i < 8; ++i) {
            const float x = -hw + 0.18f + 0.28f * float(i);
            k.part({x, floorY + 0.08f, -half + 0.055f}, {x + 0.28f, floorY + 0.13f, -half + 0.06f}, (i & 1) ? kTrTapeWhite : kTrTapeRed,
                   Material::Plain);
        }
        // Floor cross-members underneath.
        for (float z = -half + 0.4f; z < d.fifthWheelZ - 1.3f; z += 0.6f)
            k.part({-hw + 0.06f, floorY - 0.12f, z - 0.035f}, {hw - 0.06f, floorY, z + 0.035f}, kTrBlack, Material::Plain);
    }
    // Clearance and marker lamps: amber at the front top corners and halfway, red at the back, three red
    // identification lamps across the top of the rear header.
    for (float sx : {-1.0f, 1.0f}) {
        const float xo = sx * (hw + 0.012f);
        k.part({std::min(xo, sx * hw), topY - 0.1f, half - 0.3f}, {std::max(xo, sx * hw), topY - 0.04f, half - 0.18f}, kTrLamp,
               Material::Lamp, 3.0f);
        k.part({std::min(xo, sx * hw), floorY + 0.08f, 0.0f}, {std::max(xo, sx * hw), floorY + 0.14f, 0.12f}, kTrLamp, Material::Lamp, 3.0f);
        k.part({std::min(xo, sx * hw), topY - 0.1f, -half + 0.1f}, {std::max(xo, sx * hw), topY - 0.04f, -half + 0.22f}, kTrLamp,
               Material::Lamp, 1.0f);
    }
    for (float x : {-0.25f, 0.0f, 0.25f})
        k.part({x - 0.05f, topY - 0.12f, -half - 0.01f}, {x + 0.05f, topY - 0.05f, -half + 0.01f}, kTrLamp, Material::Lamp, 1.0f);
    // Side skirts from the landing gear to the tandem (aero, most vans run them now).
    for (float sx : {-1.0f, 1.0f}) {
        const float x0 = sx > 0 ? hw - 0.1f : -hw + 0.08f;
        k.part({x0, 0.42f, d.physics.axleCenter + 1.35f}, {x0 + 0.02f, floorY - 0.1f, d.fifthWheelZ - 2.45f}, {0.75f, 0.76f, 0.77f},
               Material::Plain);
    }
    addRunningGear(k, d, floorY, far, false);
    if (hull) {
        for (float x : {-hw, hw})
            for (float z : {-half, half})
                for (float y : {floorY - 0.1f, topY})
                    hull->push_back({x, y, z});
    }
    return std::move(mb.data());
}

redline::MeshData buildTanker(const CarDesign& d, bool far, std::vector<glm::vec3>* hull)
{
    redline::MeshBuilder mb;
    TrailerKit k{mb};
    const float half = d.length * 0.5f, hw = d.width * 0.5f;
    const float floorY = d.couplingHeight - 0.02f;
    // The barrel: an oval aluminium shell (2.3 m by 1.84 m), domed heads at both ends.
    const float ra = 1.15f, rb = 0.92f, cy = 1.32f + rb;
    const float z0 = -half + 0.32f, z1 = half - 0.22f;
    const int seg = far ? 12 : 40;
    std::vector<redline::LoftRing> rings;
    auto ring = [&](float z, float s) { rings.push_back({{0.0f, cy, z}, ra * s, rb * s, kTrAlloy}); };
    ring(z0 - 0.26f, 0.25f);
    ring(z0 - 0.2f, 0.62f);
    ring(z0 - 0.1f, 0.88f);
    ring(z0 - 0.03f, 0.98f);
    ring(z0, 1.0f);
    ring(z1, 1.0f);
    ring(z1 + 0.03f, 0.98f);
    ring(z1 + 0.1f, 0.88f);
    ring(z1 + 0.2f, 0.62f);
    ring(z1 + 0.26f, 0.25f);
    {
        const size_t first = mb.vertexCount();
        mb.loft(rings, {1, 0, 0}, {0, 1, 0}, seg, Material::Metal);
        k.setU(first, 0.16f); // polished
    }
    if (!far) {
        // Girth rings (the shell's stiffeners) every 1.6 m.
        for (float z = z0 + 0.8f; z < z1 - 0.5f; z += 1.6f) {
            std::vector<redline::LoftRing> band{{{0.0f, cy, z}, ra * 1.012f, rb * 1.012f, kTrAlloy},
                                                {{0.0f, cy, z + 0.07f}, ra * 1.012f, rb * 1.012f, kTrAlloy}};
            const size_t first = mb.vertexCount();
            mb.loft(band, {1, 0, 0}, {0, 1, 0}, 32, Material::Metal, false, false);
            k.setU(first, 0.3f);
        }
    }
    // On top: four manhole covers, the catwalk, the rollover fence round it, the vapour line.
    const float top = cy + rb;
    for (int i = 0; i < 4; ++i) {
        const float z = z0 + 1.6f + float(i) * (z1 - z0 - 3.2f) / 3.0f;
        const size_t first = mb.vertexCount();
        mb.cylinder({0.0f, top - 0.04f, z}, 0.3f, 0.14f, kTrAlloy, Material::Metal, far ? 8 : 18);
        k.setU(first, 0.35f);
    }
    k.part({-0.32f, top + 0.08f, z0 + 0.6f}, {0.32f, top + 0.11f, z1 - 0.6f}, kTrSteel, Material::Metal, 0.6f);
    for (float x : {-0.5f, 0.5f}) {
        k.part({x - 0.025f, top + 0.28f, z0 + 0.6f}, {x + 0.025f, top + 0.33f, z1 - 0.6f}, kTrAlloy, Material::Metal, 0.3f);
        if (!far)
            for (float z = z0 + 0.6f; z <= z1 - 0.55f; z += 1.2f)
                k.part({x - 0.02f, top - 0.1f, z - 0.02f}, {x + 0.02f, top + 0.3f, z + 0.02f}, kTrAlloy, Material::Metal, 0.3f);
    }
    if (!far) {
        k.part({0.62f, top - 0.12f, z0 + 0.3f}, {0.72f, top - 0.02f, z1 - 0.3f}, kTrAlloy, Material::Metal, 0.3f); // vapour line
        // The ladder up the back.
        for (float x : {-0.22f, 0.22f})
            k.part({x - 0.02f, floorY + 0.1f, z0 - 0.42f}, {x + 0.02f, top + 0.3f, z0 - 0.38f}, kTrAlloy, Material::Metal, 0.3f);
        for (float y = floorY + 0.3f; y < top + 0.2f; y += 0.3f)
            k.part({-0.22f, y, z0 - 0.42f}, {0.22f, y + 0.03f, z0 - 0.39f}, kTrAlloy, Material::Metal, 0.3f);
        // Reflective tape along the barrel's sides, at its widest.
        addTape(k, hw - 0.14f, 1.0f, cy - 0.03f, z0 + 0.2f, z1 - 0.2f);
        addTape(k, -hw + 0.14f, -1.0f, cy - 0.03f, z0 + 0.2f, z1 - 0.2f);
        // The hazmat placards: a red diamond (1203: gasoline) each side and on the back.
        auto diamond = [&](const glm::vec3& c, const glm::vec3& right, const glm::vec3& up, const glm::vec3& out) {
            const float s = 0.19f;
            mb.quad(c + up * s * 1.1f + out * 0.003f, c - right * s * 1.1f + out * 0.003f, c - up * s * 1.1f + out * 0.003f,
                    c + right * s * 1.1f + out * 0.003f, kTrTapeWhite, Material::Plain);
            mb.quad(c + up * s + out * 0.006f, c - right * s + out * 0.006f, c - up * s + out * 0.006f, c + right * s + out * 0.006f,
                    {0.75f, 0.06f, 0.04f}, Material::Plain);
        };
        diamond({ra + 0.005f, cy - 0.35f, -1.0f}, {0, 0, 1}, {0, 1, 0}, {1, 0, 0});
        diamond({-ra - 0.005f, cy - 0.35f, -1.0f}, {0, 0, -1}, {0, 1, 0}, {-1, 0, 0});
        diamond({0.0f, 0.75f, -half + 0.2f}, {-1, 0, 0}, {0, 1, 0}, {0, 0, -1});
    }
    // The valve cabinet and its bottom-loading adapters on the curb side, behind the landing gear.
    const float vz = d.physics.axleCenter + 1.6f;
    k.part({-hw + 0.08f, 0.62f, vz}, {-0.45f, 1.32f, vz + 2.2f}, kTrAlloy, Material::Metal, 0.4f);
    if (!far)
        for (int i = 0; i < 4; ++i)
            k.part({-hw + 0.02f, 0.78f, vz + 0.3f + float(i) * 0.48f}, {-hw + 0.1f, 0.94f, vz + 0.46f + float(i) * 0.48f}, kTrBlack,
                   Material::Plain);
    // The cradle the barrel sits in over the tandem, and a frame at the nose for the coupler.
    k.part({-0.65f, floorY - 0.1f, d.physics.axleCenter - 1.3f}, {0.65f, 1.4f, d.physics.axleCenter + 1.3f}, kTrBlack, Material::Plain);
    k.part({-0.9f, floorY - 0.1f, d.fifthWheelZ - 1.25f}, {0.9f, 1.4f, half - 0.4f}, kTrBlack, Material::Plain);
    // Lamps: amber up front, red at the back.
    for (float sx : {-1.0f, 1.0f}) {
        k.part({sx * (ra - 0.05f) - 0.05f, cy + 0.4f, z1 + 0.05f}, {sx * (ra - 0.05f) + 0.05f, cy + 0.46f, z1 + 0.12f}, kTrLamp,
               Material::Lamp, 3.0f);
        k.part({sx * (ra - 0.05f) - 0.05f, cy + 0.4f, z0 - 0.12f}, {sx * (ra - 0.05f) + 0.05f, cy + 0.46f, z0 - 0.05f}, kTrLamp,
               Material::Lamp, 1.0f);
    }
    addRunningGear(k, d, floorY, far, true);
    if (hull) {
        for (int i = 0; i < 12; ++i) {
            const float a = 6.2831853f * float(i) / 12.0f;
            for (float z : {z0 - 0.2f, z1 + 0.2f})
                hull->push_back({std::cos(a) * ra, cy + std::sin(a) * rb, z});
        }
        for (float x : {-0.9f, 0.9f})
            hull->push_back({x, floorY - 0.1f, half - 0.4f});
    }
    return std::move(mb.data());
}

redline::MeshData buildFlatbed(const CarDesign& d, bool far, std::vector<glm::vec3>* hull)
{
    redline::MeshBuilder mb;
    TrailerKit k{mb};
    const float half = d.length * 0.5f, hw = d.width * 0.5f;
    const float floorY = d.couplingHeight - 0.02f, deck = 1.52f;
    const glm::vec3 boards{0.40f, 0.29f, 0.18f}, lumber{0.80f, 0.66f, 0.46f}, endGrain{0.66f, 0.50f, 0.32f},
        wrap{0.90f, 0.90f, 0.88f}, strap{0.95f, 0.72f, 0.05f}, dunnage{0.55f, 0.42f, 0.27f};
    // The deck: hardwood boards between aluminium side rails, crossmembers under, the main beams.
    k.part({-hw + 0.05f, deck - 0.06f, -half}, {hw - 0.05f, deck, half}, boards, Material::Plain);
    for (float sx : {-1.0f, 1.0f}) {
        const float x0 = sx > 0 ? hw - 0.06f : -hw, x1 = sx > 0 ? hw : -hw + 0.06f;
        k.part({x0, deck - 0.2f, -half}, {x1, deck + 0.005f, half}, kTrAlloy, Material::Metal, 0.3f);
        if (!far) {
            for (float z = -half + 0.3f; z < half - 0.2f; z += 0.61f) // stake pockets
                k.part({x0 + sx * 0.01f, deck - 0.18f, z - 0.03f}, {x1 + sx * 0.01f, deck - 0.04f, z + 0.03f}, kTrSteel, Material::Metal,
                       0.5f);
            addTape(k, sx > 0 ? hw + 0.01f : -hw - 0.01f, sx, deck - 0.15f, -half + 0.2f, half - 0.3f);
        }
    }
    if (!far) {
        for (float x = -hw + 0.25f; x < hw - 0.2f; x += 0.2f) // the gaps between the boards
            k.part({x - 0.005f, deck + 0.0005f, -half}, {x + 0.005f, deck + 0.0015f, half}, {0.16f, 0.12f, 0.08f}, Material::Plain);
        for (float z = -half + 0.35f; z < half - 0.2f; z += 0.6f)
            k.part({-hw + 0.08f, floorY + 0.02f, z - 0.03f}, {hw - 0.08f, deck - 0.06f, z + 0.03f}, kTrAlloy, Material::Metal, 0.45f);
    }
    for (float x : {-0.5f, 0.5f})
        k.part({x - 0.05f, floorY - 0.02f, -half + 0.1f}, {x + 0.05f, deck - 0.06f, half - 0.05f}, kTrAlloy, Material::Metal, 0.4f);
    // The load: lumber bundles two high and two wide, on dunnage, the top tier in its mill wrap,
    // two straps over each stack (winched under the rail).
    const float bw = 1.2f, bh = 0.62f, gap = 0.1f;
    const float loadFront = half - 0.5f, loadBack = -half + 0.6f;
    const int stacks = 3;
    const float stackLen = (loadFront - loadBack - 0.2f * float(stacks - 1)) / float(stacks);
    float loadTop = deck;
    for (int s = 0; s < stacks; ++s) {
        const float zb = loadBack + float(s) * (stackLen + 0.2f), zf = zb + stackLen;
        float y = deck;
        for (int tier = 0; tier < 2; ++tier) {
            for (float z : {zb + 0.4f, zf - 0.4f}) // dunnage under the tier
                k.part({-2.0f * bw * 0.5f, y, z - 0.05f}, {2.0f * bw * 0.5f, y + gap, z + 0.05f}, dunnage, Material::Plain);
            y += gap;
            for (float x0 : {-bw - 0.01f, 0.01f}) {
                const glm::vec3 c = tier == 1 ? wrap : lumber;
                k.part({x0, y, zb + 0.02f}, {x0 + bw, y + bh, zf - 0.02f}, c, Material::Plain);
                k.part({x0 + 0.01f, y + 0.01f, zb}, {x0 + bw - 0.01f, y + bh - 0.01f, zb + 0.02f}, endGrain, Material::Plain);
                k.part({x0 + 0.01f, y + 0.01f, zf - 0.02f}, {x0 + bw - 0.01f, y + bh - 0.01f, zf}, endGrain, Material::Plain);
                if (!far && tier == 0) // the boards' ends, in rows
                    for (float yy = y + 0.1f; yy < y + bh - 0.05f; yy += 0.1f)
                        for (float zz : {zb - 0.001f, zf - 0.019f})
                            k.part({x0 + 0.01f, yy - 0.004f, zz}, {x0 + bw - 0.01f, yy + 0.004f, zz + 0.021f}, {0.45f, 0.33f, 0.2f},
                                   Material::Plain);
            }
            y += bh;
        }
        loadTop = y;
        for (float z : {zb + stackLen * 0.25f, zf - stackLen * 0.25f}) {
            k.part({-bw - 0.02f, y, z - 0.025f}, {bw + 0.02f, y + 0.008f, z + 0.025f}, strap, Material::Plain);
            for (float sx : {-1.0f, 1.0f}) {
                const float x = sx * (bw + 0.02f);
                k.part({std::min(x, x + sx * 0.008f), deck - 0.18f, z - 0.025f}, {std::max(x, x + sx * 0.008f), y + 0.008f, z + 0.025f}, strap,
                       Material::Plain);
                k.part({sx > 0 ? bw - 0.04f : -bw - 0.06f, y - 0.08f, z - 0.06f}, {sx > 0 ? bw + 0.06f : -bw + 0.04f, y + 0.012f, z + 0.06f},
                       kTrBlack, Material::Plain); // corner protector
                if (!far)
                    k.part({sx * (hw - 0.12f) - 0.07f, deck - 0.36f, z - 0.08f}, {sx * (hw - 0.12f) + 0.07f, deck - 0.2f, z + 0.08f}, kTrSteel,
                           Material::Metal, 0.5f); // the winch
            }
        }
    }
    // Lamps along the rail and at the back.
    for (float sx : {-1.0f, 1.0f}) {
        const float xo = sx * (hw + 0.012f);
        k.part({std::min(xo, sx * hw), deck - 0.14f, half - 0.3f}, {std::max(xo, sx * hw), deck - 0.08f, half - 0.18f}, kTrLamp, Material::Lamp, 3.0f);
        k.part({std::min(xo, sx * hw), deck - 0.14f, 0.0f}, {std::max(xo, sx * hw), deck - 0.08f, 0.12f}, kTrLamp, Material::Lamp, 3.0f);
        k.part({std::min(xo, sx * hw), deck - 0.14f, -half + 0.1f}, {std::max(xo, sx * hw), deck - 0.08f, -half + 0.22f}, kTrLamp, Material::Lamp, 1.0f);
    }
    addRunningGear(k, d, floorY, far, false);
    if (hull) {
        for (float x : {-hw, hw})
            for (float z : {-half, half}) {
                hull->push_back({x, deck - 0.2f, z});
                hull->push_back({x * 0.93f, loadTop, z * 0.97f});
            }
    }
    return std::move(mb.data());
}


// A sleeper tractor behind (and beside) its cab: the frame rails and the deck plate the body's
// bed becomes, the fifth wheel, chrome stacks, saddle tanks, air cleaners, quarter fenders over the
// tandem, mud flaps, the cab's amber roof lamps and a chrome bumper.
void addTractorKit(redline::MeshBuilder& mb, const CarDesign& d, CarModelData& out, bool far)
{
    TrailerKit k{mb};
    const float half = d.length * 0.5f, hw = d.width * 0.5f;
    const glm::vec3 chrome{0.92f, 0.93f, 0.95f};
    const float cabBack = half - d.backlightBase;
    const float rearAxle = half - d.frontOverhang - d.wheelbase;
    const float fz = d.fifthWheelZ, plate = d.couplingHeight;
    const float r = d.wheelRadius;
    // Frame rails, end to end behind the cab, and the deck plate on them.
    for (float x : {-0.47f, 0.47f})
        k.part({x - 0.05f, 0.66f, -half + 0.02f}, {x + 0.05f, 0.98f, cabBack}, kTrBlack, Material::Plain);
    k.part({-0.62f, 0.98f, cabBack - 1.05f}, {0.62f, 1.02f, cabBack - 0.05f}, kTrSteel, Material::Metal, 0.55f); // deck plate (catwalk)
    // The fifth wheel: the plate on its rocker brackets, the throat ramps at the back.
    k.part({-0.56f, 0.98f, fz - 0.12f}, {0.56f, plate - 0.06f, fz + 0.12f}, kTrBlack, Material::Plain);
    k.part({-0.62f, plate - 0.06f, fz - 0.45f}, {0.62f, plate, fz + 0.55f}, {0.08f, 0.08f, 0.085f}, Material::Metal, 0.7f);
    for (float x : {-0.42f, 0.42f})
        k.part({x - 0.2f, plate - 0.09f, fz - 0.75f}, {x + 0.2f, plate - 0.04f, fz - 0.45f}, {0.08f, 0.08f, 0.085f}, Material::Metal, 0.7f);
    if (!far)
        k.part({-0.12f, plate - 0.01f, fz - 0.05f}, {0.12f, plate + 0.002f, fz + 0.05f}, {0.15f, 0.12f, 0.05f}, Material::Plain); // grease
    // Quarter fenders over each drive axle and mud flaps behind the last one.
    const float spread = d.tandemSpread;
    for (float sx : {-1.0f, 1.0f}) {
        const float x0 = sx > 0 ? 0.62f : -hw + 0.02f, x1 = sx > 0 ? hw - 0.02f : -0.62f;
        for (float az : {rearAxle + 0.5f * spread, rearAxle - 0.5f * spread})
            k.part({x0, 2.0f * r + 0.05f, az - 0.15f}, {x1, 2.0f * r + 0.09f, az + r + 0.05f}, kTrBlack, Material::Plain);
        const float zf = rearAxle - 0.5f * spread - r - 0.1f;
        k.part({x0, 0.25f, zf - 0.012f}, {x1, 2.0f * r + 0.08f, zf}, kTrRubber, Material::Plain);
        if (!far)
            k.part({x0, 0.25f, zf - 0.03f}, {x1, 0.33f, zf - 0.01f}, chrome, Material::Metal, 0.06f); // the flap's chrome weight
    }
    // Saddle tanks under the doors: polished aluminium drums with chrome straps.
    const float tankFront = half - d.frontOverhang - r - 0.35f, tankBack = cabBack + 0.25f;
    for (float sx : {-1.0f, 1.0f}) {
        const float x = sx * (hw - 0.34f);
        std::vector<redline::LoftRing> rings{{{x, 0.74f, tankBack}, 0.30f, 0.30f, kTrAlloy}, {{x, 0.74f, tankFront}, 0.30f, 0.30f, kTrAlloy}};
        const size_t first = mb.vertexCount();
        mb.loft(rings, {1, 0, 0}, {0, 1, 0}, far ? 10 : 28, Material::Metal);
        k.setU(first, 0.08f);
        if (!far)
            for (float z : {tankBack + 0.2f, tankFront - 0.2f}) {
                std::vector<redline::LoftRing> band{{{x, 0.74f, z}, 0.308f, 0.308f, chrome}, {{x, 0.74f, z + 0.05f}, 0.308f, 0.308f, chrome}};
                const size_t b0 = mb.vertexCount();
                mb.loft(band, {1, 0, 0}, {0, 1, 0}, 28, Material::Metal, false, false);
                k.setU(b0, 0.05f);
            }
        // Steps behind the tank, up to the cab door.
        k.part({sx > 0 ? hw - 0.45f : -hw + 0.05f, 0.42f, tankBack - 0.45f}, {sx > 0 ? hw - 0.05f : -hw + 0.45f, 0.47f, tankBack - 0.05f},
               kTrAlloy, Material::Metal, 0.3f);
        // Exhaust stacks behind the sleeper, with their heat shields, and the round air cleaners
        // beside the hood.
        {
            const size_t first2 = mb.vertexCount();
            mb.cylinder({sx * (hw - 0.12f), 1.05f, cabBack - 0.14f}, 0.09f, d.roofHeight + 0.45f - 1.05f, chrome, Material::Metal, far ? 8 : 16);
            mb.cylinder({sx * (hw - 0.12f), 2.0f, cabBack - 0.14f}, 0.105f, 0.9f, chrome, Material::Metal, far ? 8 : 16);
            mb.cylinder({sx * (hw - 0.02f), d.noseHeight - 0.15f, half - d.windshieldBase + 0.35f}, 0.21f, 0.7f, chrome, Material::Metal,
                        far ? 8 : 20);
            k.setU(first2, 0.06f);
        }
        if (!far) // the stack's black tip
            mb.cylinder({sx * (hw - 0.12f), d.roofHeight + 0.38f, cabBack - 0.14f}, 0.092f, 0.07f, kTrBlack, Material::Plain, 16);
    }
    // Air tanks and the battery box between the rails, the rear cross-member with its lamps.
    k.part({-0.4f, 0.55f, cabBack - 0.6f}, {0.4f, 0.8f, cabBack - 0.1f}, kTrBlack, Material::Plain);
    k.part({-0.62f, 0.66f, -half}, {0.62f, 0.96f, -half + 0.1f}, kTrBlack, Material::Plain);
    for (float x : {-0.5f, 0.5f})
        k.part({x - 0.08f, 0.74f, -half - 0.01f}, {x + 0.08f, 0.88f, -half + 0.005f}, kTrLamp, Material::Lamp, 1.0f);
    // Five amber cab lamps along the top of the windscreen, and a chrome bumper.
    const float roofZ = half - d.roofFront + 0.06f;
    for (int i = -2; i <= 2; ++i)
        k.part({float(i) * 0.2f - 0.05f, d.roofHeight - 0.62f, roofZ - 0.04f}, {float(i) * 0.2f + 0.05f, d.roofHeight - 0.56f, roofZ + 0.04f},
               kTrLamp, Material::Lamp, 3.0f);
    k.part({-hw + 0.02f, d.bumperFront, half - 0.08f}, {hw - 0.02f, d.bumperFront + 0.34f, half + 0.1f}, chrome, Material::Metal, 0.05f);
    if (!far) // air horns on the cab roof
        for (float x : {-0.35f, 0.35f})
            k.part({x - 0.05f, d.roofHeight - 0.6f + 0.06f, roofZ - 0.6f}, {x + 0.05f, d.roofHeight - 0.5f, roofZ - 0.05f}, chrome,
                   Material::Metal, 0.05f);
    (void)out;
}

// The bed of the lofted body behind a tractor's cab, lifted clear of the tandem: what's left is the
// deck plate's edge, sitting on the frame (the kit adds the frame, the fenders and the rest).
void liftTractorDeck(MeshData& m, const CarDesign& d)
{
    const float cabBack = d.length * 0.5f - d.backlightBase - 0.04f;
    for (Vertex& v : m.vertices)
        if (v.position.z < cabBack && v.position.y < 0.96f)
            v.position.y = 0.96f;
}

} // namespace

// A Blender-built or handed-over body (assets/cars/<slug>/): its light pack, where the full one is read from, its
// pieces, beacons and seats. buildCarModel and buildTrailerModel both use it.
// A handed-over pack with wear and dirt baked in (`wear 1` in its .parts, tools/cars/newset/wear.py).
static bool packWorn(const CarDesign& d)
{
    NewSetSpec spec;
    return d.piecePack && readNewSetSpec(d.slug, spec) && spec.worn;
}

static void loadPiecePackModel(const CarDesign& d, CarModelData& out, bool lazy)
{
    if (lazy ? lazyOneOffModel(d, out) : loadOneOffModel(d, out)) {
        if (!lazy) {
            splitTyre(out.wheel, d, out.wheelRim, out.tyreFlat);
            splitTyre(out.wheelFar, d, out.wheelRimFar, out.tyreFlatFar);
        }
        out.nearPack = oneOffPackPath(d.slug, true);
        out.hinges = d.hinges;
        if (d.piecePack) {
            NewSetSpec spec;
            if (readNewSetSpec(d.slug, spec)) {
                // (The rider's grips and feet come from the pieces: read them before the pieces move out.)
                if (d.astride)
                    out.astride = astrideFromPack(d, spec);
                out.parts = std::move(spec.parts);
                out.bakedGrime = spec.worn;
                for (size_t k = 0; k < out.parts.size(); ++k)
                    if (!d.seatOn.empty() && out.parts[k].name == d.seatOn)
                        out.seatPiece = int(k);
                out.workNames = spec.workNames;
                for (const std::string& w : out.workNames)
                    out.levers = out.levers || w.rfind("arm_", 0) == 0;
                out.leverNames = spec.leverNames;
                out.leverLow = spec.leverLow;
                out.leverHigh = spec.leverHigh;
                out.swingWraps = spec.swingWraps;
                for (const auto& t : spec.tips)
                    for (size_t k = 0; k < out.parts.size(); ++k)
                        if (out.parts[k].name == t.first)
                            out.toolTips.push_back({int(k), t.second});
                out.frontBrakes = spec.frontBrakes;
                out.rearBrakes = spec.rearBrakes;
                out.kneel = spec.kneel;
                if (spec.heavy) {
                    // A truck or trailer: its twin wheels are whole pieces, only a steer axle has a knuckle to draw.
                    out.heavy = true;
                    out.twinWheels = true;
                    out.frontBrakes = !spec.towed;
                    out.rearBrakes = false;
                }
                // A trike: its one front wheel stands for the physics pair.
                out.singleFront = spec.frontTrack < 0.1f;
                // A vehicle you walk about inside: its plan, and its lockers, drawers and doors inside handed over.
                if (std::shared_ptr<WalkInPlan> walk = readWalkInPlan(d.slug)) {
                    applyWalkInPlan(*walk, out.parts);
                    out.walk = walk;
                }
            }
            // Its work pieces' light meshes (lpN:<piece>) by the piece's index.
            for (auto& lp : out.lightPieces)
                for (size_t k = 0; k < out.parts.size(); ++k)
                    if (lp.part < 0 && out.parts[k].name == lp.name)
                        lp.part = int(k);
            // Its beacons (a police car's grille and rear-window lights): the game flashes them.
            out.beacons = spec.beacons;
            if (out.beacons.empty())
                for (const auto& [name, at] : spec.points)
                    if (name.rfind("light_beacon_", 0) == 0)
                        out.beacons.push_back({at - glm::vec3(0.035f), at + glm::vec3(0.035f), name.find("_red") != std::string::npos});
            if (!out.beacons.empty()) {
                // The wash on the street comes from the highest lamps (the roof bar, where there is one).
                glm::vec3 mid(0.0f);
                float half = 0.1f, top = -1.0f;
                for (const auto& b : out.beacons)
                    top = std::max(top, b.hi.y);
                int n = 0;
                for (const auto& b : out.beacons)
                    if (b.hi.y > top - 0.1f) {
                        mid += 0.5f * (b.lo + b.hi);
                        half = std::max(half, std::max(std::abs(b.lo.x), std::abs(b.hi.x)));
                        ++n;
                    }
                mid /= float(std::max(n, 1));
                out.hasLightBar = true;
                out.lightBar = mid;
                out.lightBarHalfWidth = half;
            }
            out.steerLockDegrees = d.physics.maxSteerDegrees;
            // Everyone who rides: the handed-over car's own seats.
            if (!spec.seats.empty()) {
                out.seats.clear();
                for (const char* k : {"seat_driver", "seat_front", "seat_passenger", "seat_rear_L", "seat_rear_R", "seat_rear_C"}) {
                    const auto it = spec.seats.find(k);
                    if (it != spec.seats.end())
                        out.seats.push_back(it->second);
                }
                out.driverSeat = out.seats.front();
            }
        }
    }
}

CarModelData buildTrailerModel(const CarDesign& d, bool lazyPacks)
{
    CarModelData out;
    out.trailer = true;
    out.tyre = "semi";
    out.cabinStrength = 1.3f;
    out.crumpleStrength = 1.3f;
    const float half = d.length * 0.5f, hw = d.width * 0.5f;
    std::vector<glm::vec3> hull;
    using Builder = redline::MeshData (*)(const CarDesign&, bool, std::vector<glm::vec3>*);
    const Builder build = d.livery == Livery::Tanker ? buildTanker : d.livery == Livery::Flatbed ? buildFlatbed : buildDryVan;
    out.body = build(d, false, nullptr);
    orientAll(out.body);
    out.bodyFar = build(d, true, &hull);
    orientAll(out.bodyFar);
    float top = 0.0f;
    for (const glm::vec3& p : hull)
        top = std::max(top, p.y);

    // The shape in numbers, for the crash structure: a plain box (no doors, hood or trunk to swing).
    CarShape& sh = out.shape;
    const float floorY = d.couplingHeight - 0.02f;
    for (int i = 0; i <= 8; ++i) {
        const float z = -half + d.length * float(i) / 8.0f;
        sh.sections.push_back({z, hw, floorY, top - 0.2f, top, 0.0f, hw});
    }
    const float tandemZ = d.physics.axleCenter;
    sh.frontAxleZ = tandemZ + 0.5f * d.wheelbase;
    sh.rearAxleZ = tandemZ - 0.5f * d.wheelbase;
    sh.hoodRearZ = half - 0.3f;
    sh.trunkLid = false;
    sh.tailgate = true;
    sh.trunkFrontZ = -half + 0.3f;
    sh.twoDoors = true;
    sh.doorFrontZ = sh.doorMiddleZ = sh.doorRearZ = 0.0f;
    sh.windshieldZ = half - 0.2f;
    sh.roofFrontZ = half - 0.1f;
    sh.roofBackZ = -half + 0.1f;
    sh.backlightZ = -half + 0.2f;

    out.wheel = buildWheel(d, false);
    out.wheelFar = buildWheel(d, true);
    splitTyre(out.wheel, d, out.wheelRim, out.tyreFlat);
    splitTyre(out.wheelFar, d, out.wheelRimFar, out.tyreFlatFar);
    out.caliper = buildCaliper(d);

    redline::physics::VehicleSettings& ps = out.physics;
    ps = d.physics;
    ps.hullPoints = hull;
    // The landing gear legs (a box of their own: in the hull they'd make a wedge under the nose
    // that runs into the tractor's deck). An uncoupled trailer stands on them.
    {
        const float gz = d.fifthWheelZ - 2.1f, y0 = 0.32f, y1 = floorY - 0.1f;
        ps.extraBoxes.push_back({{0.0f, 0.5f * (y0 + y1), gz}, {0.78f, 0.5f * (y1 - y0), 0.16f}});
        ps.landingGearReach = y0 + 0.04f; // wound down, the sand shoes press into the road a little
    }
    ps.trailer = true;
    ps.wheelbase = d.wheelbase;
    ps.axleCenter = tandemZ;
    ps.frontTrack = d.frontTrack;
    ps.rearTrack = d.rearTrack;
    ps.wheelRadius = d.wheelRadius;
    ps.wheelWidth = d.tyreWidth;
    ps.rimRadius = d.rimRadius + 0.012f;

    out.coupling = {0.0f, d.couplingHeight, d.fifthWheelZ};
    out.duals = d.duals;
    if (d.livery == Livery::Tanker) {
        out.tankFill = d.tankFill;
        out.tankLoad = d.cargoMass;
        out.tankWidth = 2.2f;
        out.tankCentre = {0.0f, 1.32f + 0.92f * d.tankFill, 0.0f}; // the liquid's middle
    }
    out.halfExtents = {hw, top * 0.5f, half};
    out.center = {0.0f, top * 0.5f, 0.0f};
    out.driverSeat = {0.0f, floorY, half};
    out.driverDoor = {hw + 0.55f, 0.0f, half - 1.0f};
    if (d.piecePack) {
        // vvslov's trailers (heavy.py): the handed-over body and its moving pieces; the box above stays its
        // collision hull, landing gear and crash shape. (No one sits in a trailer: keep its own "seat".)
        const glm::vec3 seat = out.driverSeat, door = out.driverDoor;
        loadPiecePackModel(d, out, d.heavyPack && lazyPacks);
        if (out.lazyPack)
            // (Its light copy comes in with the first trailer on the road; until then nothing of it is drawn.)
            for (redline::MeshData* m : {&out.body, &out.bodyMid, &out.bodyFar, &out.glass})
                *m = redline::MeshData{};
        out.driverSeat = seat;
        out.driverDoor = door;
        out.seats.clear();
        out.exhausts.clear();
    }
    return out;
}

CarModelData buildCarModel(const CarDesign& d, bool lazyPacks)
{
    // A hidden placeholder holding a catalogue number for a set still to land (NewSetCars addCityServiceVehicles):
    // never spawned or shown, so no meshes. (Built in full, the 73 of them were 14 M triangles of model 0 on
    // the graphics card: enough on a 16 GB Windows runner's software renderer to lose the device.)
    if (d.slug == "reserved") {
        // Its frame (shape, physics, seats) is model 0's, built once; only the meshes are dropped.
        static std::mutex lock;
        static std::unique_ptr<CarModelData> frame;
        std::lock_guard<std::mutex> held(lock);
        if (!frame) {
            CarDesign whole = d;
            whole.slug = "reserved-frame";
            frame = std::make_unique<CarModelData>(buildCarModel(whole, lazyPacks));
            for (redline::MeshData* m : {&frame->body, &frame->bodyFar, &frame->bodyMid, &frame->glass, &frame->wheel, &frame->wheelFar,
                                         &frame->caliper, &frame->wheelRear, &frame->wheelRearFar, &frame->caliperRear, &frame->wheelRim,
                                         &frame->wheelRimFar, &frame->tyreFlat, &frame->tyreFlatFar})
                *m = {};
            frame->lightPieces.clear();
        }
        return *frame;
    }
    if (trailerLivery(d.livery))
        return buildTrailerModel(d, lazyPacks);
    CarModelData out;
    // Tyres by body (curves from the handling file's tyre of that name, vehicles/Handling.h).
    // Ambulances and fire engines run highway-rated road tyres, not soft-shouldered truck ones.
    const bool emergencyTruck = d.livery == Livery::Ambulance || d.livery == Livery::FireEngine || d.livery == Livery::AnimalControl ||
                                d.livery == Livery::Coroner || d.livery == Livery::Mail || d.livery == Livery::IceCream ||
                                d.livery == Livery::NewsVan;
    out.tyre = d.mudTyres ? "mud"
               : d.style == BodyStyle::Muscle || d.style == BodyStyle::Coupe ? "performance"
               : (d.style == BodyStyle::SUV || d.style == BodyStyle::Pickup) && !emergencyTruck ? "truck"
                                                                                             : "street";
    // Body-on-frame trucks and SUVs: a stiffer cabin; small hatchbacks fold sooner up front.
    out.cabinStrength = d.style == BodyStyle::SUV || d.style == BodyStyle::Pickup ? 1.2f : 1.0f;
    out.crumpleStrength = d.style == BodyStyle::Hatchback ? 0.9f : d.style == BodyStyle::Pickup ? 1.15f : 1.0f;
    if (d.crumple > 0.0f)
        out.crumpleStrength = d.crumple;
    const BodyBuilder b(d);
    const BodyDresser dress(d, b);

    // Near: ~2 cm between stations, so seams and light edges are crisp.
    const int nearSeg[SegCount] = {6, 3, 6, 6, 10, 10};
    const int farSeg[SegCount] = {1, 1, 2, 2, 3, 3};
    uint32_t seed = 2166136261u;
    for (char ch : carSlug(d)) // (the id, not the shown name: a rename keeps its look)
        seed = (seed ^ uint32_t(uint8_t(ch))) * 16777619u;
    // A lazy model (a supercar, heavy truck or lazy light pack: CarPacks.h) draws only its pack, whose light copy comes
    // in when one is about to appear; the everyday body below would be thrown away unseen (see loadPiecePackModel's
    // caller). So its near body, cabin and wheels are never built: only what the frame needs (the far grid's physics
    // hull and crash shape, the exhaust tips, the kit's hull points and light bar).
    // (Only where its pack is here: without one, the everyday body is what is drawn.)
    const bool lazyModel = (d.oneOff || d.piecePack) && (d.exotic || d.heavyPack || d.lazyLight) && lazyPacks &&
                           redline::fileExists(oneOffPackPath(d.slug, false));
    if (lazyModel) {
        redline::MeshBuilder scratch;
        addExhausts(scratch, d, b, &out.exhausts);
        addEmergencyKit(scratch, d, out, false);
    } else {
        BodyDresser fine(d, b);
        fine.setFine(true);
        const BodyGrid g = b.build(std::max(120, int(d.length / 0.02f)), nearSeg, fine.gapStations());
        redline::MeshBuilder mb, glass;
        emitGrid(mb, g, fine, &glass);
        addMirrors(mb, d, b, dress, false);
        addExhausts(mb, d, b, &out.exhausts);
        addWipers(mb, d, b, dress);
        addFrontAndRear(mb, d, g, seed);
        addDoorHandles(mb, d, b, fine, g);
        if (d.livery == Livery::Ambulance || d.livery == Livery::AnimalControl || d.livery == Livery::Coroner ||
            d.livery == Livery::Mail || d.livery == Livery::IceCream || d.livery == Livery::NewsVan) {
            // The patient box's "windows" are painted panels: back into the body with them.
            MeshData& gm = glass.data();
            std::vector<uint32_t> keep;
            const float boxFrom = d.length * 0.5f - 2.75f;
            for (size_t i = 0; i + 2 < gm.indices.size(); i += 3) {
                const Vertex* v[3] = {&gm.vertices[gm.indices[i]], &gm.vertices[gm.indices[i + 1]], &gm.vertices[gm.indices[i + 2]]};
                if (v[0]->position.z < boxFrom && v[1]->position.z < boxFrom && v[2]->position.z < boxFrom) {
                    if (glm::dot(v[0]->normal, v[0]->position - glm::vec3(0.0f, d.roofHeight * 0.5f, v[0]->position.z)) > 0.0f) {
                        const auto base = uint32_t(mb.vertexCount());
                        for (const Vertex* vv : v)
                            mb.vertex(*vv);
                        mb.addTriangle(base, base + 1, base + 2);
                    }
                } else {
                    keep.insert(keep.end(), {gm.indices[i], gm.indices[i + 1], gm.indices[i + 2]});
                }
            }
            gm.indices = keep;
        }
        paintLivery(mb.data(), d);
        const size_t cabinFrom = mb.data().vertices.size();
        addInterior(mb, d, b, fine, seed);
        // The cabin's plain surfaces: uv.y = -1 keeps the shaders' road mud off them.
        for (size_t i = cabinFrom; i < mb.data().vertices.size(); ++i)
            if (int(mb.data().vertices[i].material + 0.5f) == int(redline::Material::Plain))
                mb.data().vertices[i].uv.y = -1.0f;
        if (d.livery == Livery::SemiTractor)
            liftTractorDeck(mb.data(), d);
        addEmergencyKit(mb, d, out, false);
        out.body = std::move(mb.data());
        orientAll(out.body);
        out.glass = std::move(glass.data());
        orientAll(out.glass);
    }
    {
        const BodyGrid g = b.build(48, farSeg);
        redline::MeshBuilder mb;
        emitGrid(mb, g, dress);
        addMirrors(mb, d, b, dress, true);
        paintLivery(mb.data(), d);
        if (d.livery == Livery::SemiTractor)
            liftTractorDeck(mb.data(), d);
        addEmergencyKit(mb, d, out, true);
        out.bodyFar = std::move(mb.data());
        orientAll(out.bodyFar);
        // The physics hull wraps the simple body (wheel arches and all).
        for (int i = 0; i < g.stations; i += 2)
            for (int j = 0; j < g.ring; ++j)
                out.physics.hullPoints.push_back(g.pos[size_t(i * g.ring + j)]);
        if (d.livery == Livery::SemiTractor)
            for (glm::vec3& p : out.physics.hullPoints)
                if (p.z < d.length * 0.5f - d.backlightBase - 0.04f)
                    p.y = std::max(p.y, 0.96f);
    }
    {
        // The shape in numbers, for the crash structure.
        CarShape& sh = out.shape;
        const BodyGrid g = b.build(40, farSeg);
        for (const Station& st : g.st)
            sh.sections.push_back({st.z, st.halfWidth, st.bottom, st.belt, st.top, st.cabin, st.roofHalf});
        sh.frontAxleZ = b.frontAxleZ();
        sh.rearAxleZ = b.rearAxleZ();
        sh.hoodRearZ = d.hoodRear != 0.0f ? d.hoodRear : b.zOf(dress.tWB() + 0.03f);
        sh.trunkLid = dress.trunkLid();
        sh.tailgate = !sh.trunkLid;
        sh.bed = d.bed;
        sh.trunkFrontZ = sh.trunkLid ? b.zOf(dress.tBB() - 0.025f) : b.zOf(dress.tRB());
        if (d.bed)
            sh.trunkFrontZ = b.zOf(dress.tBB());
        sh.twoDoors = d.twoDoors;
        sh.doorFrontZ = b.zOf(dress.seamFront());
        sh.doorMiddleZ = b.zOf(dress.seamMiddle());
        sh.doorRearZ = d.twoDoors ? sh.doorMiddleZ : b.zOf(dress.seamRear());
        sh.windshieldZ = b.zOf(dress.tWB());
        sh.roofFrontZ = b.zOf(dress.tRF());
        sh.roofBackZ = b.zOf(dress.tRB());
        sh.backlightZ = b.zOf(dress.tBB());
    }
    if (!lazyModel) {
        out.wheel = buildWheel(d, false);
        out.wheelFar = buildWheel(d, true);
        splitTyre(out.wheel, d, out.wheelRim, out.tyreFlat);
        splitTyre(out.wheelFar, d, out.wheelRimFar, out.tyreFlatFar);
        out.caliper = buildCaliper(d);
    }

    // Physics: the design's engine and handling, with wheels where the body puts them.
    redline::physics::VehicleSettings& ps = out.physics;
    const auto hull = std::move(ps.hullPoints);
    ps = d.physics;
    ps.hullPoints = hull;
    ps.wheelbase = d.wheelbase;
    ps.axleCenter = 0.5f * (b.frontAxleZ() + b.rearAxleZ());
    ps.frontTrack = d.frontTrack;
    ps.rearTrack = d.rearTrack;
    ps.wheelRadius = d.wheelRadius;
    ps.wheelWidth = d.tyreWidth;
    ps.rearWheelRadius = d.rearWheelRadius;
    ps.rearWheelWidth = d.rearTyreWidth;
    ps.rimRadius = d.rimRadius + 0.012f; // the lip stands just proud of the rim's nominal size

    if (d.drawbar) {
        out.drawbar = true;
        out.coupling = {0.0f, d.couplingHeight, d.fifthWheelZ};
        if (d.rearPinZ != 0.0f)
            out.rearPin = {0.0f, d.rearPinHeight, d.rearPinZ};
        out.train = d.train;
    }
    if (d.hitch) {
        out.hitch = d.hitch;
        out.coupling = {0.0f, d.couplingHeight, d.fifthWheelZ};
    }
    out.singleAxle = d.singleAxle;
    out.wheelsHidden = d.wheelsHidden;
    if (d.livery == Livery::SemiTractor) {
        out.tyre = "semi";
        out.tractor = true;
        out.coupling = {0.0f, d.couplingHeight, d.fifthWheelZ};
        out.tandemSpread = d.tandemSpread;
        out.duals = d.duals;
    }
    out.halfExtents = {d.width * 0.5f, d.roofHeight * 0.5f, d.length * 0.5f};
    out.center = {0.0f, d.roofHeight * 0.5f, 0.0f};
    const float seatZ = b.zOf(dress.tWB()) - 0.75f;
    // A big rig's driver sits high: the cab floor is up over the engine (H-point ~1.75 m).
    const float seatY = seatHipY(d);
    const float seatX = 0.37f; // (the interior's seats: CarModels interior)
    out.driverSeat = {seatX, seatY, seatZ - 0.06f}; // hips a hand's width in front of the seat back's crease
    out.driverDoor = {d.width * 0.5f + 0.55f, 0.0f, seatZ + 0.15f};
    out.scissorDoors = d.scissorDoors;
    out.seats = {out.driverSeat, {-seatX, seatY, seatZ - 0.06f}};
    // The back seat: behind the front ones, a touch higher (stadium seating), where there is one.
    // (Where the cabin's back row is: CarModels' interior, the same test.)
    const bool backSeat = seatZ - 0.88f - 0.25f > b.zOf(dress.tBB()) && !(d.style == BodyStyle::Pickup && d.twoDoors) && d.roofHeight >= kBackSeatRoof &&
                          d.livery == Livery::None;
    if (backSeat)
        for (float x : {0.38f, -0.38f})
            out.seats.push_back({x, seatY, seatZ - 0.88f - 0.06f});
    if (d.driverHips.y > 0.0f) {
        out.driverSeat = d.driverHips;
        out.seats = {d.driverHips, d.driverHips * glm::vec3(-1, 1, 1)};
        out.driverDoor.z = d.driverHips.z + 0.15f;
        out.exhausts.clear();
        if (d.rearHips.y > 0.0f)
            out.seats.insert(out.seats.end(), {d.rearHips, d.rearHips * glm::vec3(-1, 1, 1)});
        if (d.tailpipe.y > 0.0f)
            out.exhausts.push_back(d.tailpipe);
    }
    out.paintedWheels = d.steelWheels;
    // A Blender-built body (assets/cars/<slug>/), where the model has one: same lines, axles and seats.
    if (d.oneOff || d.piecePack) {
        // The supercars and heavy trucks (rare, or only where they work) read their light copy only when one is
        // about to appear (CarPacks.h).
        loadPiecePackModel(d, out, (d.exotic || d.heavyPack || d.lazyLight) && lazyPacks);
        if (out.lazyPack)
            // (Its light copy comes in with the first one about to appear: until then nothing of it is drawn, so
            // the everyday body built above for its frame goes, as CarPacks lets a resident one go. Kept, the 64
            // lazy models' stand-in bodies took about 0.7 GB of memory and as much on the software renderer.)
            for (redline::MeshData* m : {&out.body, &out.glass, &out.bodyMid, &out.bodyFar, &out.wheel, &out.wheelFar, &out.wheelRear,
                                         &out.wheelRearFar, &out.wheelRim, &out.wheelRimFar, &out.tyreFlat, &out.tyreFlatFar,
                                         &out.caliper, &out.caliperRear})
                *m = redline::MeshData{};
    } else if (d.livery == Livery::None) {
        loadCarPack(carSlug(d), out);
    }
    if (d.duty != Livery::None && d.beacon != glm::vec3(0.0f)) { // (1926's squad car had a bell, no lamp)
        out.hasLightBar = out.beacon = true;
        out.lightBar = d.beacon;
    }
    if (out.walk) {
        for (redline::MeshData* m : {&out.body, &out.bodyMid})
            tonePaleCabin(*m, out.shape);
        for (auto& lp : out.lightPieces)
            tonePaleCabin(lp.mesh, out.shape);
    }
    for (redline::MeshData* m : {&out.body, &out.bodyMid, &out.bodyFar}) {
        addGrime(*m, out.shape, d.wheelRadius, out.bakedGrime || packWorn(d));
        markLampSides(*m);
    }
    return out;
}

bool loadCarPackMeshes(const CarDesign& d, const CarShape& shape, CarModelData& out)
{
    if (!loadOneOffModel(d, out))
        return false;
    splitTyre(out.wheel, d, out.wheelRim, out.tyreFlat);
    splitTyre(out.wheelFar, d, out.wheelRimFar, out.tyreFlatFar);
    if (out.walk) {
        for (redline::MeshData* m : {&out.body, &out.bodyMid})
            tonePaleCabin(*m, shape);
        for (auto& lp : out.lightPieces)
            tonePaleCabin(lp.mesh, shape);
    }
    if (trailerLivery(d.livery))
        return true; // (a trailer's body takes no road grime: buildTrailerModel)
    for (redline::MeshData* m : {&out.body, &out.bodyMid, &out.bodyFar}) {
        addGrime(*m, shape, d.wheelRadius, packWorn(d));
        markLampSides(*m);
    }
    return true;
}

void tonePaleCabin(redline::MeshData& m, const CarShape& shape)
{
    // A room you walk about in (an RV, a coach, vehicles/WalkIn.h): its walls and ceiling are a fixed coat of white
    // body paint, its floor and upholstery near white too, and lit through big windows under the paint's clear coat
    // they burned out to plain white with no shading at all (the 12-31 Meridienne still). The paint facing in (side
    // walls facing the middle, ceilings facing down) becomes a plain finish, and every pale plain surface is held
    // under kPale, its hue kept: a painted wall is never quite white, and the light has room to shade it. The
    // outside paint (tinted or fixed), glass and lamps keep theirs.
    (void)shape;
    constexpr float kPale = 0.66f;
    float y0 = 1e9f, y1 = -1e9f;
    for (const redline::Vertex& v : m.vertices) {
        y0 = std::min(y0, v.position.y + m.origin.y);
        y1 = std::max(y1, v.position.y + m.origin.y);
    }
    const float midY = 0.5f * (y0 + y1);
    for (redline::Vertex& v : m.vertices) {
        const int mat = int(v.material + 0.5f);
        if (mat == int(redline::Material::Glass) || mat == int(redline::Material::CarGlass) || mat == int(redline::Material::Emissive))
            continue;
        if (mat == int(redline::Material::Paint)) {
            const glm::vec3 p = v.position + m.origin;
            const bool fixedCoat = v.uv.x <= -0.5f; // (-1 - flake: its own colour, not the car's)
            const bool facingIn = (std::abs(p.x) > 0.3f && v.normal.x * p.x < -0.5f * std::abs(p.x)) || (p.y > midY && v.normal.y < -0.5f);
            if (!fixedCoat || !facingIn)
                continue;
            v.material = float(int(redline::Material::Plain));
            v.uv = glm::vec2(0.0f, -1.0f); // (inside: no road grime)
        }
        const float top = std::max({v.color.r, v.color.g, v.color.b});
        if (top > kPale)
            v.color *= kPale / top;
    }
}

void addGrime(redline::MeshData& m, const CarShape& sh, float wheelRadius, bool keepBaked)
{
    // Where road grime collects on the paint (the shader scales it by how dirty the car is):
    // thick along the sills and the bottom of the doors and bumpers, sprayed up behind each
    // wheel and round its arch, settled in the creases (a Blender-built body's paint carries
    // its baked shadowing in its colour), a light film of dust everywhere else.
    for (redline::Vertex& v : m.vertices) {
        if (int(v.material + 0.5f) != int(redline::Material::Paint))
            continue;
        const glm::vec3 p = v.position + m.origin;
        const float low = glm::clamp(1.0f - (p.y - 0.12f) / 0.45f, 0.0f, 1.0f);
        float arch = 0.0f;
        for (float az : {sh.frontAxleZ, sh.rearAxleZ}) {
            const float d = glm::length(glm::vec2(p.y - wheelRadius, p.z - az));
            const float behind = p.z < az ? 1.25f : 0.8f; // thrown back off the tread
            arch = std::max(arch, glm::clamp(1.0f - (d - wheelRadius) / 0.4f, 0.0f, 1.0f) * behind);
        }
        const float lum = std::max(v.color.r, std::max(v.color.g, v.color.b));
        const float crease = glm::clamp((0.5f - lum) / 0.35f, 0.0f, 1.0f);
        const float baked = keepBaked && v.uv.y > 0.0f ? v.uv.y : 0.0f; // a worn machine's own mask (the tools, low down)
        v.uv.y = glm::clamp(std::max(0.12f + std::max(low * low * 0.95f, arch * 0.8f) + crease * 0.45f, baked), 0.0f, 1.0f);
    }
}

// --- Blender-built cars (tools/cars/build_car.py) ---

int findCarModel(const std::string& makeAndModel)
{
    const auto& list = carCatalogue();
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].make + " " + list[i].model == makeAndModel)
            return int(i);
    return -1;
}

std::string carSlug(const CarDesign& d)
{
    if (!d.slug.empty())
        return d.slug;
    std::string out;
    for (char ch : d.make + " " + d.model) {
        const auto c = static_cast<unsigned char>(ch);
        if (std::isalnum(c))
            out += char(std::tolower(c));
        else if (ch == ' ' || ch == '-')
            if (!out.empty() && out.back() != '-')
                out += '-';
    }
    while (!out.empty() && out.back() == '-')
        out.pop_back();
    return out;
}

std::string carDesignJson(const CarDesign& d)
{
    const BodyBuilder b(d);
    const BodyDresser dress(d, b);
    std::ostringstream o;
    o.setf(std::ios::fixed);
    o.precision(4);
    auto v3 = [&](const glm::vec3& v) { o << "[" << v.x << ", " << v.y << ", " << v.z << "]"; };
    static const char* kStyles[] = {"sedan", "hatchback", "muscle", "suv", "pickup", "coupe"};
    o << "{\n  \"slug\": \"" << carSlug(d) << "\",\n  \"make\": \"" << d.make << "\",\n  \"model\": \"" << d.model << "\",\n";
    o << "  \"style\": \"" << kStyles[int(d.style)] << "\",\n";
    o << "  \"twoDoors\": " << (d.twoDoors ? "true" : "false") << ", \"bed\": " << (d.bed ? "true" : "false")
      << ", \"grille\": " << (d.grille ? "true" : "false") << ", \"chromeTrim\": " << (d.chromeTrim ? "true" : "false")
      << ", \"blackCladding\": " << (d.blackCladding ? "true" : "false") << ", \"trunkLid\": " << (dress.trunkLid() ? "true" : "false")
      << ", \"electric\": " << (d.sound == EngineSound::Electric ? "true" : "false") << ",\n";
    o << "  \"length\": " << d.length << ", \"width\": " << d.width << ", \"wheelbase\": " << d.wheelbase << ",\n";
    o << "  \"frontAxleZ\": " << b.frontAxleZ() << ", \"rearAxleZ\": " << b.rearAxleZ() << ", \"archRadius\": " << b.archRadius() << ",\n";
    o << "  \"wheelRadius\": " << d.wheelRadius << ", \"tyreWidth\": " << d.tyreWidth << ", \"frontTrack\": " << d.frontTrack
      << ", \"rearTrack\": " << d.rearTrack << ",\n";
    // How far the wheels move (tools/cars/check_wheels.py sweeps them through it).
    o << "  \"suspensionTravel\": " << d.physics.suspensionTravel << ", \"frontSpringHz\": " << d.physics.frontSpringHz
      << ", \"rearSpringHz\": " << d.physics.rearSpringHz << ", \"maxSteerDegrees\": " << d.physics.maxSteerDegrees << ",\n";
    if (d.rearWheelRadius > 0.0f)
        o << "  \"rearWheelRadius\": " << d.rearWheelRadius << ", \"rearTyreWidth\": "
          << (d.rearTyreWidth > 0.0f ? d.rearTyreWidth : d.tyreWidth) << ",\n";
    o << "  \"clearance\": " << d.clearance << ", \"bumperFront\": " << d.bumperFront << ", \"bumperRear\": " << d.bumperRear
      << ", \"beltFront\": " << d.beltFront << ", \"beltRear\": " << d.beltRear << ",\n";
    o << "  \"noseHeight\": " << d.noseHeight << ", \"cowlHeight\": " << d.cowlHeight << ", \"deckHeight\": " << d.deckHeight
      << ", \"tailHeight\": " << d.tailHeight << ", \"roofHeight\": " << d.roofHeight << ",\n";
    o << "  \"tumblehome\": " << d.tumblehome << ", \"planRoundness\": " << d.planRoundness << ", \"noseRake\": " << d.noseRake
      << ", \"tailRake\": " << d.tailRake << ", \"spokes\": " << d.spokes << ",\n";
    // Lines along the car (z, car frame).
    o << "  \"windshieldZ\": " << b.zOf(dress.tWB()) << ", \"roofFrontZ\": " << b.zOf(dress.tRF()) << ", \"roofBackZ\": "
      << b.zOf(dress.tRB()) << ", \"backlightZ\": " << b.zOf(dress.tBB()) << ",\n";
    o << "  \"doorFrontZ\": " << b.zOf(dress.seamFront()) << ", \"doorMiddleZ\": " << b.zOf(dress.seamMiddle())
      << ", \"doorRearZ\": " << (d.twoDoors ? b.zOf(dress.seamMiddle()) : b.zOf(dress.seamRear()))
      << ", \"hoodRearZ\": " << b.zOf(dress.tWB() + 0.03f) << ", \"trunkFrontZ\": "
      << (dress.trunkLid() ? b.zOf(dress.tBB() - 0.025f) : b.zOf(dress.tBB())) << ",\n";
    // Seats and the wheel (CarModels interior / buildCarModel).
    const float seatZ = b.zOf(dress.tWB()) - 0.75f;
    const float hipY = seatHipY(d);
    const bool rearRow = seatZ - 0.88f - 0.25f > b.zOf(dress.tBB()) && !(d.style == BodyStyle::Pickup && d.twoDoors) && d.roofHeight >= kBackSeatRoof;
    o << "  \"seatZ\": " << seatZ << ", \"hipY\": " << hipY << ", \"rearRow\": " << (rearRow ? "true" : "false") << ",\n";
    o << "  \"steeringWheel\": ";
    v3({0.37f, hipY + 0.36f, seatZ + 0.44f});
    o << ",\n";
    // The body's outline from tail to nose (what the crash structure is built from), finely.
    const int farSeg[SegCount] = {1, 1, 2, 2, 3, 3};
    std::vector<float> ends; // the nose and tail turn fast: sample them finely
    for (int k = 1; k < 120; ++k) {
        const float e = 0.05f * std::pow(float(k) / 120.0f, 1.5f);
        ends.push_back(e);
        ends.push_back(1.0f - e);
    }
    const BodyGrid g = b.build(241, farSeg, ends);
    o << "  \"sections\": [\n";
    for (size_t i = 0; i < g.st.size(); ++i) {
        const Station& st = g.st[i];
        o << "    [" << st.z << ", " << st.halfWidth << ", " << st.bottom << ", " << st.belt << ", " << st.top << ", "
          << st.cabin << ", " << st.roofHalf << "]" << (i + 1 < g.st.size() ? ",\n" : "\n");
    }
    o << "  ]\n}\n";
    return o.str();
}

bool loadCarPack(const std::string& slug, CarModelData& out)
{
    // The shared mesh pack reader (MeshPack.h): RLCARPK2 for cars. A pack out of Redline-Vehicles first (the rebuilt
    // time car, vvslov's Hourglass); a handed-over car's light pack there is the piece packs' kind (RLCARPK3, read by
    // NewSetCars), so then the one in assets/cars.
    MeshData body, glass, mid, far;
    for (const std::string& path : {vehicleAssetPath(slug + "/" + slug + ".carpack"), redline::assetPath("cars/" + slug + "/" + slug + ".carpack")}) {
        char magic[8] = {};
        if (!std::ifstream(path, std::ios::binary).read(magic, 8) || std::memcmp(magic, "RLCARPK2", 8) != 0)
            continue;
        body = glass = mid = far = MeshData();
        for (auto& [name, m] : meshpack::readMeshPack(path, "RLCARPK2"))
            (name == "body" ? body : name == "glass" ? glass : name == "mid" ? mid : name == "far" ? far : m) = std::move(m);
        if (!body.empty() && !far.empty())
            break;
    }
    if (body.empty() || far.empty())
        return false;
    out.body = std::move(body);
    out.glass = std::move(glass);
    out.bodyMid = std::move(mid);
    out.bodyFar = std::move(far);
    out.modelled = true;
    return true;
}

// A lamp face lit white (a headlamp or a white LED), not an amber or blue one (a beacon, a marker).
static bool whiteLamp(const glm::vec3& c)
{
    const float hi = std::max(c.r, std::max(c.g, c.b)), lo = std::min(c.r, std::min(c.g, c.b));
    return hi > 0.2f && lo > 0.75f * hi;
}

CarLampSpots findLampSpots(const redline::MeshData& body, const glm::vec3& center)
{
    CarLampSpots out;
    // kind 0 headlamp (and 5, one that's the running light too), 1 tail (and 7, a thin LED tail strip), 2 reversing; +0.25 on the right side (markLampSides).
    auto kindOf = [](float u) {
        const float k = std::floor(u + 1e-4f);
        return k >= 7.0f && k < 8.0f ? 1 : k >= 5.0f && k < 6.0f ? 0 : int(k); // (5: a headlamp that's the running light too)
    };
    struct Side { glm::vec3 sum{0.0f}; float n = 0.0f; float end = 0.0f; bool any = false; };
    // Only a lamp at its own end of the car counts: a headlamp in the front 45% of the body's length, a tail or
    // reversing lamp in the rear 45%, over 20 cm up (a handed-over car's cabin bulbs and dash lamps share the kinds).
    float zLo = 1e9f, zHi = -1e9f;
    for (const redline::Vertex& v : body.vertices) {
        zLo = std::min(zLo, v.position.z + body.origin.z);
        zHi = std::max(zHi, v.position.z + body.origin.z);
    }
    const float endReach = 0.45f * (zHi - zLo);
    for (int which = 0; which < 3; ++which) {
        const bool front = which == 0;
        // The lamp's face nearest its end of the car (a fog lamp or a work light further in doesn't count): the
        // lens's middle across and up, at its outermost point along.
        Side side[2];
        for (int pass = 0; pass < 2; ++pass)
            for (const redline::Vertex& v : body.vertices) {
                if (int(v.material + 0.5f) != int(redline::Material::Lamp) || kindOf(v.uv.x) != which)
                    continue;
                if (which == 0 && std::floor(v.uv.x + 1e-4f) >= 5.0f && !whiteLamp(v.color))
                    continue; // (an amber or blue LED: a beacon, not a headlamp)
                const glm::vec3 p = v.position + body.origin;
                if ((front ? p.z < zHi - endReach : p.z > zLo + endReach) || p.y < 0.2f)
                    continue;
                Side& s = side[p.x >= center.x ? 0 : 1];
                if (pass == 0) {
                    s.end = !s.any ? p.z : front ? std::max(s.end, p.z) : std::min(s.end, p.z);
                    s.any = true;
                } else if (std::abs(p.z - s.end) < 0.35f) {
                    s.sum += p;
                    s.n += 1.0f;
                }
            }
        int& count = which == 0 ? out.heads : which == 1 ? out.tails : out.reverses;
        glm::vec3* at = which == 0 ? out.head : which == 1 ? out.tail : out.reverse;
        for (int k = 0; k < 2; ++k)
            if (side[k].n >= 3.0f) {
                glm::vec3 p = side[k].sum / side[k].n;
                p.z = side[k].end;
                at[count++] = p;
            }
        if (count == 1 && std::abs(at[0].x - center.x) > 0.15f) {
            // One side's lamp only (the other side's faces weren't marked as a lamp): a car's lamps are a pair, so
            // its twin across the middle. (A lamp on the middle line is a motorbike's, a searchlight's: one.)
            glm::vec3 twin = at[0];
            twin.x = 2.0f * center.x - twin.x;
            at[count++] = twin;
            if (at[0].x < at[1].x)
                std::swap(at[0], at[1]); // (left, +X, first)
        }
    }
    return out;
}

std::vector<LampBeam> findLampBeams(const CarModelData& md, size_t most)
{
    // The headlamp faces' points, of the body and of the pieces drawn with it, in the car frame.
    struct P { glm::vec3 at, n, c; int k; };
    std::vector<P> pts;
    auto take = [&](const redline::MeshData& m) {
        for (const redline::Vertex& v : m.vertices) {
            if (int(v.material + 0.5f) != int(redline::Material::Lamp))
                continue;
            const float k = std::floor(v.uv.x + 1e-4f);
            if (k == 0.0f || (k >= 5.0f && k < 6.0f && whiteLamp(v.color))) // (an amber or blue LED is a beacon)
                pts.push_back({v.position + m.origin, v.normal, v.color, int(k)});
        }
    };
    take(!md.body.empty() ? md.body : md.bodyFar);
    for (const auto& lp : md.lightPieces)
        if (lp.level == 1)
            take(lp.mesh);
    // Grouped lamp by lamp: points within a cell (12 cm) of each other, flooded.
    const float cell = 0.12f;
    auto key = [&](const glm::vec3& p) {
        const glm::ivec3 c = glm::ivec3(glm::floor(p / cell));
        return (int64_t(c.x + 100000) << 40) ^ (int64_t(c.y + 100000) << 20) ^ int64_t(c.z + 100000);
    };
    std::unordered_map<int64_t, std::vector<int>> cells;
    for (size_t i = 0; i < pts.size(); ++i)
        cells[key(pts[i].at)].push_back(int(i));
    std::vector<int> group(pts.size(), -1);
    std::vector<LampBeam> beams;
    std::vector<glm::vec3> sums, lows, highs;
    for (size_t i = 0; i < pts.size(); ++i) {
        if (group[i] >= 0)
            continue;
        const int g = int(beams.size());
        beams.push_back({});
        sums.push_back(glm::vec3(0.0f));
        lows.push_back(glm::vec3(1e9f));
        highs.push_back(glm::vec3(-1e9f));
        std::vector<int> todo{int(i)};
        group[i] = g;
        while (!todo.empty()) {
            const int j = todo.back();
            todo.pop_back();
            beams[size_t(g)].at += pts[size_t(j)].at;
            sums[size_t(g)] += pts[size_t(j)].n;
            lows[size_t(g)] = glm::min(lows[size_t(g)], pts[size_t(j)].at);
            highs[size_t(g)] = glm::max(highs[size_t(g)], pts[size_t(j)].at);
            beams[size_t(g)].size += 1.0f;
            beams[size_t(g)].kind = pts[size_t(j)].k;
            beams[size_t(g)].color = pts[size_t(j)].c;
            const glm::ivec3 c = glm::ivec3(glm::floor(pts[size_t(j)].at / cell));
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dz = -1; dz <= 1; ++dz) {
                        const auto it = cells.find(key((glm::vec3(c + glm::ivec3(dx, dy, dz)) + 0.5f) * cell));
                        if (it == cells.end())
                            continue;
                        for (int q : it->second)
                            if (group[size_t(q)] < 0) {
                                group[size_t(q)] = g;
                                todo.push_back(q);
                            }
                    }
        }
    }
    std::vector<LampBeam> out;
    for (size_t g = 0; g < beams.size(); ++g) {
        LampBeam b = beams[g];
        if (b.size < 4.0f)
            continue;
        b.at /= b.size;
        // The way the lens faces: its points' normals together (a lamp whose faces point every way, a bulb inside,
        // doesn't say; then straight out from the end of the vehicle it's nearer).
        glm::vec3 n = sums[g] / b.size;
        if (glm::length(n) < 0.3f) {
            // (no say from its normals, a closed lens: it faces across its thin side. A lens far thinner across
            // the car than along it is on the side (a fire engine's scene lights), else it faces its end.)
            const glm::vec3 ext = highs[g] - lows[g];
            n = ext.x < 0.6f * ext.z ? glm::vec3(b.at.x >= md.center.x ? 1.0f : -1.0f, 0.0f, 0.0f)
                                     : glm::vec3(0.0f, 0.0f, b.at.z >= md.center.z ? 1.0f : -1.0f);
        }
        n = glm::normalize(n);
        n.y = std::clamp(n.y, -0.35f, 0.1f); // (a roof lamp aimed at the ground ahead, never up at the sky)
        b.dir = glm::normalize(n);
        if (b.at.y < 0.15f)
            continue;
        out.push_back(b);
    }
    // Twin lenses of one lamp (an LED headlamp's cells): one beam, where they stand together, facing the same way.
    for (size_t a = 0; a < out.size(); ++a)
        for (size_t b = a + 1; b < out.size(); ++b)
            if (glm::distance(out[a].at, out[b].at) < 0.35f && glm::dot(out[a].dir, out[b].dir) > 0.8f) {
                const float w = out[a].size + out[b].size;
                out[a].at = (out[a].at * out[a].size + out[b].at * out[b].size) / w;
                out[a].dir = glm::normalize(out[a].dir * out[a].size + out[b].dir * out[b].size);
                out[a].size = w;
                out.erase(out.begin() + std::ptrdiff_t(b));
                b = a;
            }
    std::sort(out.begin(), out.end(), [](const LampBeam& x, const LampBeam& y) { return x.size > y.size; });
    if (out.size() > most)
        out.resize(most);
    return out;
}

glm::vec2 archRoom(const redline::MeshData& body, const redline::physics::VehicleSettings& s)
{
    float room[4] = {1e9f, 1e9f, 1e9f, 1e9f};
    const float reach = s.suspensionTravel + 0.05f;
    for (const redline::Vertex& v : body.vertices) {
        const glm::vec3 p = v.position + body.origin;
        for (int w = 0; w < 4; ++w) {
            const bool front = w < 2, left = (w % 2) == 0;
            const float r = !front && s.rearWheelRadius > 0.0f ? s.rearWheelRadius : s.wheelRadius;
            const float width = !front && s.rearWheelWidth > 0.0f ? s.rearWheelWidth : s.wheelWidth;
            const float x = (left ? 0.5f : -0.5f) * (front ? s.frontTrack : s.rearTrack);
            const float z = s.axleCenter + (front ? 0.5f : -0.5f) * s.wheelbase;
            const float dz = p.z - z;
            if (std::abs(p.x - x) > 0.5f * width - 0.01f || std::abs(dz) > r * 0.85f || p.y < r)
                continue;
            const float top = r + std::sqrt(r * r - dz * dz); // the tyre's face under this point, at rest
            const float gap = p.y - top;
            if (gap > 0.005f && gap < reach)
                room[w] = std::min(room[w], gap);
        }
    }
    auto axle = [&](int a) {
        const float m = std::min(room[a], room[a + 1]);
        return m < 1e8f ? m : 0.0f;
    };
    return {axle(0), axle(2)};
}

void markLampSides(redline::MeshData& mesh)
{
    // The car's right side is -X (nose +Z, driver on the left at +X): its lamps
    // get +0.25 on their kind, so each side's signal can blink on its own.
    for (redline::Vertex& v : mesh.vertices)
        if (int(v.material + 0.5f) == int(redline::Material::Lamp) && v.position.x + mesh.origin.x < -0.02f &&
            v.uv.x - std::floor(v.uv.x) < 0.1f)
            v.uv.x += 0.25f;
}

} // namespace sandbox
