#include "CarModels.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using redline::Material;
using redline::MeshData;
using redline::Vertex;

namespace {

constexpr float kPi = 3.14159265f;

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

std::vector<CarDesign> makeCatalogue()
{
    using redline::physics::DriveLayout;
    std::vector<CarDesign> list;

    { // A family sedan: the most common car in Shy Town.
        CarDesign d;
        d.make = "Toyoyo";
        d.model = "Calmly";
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
        list.push_back(d);
    }
    { // A small hatchback.
        CarDesign d;
        d.make = "Hondon't";
        d.model = "Civic Duty";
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
        list.push_back(d);
    }
    { // A big American muscle sedan with a V8.
        CarDesign d;
        d.make = "Dodgy";
        d.model = "Chargeback";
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
        list.push_back(d);
    }
    { // A full-size SUV (the city's police use it too, one day).
        CarDesign d;
        d.make = "Fraud";
        d.model = "Exploiter";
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
        d.physics.antiRollStiffness = 1600.0f;
        d.physics.frontSpringHz = 1.3f;
        d.physics.rearSpringHz = 1.4f;
        d.physics.brakeTorque = 2900.0f;
        d.sound = EngineSound::V6;
        d.cylinders = 6;
        list.push_back(d);
    }
    { // A full-size pickup truck.
        CarDesign d;
        d.make = "Fraud";
        d.model = "F-1500";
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
        d.physics.antiRollStiffness = 1500.0f;
        d.physics.frontSpringHz = 1.35f;
        d.physics.rearSpringHz = 1.6f;
        d.physics.rearGrip = 0.95f;
        d.physics.brakeTorque = 3000.0f;
        d.sound = EngineSound::V8;
        d.cylinders = 8;
        list.push_back(d);
    }
    { // A rear-engined sports coupe.
        CarDesign d;
        d.make = "Porch";
        d.model = "912 Carrion";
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
        d.physics.antiRollStiffness = 2200.0f;
        d.physics.brakeTorque = 3200.0f;
        d.sound = EngineSound::Flat6;
        d.cylinders = 6;
        list.push_back(d);
    }
    { // A German-style luxury sedan.
        CarDesign d;
        d.make = "BMV";
        d.model = "5-Serious";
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
        list.push_back(d);
    }
    { // An electric sedan: no grille, one gear, instant torque.
        CarDesign d;
        d.make = "Tezla";
        d.model = "Model Ex";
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
        list.push_back(d);
    }

    // ---- The emergency services (after the everyday cars: traffic never picks these) ----
    { // Shy Town P.D.'s patrol car: the muscle sedan with a police package.
        CarDesign d = list[2];
        d.model = "Chargeback Pursuit";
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
        list.push_back(d);
    }
    { // The ambulance: a box-bodied van (the box is the van's tall greenhouse, painted over behind the cab).
        CarDesign d;
        d.make = "Fraud";
        d.model = "Econo-Lie Ambulance";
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
        d.physics.antiRollStiffness = 22000.0f;
        d.physics.maxPitchRollDegrees = 40.0f;
        d.physics.frontSpringHz = 1.45f;
        d.physics.rearSpringHz = 1.65f;
        d.physics.brakeTorque = 6500.0f;
        d.physics.handbrakeTorque = 8000.0f;
        d.sound = EngineSound::V8;
        d.cylinders = 8;
        list.push_back(d);
    }
    { // The fire engine: a cab-forward pumper with an equipment body and a ladder on top.
        CarDesign d;
        d.make = "Pierced";
        d.model = "Arrogant XT Pumper";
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
        d.physics.antiRollStiffness = 20000.0f;
        d.physics.maxPitchRollDegrees = 35.0f; // a game fire engine doesn't end up on its roof
        d.physics.frontSpringHz = 1.5f;
        d.physics.rearSpringHz = 1.7f;
        d.physics.maxSteerDegrees = 40.0f;
        d.physics.brakeTorque = 16000.0f;
        d.physics.handbrakeTorque = 18000.0f;
        d.sound = EngineSound::V8;
        d.cylinders = 6;
        list.push_back(d);
    }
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

    BodyGrid build(int stations, const int (&perSeg)[SegCount]) const
    {
        const CarDesign& d = m_d;
        BodyGrid g;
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
            const float t = float(i) / float(stations - 1);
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
        const float stationStep = 1.0f / float(g.stations - 1);
        auto near = [&](float tt, float width) { return std::abs(t - tt) < width * 0.5f + stationStep * 0.5f; };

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
            if (onDoor && (near(m_seamFront, 0.005f) || near(m_seamMiddle, 0.005f) ||
                           (!d.twoDoors && near(m_seamRear, 0.005f))))
                return kSeam;
            // Door handles, just in front of each door's rear edge.
            const float handleY = s.belt - 0.09f;
            const bool handleT = near(m_seamMiddle + 0.035f, 0.035f) || (!d.twoDoors && near(m_seamRear + 0.035f, 0.035f));
            if (handleT && std::abs(c.y - handleY) < 0.022f)
                return d.chromeTrim ? kChrome : Look{Material::Paint, {0.7f, 0.7f, 0.7f}, 0.0f};
        }
        if (seg == SegTop && s.cabin < 0.5f) {
            if (near(m_tWB + 0.03f, 0.004f) && t > m_tWB)
                return kBlackTrim; // cowl / wiper gap
            if (!d.bed && near(m_tBB - 0.025f, 0.004f) && t < m_tBB && d.style != BodyStyle::Hatchback && d.style != BodyStyle::SUV)
                return kSeam; // trunk lid
        }
        return kPaint;
    }

    float tWB() const { return m_tWB; }
    float tRF() const { return m_tRF; }

private:
    const CarDesign& m_d;
    const BodyBuilder& m_b;
    float m_tWB, m_tRF, m_tRB, m_tBB;
    float m_tFrontArch, m_tRearArch;
    float m_seamFront, m_seamRear, m_seamMiddle, m_pillarB;
};

void emitGrid(redline::MeshBuilder& mb, const BodyGrid& g, const BodyDresser& dress)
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

void addExhausts(redline::MeshBuilder& mb, const CarDesign& d, const BodyBuilder& b)
{
    if (d.sound == EngineSound::Electric)
        return;
    const Station s = b.station(0.012f);
    const float z = -d.length * 0.5f + 0.06f;
    const int pipes = d.cylinders >= 6 ? 2 : 1;
    for (int k = 0; k < pipes; ++k) {
        const float x = pipes == 2 ? (k == 0 ? 0.55f : -0.55f) : -0.45f;
        const glm::vec3 c{x * d.width * 0.5f, s.bottom + 0.06f, z};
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
    sidewall(-1.0f, true);
    tyre.push_back({-hw + 0.012f, R - 0.008f});
    if (far) {
        tyre.push_back({hw - 0.012f, R - 0.008f});
    } else {
        // Tread with four grooves running around.
        const float x0 = -hw + 0.03f, x1 = hw - 0.03f;
        tyre.push_back({x0, R});
        const int grooves = 4;
        for (int gi = 0; gi < grooves; ++gi) {
            const float gx = x0 + (x1 - x0) * (float(gi) + 0.5f) / float(grooves);
            tyre.push_back({gx - 0.008f, R});
            tyre.push_back({gx - 0.006f, R - 0.009f});
            tyre.push_back({gx + 0.006f, R - 0.009f});
            tyre.push_back({gx + 0.008f, R});
        }
        tyre.push_back({x1, R});
    }
    tyre.push_back({hw - 0.012f, R - 0.008f});
    sidewall(1.0f, false);
    const size_t firstTyreIndex = mb.data().indices.size();
    revolve(mb, tyre, far ? 18 : 72, rubber, Material::Plain, 0.0f);
    fixWinding(mb.data(), firstTyreIndex);

    // --- Rim ---
    const glm::vec3 rim = d.rimColor;
    const float faceX = hw - 0.012f;
    std::vector<glm::vec2> lip = {{faceX - 0.04f, rr + 0.012f}, {faceX + 0.004f, rr + 0.012f}, {faceX + 0.008f, rr},
                                  {faceX + 0.002f, rr - 0.018f}, {faceX - 0.02f, rr - 0.026f}};
    const size_t firstRim = mb.data().indices.size();
    revolve(mb, lip, far ? 18 : 64, rim, Material::Metal, d.rimRoughness);
    // Barrel (the inside of the rim, mostly in shadow).
    std::vector<glm::vec2> barrel = {{faceX - 0.02f, rr - 0.02f}, {-hw + 0.03f, rr - 0.015f}, {-hw + 0.03f, rr - 0.04f}};
    revolve(mb, barrel, far ? 12 : 40, rim * 0.5f, Material::Metal, 0.4f);
    fixWinding(mb.data(), firstRim);

    // Brake disc behind the spokes.
    if (!far) {
        std::vector<glm::vec2> disc = {{-0.02f, 0.06f}, {-0.02f, rr - 0.035f}, {-0.05f, rr - 0.035f}, {-0.05f, 0.06f}};
        const size_t firstDisc = mb.data().indices.size();
        revolve(mb, disc, 40, {0.42f, 0.42f, 0.42f}, Material::Metal, 0.35f, false);
        fixWinding(mb.data(), firstDisc);
    }

    // Spokes: from the hub to the lip, dished (the hub sits deeper than the rim edge).
    const int spokes = far ? std::min(d.spokes, 5) : d.spokes;
    const float hubR = 0.075f, hubX = faceX - 0.055f;
    for (int k = 0; k < spokes; ++k) {
        const float a = 2.0f * kPi * float(k) / float(spokes);
        const glm::vec3 radial{0.0f, std::cos(a), std::sin(a)};
        const glm::vec3 tangent{0.0f, -std::sin(a), std::cos(a)};
        const float w0 = d.spokes >= 10 ? 0.022f : 0.036f, w1 = d.spokes >= 10 ? 0.014f : 0.026f;
        const float depth = 0.025f;
        const glm::vec3 in0 = glm::vec3(hubX, 0, 0) + radial * hubR, in1 = glm::vec3(faceX - 0.006f, 0, 0) + radial * (rr - 0.02f);
        const glm::vec3 c[8] = {
            in0 - tangent * w0, in0 + tangent * w0, in1 + tangent * w1, in1 - tangent * w1,
            in0 - tangent * w0 - glm::vec3(depth, 0, 0), in0 + tangent * w0 - glm::vec3(depth, 0, 0),
            in1 + tangent * w1 - glm::vec3(depth, 0, 0), in1 - tangent * w1 - glm::vec3(depth, 0, 0)};
        const size_t first = mb.data().indices.size();
        const size_t firstV = mb.vertexCount();
        mb.quad(c[0], c[1], c[2], c[3], rim, Material::Metal);                       // face
        mb.quad(c[1], c[5], c[6], c[2], rim * 0.8f, Material::Metal);                // sides
        mb.quad(c[4], c[0], c[3], c[7], rim * 0.8f, Material::Metal);
        for (size_t v = firstV; v < mb.vertexCount(); ++v)
            mb.data().vertices[v].uv = {d.rimRoughness, 0.0f};
        // Face the right way: the front face looks outward (+X).
        for (size_t i = first; i + 2 < mb.data().indices.size(); i += 3) {
            const auto& vs = mb.data().vertices;
            const glm::vec3 p = vs[mb.data().indices[i]].position;
            const glm::vec3 fn = glm::cross(vs[mb.data().indices[i + 1]].position - p, vs[mb.data().indices[i + 2]].position - p);
            const glm::vec3 centre = (c[0] + c[2] + c[4] + c[6]) * 0.25f;
            const glm::vec3 triCentre = (p + vs[mb.data().indices[i + 1]].position + vs[mb.data().indices[i + 2]].position) / 3.0f;
            if (glm::dot(fn, triCentre - centre) < 0.0f)
                std::swap(mb.data().indices[i + 1], mb.data().indices[i + 2]);
        }
        for (size_t v = firstV; v < mb.vertexCount(); ++v) {
            auto& vx = mb.data().vertices[v];
            const glm::vec3 centre = (c[0] + c[2] + c[4] + c[6]) * 0.25f;
            if (glm::dot(vx.normal, vx.position - centre) < 0.0f)
                vx.normal = -vx.normal;
        }
    }
    // Hub: a raised centre cap with lug nuts around it.
    std::vector<glm::vec2> hub = {{hubX - 0.01f, hubR + 0.004f}, {hubX + 0.004f, hubR}, {hubX + 0.008f, 0.045f},
                                  {hubX + 0.016f, 0.03f}, {hubX + 0.019f, 0.0f}};
    const size_t firstHub = mb.data().indices.size();
    revolve(mb, hub, far ? 10 : 32, rim, Material::Metal, d.rimRoughness);
    fixWinding(mb.data(), firstHub);
    if (!far)
        for (int k = 0; k < 5; ++k) {
            const float a = 2.0f * kPi * float(k) / 5.0f + 0.3f;
            const glm::vec3 c{hubX + 0.012f, std::cos(a) * 0.052f, std::sin(a) * 0.052f};
            std::vector<glm::vec2> nut = {{-0.008f, 0.0085f}, {0.006f, 0.0085f}, {0.009f, 0.004f}, {0.01f, 0.0f}};
            redline::MeshBuilder nb;
            revolve(nb, nut, 8, {0.75f, 0.75f, 0.77f}, Material::Metal, 0.15f);
            fixWinding(nb.data(), 0);
            mb.append(nb.data(), glm::mat3(1.0f), c);
        }
    return std::move(mb.data());
}

MeshData buildCaliper(const CarDesign& d)
{
    redline::MeshBuilder mb;
    const float rr = d.rimRadius;
    const glm::vec3 col = d.redCalipers ? glm::vec3(0.6f, 0.04f, 0.03f) : glm::vec3(0.18f, 0.18f, 0.19f);
    // A curved block hugging the top-rear of the disc.
    const int n = 6;
    const float r0 = rr - 0.075f, r1 = rr - 0.03f, x0 = -0.065f, x1 = -0.005f;
    for (int k = 0; k < n; ++k) {
        const float a0 = 1.9f + 0.9f * float(k) / float(n), a1 = 1.9f + 0.9f * float(k + 1) / float(n);
        auto P = [&](float r, float a, float x) { return glm::vec3(x, std::sin(a) * r, std::cos(a) * r); };
        mb.quad(P(r0, a0, x1), P(r1, a0, x1), P(r1, a1, x1), P(r0, a1, x1), col, Material::Plain);
        mb.quad(P(r1, a0, x1), P(r1, a0, x0), P(r1, a1, x0), P(r1, a1, x1), col, Material::Plain);
        mb.quad(P(r0, a1, x1), P(r0, a1, x0), P(r0, a0, x0), P(r0, a0, x1), col, Material::Plain);
    }
    // Point every face away from the middle of the block.
    const glm::vec3 mid{0.5f * (x0 + x1), std::sin(2.35f) * 0.5f * (r0 + r1), std::cos(2.35f) * 0.5f * (r0 + r1)};
    MeshData& m = mb.data();
    for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
        Vertex& a = m.vertices[m.indices[i]];
        const glm::vec3 fc = (a.position + m.vertices[m.indices[i + 1]].position + m.vertices[m.indices[i + 2]].position) / 3.0f;
        const glm::vec3 fn = glm::cross(m.vertices[m.indices[i + 1]].position - a.position,
                                        m.vertices[m.indices[i + 2]].position - a.position);
        if (glm::dot(fn, fc - mid) < 0.0f)
            std::swap(m.indices[i + 1], m.indices[i + 2]);
    }
    for (Vertex& v : m.vertices)
        if (glm::dot(v.normal, v.position - mid) < 0.0f)
            v.normal = -v.normal;
    return std::move(mb.data());
}

// Fixes the winding of loose triangles (mirror glass, etc.) against their own normals.
void orientAll(MeshData& m) { fixWinding(m, 0); }

} // namespace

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
    return l == Livery::FireEngine ? glm::vec3(0.62f, 0.035f, 0.03f) : glm::vec3(0.96f, 0.96f, 0.95f);
}

// Paints the scheme into the body's own vertices (paint is the vertex colour
// times the instance's paint, which is white for these).
void paintLivery(MeshData& m, const CarDesign& d)
{
    if (d.livery == Livery::None)
        return;
    const float half = d.length * 0.5f;
    const float belt = 0.5f * (d.beltFront + d.beltRear);
    const glm::vec3 base = liveryBase(d.livery);
    const glm::vec3 navy{0.05f, 0.09f, 0.32f}, white{0.96f, 0.96f, 0.95f}, red{0.78f, 0.06f, 0.05f};
    for (Vertex& v : m.vertices) {
        const glm::vec3 p = v.position;
        Material mat = Material(uint32_t(v.material + 0.5f));
        if (d.livery == Livery::Ambulance && mat == Material::CarGlass && p.z < half - 2.75f) {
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
        default:
            break;
        }
        v.color = c;
    }
}

// The kit bolted on: light bar housing, push bar, the fire engine's equipment body and ladder.
void addEmergencyKit(redline::MeshBuilder& mb, const CarDesign& d, CarModelData& out, bool far)
{
    if (d.livery == Livery::None)
        return;
    const float half = d.length * 0.5f, hw = d.width * 0.5f;
    const glm::vec3 black{0.03f, 0.03f, 0.035f}, alloy{0.7f, 0.71f, 0.73f};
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

CarModelData buildCarModel(const CarDesign& d)
{
    CarModelData out;
    const BodyBuilder b(d);
    const BodyDresser dress(d, b);

    // Near: ~2 cm between stations, so seams and light edges are crisp.
    const int nearSeg[SegCount] = {6, 3, 6, 6, 10, 10};
    const int farSeg[SegCount] = {1, 1, 2, 2, 3, 3};
    {
        const BodyGrid g = b.build(std::max(120, int(d.length / 0.02f)), nearSeg);
        redline::MeshBuilder mb;
        emitGrid(mb, g, dress);
        addMirrors(mb, d, b, dress, false);
        addExhausts(mb, d, b);
        addWipers(mb, d, b, dress);
        paintLivery(mb.data(), d);
        addEmergencyKit(mb, d, out, false);
        out.body = std::move(mb.data());
        orientAll(out.body);
    }
    {
        const BodyGrid g = b.build(48, farSeg);
        redline::MeshBuilder mb;
        emitGrid(mb, g, dress);
        addMirrors(mb, d, b, dress, true);
        paintLivery(mb.data(), d);
        addEmergencyKit(mb, d, out, true);
        out.bodyFar = std::move(mb.data());
        orientAll(out.bodyFar);
        // The physics hull wraps the simple body (wheel arches and all).
        for (int i = 0; i < g.stations; i += 2)
            for (int j = 0; j < g.ring; ++j)
                out.physics.hullPoints.push_back(g.pos[size_t(i * g.ring + j)]);
    }
    out.wheel = buildWheel(d, false);
    out.wheelFar = buildWheel(d, true);
    out.caliper = buildCaliper(d);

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

    out.halfExtents = {d.width * 0.5f, d.roofHeight * 0.5f, d.length * 0.5f};
    out.center = {0.0f, d.roofHeight * 0.5f, 0.0f};
    const float seatZ = b.zOf(dress.tWB()) - 0.75f;
    out.driverSeat = {0.37f, d.clearance + 0.38f, seatZ};
    out.driverDoor = {d.width * 0.5f + 0.55f, 0.0f, seatZ + 0.15f};
    return out;
}

} // namespace sandbox
