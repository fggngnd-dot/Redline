#include "CarModels.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <array>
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

    // ---- The city's trucks (city/): never in everyday traffic either ----
    const CarDesign pumper = list.back();
    { // Streets & Sanitization's garbage truck: a cab-forward rear-loading packer.
        CarDesign d = pumper;
        d.make = "Autoscar";
        d.model = "Xpeditious Packer";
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
        list.push_back(d);
    }
    { // A street sweeper: short, tall, slow, brooms out front and a hopper behind the cab.
        CarDesign d = pumper;
        d.make = "Elgone";
        d.model = "Pelicant Sweeper";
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
        list.push_back(d);
    }
    { // Untied Road Towing's rollback: a medium-duty conventional cab and a flatbed.
        CarDesign d;
        d.make = "Fraud";
        d.model = "F-650 Rollback";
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
        d.physics.antiRollStiffness = 22000.0f;
        d.physics.maxPitchRollDegrees = 35.0f;
        d.physics.frontSpringHz = 1.5f;
        d.physics.rearSpringHz = 1.7f;
        d.physics.brakeTorque = 14000.0f;
        d.physics.handbrakeTorque = 16000.0f;
        d.sound = EngineSound::V8;
        d.cylinders = 8;
        list.push_back(d);
    }
    const CarDesign rollback = list.back();
    { // Dept. of Transportation's pothole truck: the same medium-duty cab with a short dump
      // body and an insulated asphalt hot box on it (the crew shovels hot patch out of its
      // back door), an arrow board folded up behind the cab.
        CarDesign d = rollback;
        d.make = "Internationale";
        d.model = "WorkStir Patcher";
        d.livery = Livery::RoadCrew;
        d.chromeTrim = false;
        d.physics.mass = 9600.0f;
        list.push_back(d);
    }
    { // ComEdy Electric's line truck: the same medium-duty cab with a utility body (tool
      // compartments down both sides) and an articulating aerial device on a turret at the
      // back: two booms folded forward over the cab and a fibreglass bucket (the boom and
      // bucket are drawn by the game, city/CityView.cpp, so they can rise).
        CarDesign d = rollback;
        d.make = "Fraud";
        d.model = "F-750 Halt-Tek Bucket";
        d.livery = Livery::Utility;
        d.chromeTrim = false;
        d.physics.mass = 9600.0f;
        list.push_back(d);
    }
    { // Animal Scare & Control: a box van, kennel compartments down both sides of the box.
        CarDesign d;
        for (const CarDesign& e : list)
            if (e.livery == Livery::Ambulance)
                d = e;
        d.model = "Econo-Lie Kennel Van";
        d.livery = Livery::AnimalControl;
        d.length = 6.40f;
        d.roofHeight = 2.62f;
        d.roofBack = 6.25f; d.backlightBase = 6.36f;
        d.physics.mass = 4200.0f;
        list.push_back(d);
    }
    // The building contractors' trucks (city/ConstructionCrews.cpp): the same medium-duty chassis
    // (its handling is known good loaded), with their own bodies. What moves (the dump body, the
    // drum, the crane) is drawn by the game, city/CityView.cpp.
    { // A dump truck for hauling debris out and fill in: a tandem-axle look, a steel dump body.
        CarDesign d = rollback;
        d.make = "Mack-n-Cheese";
        d.model = "Granite Dump";
        d.livery = Livery::DumpTruck;
        d.chromeTrim = true;
        d.physics.mass = 9600.0f;
        list.push_back(d);
    }
    { // A ready-mix concrete truck: the drum turning all the way from the plant.
        CarDesign d = rollback;
        d.make = "McNeilus-Bueller";
        d.model = "Bridgemaster Mixer";
        d.livery = Livery::Mixer;
        d.chromeTrim = false;
        d.physics.mass = 9600.0f;
        list.push_back(d);
    }
    { // A boom truck: a telescopic crane on a turret behind the cab, a flatbed for the load.
        CarDesign d = rollback;
        d.make = "Mani-Tex-Mex";
        d.model = "40124 Boom Truck";
        d.livery = Livery::BoomTruck;
        d.chromeTrim = false;
        d.physics.mass = 9600.0f;
        list.push_back(d);
    }
    { // The Crook County Medical Examiner's removal van: the kennel van's box van (the same chassis
      // and handling), dark, windowless behind the cab, a cot and body bags in the back.
        CarDesign d;
        for (const CarDesign& e : list)
            if (e.livery == Livery::AnimalControl)
                d = e;
        d.make = "Chevrolay";
        d.model = "Excess 3500 Removal Van";
        d.livery = Livery::Coroner;
        list.push_back(d);
    }
    { // The U.S. Postal Disservice's delivery truck: a tall, short box van, the carrier's seat on
      // the right (the kennel van's chassis, cut down).
        CarDesign d;
        for (const CarDesign& e : list)
            if (e.livery == Livery::AnimalControl)
                d = e;
        d.make = "Oshgosh";
        d.model = "Next-Gen Delay Vehicle";
        d.livery = Livery::Mail;
        d.length = 5.60f; d.wheelbase = 3.55f;
        d.roofHeight = 2.55f;
        d.roofBack = 5.45f; d.backlightBase = 5.56f;
        list.push_back(d);
    }
    { // A conventional (Type C) school bus: the medium-duty cab's hood and windshield with the
      // bus body over and behind it (the body's a kit, below). The line truck's chassis and handling.
        CarDesign d = rollback;
        d.make = "Blue Bored";
        d.model = "Vision School Bus";
        d.livery = Livery::SchoolBus;
        d.chromeTrim = false;
        d.physics.mass = 9600.0f;
        list.push_back(d);
    }
    // ---- The Kaskaw National Guard (six stars only; after everything else so no model id moves) ----
    { // A troop truck: the medium-duty chassis, olive drab, a canvas-covered cargo body over
      // benches (the kit, below), big off-road tyres and a lot of torque.
        CarDesign d = rollback;
        d.make = "Am-General-ly";
        d.model = "Hum-Drum Troop Carrier";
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
        list.push_back(d);
    }
    { // An armoured car: a short, tall, slab-sided box on a heavy 4x4 chassis, slit windows,
      // a turret with a heavy machine gun on the roof (the kit).
        CarDesign d = rollback;
        d.make = "Lenco-Motive";
        d.model = "BareCat Armoured Car";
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
        list.push_back(d);
    }
    // ---- Winter (S4): Snow Command (after everything else so no model id moves) ----
    { // A Streets & Sanitization plow: the medium-duty cab (its handling is known good loaded),
      // an orange V-box spreader full of rock salt, a reversible blade on a push frame.
        CarDesign d = rollback;
        d.make = "Internationale";
        d.model = "SnowStir 7400 Plow";
        d.livery = Livery::SnowPlow;
        d.chromeTrim = false;
        d.physics.mass = 8000.0f; // empty, salt box part-loaded (the handling file has the same figure)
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
        list.push_back(d);
    }
    // ---- TV news live trucks (city/NewsCrews.cpp), one per station ----
    { // The medical examiner's box van (the kennel van's chassis and handling) built up as an
      // ENG live truck: equipment racks and a generator in the box, the mast inside behind the
      // cab, a roof rack. FAUX 32's is a satellite truck instead: the dish on the roof.
        CarDesign base;
        for (const CarDesign& e : list)
            if (e.livery == Livery::Coroner)
                base = e;
        const char* models[4] = {"Excess 3500 Live Truck (WGN-ope 9)", "Excess 3500 Live Truck (Eyewitless 7)",
                                 "Excess 3500 Live Truck (NBSee 5)", "Excess 3500 SNG Truck (FAUX 32)"};
        for (int i = 0; i < 4; ++i) {
            CarDesign d = base;
            d.model = models[i];
            d.livery = Livery::NewsVan;
            d.liveryVariant = i;
            list.push_back(d);
        }
    }
    // ---- After a storm (city/StormCrews.cpp; after everything else so no model id moves) ----
    { // The Bureau of Forgetry's chip truck: the medium-duty cab with a tall steel chip box (the
      // chipper blows into it over the front), a pintle hitch for the brush chipper behind.
        CarDesign d = rollback;
        d.make = "Internationale";
        d.model = "DuraStir Chip Dump";
        d.livery = Livery::ChipTruck;
        d.chromeTrim = false;
        d.physics.mass = 9600.0f;
        list.push_back(d);
    }
    { // Water Mismanagement's pump truck: a flatbed carrying a skid-mounted diesel trash pump,
      // suction and lay-flat discharge hose on reels.
        CarDesign d = rollback;
        d.make = "Fraud";
        d.model = "F-650 Sump-Thing Pump Truck";
        d.livery = Livery::PumpTruck;
        d.chromeTrim = false;
        d.physics.mass = 9600.0f;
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
    const size_t firstTyreVertex = mb.vertexCount();
    const int tyreSegments = far ? 18 : 96;
    revolve(mb, tyre, tyreSegments, rubber, Material::Plain, 0.0f);
    fixWinding(mb.data(), firstTyreIndex);
    if (!far) {
        // Tread blocks: every other step around the tread is a dark sipe; the
        // sidewall is a shade lighter, worn rubber, with a raised ring of "lettering".
        const size_t n = tyre.size();
        for (size_t v = firstTyreVertex; v < mb.vertexCount(); ++v) {
            Vertex& vx = mb.data().vertices[v];
            const size_t s = (v - firstTyreVertex) / n;
            const float r = glm::length(glm::vec2(vx.position.y, vx.position.z));
            if (r > R - 0.012f)
                vx.color = (s % 2 == 0) ? rubber * 0.45f : rubber;
            else if (r > rr + 0.05f && r < rr + 0.075f && std::abs(vx.position.x) > hw - 0.02f)
                vx.color = (s % 6 < 4) ? glm::vec3(0.11f, 0.11f, 0.115f) : rubber * 1.3f;
            else
                vx.color = rubber * 1.3f;
        }
    }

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
    static const glm::vec3 kTrims[] = {{0.040f, 0.040f, 0.044f}, {0.14f, 0.14f, 0.15f}, {0.36f, 0.27f, 0.18f}, {0.30f, 0.05f, 0.04f}};
    int pick = int(seed % 3u);
    if ((d.style == BodyStyle::Muscle || d.style == BodyStyle::Coupe) && (seed / 3u) % 3u == 0u)
        pick = 3;
    if (d.livery != Livery::None)
        pick = 0;
    const glm::vec3 trim = kTrims[pick];
    const glm::vec3 dark{0.03f, 0.03f, 0.033f}, headliner{0.42f, 0.41f, 0.38f}, carpet{0.025f, 0.025f, 0.027f};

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
    const float hipY = d.clearance + 0.38f;
    const float floorY = d.clearance + 0.08f;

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
    const bool rearRow = rearZ - 0.25f > b.zOf(dress.tBB()) && !(d.style == BodyStyle::Pickup && d.twoDoors);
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
        revolve(wb, torus, 40, {0.03f, 0.03f, 0.032f}, Material::Plain, 0.0f);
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

// Streets & Sanitization blue, sweeper orange, tow-truck red.
const glm::vec3 kSanBlue{0.06f, 0.22f, 0.52f}, kSweepOrange{0.95f, 0.38f, 0.04f}, kTowRed{0.70f, 0.05f, 0.04f};
// DOT orange, Animal Scare & Control green.
const glm::vec3 kDotOrange{0.93f, 0.42f, 0.05f}, kAnimalGreen{0.10f, 0.38f, 0.20f};
// ComEdy navy.
const glm::vec3 kComEdyNavy{0.05f, 0.12f, 0.30f};
// The Bureau of Forgetry's green; Water Mismanagement's teal.
const glm::vec3 kForestGreen{0.08f, 0.30f, 0.14f}, kWaterTeal{0.02f, 0.40f, 0.48f};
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
    if (d.livery == Livery::None)
        return;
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
        case Livery::ChipTruck:
            if (side && p.y > belt - 0.38f && p.y < belt - 0.16f)
                c = kForestGreen;
            break;
        case Livery::PumpTruck:
            if (side && p.y > belt - 0.34f && p.y < belt - 0.18f)
                c = kWaterTeal;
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
            case 0: // WGN-ope 9: navy below the belt, a red pinstripe on it, white above
                if (round && p.y < belt - 0.06f)
                    c = kNewsNavy;
                else if (round && p.y < belt + 0.0f)
                    c = kNewsRed;
                break;
            case 1: // Eyewitless 7: white, a blue band low down
                if (round && p.y > 0.5f && p.y < belt - 0.12f)
                    c = kNewsBlue;
                break;
            case 2: // NBSee 5: white, a thin gold rocker line
                if (round && p.y > 0.5f && p.y < 0.6f)
                    c = kNewsGold;
                break;
            default: // FAUX 32: black all over, a red band at the belt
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
void addEmergencyKit(redline::MeshBuilder& mb, const CarDesign& d, CarModelData& out, bool far)
{
    if (d.livery == Livery::None)
        return;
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
            case 0: // WGN-ope 9: a white 9 on the navy, a red bar under the "WGN-ope" block above it
                numeral(mb, 9, x, s, 0.62f, s > 0 ? -half + 0.55f : -half + 1.55f, 1.0f, white);
                mb.box({x - 0.004f, 1.78f, -half + 0.5f}, {x + 0.004f, 1.98f, -half + 2.3f}, kNewsNavy, Material::Plain);
                for (int k = 0; k < 6; ++k) // the call letters as blocks
                    mb.box({x - 0.006f, 1.82f, -half + 0.6f + float(k) * 0.28f}, {x + 0.006f, 1.94f, -half + 0.78f + float(k) * 0.28f}, white, Material::Plain);
                break;
            case 1: { // Eyewitless 7: a red 7 on a blue tile, "EYEWITLESS NEWS" as a white bar under it
                const float z0 = -half + 0.5f;
                mb.box({x - 0.004f, 0.95f, z0}, {x + 0.004f, 2.0f, z0 + 1.05f}, kNewsBlue, Material::Plain);
                numeral(mb, 7, x + s * 0.004f, s, 1.05f, s > 0 ? z0 + 0.25f : z0 + 0.8f, 0.85f, kNewsRed);
                mb.box({x - 0.006f, 0.8f, z0}, {x + 0.006f, 0.9f, z0 + 2.2f}, kNewsBlue, Material::Plain);
                break;
            }
            case 2: { // NBSee 5: a fan of six coloured feathers and a gold 5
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
            default: // FAUX 32: white 3 and 2, a red bug over them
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
    if (d.livery == Livery::ChipTruck) {
        // A chip box: steel walls taller than the cab, ribbed outside, the front wall cut low so
        // the chipper's spout can blow in over it, a hinged tailgate, a tool box under the body
        // for the saws and fuel, a pintle hitch and safety chains on the bumper.
        const float zFront = half - d.backlightBase - 0.15f, zBack = -half + 0.05f;
        const float floorY = 1.15f, wallY = 3.05f;
        const glm::vec3 steel{0.30f, 0.30f, 0.31f}, green = kForestGreen;
        mb.box({-0.55f, 0.62f, zBack}, {0.55f, 0.92f, zFront}, black, Material::Plain); // frame rails
        mb.box({-hw + 0.03f, floorY - 0.12f, zBack}, {hw - 0.03f, floorY, zFront}, green * 0.8f, Material::Paint);
        for (float sx : {-1.0f, 1.0f}) {
            const float x0 = sx > 0 ? hw - 0.08f : -hw + 0.03f, x1 = sx > 0 ? hw - 0.03f : -hw + 0.08f;
            mb.box({x0, floorY, zBack}, {x1, wallY, zFront}, green, Material::Paint);
            if (!far)
                for (int i = 0; i < 6; ++i) { // stiffening ribs down the outside
                    const float z = zBack + 0.2f + float(i) * (zFront - zBack - 0.4f) / 5.0f;
                    const float xs = sx * (hw - 0.01f);
                    mb.box({std::min(xs, xs + sx * 0.05f), floorY, z - 0.04f}, {std::max(xs, xs + sx * 0.05f), wallY, z + 0.04f},
                           green * 0.85f, Material::Paint);
                }
            // Fender over the wheels, mud flap.
            const float f0 = sx > 0 ? hw - 0.42f : -hw, f1 = sx > 0 ? hw : -hw + 0.42f;
            mb.box({f0, 1.05f, -half + 0.9f}, {f1, 1.12f, -half + 2.7f}, black, Material::Plain);
            mb.box({f0 + sx * 0.02f, 0.25f, zBack + 0.02f}, {f1, 0.95f, zBack + 0.05f}, black, Material::Plain);
        }
        // The front wall, full height, a cab guard lip over the top.
        mb.box({-hw + 0.03f, floorY, zFront - 0.1f}, {hw - 0.03f, wallY + 0.15f, zFront}, green, Material::Paint);
        mb.box({-hw + 0.03f, wallY + 0.05f, zFront}, {hw - 0.03f, wallY + 0.15f, zFront + 0.35f}, green * 0.85f, Material::Paint);
        // The tailgate (two doors, hinged at the top), its upper part left open: the chipper's
        // spout comes over it and blows the chips in toward the front.
        mb.box({-hw + 0.03f, floorY, zBack - 0.06f}, {hw - 0.03f, wallY - 0.8f, zBack}, green * 0.9f, Material::Paint);
        mb.box({-hw + 0.03f, wallY - 0.1f, zBack - 0.06f}, {hw - 0.03f, wallY, zBack}, green * 0.9f, Material::Paint); // top rail
        for (float sx : {-1.0f, 1.0f})
            mb.box({sx > 0 ? hw - 0.25f : -hw + 0.03f, wallY - 0.8f, zBack - 0.06f}, {sx > 0 ? hw - 0.03f : -hw + 0.25f, wallY, zBack},
                   green * 0.9f, Material::Paint); // corner posts
        if (!far) {
            mb.box({-0.02f, floorY, zBack - 0.08f}, {0.02f, wallY - 0.8f, zBack - 0.05f}, black, Material::Plain);
            // Chips heaped in the box (seen through the open back), highest at the front where they're blown.
            mb.box({-hw + 0.1f, floorY, zBack + 0.1f}, {hw - 0.1f, floorY + 0.9f, zFront - 0.15f}, {0.62f, 0.50f, 0.32f}, Material::Plain);
            mb.box({-hw + 0.1f, floorY + 0.9f, zFront - 1.6f}, {hw - 0.1f, floorY + 1.4f, zFront - 0.15f}, {0.58f, 0.47f, 0.30f}, Material::Plain);
            // Saw box under the body, the hitch and chains, tail lights.
            mb.box({hw - 0.55f, 0.55f, zFront - 1.6f}, {hw - 0.05f, 1.0f, zFront - 0.4f}, steel, Material::Metal);
            mb.box({-0.12f, 0.55f, zBack - 0.35f}, {0.12f, 0.72f, zBack}, black, Material::Plain);
            for (float sx : {-1.0f, 1.0f})
                mb.box({sx * (hw - 0.3f) - 0.12f, 0.75f, zBack - 0.08f}, {sx * (hw - 0.3f) + 0.12f, 0.85f, zBack - 0.05f},
                       {0.75f, 0.05f, 0.04f}, Material::Plain);
        }
        for (float x : {-hw, hw})
            for (float z : {-half - 0.02f, zFront})
                out.physics.hullPoints.push_back({x, 2.05f, z});
    }
    if (d.livery == Livery::PumpTruck) {
        // A steel flatbed with stake sides; on it the pump skid (a diesel engine under a yellow
        // canopy, the pump's volute and its 6-inch suction and discharge ports at the back), a
        // fuel tank, a reel of hard suction hose and a reel of blue lay-flat discharge hose.
        const float zFront = half - d.backlightBase - 0.2f, zBack = -half + 0.05f;
        const float deck = 1.22f;
        const glm::vec3 steel{0.30f, 0.30f, 0.31f}, yellow{0.90f, 0.70f, 0.08f}, teal = kWaterTeal;
        mb.box({-0.55f, 0.62f, zBack}, {0.55f, 0.92f, zFront}, black, Material::Plain);
        mb.box({-hw + 0.02f, deck - 0.12f, zBack}, {hw - 0.02f, deck, zFront}, steel, Material::Metal);
        for (float sx : {-1.0f, 1.0f}) {
            const float x0 = sx > 0 ? hw - 0.07f : -hw + 0.02f, x1 = sx > 0 ? hw - 0.02f : -hw + 0.07f;
            mb.box({x0, deck, zBack}, {x1, deck + 0.45f, zFront}, teal, Material::Paint); // stake sides
            const float f0 = sx > 0 ? hw - 0.42f : -hw, f1 = sx > 0 ? hw : -hw + 0.42f;
            mb.box({f0, 1.05f, -half + 0.9f}, {f1, 1.12f, -half + 2.7f}, black, Material::Plain);
            mb.box({f0 + sx * 0.02f, 0.25f, zBack + 0.02f}, {f1, 0.95f, zBack + 0.05f}, black, Material::Plain);
        }
        mb.box({-hw + 0.02f, deck, zFront - 0.1f}, {hw - 0.02f, deck + 1.0f, zFront}, teal, Material::Paint); // headboard
        // The skid: a frame, the engine under its canopy, the radiator end grille, the pump.
        const float sz0 = zBack + 0.35f, sz1 = zBack + 2.35f;
        mb.box({-0.75f, deck, sz0}, {0.75f, deck + 0.12f, sz1}, black, Material::Plain);
        mb.box({-0.65f, deck + 0.12f, sz0 + 0.55f}, {0.65f, deck + 1.25f, sz1}, yellow, Material::Paint);
        if (!far) {
            mb.box({-0.55f, deck + 0.25f, sz1 + 0.001f}, {0.55f, deck + 1.1f, sz1 + 0.02f}, black, Material::Plain); // grille
            mb.box({0.35f, deck + 1.25f, sz0 + 1.2f}, {0.45f, deck + 1.65f, sz0 + 1.3f}, black, Material::Plain);   // exhaust stack
            // The pump's volute at the back of the skid, its suction port facing back and the
            // discharge port up and to the side.
            mb.cylinder({0.0f, deck + 0.55f, sz0 + 0.05f}, 0.38f, 0.45f, steel, Material::Metal, 14);
            mb.box({-0.11f, deck + 0.44f, zBack - 0.02f}, {0.11f, deck + 0.66f, sz0 + 0.1f}, steel, Material::Metal);
            mb.box({0.30f, deck + 0.85f, sz0 + 0.1f}, {0.52f, deck + 1.05f, sz0 + 0.4f}, steel, Material::Metal);
            // Fuel tank, hose reels (hard black suction, blue lay-flat), a tool box.
            mb.box({-hw + 0.12f, deck, sz1 + 0.15f}, {-0.2f, deck + 0.55f, sz1 + 0.75f}, steel * 0.8f, Material::Metal);
            const float rz = zFront - 0.75f;
            for (float sx : {-1.0f, 1.0f}) {
                const glm::vec3 hose = sx < 0 ? glm::vec3(0.04f) : glm::vec3(0.10f, 0.25f, 0.60f);
                // The reel: hose wound round a drum (axle across the truck), steel flanges either side.
                const size_t first = mb.vertexCount();
                mb.cylinder({0.0f, -0.24f, 0.0f}, 0.40f, 0.48f, hose, Material::Plain, 16);
                mb.cylinder({0.0f, -0.27f, 0.0f}, 0.46f, 0.03f, steel, Material::Metal, 16);
                mb.cylinder({0.0f, 0.24f, 0.0f}, 0.46f, 0.03f, steel, Material::Metal, 16);
                const glm::mat3 across = glm::mat3_cast(glm::angleAxis(1.5707963f, glm::vec3(0, 0, 1)));
                mb.transformFrom(first, across, {sx * 0.55f, deck + 0.5f, rz});
            }
            mb.box({-hw + 0.1f, deck + 0.05f, rz - 0.1f}, {-hw + 0.14f, deck + 1.0f, rz + 0.1f}, steel, Material::Metal);
            mb.box({hw - 0.14f, deck + 0.05f, rz - 0.1f}, {hw - 0.1f, deck + 1.0f, rz + 0.1f}, steel, Material::Metal);
            for (float sx : {-1.0f, 1.0f})
                mb.box({sx * (hw - 0.3f) - 0.12f, 0.80f, zBack - 0.04f}, {sx * (hw - 0.3f) + 0.12f, 0.92f, zBack - 0.01f},
                       {0.75f, 0.05f, 0.04f}, Material::Plain);
        }
        for (float x : {-hw, hw})
            for (float z : {-half - 0.02f, zFront})
                out.physics.hullPoints.push_back({x, 2.05f, z});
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

CarModelData buildCarModel(const CarDesign& d)
{
    CarModelData out;
    // Tyres by body (curves from the handling file's tyre of that name, vehicles/Handling.h).
    // Ambulances and fire engines run highway-rated road tyres, not soft-shouldered truck ones.
    const bool emergencyTruck = d.livery == Livery::Ambulance || d.livery == Livery::FireEngine || d.livery == Livery::AnimalControl ||
                                d.livery == Livery::Coroner || d.livery == Livery::Mail || d.livery == Livery::IceCream ||
                                d.livery == Livery::NewsVan;
    out.tyre = d.style == BodyStyle::Muscle || d.style == BodyStyle::Coupe ? "performance"
               : (d.style == BodyStyle::SUV || d.style == BodyStyle::Pickup) && !emergencyTruck ? "truck"
                                                                                             : "street";
    // Body-on-frame trucks and SUVs: a stiffer cabin; small hatchbacks fold sooner up front.
    out.cabinStrength = d.style == BodyStyle::SUV || d.style == BodyStyle::Pickup ? 1.2f : 1.0f;
    out.crumpleStrength = d.style == BodyStyle::Hatchback ? 0.9f : d.style == BodyStyle::Pickup ? 1.15f : 1.0f;
    const BodyBuilder b(d);
    const BodyDresser dress(d, b);

    // Near: ~2 cm between stations, so seams and light edges are crisp.
    const int nearSeg[SegCount] = {6, 3, 6, 6, 10, 10};
    const int farSeg[SegCount] = {1, 1, 2, 2, 3, 3};
    uint32_t seed = 2166136261u;
    for (char ch : d.make + d.model)
        seed = (seed ^ uint32_t(uint8_t(ch))) * 16777619u;
    {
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
        addInterior(mb, d, b, fine, seed);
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
        addEmergencyKit(mb, d, out, true);
        out.bodyFar = std::move(mb.data());
        orientAll(out.bodyFar);
        // The physics hull wraps the simple body (wheel arches and all).
        for (int i = 0; i < g.stations; i += 2)
            for (int j = 0; j < g.ring; ++j)
                out.physics.hullPoints.push_back(g.pos[size_t(i * g.ring + j)]);
    }
    {
        // The shape in numbers, for the crash structure.
        CarShape& sh = out.shape;
        const BodyGrid g = b.build(40, farSeg);
        for (const Station& st : g.st)
            sh.sections.push_back({st.z, st.halfWidth, st.bottom, st.belt, st.top, st.cabin, st.roofHalf});
        sh.frontAxleZ = b.frontAxleZ();
        sh.rearAxleZ = b.rearAxleZ();
        sh.hoodRearZ = b.zOf(dress.tWB() + 0.03f);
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
    out.wheel = buildWheel(d, false);
    out.wheelFar = buildWheel(d, true);
    splitTyre(out.wheel, d, out.wheelRim, out.tyreFlat);
    splitTyre(out.wheelFar, d, out.wheelRimFar, out.tyreFlatFar);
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
    ps.rimRadius = d.rimRadius + 0.012f; // the lip stands just proud of the rim's nominal size

    out.halfExtents = {d.width * 0.5f, d.roofHeight * 0.5f, d.length * 0.5f};
    out.center = {0.0f, d.roofHeight * 0.5f, 0.0f};
    const float seatZ = b.zOf(dress.tWB()) - 0.75f;
    out.driverSeat = {0.37f, d.clearance + 0.38f, seatZ};
    out.driverDoor = {d.width * 0.5f + 0.55f, 0.0f, seatZ + 0.15f};
    return out;
}

} // namespace sandbox
