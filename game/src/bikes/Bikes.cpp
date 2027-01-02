#include "bikes/Bikes.h"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Vehicle/MotorcycleController.h>
#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>
#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>

#include <algorithm>
#include <cmath>

namespace sandbox::bikes {

using redline::physics::toGlm;
using redline::physics::toJolt;
namespace Layers = redline::physics::Layers;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kG = 9.81f;
constexpr float kAir = 1.2f; // kg/m³ at sea level

float deg(float d) { return d * kPi / 180.0f; }

BikeDesign base(const char* name, const char* maker, const char* style, FrameStyle frame)
{
    BikeDesign d;
    d.name = name;
    d.maker = maker;
    d.style = style;
    d.frame = frame;
    return d;
}

std::vector<BikeDesign> buildCatalogue()
{
    std::vector<BikeDesign> c;
    {
        // Heavy steel step-through dock bike: 3-speed hub, roller brakes, upright rider.
        BikeDesign d = base("Lake Cycle", "Lake Cycle Share", "share bike", FrameStyle::DockBike);
        d.mass = 23.0f;
        d.wheelbase = 1.12f;
        d.frontRadius = d.rearRadius = 0.34f; // 26 in
        d.tyreWidth = 0.05f;
        d.rakeDegrees = 20.0f;
        d.trail = 0.065f;
        d.comHeight = 1.0f;
        d.comForward = -0.13f;
        d.frontTravel = 0.03f;
        d.rearTravel = 0.025f;
        d.maxLeanDegrees = 40.0f;
        d.frontBrakeTorque = 150.0f;
        d.rearBrakeTorque = 110.0f;
        d.dragArea = 0.65f;
        d.rolling = 0.008f;
        d.gears = {1.45f, 1.9f, 2.4f}; // 3-speed hub
        d.saddle = {0.0f, 0.92f, -0.24f};
        d.grips = {0.0f, 1.09f, 0.33f};
        d.barWidth = 0.62f;
        d.bottomBracket = {0.0f, 0.28f, -0.03f};
        d.share = true;
        d.frameColour = {0.09f, 0.42f, 0.78f};
        d.accentColour = {0.95f, 0.95f, 0.95f};
        c.push_back(d);
    }
    {
        BikeDesign d = base("Commuter", "Corso", "hybrid", FrameStyle::Hybrid);
        d.mass = 13.0f;
        d.wheelbase = 1.06f;
        d.frontRadius = d.rearRadius = 0.35f; // 700 x 38c
        d.tyreWidth = 0.038f;
        d.rakeDegrees = 19.0f;
        d.trail = 0.062f;
        d.comHeight = 1.0f;
        d.comForward = -0.1f;
        d.maxLeanDegrees = 44.0f;
        d.frontBrakeTorque = 210.0f;
        d.rearBrakeTorque = 110.0f;
        d.dragArea = 0.5f;
        d.rolling = 0.005f;
        d.gears = {1.2f, 1.45f, 1.7f, 2.0f, 2.35f, 2.75f, 3.2f, 3.65f}; // 44t x 12-36 8-speed
        d.saddle = {0.0f, 0.97f, -0.2f};
        d.grips = {0.0f, 1.04f, 0.42f};
        d.barWidth = 0.6f;
        d.frameColour = {0.12f, 0.14f, 0.15f};
        d.accentColour = {0.85f, 0.45f, 0.1f};
        c.push_back(d);
    }
    {
        BikeDesign d = base("Streetfang", "Streetfang", "BMX", FrameStyle::Bmx);
        d.mass = 11.0f;
        d.wheelbase = 0.96f;
        d.frontRadius = d.rearRadius = 0.255f; // 20 x 2.3
        d.tyreWidth = 0.058f;
        d.rakeDegrees = 15.0f; // 75 deg head
        d.trail = 0.04f;
        d.comHeight = 0.92f;
        d.comForward = -0.06f;
        d.frontTravel = 0.035f;
        d.rearTravel = 0.03f;
        d.maxSteerDegrees = 70.0f;
        d.maxLeanDegrees = 45.0f;
        d.frontBrakeTorque = 0.0f; // brakeless front, a U-brake on the back
        d.rearBrakeTorque = 120.0f;
        d.dragArea = 0.55f;
        d.rolling = 0.009f;
        d.gears = {2.78f}; // 25/9
        d.crankLength = 0.175f;
        d.sprintPower = 680.0f;
        d.saddle = {0.0f, 0.74f, -0.3f};
        d.grips = {0.0f, 1.0f, 0.3f};
        d.barWidth = 0.72f;
        d.bottomBracket = {0.0f, 0.3f, -0.02f};
        d.frameColour = {0.05f, 0.05f, 0.06f};
        d.accentColour = {0.82f, 0.08f, 0.1f};
        c.push_back(d);
    }
    {
        BikeDesign d = base("Trail", "Switchrock", "mountain bike", FrameStyle::Mountain);
        d.mass = 14.5f;
        d.wheelbase = 1.22f;
        d.frontRadius = d.rearRadius = 0.375f; // 29 x 2.4
        d.tyreWidth = 0.06f;
        d.rakeDegrees = 25.0f; // 65 deg head
        d.trail = 0.115f;
        d.comHeight = 1.0f;
        d.comForward = -0.08f;
        d.frontTravel = 0.15f;
        d.rearTravel = 0.14f;
        d.frontHz = 2.0f;
        d.rearHz = 2.2f;
        d.damping = 0.45f;
        d.maxSteerDegrees = 45.0f;
        d.maxLeanDegrees = 48.0f;
        d.frontBrakeTorque = 280.0f; // 4-piston, 203 mm rotor
        d.rearBrakeTorque = 170.0f;
        d.tyreGrip = 1.1f;
        d.dragArea = 0.55f;
        d.rolling = 0.012f;
        d.gears = {0.63f, 0.76f, 0.89f, 1.0f, 1.14f, 1.33f, 1.52f, 1.78f, 2.13f, 2.46f, 2.91f, 3.2f}; // 32t x 10-51
        d.saddle = {0.0f, 1.0f, -0.24f};
        d.grips = {0.0f, 1.1f, 0.4f};
        d.barWidth = 0.78f;
        d.bottomBracket = {0.0f, 0.33f, -0.04f};
        d.frameColour = {0.2f, 0.32f, 0.18f};
        d.accentColour = {0.95f, 0.75f, 0.1f};
        c.push_back(d);
    }
    {
        BikeDesign d = base("Aero", "Velocitron", "road bike", FrameStyle::Road);
        d.mass = 7.9f;
        d.wheelbase = 0.99f;
        d.frontRadius = d.rearRadius = 0.336f; // 700 x 28c
        d.tyreWidth = 0.028f;
        d.rakeDegrees = 17.0f; // 73 deg head
        d.trail = 0.057f;
        d.comHeight = 0.97f;
        d.comForward = -0.05f;
        d.frontTravel = 0.012f;
        d.rearTravel = 0.01f;
        d.frontHz = 4.5f;
        d.rearHz = 4.8f;
        d.maxSteerDegrees = 35.0f;
        d.maxLeanDegrees = 50.0f;
        d.frontBrakeTorque = 240.0f;
        d.rearBrakeTorque = 120.0f;
        d.tyreGrip = 1.05f;
        d.dragArea = 0.32f; // on the drops
        d.rolling = 0.004f;
        d.gears = {1.21f, 1.36f, 1.55f, 1.79f, 2.0f, 2.27f, 2.62f, 3.0f, 3.33f, 3.85f, 4.17f, 4.55f}; // 50/34 x 11-28
        d.cruisePower = 200.0f;
        d.sprintPower = 720.0f;
        d.saddle = {0.0f, 1.02f, -0.2f};
        d.grips = {0.0f, 0.98f, 0.5f};
        d.barWidth = 0.42f;
        d.bottomBracket = {0.0f, 0.27f, -0.02f};
        d.frameColour = {0.75f, 0.06f, 0.08f};
        d.accentColour = {0.06f, 0.06f, 0.07f};
        c.push_back(d);
    }
    {
        // Long-john: a box between the rider and a small front wheel on a long steering linkage.
        BikeDesign d = base("Long-John", "Haulsome", "cargo bike", FrameStyle::CargoBox);
        d.mass = 35.0f;
        d.wheelbase = 1.85f;
        d.frontRadius = 0.255f; // 20 in
        d.rearRadius = 0.34f;   // 26 in
        d.tyreWidth = 0.05f;
        d.rakeDegrees = 21.0f;
        d.trail = 0.06f;
        d.comHeight = 0.88f;
        d.comForward = -0.42f; // the rider sits over the back; the box is empty
        d.frontTravel = 0.03f;
        d.rearTravel = 0.025f;
        d.maxSteerDegrees = 35.0f;
        d.maxLeanDegrees = 38.0f;
        d.frontBrakeTorque = 200.0f;
        d.rearBrakeTorque = 150.0f;
        d.dragArea = 0.7f;
        d.rolling = 0.009f;
        d.gears = {1.1f, 1.3f, 1.55f, 1.8f, 2.1f, 2.45f, 2.75f, 3.05f};
        d.saddle = {0.0f, 0.93f, -0.68f};
        d.grips = {0.0f, 1.08f, -0.22f};
        d.barWidth = 0.64f;
        d.bottomBracket = {0.0f, 0.3f, -0.48f};
        d.frameColour = {0.25f, 0.42f, 0.36f};
        d.accentColour = {0.55f, 0.36f, 0.2f};
        c.push_back(d);
    }
    {
        // The share e-bike: same dock frame, a 250 W hub motor, assist to 32 km/h, a 500 Wh battery.
        BikeDesign d = c[0];
        d.name = "Lake Cycle E";
        d.style = "share e-bike";
        d.kind = BikeKind::EBike;
        d.mass = 30.0f;
        d.comForward = -0.15f;
        d.frontBrakeTorque = 200.0f;
        d.rearBrakeTorque = 140.0f;
        d.assistPower = 250.0f;
        d.assistCutoff = 32.0f / 3.6f;
        d.batteryWh = 500.0f;
        d.frameColour = {0.05f, 0.62f, 0.86f};
        c.push_back(d);
    }
    // --- Stand-up e-scooters (F2). The rider stands on a deck a hand's height off the road; the bars are
    // a T at hip height on a stem raked back a little; a hub motor in the back wheel (both wheels on the
    // performance one). Rental fleets are governed to the city's limit (Shy Town's: 15 mph) and will not
    // start the motor from a standstill: the rider kicks it to a walking pace first.
    auto scooter = [&](const char* name, const char* maker, const char* style, FrameStyle frame) {
        BikeDesign d = base(name, maker, style, frame);
        d.kind = BikeKind::Scooter;
        d.standing = true;
        d.rakeDegrees = 16.0f; // a 74 deg head: quick, a little nervous
        d.trail = 0.035f;
        d.maxSteerDegrees = 35.0f;
        d.maxLeanDegrees = 28.0f; // small tyres and a low deck: it scrapes past this
        d.frontTravel = 0.012f;   // the tyres are the suspension
        d.rearTravel = 0.01f;
        d.frontHz = d.rearHz = 5.0f;
        d.damping = 0.55f;
        d.dragArea = 0.6f; // stood bolt upright
        d.gears = {1.0f};
        d.crankLength = 0.0f;
        d.crankTorqueMax = 0.0f;
        return d;
    };
    // The T-bar sits on top of the stem, which runs up the steering axis from the front axle.
    auto onAxis = [](BikeDesign& d) { d.grips.z = 0.5f * d.wheelbase - std::tan(deg(d.rakeDegrees)) * (d.grips.y - d.frontRadius) - 0.015f; };
    {
        // Skip One: the black share scooter. Cast aluminium frame, 10 in solid-core tyres, a swappable pack.
        BikeDesign d = scooter("One", "Skip", "share e-scooter", FrameStyle::ShareScooter);
        d.mass = 28.0f;
        d.wheelbase = 0.88f;
        d.frontRadius = d.rearRadius = 0.127f; // 10 in
        d.tyreWidth = 0.058f;
        d.comHeight = 0.98f;
        d.comForward = -0.03f;
        d.frontBrakeTorque = 42.0f; // a drum in the front hub
        d.rearBrakeTorque = 28.0f;  // the motor braking (regen) and a fender stamp
        d.rolling = 0.01f;
        d.motorPower = 350.0f;
        d.motorPeak = 350.0f; // a rental has no sport mode
        d.motorForce = 240.0f;
        d.topSpeed = 15.0f * 0.44704f;
        d.batteryWh = 470.0f;
        d.kickStart = 1.35f; // 3 mph
        d.deckHeight = 0.15f;
        d.deckFront = 0.15f;
        d.deckRear = -0.15f;
        d.saddle = {0.0f, 0.15f + 0.98f, -0.04f};
        d.grips = {0.0f, 1.15f, 0.0f};
        d.barWidth = 0.54f;
        d.share = true;
        d.frameColour = {0.12f, 0.13f, 0.14f};
        d.accentColour = {0.25f, 0.68f, 0.96f};
        onAxis(d);
        c.push_back(d);
    }
    {
        // Verde Gen 4: the green one. Bigger 11 in tyres, dual brakes, a wide textured deck, a double stand.
        BikeDesign d = scooter("Gen 4", "Verde", "share e-scooter", FrameStyle::ShareScooter);
        d.mass = 33.0f;
        d.wheelbase = 0.93f;
        d.frontRadius = d.rearRadius = 0.14f; // 11 in
        d.tyreWidth = 0.065f;
        d.comHeight = 0.99f;
        d.comForward = -0.03f;
        d.frontBrakeTorque = 55.0f;
        d.rearBrakeTorque = 38.0f;
        d.rolling = 0.009f;
        d.motorPower = 350.0f;
        d.motorPeak = 350.0f;
        d.motorForce = 260.0f;
        d.topSpeed = 15.0f * 0.44704f;
        d.batteryWh = 550.0f;
        d.kickStart = 1.35f;
        d.deckHeight = 0.17f;
        d.deckFront = 0.16f;
        d.deckRear = -0.17f;
        d.saddle = {0.0f, 0.17f + 0.98f, -0.04f};
        d.grips = {0.0f, 1.17f, 0.0f};
        d.barWidth = 0.56f;
        d.share = true;
        d.frameColour = {0.33f, 0.78f, 0.18f};
        d.accentColour = {0.96f, 0.97f, 0.95f};
        onAxis(d);
        c.push_back(d);
    }
    {
        // Ferro Max: the commuter everyone owns. 19 kg, 10 in tubeless tyres, a 551 Wh pack in the deck,
        // the motor in the back wheel; 18.6 mph in sport mode, a little slower in drive.
        BikeDesign d = scooter("Max", "Ferro", "folding e-scooter", FrameStyle::FoldingScooter);
        d.mass = 19.1f;
        d.wheelbase = 0.84f;
        d.frontRadius = d.rearRadius = 0.127f;
        d.tyreWidth = 0.06f;
        d.frontTravel = 0.015f;
        d.rearTravel = 0.013f; // pneumatic: a touch softer than the rentals' solid tyres
        d.comHeight = 0.97f;
        d.comForward = -0.02f;
        d.frontBrakeTorque = 40.0f; // front drum
        d.rearBrakeTorque = 26.0f;  // electronic brake in the motor
        d.rolling = 0.008f;
        d.motorPower = 350.0f;
        d.motorPeak = 700.0f;
        d.motorForce = 230.0f;
        d.topSpeed = 30.0f / 3.6f;
        d.cruiseTopSpeed = 20.0f / 3.6f; // "D" mode
        d.batteryWh = 551.0f;
        d.kickStart = 0.85f;
        d.deckHeight = 0.15f;
        d.deckFront = 0.13f;
        d.deckRear = -0.15f;
        d.saddle = {0.0f, 0.15f + 0.98f, -0.04f};
        d.grips = {0.0f, 1.17f, 0.0f};
        d.barWidth = 0.47f;
        d.frameColour = {0.2f, 0.21f, 0.22f};
        d.accentColour = {0.86f, 0.14f, 0.1f};
        onAxis(d);
        c.push_back(d);
    }
    {
        // Twinbolt: a motor in each wheel, swingarms on springs both ends, hydraulic discs, a wide grip-taped
        // deck and a 60 V pack: 40 mph with the rider tucked behind the bars.
        BikeDesign d = scooter("Thunderclap", "Twinbolt", "dual-motor e-scooter", FrameStyle::DualScooter);
        d.mass = 41.0f;
        d.wheelbase = 1.02f;
        d.frontRadius = d.rearRadius = 0.142f; // 11 in, wide
        d.tyreWidth = 0.09f;
        d.rakeDegrees = 18.0f;
        d.trail = 0.05f;
        d.maxLeanDegrees = 36.0f;
        d.frontTravel = 0.07f;
        d.rearTravel = 0.06f;
        d.frontHz = 2.6f;
        d.rearHz = 2.8f;
        d.damping = 0.45f;
        d.comHeight = 0.98f;
        d.comForward = 0.02f;
        d.frontBrakeTorque = 120.0f; // hydraulic discs, 160 mm
        d.rearBrakeTorque = 95.0f;
        d.tyreGrip = 1.08f;
        d.rolling = 0.01f;
        d.motorPower = 2000.0f;
        d.motorPeak = 5400.0f;
        d.motorForce = 640.0f;
        d.motorWheels = 2;
        d.topSpeed = 65.0f / 3.6f;
        d.cruiseTopSpeed = 40.0f / 3.6f; // single-motor eco; Shift wakes the second motor and the full current
        d.batteryWh = 1560.0f;
        d.kickStart = 0.0f;
        d.deckHeight = 0.22f;
        d.deckFront = 0.18f;
        d.deckRear = -0.2f;
        d.saddle = {0.0f, 0.22f + 0.96f, -0.03f};
        d.grips = {0.0f, 1.2f, 0.0f};
        d.barWidth = 0.64f;
        d.frameColour = {0.06f, 0.06f, 0.07f};
        d.accentColour = {0.98f, 0.47f, 0.05f};
        onAxis(d);
        c.push_back(d);
    }
    {
        // Kickline kick scooter: 200 mm polyurethane wheels, no motor, a spring fender brake under the heel.
        BikeDesign d = scooter("A5 Lux", "Kickline", "kick scooter", FrameStyle::KickScooter);
        d.mass = 4.3f;
        d.wheelbase = 0.72f;
        d.frontRadius = d.rearRadius = 0.1f;
        d.tyreWidth = 0.03f;
        d.frontTravel = 0.004f;
        d.rearTravel = 0.004f;
        d.frontHz = d.rearHz = 8.0f;
        d.comHeight = 0.95f;
        d.comForward = -0.02f;
        d.frontBrakeTorque = 0.0f;
        d.rearBrakeTorque = 16.0f; // the heel on the fender
        d.tyreGrip = 0.85f;        // urethane on concrete
        d.rolling = 0.011f;
        d.deckHeight = 0.1f;
        d.deckFront = 0.1f;
        d.deckRear = -0.13f;
        d.saddle = {0.0f, 0.1f + 0.98f, -0.04f};
        d.grips = {0.0f, 1.02f, 0.0f};
        d.barWidth = 0.46f;
        d.frameColour = {0.74f, 0.75f, 0.77f};
        d.accentColour = {0.85f, 0.08f, 0.09f};
        onAxis(d);
        c.push_back(d);
    }
    {
        // Hauler 20: a fat-tyre utility e-bike on 20 x 3.3 in tyres, a 750 W rear hub and a thumb throttle
        // (US class 2: the motor stops helping at 20 mph), a rack and a 672 Wh pack on the down tube.
        BikeDesign d = c[size_t(BikeModel::PedaltonCommuter)];
        d.name = "Hauler 20";
        d.maker = "Lakeline";
        d.style = "utility e-bike";
        d.kind = BikeKind::EBike;
        d.mass = 30.0f;
        d.wheelbase = 1.2f;
        d.frontRadius = d.rearRadius = 0.296f; // 20 in rim, 3.3 in tyre
        d.tyreWidth = 0.084f;
        d.frontTravel = 0.02f;
        d.rearTravel = 0.02f;
        d.frontHz = 3.4f;
        d.rearHz = 3.4f;
        d.comHeight = 0.97f;
        d.comForward = -0.14f;
        d.tyreGrip = 1.05f;
        d.rolling = 0.012f;
        d.frontBrakeTorque = 200.0f;
        d.rearBrakeTorque = 150.0f;
        d.gears = {1.75f, 2.05f, 2.4f, 2.8f, 3.25f, 3.75f, 4.3f}; // 48t x 11-28 on a small wheel
        d.assistPower = 750.0f;
        d.assistCutoff = 20.0f * 0.44704f;
        d.throttle = true;
        d.batteryWh = 672.0f;
        d.saddle = {0.0f, 0.93f, -0.3f};
        d.grips = {0.0f, 1.07f, 0.3f};
        d.barWidth = 0.62f;
        d.bottomBracket = {0.0f, 0.3f, -0.06f};
        d.frameColour = {0.36f, 0.4f, 0.27f};
        d.accentColour = {0.92f, 0.62f, 0.12f};
        c.push_back(d);
    }
    {
        // Trail E: the trail bike with a mid-drive that multiplies the rider's own effort (US class 1).
        BikeDesign d = c[size_t(BikeModel::SwitchrockTrail)];
        d.name = "Trail E";
        d.maker = "Northbranch";
        d.style = "e-mountain bike";
        d.kind = BikeKind::EBike;
        d.mass = 22.5f;
        d.comHeight = 0.98f;
        d.assistPower = 560.0f;
        d.assistCutoff = 20.0f * 0.44704f;
        d.batteryWh = 700.0f;
        d.frameColour = {0.42f, 0.1f, 0.12f};
        d.accentColour = {0.9f, 0.9f, 0.88f};
        c.push_back(d);
    }
    // --- Fleet F3: engines. Numbers from each class's real benchmarks (manufacturer spec sheets and
    // dyno tests): crank torque curves, gearing, weights, geometry. Rolling radius = half the rim + the
    // tyre's section height (width x aspect ratio). ---
    auto moto = [&](const char* name, const char* maker, const char* style, FrameStyle frame, BikeKind kind) {
        BikeDesign d = base(name, maker, style, frame);
        d.kind = kind;
        d.riderMass = 80.0f;    // rider in boots, jacket and helmet
        d.rolling = 0.016f;     // motorcycle tyres at road pressures
        d.damping = 0.5f;
        d.gears = {1.0f};       // (bicycle gearing: unused)
        d.crankTorqueMax = 0.0f;
        d.cruisePower = d.sprintPower = 0.0f;
        return d;
    };
    auto tyre = [](float rimInches, float widthMm, float aspect) { return 0.5f * rimInches * 0.0254f + widthMm * 0.001f * aspect; };
    {
        // Aurelia Lucca 125: the classic Italian-style 125 scooter. Pressed-steel monocoque, 11/12 in wheels,
        // air-cooled single on a swinging engine unit, CVT. 7.8 kW at 7700, 10.4 Nm at 6500, ~125 kg wet.
        BikeDesign d = moto("Lucca 125", "Aurelia", "scooter", FrameStyle::StepThrough, BikeKind::Moped);
        d.engine = EngineLayout::Single;
        d.cylinders = 1;
        d.displacement = 124.0f;
        d.mass = 125.0f;
        d.wheelbase = 1.34f;
        d.frontRadius = tyre(11.0f, 110.0f, 0.7f);
        d.frontRimInches = 11.0f;
        d.frontTyreWidth = 0.110f;
        d.rearRadius = tyre(12.0f, 120.0f, 0.7f);
        d.rearRimInches = 12.0f;
        d.tyreWidth = 0.115f;
        d.rakeDegrees = 27.0f;
        d.trail = 0.08f;
        d.comHeight = 0.76f;
        d.comForward = -0.12f;
        d.bikeComHeight = 0.45f;
        d.frontTravel = 0.08f;
        d.rearTravel = 0.08f;
        d.maxSteerDegrees = 38.0f;
        d.maxLeanDegrees = 40.0f;
        d.frontBrakeTorque = 340.0f; // 200 mm disc
        d.rearBrakeTorque = 200.0f;  // 140 mm drum
        d.tyreGrip = 1.0f;
        d.dragArea = 0.6f;
        d.torqueCurve = {{1500, 5.5f}, {2500, 7.2f}, {3500, 8.6f}, {5000, 9.8f}, {6500, 10.4f}, {7700, 9.7f}, {8700, 7.6f}, {9300, 6.0f}};
        d.idleRpm = 1700.0f;
        d.redlineRpm = 9000.0f;
        d.limiterRpm = 9400.0f;
        d.cvt = true;
        d.clutchInRpm = 3300.0f;
        d.cvtRpm = 7300.0f;
        d.cvtLow = 24.5f; // variator low x the reduction gears in the engine unit's hub
        d.cvtHigh = 7.6f;
        d.gearRatios = {1.0f};
        d.driveEfficiency = 0.84f;
        d.engineBraking = 4.0f; // a scooter freewheels: the centrifugal clutch lets go
        d.abs = true;
        d.saddle = {0.0f, 0.87f, -0.22f};
        d.grips = {0.0f, 1.02f, 0.4f};
        d.barWidth = 0.7f;
        d.pegs = {0.12f, 0.32f, 0.22f}; // the floorboard
        d.pillion = true;
        d.frameColour = {0.62f, 0.82f, 0.74f}; // pastel mint
        d.accentColour = {0.85f, 0.83f, 0.78f};
        c.push_back(d);
    }
    {
        // Takara Raiden 1000: the litre superbike. Crossplane inline-four, 146 kW at 13,500, 112 Nm at 11,500,
        // 203 kg wet, 1405 mm wheelbase, 24 deg / 102 mm, 6-speed with a quickshifter, launch, wheelie and
        // traction control, the 299 km/h gentleman's limit.
        BikeDesign d = moto("Raiden 1000", "Takara", "superbike", FrameStyle::Supersport, BikeKind::Motorbike);
        d.engine = EngineLayout::InlineFour;
        d.cylinders = 4;
        d.displacement = 998.0f;
        d.mass = 203.0f;
        d.wheelbase = 1.405f;
        d.frontRadius = tyre(17.0f, 120.0f, 0.7f);
        d.frontRimInches = 17.0f;
        d.frontTyreWidth = 0.120f;
        d.rearRadius = tyre(17.0f, 190.0f, 0.55f);
        d.rearRimInches = 17.0f;
        d.tyreWidth = 0.19f;
        d.rakeDegrees = 24.0f;
        d.trail = 0.102f;
        d.comHeight = 0.7f;
        d.comForward = 0.03f;
        d.bikeComHeight = 0.57f;
        d.frontTravel = 0.12f;
        d.rearTravel = 0.12f;
        d.maxSteerDegrees = 27.0f;
        d.maxLeanDegrees = 55.0f;
        d.frontBrakeTorque = 1050.0f; // twin 320 mm discs, radial four-pots
        d.rearBrakeTorque = 300.0f;
        d.tyreGrip = 1.3f;            // warm sport tyres
        d.dragArea = 0.44f;           // sat up; tucked (Shift) it is ~0.31
        d.torqueCurve = {{1250, 42.0f}, {2000, 52.0f}, {4000, 72.0f}, {6000, 80.0f}, {8000, 90.0f}, {9000, 95.0f},
                         {10000, 104.0f}, {11500, 112.4f}, {12500, 109.0f}, {13500, 103.3f}, {14000, 97.0f}, {14500, 84.0f}};
        d.idleRpm = 1250.0f;
        d.redlineRpm = 13750.0f;
        d.limiterRpm = 14200.0f;
        d.gearRatios = {2.6f, 2.176f, 1.842f, 1.578f, 1.39f, 1.25f};
        d.primaryRatio = 1.634f;
        d.finalRatio = 41.0f / 16.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 8500.0f;
        d.engineBraking = 22.0f; // the slipper clutch takes the worst of it
        d.shiftTime = 0.06f;
        d.quickshifter = true;
        d.abs = true;
        d.wheelieControl = true;
        d.speedLimiter = 299.0f / 3.6f;
        d.saddle = {0.0f, 0.92f, -0.14f};
        d.grips = {0.0f, 0.86f, 0.41f};
        d.barWidth = 0.66f;
        d.pegs = {0.17f, 0.42f, -0.27f};
        d.pillion = true;
        d.frameColour = {0.05f, 0.16f, 0.55f}; // racing blue
        d.accentColour = {0.92f, 0.92f, 0.94f};
        c.push_back(d);
    }
    {
        // Takara Tora 400: the A2 starter sportbike. Parallel twin, 36 kW at 10,000, 38 Nm at 8000,
        // 166 kg wet, 1370 mm, 24.7 deg / 92 mm; 6-speed 2.929 / 2.056 / 1.619 / 1.333 / 1.154 / 1.037,
        // primary 2.219, final 41/14.
        BikeDesign d = moto("Tora 400", "Takara", "sport bike", FrameStyle::Supersport, BikeKind::Motorbike);
        d.engine = EngineLayout::ParallelTwin;
        d.cylinders = 2;
        d.displacement = 399.0f;
        d.mass = 166.0f;
        d.wheelbase = 1.37f;
        d.frontRadius = tyre(17.0f, 110.0f, 0.7f);
        d.frontRimInches = 17.0f;
        d.frontTyreWidth = 0.110f;
        d.rearRadius = tyre(17.0f, 150.0f, 0.6f);
        d.rearRimInches = 17.0f;
        d.tyreWidth = 0.15f;
        d.rakeDegrees = 24.7f;
        d.trail = 0.092f;
        d.comHeight = 0.72f;
        d.comForward = 0.0f;
        d.bikeComHeight = 0.55f;
        d.frontTravel = 0.12f;
        d.rearTravel = 0.13f;
        d.maxSteerDegrees = 30.0f;
        d.maxLeanDegrees = 50.0f;
        d.frontBrakeTorque = 620.0f; // one 310 mm disc
        d.rearBrakeTorque = 230.0f;
        d.tyreGrip = 1.15f;
        d.dragArea = 0.5f;
        d.torqueCurve = {{1300, 18.0f}, {2000, 22.0f}, {4000, 30.0f}, {6000, 35.0f}, {8000, 38.0f}, {9000, 37.0f},
                         {10000, 34.4f}, {11000, 30.5f}, {12000, 25.5f}, {12600, 22.0f}};
        d.idleRpm = 1300.0f;
        d.redlineRpm = 12000.0f;
        d.limiterRpm = 12500.0f;
        d.gearRatios = {2.929f, 2.056f, 1.619f, 1.333f, 1.154f, 1.037f};
        d.primaryRatio = 2.219f;
        d.finalRatio = 41.0f / 14.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 6500.0f;
        d.engineBraking = 9.0f;
        d.shiftTime = 0.22f;
        d.abs = true;
        d.saddle = {0.0f, 0.87f, -0.16f};
        d.grips = {0.0f, 0.93f, 0.39f};
        d.barWidth = 0.68f;
        d.pegs = {0.16f, 0.37f, -0.22f};
        d.pillion = true;
        d.frameColour = {0.3f, 0.62f, 0.08f}; // lime
        d.accentColour = {0.06f, 0.06f, 0.07f};
        c.push_back(d);
    }
    {
        // Ravelli Bestia 937: the naked Italian. 937 cc 11-degree L-twin, 82 kW at 9250, 93 Nm at 6500,
        // 188 kg wet, 1474 mm, 24 deg / 93 mm; quickshifter up and down, cornering ABS, wheelie control.
        BikeDesign d = moto("Bestia 937", "Ravelli", "naked", FrameStyle::Naked, BikeKind::Motorbike);
        d.engine = EngineLayout::VTwin;
        d.cylinders = 2;
        d.displacement = 937.0f;
        d.mass = 188.0f;
        d.wheelbase = 1.474f;
        d.frontRadius = tyre(17.0f, 120.0f, 0.7f);
        d.frontRimInches = 17.0f;
        d.frontTyreWidth = 0.120f;
        d.rearRadius = tyre(17.0f, 180.0f, 0.55f);
        d.rearRimInches = 17.0f;
        d.tyreWidth = 0.18f;
        d.rakeDegrees = 24.0f;
        d.trail = 0.093f;
        d.comHeight = 0.73f;
        d.comForward = 0.0f;
        d.bikeComHeight = 0.56f;
        d.frontTravel = 0.13f;
        d.rearTravel = 0.14f;
        d.maxSteerDegrees = 32.0f;
        d.maxLeanDegrees = 52.0f;
        d.frontBrakeTorque = 980.0f;
        d.rearBrakeTorque = 280.0f;
        d.tyreGrip = 1.25f;
        d.dragArea = 0.56f; // upright on a wide bar, no screen
        d.torqueCurve = {{1300, 45.0f}, {2000, 55.0f}, {3000, 70.0f}, {4000, 80.0f}, {5000, 86.0f}, {6500, 93.0f},
                         {7500, 91.0f}, {8500, 88.0f}, {9250, 84.7f}, {10000, 76.0f}, {10700, 66.0f}};
        d.idleRpm = 1300.0f;
        d.redlineRpm = 10250.0f;
        d.limiterRpm = 10600.0f;
        d.gearRatios = {37.0f / 15.0f, 30.0f / 17.0f, 28.0f / 20.0f, 26.0f / 22.0f, 24.0f / 23.0f, 23.0f / 24.0f};
        d.primaryRatio = 61.0f / 33.0f;
        d.finalRatio = 43.0f / 15.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 6000.0f;
        d.engineBraking = 26.0f; // a big twin's compression
        d.shiftTime = 0.07f;
        d.quickshifter = true;
        d.abs = true;
        d.wheelieControl = true;
        d.saddle = {0.0f, 0.9f, -0.15f};
        d.grips = {0.0f, 1.02f, 0.34f};
        d.barWidth = 0.78f;
        d.pegs = {0.16f, 0.38f, -0.2f};
        d.pillion = true;
        d.frameColour = {0.72f, 0.04f, 0.03f}; // Italian red
        d.accentColour = {0.08f, 0.08f, 0.09f};
        c.push_back(d);
    }
    {
        // Bancroft Prairie 1868: the big American bagger. 1868 cc 45-degree pushrod V-twin, ~160 Nm at 3000,
        // 70 kW at 5000, 375 kg, 1625 mm, 29 deg / 170 mm, floorboards that scrape at ~31 deg, a belt drive,
        // 6-speed (overall 9.6 in first to 2.875 in sixth).
        BikeDesign d = moto("Prairie 1868", "Bancroft", "bagger", FrameStyle::Cruiser, BikeKind::Motorbike);
        d.engine = EngineLayout::VTwin;
        d.cylinders = 2;
        d.displacement = 1868.0f;
        d.mass = 375.0f;
        d.wheelbase = 1.625f;
        d.frontRadius = tyre(17.0f, 130.0f, 0.8f);
        d.frontRimInches = 17.0f;
        d.frontTyreWidth = 0.130f;
        d.rearRadius = tyre(16.0f, 180.0f, 0.65f);
        d.rearRimInches = 16.0f;
        d.tyreWidth = 0.18f;
        d.rakeDegrees = 29.0f;
        d.trail = 0.17f;
        d.comHeight = 0.62f;
        d.comForward = -0.08f;
        d.bikeComHeight = 0.52f;
        d.frontTravel = 0.117f;
        d.rearTravel = 0.06f;
        d.maxSteerDegrees = 38.0f;
        d.maxLeanDegrees = 31.0f; // the floorboards touch down
        d.frontBrakeTorque = 1100.0f;
        d.rearBrakeTorque = 520.0f;
        d.tyreGrip = 1.05f;
        d.dragArea = 0.85f; // a batwing fairing, but a big upright rider and bags
        d.torqueCurve = {{850, 105.0f}, {1000, 118.0f}, {1750, 140.0f}, {2500, 155.0f}, {3000, 160.0f}, {3500, 158.0f},
                         {4000, 150.0f}, {4500, 142.0f}, {5000, 133.0f}, {5500, 120.0f}, {5800, 108.0f}};
        d.idleRpm = 850.0f;
        d.redlineRpm = 5500.0f;
        d.limiterRpm = 5700.0f;
        d.gearRatios = {3.34f, 2.31f, 1.72f, 1.39f, 1.19f, 1.0f};
        d.primaryRatio = 46.0f / 34.0f;
        d.finalRatio = 68.0f / 32.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 2200.0f;
        d.engineBraking = 38.0f;
        d.shiftTime = 0.38f; // a clunk into each gear
        d.abs = true;
        d.beltDrive = true;
        d.saddle = {0.0f, 0.78f, -0.28f};
        d.grips = {0.0f, 1.07f, 0.24f};
        d.barWidth = 0.84f;
        d.pegs = {0.25f, 0.3f, 0.24f}; // floorboards, forward
        d.pillion = true;
        d.panniers = true;
        d.frameColour = {0.04f, 0.04f, 0.045f}; // vivid black
        d.accentColour = {0.82f, 0.82f, 0.84f};
        c.push_back(d);
    }
    {
        // Hartmann Alpen T 1250: the long-distance tourer. 1254 cc boxer with variable cam timing, 100 kW at 7750,
        // 143 Nm at 6250, 279 kg, 1485 mm, 116 mm trail, shaft drive, a tall screen, cases and a top box.
        BikeDesign d = moto("Alpen T 1250", "Hartmann", "tourer", FrameStyle::Tourer, BikeKind::Motorbike);
        d.engine = EngineLayout::Boxer;
        d.cylinders = 2;
        d.displacement = 1254.0f;
        d.mass = 279.0f;
        d.wheelbase = 1.485f;
        d.frontRadius = tyre(17.0f, 120.0f, 0.7f);
        d.frontRimInches = 17.0f;
        d.frontTyreWidth = 0.120f;
        d.rearRadius = tyre(17.0f, 180.0f, 0.55f);
        d.rearRimInches = 17.0f;
        d.tyreWidth = 0.18f;
        d.rakeDegrees = 25.9f;
        d.trail = 0.116f;
        d.comHeight = 0.74f;
        d.comForward = 0.0f;
        d.bikeComHeight = 0.56f;
        d.frontTravel = 0.12f;
        d.rearTravel = 0.136f;
        d.maxSteerDegrees = 33.0f;
        d.maxLeanDegrees = 46.0f;
        d.frontBrakeTorque = 1050.0f;
        d.rearBrakeTorque = 400.0f;
        d.tyreGrip = 1.2f;
        d.dragArea = 0.6f; // the fairing and screen do a lot of work (for a bike this size)
        d.torqueCurve = {{1000, 82.0f}, {1500, 95.0f}, {2500, 115.0f}, {3500, 125.0f}, {4500, 132.0f}, {5500, 139.0f},
                         {6250, 143.0f}, {7000, 134.0f}, {7750, 123.0f}, {8500, 108.0f}, {9200, 94.0f}};
        d.idleRpm = 1000.0f;
        d.redlineRpm = 9000.0f;
        d.limiterRpm = 9200.0f;
        d.gearRatios = {2.438f, 1.714f, 1.296f, 1.059f, 0.906f, 0.794f};
        d.primaryRatio = 1.65f;
        d.finalRatio = 2.91f;
        d.driveEfficiency = 0.9f;
        d.launchRpm = 4000.0f;
        d.engineBraking = 24.0f;
        d.shiftTime = 0.08f;
        d.quickshifter = true; // "shift assistant"
        d.abs = true;
        d.shaftDrive = true;
        d.saddle = {0.0f, 0.88f, -0.2f};
        d.grips = {0.0f, 1.08f, 0.32f};
        d.barWidth = 0.8f;
        d.pegs = {0.18f, 0.35f, -0.12f};
        d.pillion = true;
        d.panniers = true;
        d.topBox = true;
        d.frameColour = {0.55f, 0.56f, 0.58f}; // silver
        d.accentColour = {0.08f, 0.09f, 0.1f};
        c.push_back(d);
    }
    {
        // The same tourer in police dress: light bars front and rear, siren, radio, a heavier battery.
        BikeDesign d = c[size_t(BikeModel::BavariaRT)];
        d.name = "RT 1250 Police";
        d.style = "police bike";
        d.mass += 24.0f;
        d.police = true;
        d.frameColour = {0.94f, 0.94f, 0.95f};
        d.accentColour = {0.05f, 0.12f, 0.42f};
        c.push_back(d);
    }
    {
        // Takara MX 450: a motocross bike. 450 cc single, 39 kW at 9100, 48 Nm at 6600 (rear-wheel dyno),
        // ~111 kg ready to ride, 1480 mm, 27 deg / 114 mm, 310 mm of travel each end, 5-speed, no lights.
        BikeDesign d = moto("MX 450", "Takara", "motocross", FrameStyle::Motocross, BikeKind::DirtBike);
        d.engine = EngineLayout::Single;
        d.cylinders = 1;
        d.displacement = 450.0f;
        d.mass = 111.0f;
        d.wheelbase = 1.48f;
        d.frontRadius = tyre(21.0f, 80.0f, 1.0f);
        d.frontRimInches = 21.0f;
        d.frontTyreWidth = 0.080f;
        d.rearRadius = tyre(19.0f, 110.0f, 0.9f);
        d.rearRimInches = 19.0f;
        d.tyreWidth = 0.11f;
        d.rakeDegrees = 27.2f;
        d.trail = 0.114f;
        d.comHeight = 0.84f;
        d.comForward = 0.01f; // the rider sits forward, right up on the tank
        d.bikeComHeight = 0.62f;
        d.frontTravel = 0.31f;
        d.rearTravel = 0.315f;
        d.damping = 0.6f;
        d.maxSteerDegrees = 42.0f;
        d.maxLeanDegrees = 45.0f;
        d.frontBrakeTorque = 480.0f; // one 260 mm disc
        d.rearBrakeTorque = 260.0f;  // locks easily: that's how a dirt bike slides round a turn
        d.tyreGrip = 0.95f;          // knobblies on tarmac
        d.dragArea = 0.62f;
        d.torqueCurve = {{1800, 28.0f}, {3500, 38.0f}, {5000, 44.0f}, {6600, 47.6f}, {8000, 45.0f}, {9100, 41.0f},
                         {10000, 36.0f}, {11000, 29.0f}, {11600, 24.0f}};
        d.idleRpm = 1800.0f;
        d.redlineRpm = 11000.0f;
        d.limiterRpm = 11500.0f;
        d.gearRatios = {1.857f, 1.5f, 1.235f, 1.045f, 0.913f};
        d.primaryRatio = 2.792f;
        d.finalRatio = 49.0f / 13.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 7000.0f;
        d.engineBraking = 18.0f;
        d.shiftTime = 0.14f; // clutchless upshifts, the way racers do
        d.knobbly = true;
        d.saddle = {0.0f, 1.05f, -0.1f};
        d.grips = {0.0f, 1.12f, 0.31f};
        d.barWidth = 0.81f;
        d.pegs = {0.18f, 0.42f, -0.06f};
        d.frameColour = {0.82f, 0.06f, 0.05f};
        d.accentColour = {0.95f, 0.95f, 0.95f};
        c.push_back(d);
    }
    {
        // Volkmar Enduro 300: a two-stroke enduro plated for the road. Little low down, then it comes on the pipe
        // at ~6000 and screams to 9500; ~35 kW, ~112 kg with fuel, 6-speed, lights, mirrors, a plate.
        BikeDesign d = moto("Enduro 300", "Volkmar", "enduro", FrameStyle::Enduro, BikeKind::DirtBike);
        d.engine = EngineLayout::TwoStroke;
        d.cylinders = 1;
        d.displacement = 293.0f;
        d.mass = 112.0f;
        d.wheelbase = 1.487f;
        d.frontRadius = tyre(21.0f, 90.0f, 0.9f);
        d.frontRimInches = 21.0f;
        d.frontTyreWidth = 0.090f;
        d.rearRadius = tyre(18.0f, 140.0f, 0.8f);
        d.rearRimInches = 18.0f;
        d.tyreWidth = 0.14f;
        d.rakeDegrees = 26.5f;
        d.trail = 0.11f;
        d.comHeight = 0.83f;
        d.comForward = 0.01f;
        d.bikeComHeight = 0.6f;
        d.frontTravel = 0.3f;
        d.rearTravel = 0.31f;
        d.damping = 0.6f;
        d.maxSteerDegrees = 42.0f;
        d.maxLeanDegrees = 45.0f;
        d.frontBrakeTorque = 460.0f;
        d.rearBrakeTorque = 250.0f;
        d.tyreGrip = 0.95f;
        d.dragArea = 0.62f;
        d.torqueCurve = {{1500, 14.0f}, {2500, 19.0f}, {3500, 25.0f}, {5000, 34.0f}, {6000, 40.0f}, {7000, 43.0f}, {8000, 42.0f},
                         {8500, 38.0f}, {9500, 30.0f}, {10200, 22.0f}};
        d.idleRpm = 1500.0f;
        d.redlineRpm = 9500.0f;
        d.limiterRpm = 10200.0f;
        d.gearRatios = {2.0f, 1.625f, 1.3f, 1.05f, 0.85f, 0.72f};
        d.primaryRatio = 72.0f / 26.0f;
        d.finalRatio = 50.0f / 14.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 6000.0f;
        d.engineBraking = 7.0f; // a two-stroke hardly holds you back
        d.shiftTime = 0.14f;
        d.knobbly = true;
        d.saddle = {0.0f, 1.03f, -0.11f};
        d.grips = {0.0f, 1.11f, 0.32f};
        d.barWidth = 0.8f;
        d.pegs = {0.18f, 0.41f, -0.06f};
        d.frameColour = {0.95f, 0.42f, 0.02f}; // orange
        d.accentColour = {0.12f, 0.16f, 0.32f};
        c.push_back(d);
    }
    {
        // Takara Pup 125: the 125 cc mini bike. Air-cooled single, 7.2 kW at 7250, 10.8 Nm at 5500, 103 kg,
        // 1200 mm, 25 deg / 84 mm, 12 in wheels, 5-speed, chain 15/38.
        BikeDesign d = moto("Pup 125", "Takara", "mini bike", FrameStyle::MiniBike, BikeKind::Motorbike);
        d.engine = EngineLayout::Single;
        d.cylinders = 1;
        d.displacement = 124.0f;
        d.mass = 103.0f;
        d.wheelbase = 1.2f;
        d.frontRadius = tyre(12.0f, 120.0f, 0.7f);
        d.frontRimInches = 12.0f;
        d.frontTyreWidth = 0.120f;
        d.rearRadius = tyre(12.0f, 130.0f, 0.7f);
        d.rearRimInches = 12.0f;
        d.tyreWidth = 0.125f;
        d.rakeDegrees = 25.0f;
        d.trail = 0.084f;
        d.comHeight = 0.74f;
        d.comForward = -0.05f;
        d.bikeComHeight = 0.45f;
        d.frontTravel = 0.1f;
        d.rearTravel = 0.105f;
        d.maxSteerDegrees = 38.0f;
        d.maxLeanDegrees = 42.0f;
        d.frontBrakeTorque = 300.0f;
        d.rearBrakeTorque = 150.0f;
        d.tyreGrip = 1.05f;
        d.dragArea = 0.55f;
        d.torqueCurve = {{1400, 6.5f}, {2000, 7.5f}, {3500, 9.5f}, {5500, 10.8f}, {6500, 10.3f}, {7250, 9.5f}, {8000, 8.2f}, {9000, 6.4f}};
        d.idleRpm = 1400.0f;
        d.redlineRpm = 8500.0f;
        d.limiterRpm = 9000.0f;
        d.gearRatios = {2.5f, 1.55f, 1.15f, 0.923f, 0.793f};
        d.primaryRatio = 3.35f;
        d.finalRatio = 38.0f / 15.0f;
        d.driveEfficiency = 0.92f;
        d.launchRpm = 5000.0f;
        d.engineBraking = 4.5f;
        d.shiftTime = 0.24f;
        d.abs = true;
        d.saddle = {0.0f, 0.83f, -0.14f};
        d.grips = {0.0f, 1.0f, 0.31f};
        d.barWidth = 0.72f;
        d.pegs = {0.15f, 0.3f, -0.1f};
        d.pillion = true;
        d.frameColour = {0.95f, 0.78f, 0.05f}; // yellow
        d.accentColour = {0.07f, 0.07f, 0.08f};
        c.push_back(d);
    }
    {
        // Ampere SR Volt: the electric naked. A 190 Nm motor (flat to ~4100 rpm, then 82 kW of constant power),
        // one belt ratio (90/20), 17.3 kWh, 226 kg, regen on a closed throttle, silent but for the whine.
        BikeDesign d = moto("SR Volt", "Ampere", "electric naked", FrameStyle::ElectricNaked, BikeKind::Motorbike);
        d.engine = EngineLayout::Electric;
        d.mass = 226.0f;
        d.wheelbase = 1.45f;
        d.frontRadius = tyre(17.0f, 120.0f, 0.7f);
        d.frontRimInches = 17.0f;
        d.frontTyreWidth = 0.120f;
        d.rearRadius = tyre(17.0f, 180.0f, 0.55f);
        d.rearRimInches = 17.0f;
        d.tyreWidth = 0.18f;
        d.rakeDegrees = 24.5f;
        d.trail = 0.096f;
        d.comHeight = 0.71f;
        d.comForward = 0.0f;
        d.bikeComHeight = 0.55f;
        d.frontTravel = 0.12f;
        d.rearTravel = 0.14f;
        d.maxSteerDegrees = 31.0f;
        d.maxLeanDegrees = 52.0f;
        d.frontBrakeTorque = 980.0f;
        d.rearBrakeTorque = 300.0f;
        d.tyreGrip = 1.25f;
        d.dragArea = 0.55f;
        d.torqueCurve = {{0, 190.0f}, {4100, 190.0f}, {5000, 156.6f}, {6000, 130.5f}, {7000, 111.9f}, {7600, 103.0f}, {7900, 60.0f}};
        d.idleRpm = 0.0f;
        d.redlineRpm = 7600.0f;
        d.limiterRpm = 7800.0f;
        d.gearRatios = {1.0f};
        d.primaryRatio = 1.0f;
        d.finalRatio = 90.0f / 20.0f;
        d.driveEfficiency = 0.93f;
        d.engineBraking = 40.0f; // regen
        d.abs = true;
        d.wheelieControl = true;
        d.beltDrive = true;
        d.batteryWh = 17300.0f;
        d.speedLimiter = 200.0f / 3.6f;
        d.saddle = {0.0f, 0.88f, -0.15f};
        d.grips = {0.0f, 1.02f, 0.36f};
        d.barWidth = 0.76f;
        d.pegs = {0.16f, 0.37f, -0.18f};
        d.pillion = true;
        d.frameColour = {0.12f, 0.13f, 0.14f};
        d.accentColour = {0.1f, 0.75f, 0.85f}; // electric cyan
        c.push_back(d);
    }
    // Motorbike springs are set up for ~30% of the travel as sag with the rider aboard (the race-shop rule of
    // thumb): that leaves the fork the rest to soak up a hard stop's weight transfer without bottoming out.
    addRoundOneBikes(c);
    addMotorcyclesOne(c);
    for (BikeDesign& d : c)
        if (d.engine != EngineLayout::None) {
            d.frontHz = std::sqrt(kG / (0.3f * d.frontTravel)) / (2.0f * kPi);
            d.rearHz = std::sqrt(kG / (0.3f * d.rearTravel)) / (2.0f * kPi);
            d.damping = std::max(d.damping, 0.6f);
        }
    return c;
}

} // namespace

const std::vector<BikeDesign>& bikeCatalogue()
{
    static const std::vector<BikeDesign> c = buildCatalogue();
    return c;
}

bool isScooter(const BikeDesign& d) { return d.kind == BikeKind::Scooter; }

std::string displayName(const BikeDesign& d)
{
    const std::string brand = d.maker.substr(0, d.maker.find(' '));
    if (d.maker.empty() || d.name.rfind(brand, 0) == 0)
        return d.name;
    return d.maker + " " + d.name;
}

float scooterDrive(const BikeDesign& d, float throttle, float v, bool sport)
{
    if (d.motorPower <= 0.0f || throttle <= 0.0f)
        return 0.0f;
    const float power = throttle * (sport ? std::max(d.motorPeak, d.motorPower) : d.motorPower);
    float force = std::min(power / std::max(v, 0.3f), d.motorForce * throttle);
    // The governor: the controller backs the current off over the last ~0.7 m/s before the limit.
    const float top = sport || d.cruiseTopSpeed <= 0.0f ? d.topSpeed : d.cruiseTopSpeed;
    force *= std::clamp((top - v) / 0.7f, 0.0f, 1.0f);
    return force;
}

bool hasEngine(const BikeDesign& d) { return d.engine != EngineLayout::None; }

float engineTorque(const BikeDesign& d, float rpm)
{
    const auto& c = d.torqueCurve;
    if (c.empty())
        return 0.0f;
    if (rpm <= c.front().x)
        return c.front().y * std::clamp(rpm / std::max(c.front().x, 1.0f), 0.6f, 1.0f);
    for (size_t i = 1; i < c.size(); ++i)
        if (rpm <= c[i].x) {
            const float t = (rpm - c[i - 1].x) / std::max(c[i].x - c[i - 1].x, 1.0f);
            return c[i - 1].y + (c[i].y - c[i - 1].y) * t;
        }
    // Past the last point: falling away fast.
    return std::max(0.0f, c.back().y * (1.0f - (rpm - c.back().x) / 1500.0f));
}

// How much of the drag tucking in saves (Shift): chin on the tank behind a race screen, or not much at all
// sat up behind a tourer's fairing or on a cruiser's pulled-back bars.
float tuckDrag(const BikeDesign& d)
{
    switch (d.frame) {
    case FrameStyle::Supersport:    return 0.7f;
    case FrameStyle::Naked:
    case FrameStyle::ElectricNaked:
    case FrameStyle::MiniBike:      return 0.82f;
    case FrameStyle::Tourer:        return 0.9f;
    case FrameStyle::Cruiser:       return 0.95f;
    case FrameStyle::StepThrough:   return 0.92f;
    case FrameStyle::Motocross:
    case FrameStyle::Enduro:        return 0.85f;
    default:                        return 0.92f;
    }
}

float overallRatio(const BikeDesign& d, int gear)
{
    if (d.gearRatios.empty())
        return d.primaryRatio * d.finalRatio;
    const int g = std::clamp(gear, 0, int(d.gearRatios.size()) - 1);
    return d.primaryRatio * d.gearRatios[size_t(g)] * d.finalRatio;
}

float pedalEfficiency(float cadence)
{
    // Strongest near 85 rpm; half as strong at 40 or 130; nothing left past ~155 (spun out).
    // Slower than ~50 rpm the rider is grinding: what holds them back is how hard they can push
    // (the crank torque cap in beforePhysics), not their legs' speed.
    if (cadence <= 50.0f)
        return 0.7f + 0.0016f * std::max(cadence, 0.0f);
    const float x = (cadence - 85.0f) / 64.0f;
    return std::clamp(1.0f - x * x, 0.0f, 1.0f);
}

struct BikeSystem::Rig {
    JPH::Ref<JPH::VehicleConstraint> constraint;
    JPH::Ref<JPH::VehicleCollisionTester> tester;
    JPH::MotorcycleController* controller = nullptr;
    std::array<JPH::WheelSettingsWV*, 2> wheels{};
    JPH::RefConst<JPH::Shape> ridden, riderless;
    float shiftCooldown = 0.0f;
    float turn = 0.0f;      // smoothed yaw rate (rad/s), what the rider balances against
    float carve = 0.0f;     // the turn the bars ask of a motorbike at speed (rad/s), eased in
    float frontEase = 1.0f; // how much of the front lever the rider dares use (eases off as the rear lifts)
    float driveEase = 1.0f; // how much of a scooter's throttle the rider dares use (eases off as the front lifts)
    bool motorOn = false;   // a scooter's motor engaged (it stays engaged below the kick-start speed once running)
    bool lastDown = false;
    // Engines (F3).
    float cvtRatio = 0.0f;
    float popCooldown = 0.0f;
    float limiterTimer = 0.0f;
    float backTimer = 0.0f;  // s the stopped rider has held the brake (then paddles it backwards)
};

// One step of an engine: the twistgrip, the gearbox (it shifts itself the way a rider would, unless asked),
// the clutch (slipped pulling away, in for a gear change unless there's a quickshifter), the crank's rpm and
// the push it puts through the chain to the rear tyre (b.drive, N; negative = engine braking or regen).
void BikeSystem::stepEngine(Bike& b, Rig& rig, const BikeDesign& d, const BikeControls& c, float v, float dt)
{
    const bool electric = d.engine == EngineLayout::Electric;
    if (!b.engineOn) {
        b.rpm = std::max(0.0f, b.rpm - dt * 4000.0f);
        b.throttle = 0.0f;
        b.clutch = 0.0f;
        b.engineLoad = 0.0f;
        b.motor = 0.0f;
        return;
    }
    const float r = d.rearRadius;
    const float wheelRpm = std::max(v, 0.0f) / (2.0f * kPi * r) * 60.0f;
    float want = b.ridden ? std::clamp(c.pedal, 0.0f, 1.0f) : 0.0f;
    if (electric && b.battery <= 0.0f)
        want = 0.0f;
    // A rider rolls the throttle on over ~0.15 s and snaps it shut in less than 0.1.
    const float before = b.throttle;
    b.throttle += std::clamp(want - b.throttle, -dt / 0.08f, dt / 0.15f);
    const float lim = d.limiterRpm > 0.0f ? d.limiterRpm : d.redlineRpm * 1.04f;
    rig.shiftCooldown = std::max(0.0f, rig.shiftCooldown - dt);
    rig.popCooldown = std::max(0.0f, rig.popCooldown - dt);
    rig.limiterTimer = std::max(0.0f, rig.limiterTimer - dt);
    b.shifting = std::max(0.0f, b.shifting - dt);

    // --- Which gear ---
    const int gears = std::max(int(d.gearRatios.size()), 1);
    float ratio = overallRatio(d, b.gear);
    auto shiftTo = [&](int g) {
        const int up = g > b.gear ? 1 : -1;
        b.gear = g;
        b.shifting = up > 0 ? d.shiftTime : (d.quickshifter ? 0.08f : 0.2f);
        rig.shiftCooldown = b.shifting + 0.3f;
        m_events.push_back({BikeEventKind::Shift, b.id, b.current.position, b.velocity, float(up)});
    };
    if (d.cvt) {
        // The variator holds the engine near its best rpm under throttle, and lets it fall back to the
        // clutch's speed off it; the belt moves across the pulleys in a fraction of a second, not at once.
        const float hold = d.clutchInRpm + (d.cvtRpm - d.clutchInRpm) * b.throttle;
        const float target = std::clamp(hold / std::max(wheelRpm, 1.0f), d.cvtHigh, d.cvtLow);
        rig.cvtRatio = rig.cvtRatio <= 0.0f ? target : rig.cvtRatio + (target - rig.cvtRatio) * std::min(1.0f, dt * 3.0f);
        ratio = rig.cvtRatio;
    } else if (!electric && gears > 1 && b.ridden) {
        const float now = wheelRpm * ratio;
        if (b.shifting <= 0.0f) {
            if (c.gearUp && b.gear + 1 < gears)
                shiftTo(b.gear + 1);
            else if (c.gearDown && b.gear > 0 && wheelRpm * overallRatio(d, b.gear - 1) < lim)
                shiftTo(b.gear - 1);
            else if (rig.shiftCooldown <= 0.0f) {
                // Short-shifting when cruising, near the redline flat out; down a gear when the revs sag.
                const float upAt = d.redlineRpm * (0.4f + 0.56f * std::pow(b.throttle, 0.6f));
                const float downAt = d.redlineRpm * (0.24f + 0.34f * b.throttle);
                const bool closed = b.throttle < 0.05f; // off the gas (braking, coasting): no upshifts short of the redline
                if (b.gear + 1 < gears && now > (closed ? d.redlineRpm * 0.97f : upAt) && wheelRpm * overallRatio(d, b.gear + 1) > d.idleRpm * 1.4f)
                    shiftTo(b.gear + 1);
                else if (b.gear > 0 && now < downAt && wheelRpm * overallRatio(d, b.gear - 1) < d.redlineRpm * 0.86f)
                    shiftTo(b.gear - 1);
                else if (b.gear > 0 && v < 1.5f && b.throttle < 0.1f)
                    shiftTo(0); // clicked down to first, stopped at the lights
            }
        }
        ratio = overallRatio(d, b.gear);
    }

    // --- Clutch, rpm and torque at the crank ---
    const float locked = wheelRpm * ratio;
    float crank = 0.0f;     // Nm through the clutch
    float engineRpm = locked;
    if (electric) {
        b.clutch = 1.0f;
        const float regen = d.engineBraking * (1.0f - b.throttle) * std::clamp(v / 3.0f, 0.0f, 1.0f);
        crank = engineTorque(d, locked) * b.throttle - regen;
        if (locked >= lim || (d.speedLimiter > 0.0f && v > d.speedLimiter))
            crank = std::min(crank, 0.0f);
    } else {
        const float bite = d.cvt ? d.clutchInRpm : d.idleRpm * 1.3f;
        // Pulling away: the clutch slips (fed out by the rider, or a centrifugal clutch biting) with the engine
        // held up where it pulls, passing what the engine makes, until the gearbox catches up with it.
        const float hold = d.cvt ? d.clutchInRpm + (d.cvtRpm - d.clutchInRpm) * 0.75f * b.throttle
                                 : d.idleRpm + (std::max(d.launchRpm, d.idleRpm) - d.idleRpm) * b.throttle;
        // (A rider lets the lever right out once the bike is rolling at ~60% of those revs in gear: the rpm drops
        // as it bites. A centrifugal clutch locks once the variator catches up.)
        const bool slipping = b.throttle > 0.02f ? locked < hold * (d.cvt ? 0.97f : 0.6f) && (d.cvt || b.gear == 0) : locked < bite;
        if (slipping) {
            if (b.throttle > 0.02f) {
                engineRpm = std::max(locked, hold);
                const float grab = d.cvt ? std::clamp((engineRpm - d.clutchInRpm) / 900.0f, 0.0f, 1.0f) : 1.0f;
                b.clutch = std::clamp(locked / std::max(engineRpm, 1.0f), 0.0f, 1.0f);
                crank = engineTorque(d, engineRpm) * b.throttle * grab;
            } else {
                engineRpm = d.idleRpm; // clutch in (or the centrifugal one let go): it idles, the bike rolls
                b.clutch = 0.0f;
            }
        } else {
            b.clutch = 1.0f;
            crank = engineTorque(d, locked) * b.throttle - d.engineBraking * (locked / std::max(d.redlineRpm, 1.0f)) * (1.0f - b.throttle);
        }
        if (b.shifting > 0.0f) {
            if (d.quickshifter)
                crank = 0.0f; // the ignition cut: the gears unload and the dog rings slide across
            else {
                crank = 0.0f; // clutch in: the revs drop toward the next gear's
                b.clutch = 0.0f;
                engineRpm = std::max(locked, d.idleRpm);
            }
        }
        if (engineRpm >= lim) {
            crank = std::min(crank, 0.0f);
            b.limiting = true;
            if (rig.limiterTimer <= 0.0f) {
                m_events.push_back({BikeEventKind::Limiter, b.id, b.current.position, b.velocity, 1.0f});
                rig.limiterTimer = 0.12f;
            }
        }
        if (d.speedLimiter > 0.0f && v > d.speedLimiter)
            crank = std::min(crank, 0.0f);
        engineRpm = std::min(engineRpm, lim + 150.0f);
        // An overrun pop: the throttle snapped shut from high revs.
        if (before > 0.6f && b.throttle < 0.25f && b.rpm > d.redlineRpm * 0.55f && rig.popCooldown <= 0.0f) {
            m_events.push_back({BikeEventKind::Backfire, b.id, b.current.position, b.velocity, b.rpm / std::max(d.redlineRpm, 1.0f)});
            rig.popCooldown = 0.9f;
        }
    }
    // The crank (or rotor) can't change speed at once: it has its inertia.
    const float follow = b.clutch > 0.95f ? 30.0f : 9.0f;
    b.rpm += (std::max(engineRpm, electric ? 0.0f : d.idleRpm * 0.95f) - b.rpm) * std::min(1.0f, dt * follow);
    // To the tyre (engine braking only once it's rolling).
    b.drive = crank * ratio * d.driveEfficiency / r;
    if (b.drive < 0.0f && v < 1.0f)
        b.drive = 0.0f;
    b.engineLoad = std::clamp(crank / std::max(engineTorque(d, std::max(b.rpm, 1.0f)), 1.0f), 0.0f, 1.0f);
    if (electric) {
        const float w = b.rpm * 2.0f * kPi / 60.0f;
        b.motor = crank * w;
        // Out of the pack: the motor and inverter (~90%) on the way out, ~60% of regen back in.
        const float fromPack = b.motor > 0.0f ? b.motor / 0.9f : b.motor * 0.6f;
        b.battery = std::clamp(b.battery - fromPack * dt / (std::max(d.batteryWh, 1.0f) * 3600.0f), 0.0f, 1.0f);
    }
}


namespace {

// The body: the frame (and the rider while someone is aboard), with the centre of mass put where
// the design says. Riderless it is just the bike: lower, lighter, its weight between the wheels.
JPH::RefConst<JPH::Shape> bodyShape(const BikeDesign& d, bool withRider)
{
    const float halfLen = d.wheelbase * 0.5f + 0.5f * (d.frontRadius + d.rearRadius) * 0.55f;
    // Seated, a rider's head is ~1.62 m up; stood on a scooter's deck, a whole person's height above it.
    // Seated on a motorbike, the head is ~0.75 m above the hips.
    const float top = withRider ? (d.standing ? d.deckHeight + 1.78f : hasEngine(d) ? d.saddle.y + 0.75f : 1.62f)
                                : std::max(d.grips.y, d.saddle.y) + 0.04f;
    const float halfWidth = hasEngine(d) ? (withRider ? 0.3f : 0.22f) : (withRider ? 0.24f : 0.14f);
    float bottom = d.standing ? std::max(d.deckHeight - 0.05f, 0.06f) : 0.22f;
    float width = halfWidth;
    if (hasEngine(d)) {
        // Kept clear of the road at full lean (the box's bottom edge mustn't touch before the tyres let go).
        bottom = 0.3f;
        width = std::min(halfWidth, bottom / std::tan(deg(d.maxLeanDegrees + 4.0f)));
    }
    JPH::RefConst<JPH::Shape> box =
        JPH::RotatedTranslatedShapeSettings(JPH::Vec3(0.0f, 0.5f * (top + bottom), 0.0f), JPH::Quat::sIdentity(),
                                            new JPH::BoxShape(JPH::Vec3(width, 0.5f * (top - bottom), halfLen), 0.03f))
            .Create()
            .Get();
    const float comY = withRider ? d.comHeight : d.bikeComHeight > 0.0f ? d.bikeComHeight : 0.55f * (d.frontRadius + d.rearRadius) + 0.15f;
    const float comZ = withRider ? d.comForward : d.comForward * 0.3f;
    const JPH::Vec3 wanted(0.0f, comY, comZ);
    return JPH::OffsetCenterOfMassShapeSettings(wanted - box->GetCenterOfMass(), box).Create().Get();
}

void setMass(redline::physics::PhysicsWorld& physics, JPH::BodyID id, const JPH::Shape* shape, float mass)
{
    JPH::BodyLockWrite lock(physics.system().GetBodyLockInterface(), id);
    if (!lock.Succeeded())
        return;
    JPH::Body& body = lock.GetBody();
    JPH::MassProperties mp = shape->GetMassProperties();
    mp.ScaleToMass(mass);
    // A rider sits tall over the frame: more roll and pitch inertia than a box of the same mass
    // (shoulders and head far from the axis). Scale the box's inertia up a little to match.
    mp.mInertia = mp.mInertia * 1.15f;
    mp.mInertia(3, 3) = 1.0f;
    body.GetMotionProperties()->SetMassProperties(JPH::EAllowedDOFs::All, mp);
}

} // namespace

BikeSystem::BikeSystem(redline::physics::PhysicsWorld& physics) : m_physics(physics) {}

BikeSystem::~BikeSystem() { clear(); }

void BikeSystem::clear()
{
    while (!m_bikes.empty())
        remove(m_bikes.back().get());
}

BikeSystem::Rig& BikeSystem::rigOf(const Bike& b)
{
    for (size_t i = 0; i < m_bikes.size(); ++i)
        if (m_bikes[i].get() == &b)
            return *m_rigs[i];
    return *m_rigs.front();
}

void BikeSystem::build(Bike& b, const glm::vec3& position, float yaw)
{
    const BikeDesign& d = design(b);
    auto rig = std::make_unique<Rig>();
    rig->ridden = bodyShape(d, true);
    rig->riderless = bodyShape(d, false);

    const glm::quat rot = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
    JPH::BodyCreationSettings bs(rig->riderless, toJolt(position), toJolt(rot), JPH::EMotionType::Dynamic, Layers::Moving);
    bs.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    bs.mMassPropertiesOverride.mMass = d.mass;
    bs.mFriction = 0.5f;
    bs.mRestitution = 0.1f;
    bs.mLinearDamping = 0.0f; // air drag by hand
    bs.mAngularDamping = 0.05f;
    bs.mMotionQuality = JPH::EMotionQuality::LinearCast;
    bs.mUserData = uint64_t(d.mass * 1000.0f);
    b.body = m_physics.bodies().CreateAndAddBody(bs, JPH::EActivation::Activate);

    JPH::VehicleConstraintSettings vc;
    vc.mUp = JPH::Vec3::sAxisY();
    vc.mForward = JPH::Vec3::sAxisZ();
    vc.mMaxPitchRollAngle = kPi; // free to fall over and to loop a wheelie

    const float frontZ = 0.5f * d.wheelbase, rearZ = -0.5f * d.wheelbase;
    auto wheel = [&](bool front) {
        const float radius = front ? d.frontRadius : d.rearRadius;
        const float travel = front ? d.frontTravel : d.rearTravel;
        const float hz = front ? d.frontHz : d.rearHz;
        const float sag = kG / ((2.0f * kPi * hz) * (2.0f * kPi * hz));
        const float minLength = 0.02f;
        const float maxLength = minLength + travel + sag;
        const float restLength = std::clamp(maxLength - sag, minLength + 0.005f, maxLength - 0.002f);
        // The fork leans back with the steering axis: the wheel travels along it.
        const JPH::Vec3 dir = front ? JPH::Vec3(0.0f, -1.0f, std::tan(deg(d.rakeDegrees))).Normalized() : JPH::Vec3(0, -1, 0);
        const JPH::Vec3 centre(0.0f, radius, front ? frontZ : rearZ);
        JPH::Ref<JPH::WheelSettingsWV> w = new JPH::WheelSettingsWV;
        w->mPosition = centre - dir * restLength;
        w->mSuspensionDirection = dir;
        w->mSteeringAxis = front ? -dir : JPH::Vec3(0, 1, 0);
        w->mWheelUp = JPH::Vec3(0, 1, 0);
        w->mWheelForward = JPH::Vec3(0, 0, 1);
        w->mSuspensionMinLength = minLength;
        w->mSuspensionMaxLength = maxLength;
        w->mSuspensionSpring.mFrequency = hz;
        w->mSuspensionSpring.mDamping = d.damping;
        w->mRadius = radius;
        w->mWidth = d.tyreWidth;
        w->mMaxSteerAngle = front ? deg(d.maxSteerDegrees) : 0.0f;
        w->mMaxBrakeTorque = front ? d.frontBrakeTorque : d.rearBrakeTorque;
        w->mMaxHandBrakeTorque = 0.0f;
        // A bicycle wheel: ~1.3 kg of rim, spokes and tyre near the edge.
        // A scooter's: a hub motor (~3.5 kg of magnets and copper) in a driven wheel, a light cast wheel
        // otherwise, a 200 mm urethane wheel on a kick scooter.
        float wheelMass = d.kind == BikeKind::Bicycle || d.kind == BikeKind::EBike ? 1.3f : 6.0f;
        if (d.kind == BikeKind::Scooter)
            wheelMass = d.motorPower <= 0.0f ? 0.35f : (!front || d.motorWheels > 1) ? 3.5f : 1.2f;
        // A motorbike's: a cast or spoked wheel, a tyre, the discs (and at the back the sprocket and cush drive):
        // ~11 kg front, ~15 kg rear on a road bike; a dirt bike's are lighter.
        if (hasEngine(d))
            wheelMass = (d.kind == BikeKind::DirtBike ? 8.5f : d.frame == FrameStyle::StepThrough || d.frame == FrameStyle::MiniBike ? 7.0f : 11.0f) *
                        (front ? 1.0f : 1.35f);
        w->mInertia = wheelMass * radius * radius * 0.85f;
        w->mAngularDamping = 0.02f; // good bearings
        // Tyre grip curves: a narrow tyre holds a little less sideways and lets go sooner.
        w->mLongitudinalFriction.Clear();
        w->mLongitudinalFriction.AddPoint(0.0f, 0.0f);
        w->mLongitudinalFriction.AddPoint(0.06f, 1.1f * d.tyreGrip);
        w->mLongitudinalFriction.AddPoint(0.2f, 1.0f * d.tyreGrip);
        w->mLongitudinalFriction.AddPoint(1.0f, 0.75f * d.tyreGrip);
        w->mLateralFriction.Clear();
        w->mLateralFriction.AddPoint(0.0f, 0.0f);
        w->mLateralFriction.AddPoint(4.0f, 1.0f * d.tyreGrip);
        w->mLateralFriction.AddPoint(9.0f, 1.05f * d.tyreGrip);
        w->mLateralFriction.AddPoint(30.0f, 0.75f * d.tyreGrip);
        w->mLateralFriction.AddPoint(90.0f, 0.65f * d.tyreGrip);
        rig->wheels[front ? 0 : 1] = w.GetPtr();
        vc.mWheels.push_back(JPH::Ref<JPH::WheelSettings>(w.GetPtr()));
    };
    wheel(true);
    wheel(false);

    JPH::Ref<JPH::MotorcycleControllerSettings> cs = new JPH::MotorcycleControllerSettings;
    // Pedalled bikes: the engine is never in gear (the drive is the rider's push at the rear
    // contact patch, below). Jolt still wants a sane engine.
    cs->mEngine.mMaxTorque = 1.0f;
    cs->mEngine.mMinRPM = 0.0f;
    cs->mEngine.mMaxRPM = 3000.0f;
    cs->mEngine.mInertia = 0.05f;
    cs->mTransmission.mMode = JPH::ETransmissionMode::Manual;
    cs->mTransmission.mGearRatios = {1.0f};
    cs->mTransmission.mReverseGearRatios = {-1.0f};
    cs->mTransmission.mClutchStrength = 1.0f;
    cs->mDifferentials.resize(1);
    cs->mDifferentials[0].mLeftWheel = -1;
    cs->mDifferentials[0].mRightWheel = 1;
    cs->mDifferentials[0].mDifferentialRatio = 1.0f;
    cs->mMaxLeanAngle = deg(d.maxLeanDegrees);
    // The rider's balance: stiff enough to hold the bike in its lean, soft enough to let the bike
    // be pushed about (bikes are light; the spring scales with the roll inertia it has to move).
    const float total = d.mass + d.riderMass;
    cs->mLeanSpringConstant = 55.0f * total;
    cs->mLeanSpringDamping = 11.0f * total;
    cs->mLeanSpringIntegrationCoefficient = 0.0f;
    cs->mLeanSmoothingFactor = 0.8f;
    vc.mController = cs;

    {
        JPH::BodyLockWrite lock(m_physics.system().GetBodyLockInterface(), b.body);
        rig->constraint = new JPH::VehicleConstraint(lock.GetBody(), vc);
    }
    rig->controller = static_cast<JPH::MotorcycleController*>(rig->constraint->GetController());
    rig->controller->GetTransmission().Set(0, 0.0f);
    // Balance is the rider's job (beforePhysics): Jolt's own lean spring aims at the direction of the
    // ground's push, which in a steady turn sits well short of the lean the turn needs.
    rig->controller->EnableLeanController(false);
    rig->constraint->SetCombineFriction([](JPH::uint, float&, float&, const JPH::Body&, const JPH::SubShapeID&) {});
    rig->tester = new JPH::VehicleCollisionTesterCastCylinder(Layers::Moving, 1.0f); // fully round in section, like a real tyre
    rig->constraint->SetVehicleCollisionTester(rig->tester);
    m_physics.system().AddConstraint(rig->constraint);
    m_physics.system().AddStepListener(rig->constraint);

    b.current.position = position;
    b.current.rotation = rot;
    b.previous = b.current;
    m_rigs.push_back(std::move(rig));
}

Bike* BikeSystem::spawn(int model, const glm::vec3& position, float yaw)
{
    auto bike = std::make_unique<Bike>();
    bike->id = m_nextId++;
    bike->model = std::clamp(model, 0, int(bikeCatalogue().size()) - 1);
    bike->gear = int(design(*bike).gears.size()) / 2;
    Bike* b = bike.get();
    m_bikes.push_back(std::move(bike));
    build(*b, position, yaw);
    b->parked = false;
    // Nobody aboard yet: it would fall over at once. Held up until someone takes it or it's knocked.
    afterPhysics(0.0f);
    return b;
}

Bike* BikeSystem::spawnParked(int model, const glm::vec3& position, float yaw, bool docked)
{
    Bike* b = spawn(model, position, yaw);
    b->docked = docked && design(*b).share;
    setParked(*b, true);
    return b;
}

void BikeSystem::setParked(Bike& b, bool parked)
{
    b.parked = parked;
    JPH::BodyInterface& bi = m_physics.bodies();
    if (parked) {
        // On its kickstand (leaning a little to the left), or upright in its dock: held still and
        // asleep until something wakes it (a hit, someone taking it).
        JPH::RVec3 p;
        JPH::Quat q;
        bi.GetPositionAndRotation(b.body, p, q);
        const glm::vec3 fwd = toGlm(q) * glm::vec3(0, 0, 1);
        const float yaw = std::atan2(fwd.x, fwd.z);
        const float stand = b.docked ? 0.0f : -0.13f;
        const glm::quat rot = glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(stand, glm::vec3(0, 0, 1));
        glm::vec3 at = toGlm(JPH::Vec3(p));
        bi.SetPositionAndRotation(b.body, toJolt(at), toJolt(rot), JPH::EActivation::DontActivate);
        bi.SetLinearAndAngularVelocity(b.body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
        bi.SetMotionType(b.body, JPH::EMotionType::Kinematic, JPH::EActivation::DontActivate);
        b.current.rotation = rot;
        b.previous = b.current;
    } else {
        bi.SetMotionType(b.body, JPH::EMotionType::Dynamic, JPH::EActivation::Activate);
        b.docked = false;
    }
}

void BikeSystem::remove(Bike* bike)
{
    for (size_t i = 0; i < m_bikes.size(); ++i) {
        if (m_bikes[i].get() != bike)
            continue;
        Rig& rig = *m_rigs[i];
        m_physics.system().RemoveStepListener(rig.constraint);
        m_physics.system().RemoveConstraint(rig.constraint);
        rig.constraint = nullptr;
        m_physics.removeAndDestroy(bike->body);
        m_bikes.erase(m_bikes.begin() + long(i));
        m_rigs.erase(m_rigs.begin() + long(i));
        return;
    }
}

void BikeSystem::take(Bike& b)
{
    const BikeDesign& d = design(b);
    Rig& rig = rigOf(b);
    JPH::BodyInterface& bi = m_physics.bodies();
    if (b.parked) {
        if (!b.docked)
            m_events.push_back({BikeEventKind::StandUp, b.id, b.current.position, glm::vec3(0.0f), 0.0f});
        setParked(b, false);
    }
    if (b.down) {
        // Picked up off the ground and stood back on its wheels.
        JPH::RVec3 p;
        JPH::Quat q;
        bi.GetPositionAndRotation(b.body, p, q);
        const glm::vec3 fwd = toGlm(q) * glm::vec3(0, 0, 1);
        const float yaw = std::atan2(fwd.x, fwd.z);
        glm::vec3 at = toGlm(JPH::Vec3(p));
        at.y += 0.25f;
        bi.SetPositionAndRotation(b.body, toJolt(at), toJolt(glm::angleAxis(yaw, glm::vec3(0, 1, 0))), JPH::EActivation::Activate);
        bi.SetLinearAndAngularVelocity(b.body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
        b.down = false;
    }
    bi.SetShape(b.body, rig.ridden, false, JPH::EActivation::Activate);
    setMass(m_physics, b.body, rig.ridden, d.mass + d.riderMass);
    b.ridden = true;
    b.riderlessTime = 0.0f;
    b.controls = {};
    if (hasEngine(d) && !b.engineOn) {
        // The key, the kill switch to run, the starter: it catches and settles to idle.
        b.engineOn = true;
        b.rpm = d.idleRpm * 1.6f;
        if (std::abs(speed(b)) < 1.0f)
            b.gear = 0;
        m_events.push_back({BikeEventKind::EngineStart, b.id, b.current.position, glm::vec3(0.0f), 1.0f});
    }
}

void BikeSystem::leave(Bike& b)
{
    if (!b.ridden)
        return;
    const BikeDesign& d = design(b);
    Rig& rig = rigOf(b);
    JPH::BodyInterface& bi = m_physics.bodies();
    b.ridden = false;
    b.controls = {};
    if (b.engineOn) {
        // Stepping off it stopped: the key comes out. Thrown off at speed: the tip-over switch kills it.
        b.engineOn = false;
        m_events.push_back({BikeEventKind::EngineStop, b.id, b.current.position, glm::vec3(0.0f), 1.0f});
    }
    bi.SetShape(b.body, rig.riderless, false, JPH::EActivation::Activate);
    setMass(m_physics, b.body, rig.riderless, d.mass);
    // Stopped and upright: the stand goes down. Moving: it carries on and falls over, tipped by the
    // rider's push as they step off to the left (a perfectly balanced bike on a perfectly flat
    // floor would roll on upright forever; nothing real is that balanced).
    if (std::abs(speed(b)) < 0.8f && std::abs(b.lean) < 0.25f) {
        setParked(b, true);
        m_events.push_back({BikeEventKind::StandDown, b.id, b.current.position, glm::vec3(0.0f), 0.0f});
    } else {
        const glm::vec3 fwd = b.current.rotation * glm::vec3(0, 0, 1);
        JPH::BodyLockRead lock(m_physics.system().GetBodyLockInterface(), b.body);
        if (lock.Succeeded()) {
            const JPH::Vec3 w = JPH::Vec3(fwd.x, fwd.y, fwd.z) * 0.35f; // rad/s, tipping toward the right
            const JPH::Mat44 inertia = lock.GetBody().GetInverseInertia().Inversed3x3();
            const glm::vec3 impulse = toGlm(inertia.Multiply3x3(w));
            lock.ReleaseLock();
            bi.AddAngularImpulse(b.body, toJolt(impulse));
        }
    }
}

void BikeSystem::knock(Bike& b, const glm::vec3& impulse)
{
    if (b.ridden)
        return;
    if (b.parked)
        setParked(b, false);
    m_physics.bodies().AddImpulse(b.body, toJolt(impulse));
    m_events.push_back({BikeEventKind::Knocked, b.id, b.current.position, impulse / std::max(design(b).mass, 1.0f), glm::length(impulse) / std::max(design(b).mass, 1.0f)});
}

void BikeSystem::ringBell(const Bike& b)
{
    m_events.push_back({BikeEventKind::Bell, b.id, b.current.position + b.current.rotation * design(b).grips, b.velocity, 1.0f});
}

void BikeSystem::throwRider(Bike& b, float strength)
{
    BikeEvent e;
    e.kind = BikeEventKind::Thrown;
    e.bike = b.id;
    e.position = saddlePosition(b);
    e.velocity = b.velocityBefore;
    e.strength = strength;
    m_events.push_back(e);
    leave(b);
}

std::vector<BikeEvent> BikeSystem::takeEvents()
{
    std::vector<BikeEvent> out;
    out.swap(m_events);
    return out;
}

Bike* BikeSystem::nearest(const glm::vec3& point, float reach)
{
    Bike* best = nullptr;
    float bestD = reach;
    for (const auto& b : m_bikes) {
        const glm::vec3 c = b->current.position + b->current.rotation * glm::vec3(0.0f, 0.6f, 0.0f);
        // Distance to the line between the axles, not just the middle: a bike is long and thin.
        const glm::vec3 fwd = b->current.rotation * glm::vec3(0, 0, 1);
        const float half = design(*b).wheelbase * 0.5f + 0.3f;
        const float t = std::clamp(glm::dot(point - c, fwd), -half, half);
        const glm::vec3 closest = c + fwd * t;
        glm::vec3 off = point - closest;
        off.y *= 0.5f;
        const float dist = glm::length(off);
        if (dist < bestD) {
            bestD = dist;
            best = b.get();
        }
    }
    return best;
}

Bike* BikeSystem::find(JPH::BodyID body)
{
    for (const auto& b : m_bikes)
        if (b->body == body)
            return b.get();
    return nullptr;
}

glm::vec3 BikeSystem::saddlePosition(const Bike& b) const
{
    return b.current.position + b.current.rotation * design(b).saddle;
}

float BikeSystem::speed(const Bike& b) const
{
    return glm::dot(b.velocity, b.current.rotation * glm::vec3(0, 0, 1));
}

void BikeSystem::beforePhysics(float dt)
{
    JPH::BodyInterface& bi = m_physics.bodies();
    for (size_t i = 0; i < m_bikes.size(); ++i) {
        Bike& b = *m_bikes[i];
        Rig& rig = *m_rigs[i];
        const BikeDesign& d = design(b);
        b.velocityBefore = b.velocity;
        if (b.parked)
            continue;
        const BikeControls& c = b.ridden ? b.controls : BikeControls{};
        const glm::quat rot = b.current.rotation;
        const glm::vec3 fwd = rot * glm::vec3(0, 0, 1);
        const float v = glm::dot(b.velocity, fwd);
        const float total = d.mass + (b.ridden ? d.riderMass : 0.0f);
        rig.controller->GetTransmission().Set(0, 0.0f);

        b.absActive = false;
        // --- Brakes: front does most of it on the main lever; Space is the rear alone. ---
        // The rider eases the front lever when the back wheel goes light, the way anyone who has
        // ridden a while does (and modern motorbike ABS does): a hard stop, not a somersault. Weight
        // pushed forward over the bars (shift > 0.5) says they want the stoppie: no easing.
        float front = c.brake;
        if (front > 0.0f && c.shift < 0.5f) {
            const JPH::Wheel* rearWheel = rig.constraint->GetWheel(1);
            const float load = rearWheel->HasContact() ? std::max(rearWheel->GetSuspensionLambda() / dt, 0.0f) : 0.0f;
            const float share = load / std::max(total * kG, 1.0f); // of the bike's weight on the rear wheel
            rig.frontEase = share < 0.12f ? std::max(0.0f, rig.frontEase - dt * 6.0f) : std::min(1.0f, rig.frontEase + dt * 2.0f);
            front *= rig.frontEase;
        } else {
            rig.frontEase = 1.0f;
        }
        // (On a motorbike the main lever is the front; the foot gives the rear a touch with it: it is light under a
        // hard stop, and a locked rear wheel slides the back out.)
        float rear = std::max(c.brake * (hasEngine(d) ? 0.45f : 1.0f), c.rearBrake);
        const bool braking = front > 0.0f || rear > 0.0f;
        rig.wheels[0]->mMaxBrakeTorque = d.frontBrakeTorque * front;
        rig.wheels[1]->mMaxBrakeTorque = d.rearBrakeTorque * rear;
        if (hasEngine(d)) {
            // Motorbike brakes are strong enough to lock either wheel at a squeeze. While the tyre holds, the
            // caliper's pull goes to the road through the contact patch (pad force x disc radius / tyre
            // radius); asked for more than the tyre has, ABS holds it just short of locking, and without
            // ABS the wheel locks and slides (left to the tyre model, which gives a locked tyre's grip).
            for (int w = 0; w < 2; ++w) {
                const JPH::Wheel* wh = rig.constraint->GetWheel(uint32_t(w));
                const float lever = w == 0 ? front : rear;
                const float radius = w == 0 ? d.frontRadius : d.rearRadius;
                rig.wheels[size_t(w)]->mMaxBrakeTorque = 0.0f;
                if (lever <= 0.0f || !wh->HasContact() || std::abs(v) < 0.4f) {
                    if (lever > 0.0f) // (at a crawl: the brake simply holds the wheel)
                        rig.wheels[size_t(w)]->mMaxBrakeTorque = (w == 0 ? d.frontBrakeTorque : d.rearBrakeTorque) * lever;
                    continue;
                }
                const float load = std::max(wh->GetSuspensionLambda() / dt, 0.0f);
                const float most = load * 1.05f * d.tyreGrip;
                const float want = lever * (w == 0 ? d.frontBrakeTorque : d.rearBrakeTorque) / radius;
                float f = want;
                if (want > most) {
                    if (!d.abs) {
                        rig.wheels[size_t(w)]->mMaxBrakeTorque = (w == 0 ? d.frontBrakeTorque : d.rearBrakeTorque) * lever; // locked
                        continue;
                    }
                    f = most * 0.95f;
                    b.absActive = true;
                }
                const glm::vec3 along = toGlm(wh->GetContactLongitudinal());
                const glm::vec3 dir = glm::dot(along, fwd) < 0.0f ? -along : along;
                bi.AddForce(b.body, toJolt(-dir * (f * (v >= 0.0f ? 1.0f : -1.0f))), wh->GetContactPosition(), JPH::EActivation::Activate);
            }
        }
        // Steering: at speed a rider only turns the bars as far as a lean they're happy with allows
        // (tan lean = v^2 / g r, and r ~ wheelbase / steer angle); a full stab of the bars at 25 km/h would
        // put anyone on the floor. Scooter riders keep to a shallow 10-15 deg on those small tyres.
        float steerIn = std::clamp(c.steer, -1.0f, 1.0f);
        {
            const float comfy = deg(d.maxLeanDegrees) * (isScooter(d) ? 0.55f : 0.85f);
            const float vv = std::max(std::abs(v), 0.1f);
            const float rMin = vv * vv / (kG * std::tan(comfy));
            const float cap = std::atan(d.wheelbase / std::max(rMin, 1e-3f)) / deg(d.maxSteerDegrees);
            steerIn = std::clamp(steerIn, -std::min(cap, 1.0f), std::min(cap, 1.0f));
        }
        rig.controller->SetDriverInput(0.0f, steerIn, braking ? 1.0f : 0.0f, 0.0f);
        // A bicycle doesn't back up under its own steam: the brake just brakes.

        const JPH::Wheel* rw = rig.constraint->GetWheel(1);
        const JPH::Wheel* fw = rig.constraint->GetWheel(0);
        const float rearR = d.rearRadius;

        // --- Pedalling ---
        b.power = 0.0f;
        b.assist = 0.0f;
        const bool pedalled = d.kind == BikeKind::Bicycle || d.kind == BikeKind::EBike;
        const float wheelRpm = std::max(v, 0.0f) / (2.0f * kPi * rearR) * 60.0f;
        if (pedalled && b.ridden) {
            // Gears: shift to keep the cadence near 85 rpm (the way a rider would).
            rig.shiftCooldown = std::max(0.0f, rig.shiftCooldown - dt);
            const float cadenceNow = wheelRpm / d.gears[size_t(b.gear)];
            if (rig.shiftCooldown <= 0.0f && c.pedal > 0.05f) {
                if (cadenceNow > 100.0f && b.gear + 1 < int(d.gears.size())) {
                    ++b.gear;
                    rig.shiftCooldown = 0.35f;
                } else if (cadenceNow < 62.0f && b.gear > 0) {
                    --b.gear;
                    rig.shiftCooldown = 0.35f;
                }
            }
            const float ratio = d.gears[size_t(b.gear)];
            const bool sprinting = c.sprint && b.stamina > 0.05f;
            const float want = c.pedal * (sprinting ? d.sprintPower : d.cruisePower);
            b.cadence = wheelRpm / ratio;
            b.power = want * pedalEfficiency(b.cadence);
            if (sprinting)
                b.stamina = std::max(0.0f, b.stamina - dt * c.pedal / 25.0f);
            else
                b.stamina = std::min(1.0f, b.stamina + dt / 40.0f);
            // The motor helps as much as the rider puts in, up to its rating, fading out by the cut-off.
            if (d.assistPower > 0.0f && b.battery > 0.0f) {
                const float fade = std::clamp((d.assistCutoff - std::max(v, 0.0f)) / (2.0f / 3.6f), 0.0f, 1.0f);
                b.assist = std::min(d.assistPower, std::max(b.power, c.pedal * 80.0f)) * fade;
                if (d.throttle) // the thumb throttle: full motor whatever the legs are doing
                    b.assist = std::max(b.assist, c.pedal * d.assistPower * fade);
                const float wh = d.batteryWh > 0.0f ? d.batteryWh : 500.0f;
                b.battery = std::max(0.0f, b.battery - b.assist * dt / (wh * 3600.0f * 0.85f));
            }
            if (c.pedal > 0.02f && b.cadence < 30.0f)
                b.cadence = std::max(b.cadence, 30.0f * c.pedal); // grinding up from a stop
            // Push at the rear contact patch: power over speed, capped by what the legs can stand on.
            if (rw->HasContact() && (b.power + b.assist) > 0.0f) {
                const float fromPower = (b.power + b.assist) / std::max(v, 0.6f);
                // (A throttle hub motor's controller limits its current: ~80 Nm at the hub from a standstill.)
                const float fromLegs = c.pedal * d.crankTorqueMax / (ratio * rearR) +
                                       (b.assist > 0.0f ? std::min(b.assist / std::max(v, 1.5f), d.throttle ? 80.0f / rearR : 1e9f) : 0.0f);
                float force = std::min(fromPower, fromLegs);
                // Unless they're after a wheelie (weight back), a rider eases off as the front goes light.
                if (c.shift > -0.3f) {
                    const float frontLoad = fw->HasContact() ? std::max(fw->GetSuspensionLambda() / dt, 0.0f) : 0.0f;
                    const float frontShare = frontLoad / std::max(total * kG, 1.0f);
                    rig.driveEase = frontShare < 0.12f ? std::max(0.2f, rig.driveEase - dt * 5.0f) : std::min(1.0f, rig.driveEase + dt * 2.0f);
                    force *= rig.driveEase;
                }
                const float load = std::max(rw->GetSuspensionLambda() / dt, 0.0f);
                force = std::min(force, load * 1.05f * d.tyreGrip); // no more than the tyre can put down
                const glm::vec3 along = toGlm(rw->GetContactLongitudinal());
                const glm::vec3 dir = glm::dot(along, fwd) < 0.0f ? -along : along;
                bi.AddForce(b.body, toJolt(dir * force), rw->GetContactPosition(), JPH::EActivation::Activate);
            }
            if (c.pedal > 0.02f)
                b.crank += b.cadence * 2.0f * kPi / 60.0f * dt;
        } else {
            b.cadence = 0.0f;
        }

        // --- Stand-up scooters: kick it off, then the hub motor ---
        b.motor = 0.0f;
        if (isScooter(d) && b.ridden) {
            const bool down = rw->HasContact() && fw->HasContact();
            const glm::vec3 flat = glm::length(glm::vec3(fwd.x, 0.0f, fwd.z)) > 1e-3f ? glm::normalize(glm::vec3(fwd.x, 0.0f, fwd.z)) : fwd;
            // Setting off from a stop (the rider's free hand goes out for a moment, then back to the bar).
            if (b.pullAway < 0.0f) {
                if (c.pedal > 0.05f)
                    b.pullAway = 0.0f;
            } else {
                b.pullAway += dt;
                if (std::abs(v) < 0.3f && c.pedal < 0.05f)
                    b.pullAway = -1.0f;
            }
            const bool kickOnly = d.motorPower <= 0.0f;
            const bool engaged = !kickOnly && b.battery > 0.0f && (v >= d.kickStart || (rig.motorOn && v > 0.3f));
            rig.motorOn = engaged && c.pedal > 0.02f;
            // A kick: the back foot comes off the deck, plants beside it, pushes back along the ground and
            // comes back up. It pushes for the middle 40% of the stroke, and a foot can only add speed while
            // it moves backwards faster than the road does, so kicks do less the faster it is going.
            b.kickRest = std::max(0.0f, b.kickRest - dt);
            if (b.kick < 0.0f && c.pedal > 0.05f && !engaged && down && b.kickRest <= 0.0f)
                b.kick = 0.0f;
            if (b.kick >= 0.0f) {
                const float stroke = c.sprint ? 0.52f : 0.62f;
                const float before = b.kick;
                b.kick += dt / stroke;
                if (before < 0.2f && b.kick >= 0.2f)
                    m_events.push_back({BikeEventKind::Kick, b.id, b.current.position + rot * glm::vec3(-0.17f, -0.0f, d.deckRear), b.velocity, 1.0f});
                if (b.kick >= 0.2f && b.kick < 0.6f && rw->HasContact()) {
                    const float footTop = c.sprint ? 6.0f : 5.2f; // how fast a foot can sweep back along the ground
                    const float dv = std::max(c.pedal, 0.6f) * (c.sprint ? 1.3f : 1.1f) * std::max(0.0f, 1.0f - std::max(v, 0.0f) / footTop);
                    const glm::vec3 com = toGlm(JPH::Vec3(bi.GetCenterOfMassPosition(b.body)));
                    bi.AddForce(b.body, toJolt(flat * (total * dv / (0.4f * stroke))), toJolt(com), JPH::EActivation::Activate);
                }
                if (b.kick >= 1.0f) {
                    b.kick = -1.0f;
                    // Glide a moment before the next one (a relaxed rider glides longer).
                    b.kickRest = c.sprint ? 0.05f : 0.15f + 0.45f * (1.0f - c.pedal);
                }
            }
            // The motor: the controller's current limit, the rated power, and the governor. The rider eases off
            // the throttle when the front goes light (a dual-motor scooter would loop otherwise).
            if (engaged && c.pedal > 0.02f) {
                const float throttle = c.pedal * (b.battery < 0.08f ? 0.45f : 1.0f);
                float force = scooterDrive(d, throttle, std::max(v, 0.0f), c.sprint);
                const float frontLoad = fw->HasContact() ? std::max(fw->GetSuspensionLambda() / dt, 0.0f) : 0.0f;
                const float frontShare = frontLoad / std::max(total * kG, 1.0f);
                rig.driveEase = frontShare < 0.15f ? std::max(0.25f, rig.driveEase - dt * 5.0f) : std::min(1.0f, rig.driveEase + dt * 2.0f);
                force *= rig.driveEase;
                float put = 0.0f;
                for (int wi = d.motorWheels > 1 ? 0 : 1; wi < 2; ++wi) {
                    const JPH::Wheel* wh = rig.constraint->GetWheel(uint32_t(wi));
                    if (!wh->HasContact())
                        continue;
                    float f = force / float(d.motorWheels);
                    const float load = std::max(wh->GetSuspensionLambda() / dt, 0.0f);
                    f = std::min(f, load * 1.05f * d.tyreGrip);
                    const glm::vec3 along = toGlm(wh->GetContactLongitudinal());
                    const glm::vec3 dir = glm::dot(along, fwd) < 0.0f ? -along : along;
                    bi.AddForce(b.body, toJolt(dir * f), wh->GetContactPosition(), JPH::EActivation::Activate);
                    put += f;
                }
                b.motor = put * std::max(v, 0.0f) + 0.04f * put * put / std::max(d.motorForce, 1.0f); // + copper losses at low speed
                b.battery = std::max(0.0f, b.battery - b.motor * dt / (std::max(d.batteryWh, 1.0f) * 3600.0f * 0.82f));
            } else {
                rig.driveEase = 1.0f;
            }
        } else if (isScooter(d)) {
            b.kick = -1.0f;
            b.pullAway = -1.0f;
        }

        // --- Engines (fleet F3): throttle -> crank torque -> clutch -> gearbox -> chain -> rear tyre ---
        b.drive = 0.0f;
        b.limiting = false;
        if (hasEngine(d)) {
            stepEngine(b, rig, d, c, v, dt);
            if (b.ridden && rw->HasContact() && std::abs(b.drive) > 0.0f) {
                float force = b.drive;
                const float frontLoad = fw->HasContact() ? std::max(fw->GetSuspensionLambda() / dt, 0.0f) : 0.0f;
                const float frontShare = frontLoad / std::max(total * kG, 1.0f);
                if (force > 0.0f) {
                    // The front coming up: the electronics trim the power (wheelie control), and a rider who
                    // isn't after a wheelie (weight back, Q) rolls off the throttle the way anyone would.
                    const bool wantsWheelie = c.shift < -0.3f;
                    if (d.wheelieControl && !wantsWheelie && b.pitch > 0.08f)
                        force *= std::clamp(1.0f - (b.pitch - 0.08f) / 0.08f, 0.15f, 1.0f);
                    if (!wantsWheelie) {
                        // (The electronics hold the front skimming the road better than a rider's wrist can.)
                        // A rider feeds the throttle to keep the front just skimming: less the lighter it gets.
                        const float light = d.wheelieControl ? 0.03f : 0.05f;
                        const float ease = std::clamp((frontShare - 0.5f * light) / light, 0.25f, 1.0f);
                        rig.driveEase += (ease - rig.driveEase) * std::min(1.0f, dt * (ease < rig.driveEase ? 12.0f : 4.0f));
                        force *= rig.driveEase;
                    } else {
                        rig.driveEase = 1.0f;
                    }
                }
                const float load = std::max(rw->GetSuspensionLambda() / dt, 0.0f);
                const float most = load * 1.05f * d.tyreGrip;
                // More than the tyre can put down: it spins up (or locks under engine braking) and slides.
                b.wheelspin = std::abs(force) > most;
                force = std::clamp(force, -most, most) * (b.wheelspin ? 0.85f : 1.0f);
                const glm::vec3 along = toGlm(rw->GetContactLongitudinal());
                const glm::vec3 dir = glm::dot(along, fwd) < 0.0f ? -along : along;
                bi.AddForce(b.body, toJolt(dir * force), rw->GetContactPosition(), JPH::EActivation::Activate);
                b.drive = force;
            } else {
                b.wheelspin = false;
            }
            // Paddling it backwards with the feet (a stopped rider holding the brake to shuffle back).
            if (b.ridden && c.brake > 0.5f && std::abs(v) < 0.6f && c.pedal < 0.05f) {
                rig.backTimer += dt;
                if (rig.backTimer > 0.6f && v > -0.6f && rw->HasContact()) {
                    rig.wheels[0]->mMaxBrakeTorque = rig.wheels[1]->mMaxBrakeTorque = 0.0f;
                    rig.controller->SetDriverInput(0.0f, steerIn, 0.0f, 0.0f);
                    bi.AddForce(b.body, toJolt(-fwd * (total * 0.9f)), toJolt(toGlm(JPH::Vec3(bi.GetCenterOfMassPosition(b.body)))),
                                JPH::EActivation::Activate);
                }
            } else {
                rig.backTimer = 0.0f;
            }
        }

        // --- Air and rolling drag ---
        const glm::vec3 vel = b.velocity;
        const float sp = glm::length(vel);
        if (sp > 0.05f) {
            const float area = d.dragArea * (b.ridden ? 1.0f : 0.35f) * (c.sprint ? tuckDrag(d) : 1.0f);
            const glm::vec3 drag = -0.5f * kAir * area * sp * vel;
            const int down = int(rw->HasContact()) + int(fw->HasContact());
            glm::vec3 roll(0.0f);
            if (down > 0) {
                glm::vec3 flat = vel - glm::vec3(0, vel.y, 0);
                const float fl = glm::length(flat);
                if (fl > 0.05f)
                    roll = -flat / fl * std::min(d.rolling * total * kG, total * fl / dt * 0.5f);
            }
            const glm::vec3 com = toGlm(JPH::Vec3(bi.GetCenterOfMassPosition(b.body)));
            bi.AddForce(b.body, toJolt(drag + roll), toJolt(com), JPH::EActivation::DontActivate);
        }

        // --- The rider's weight: forward over the bars presses the front down; back lifts it. ---
        // Tucked in on a motorbike (Shift), chin on the tank: the weight goes forward and down a little.
        if (b.ridden && c.sprint && hasEngine(d) && c.shift > -0.3f) {
            const glm::vec3 right = rot * glm::vec3(-1, 0, 0);
            // (Stood on a dirt bike's pegs in the attack position, head over the bars, it's further forward still.)
            const float arm = d.kind == BikeKind::DirtBike ? 0.14f : 0.07f;
            bi.AddTorque(b.body, toJolt(right * (d.riderMass * kG * arm)), JPH::EActivation::Activate);
        }
        if (b.ridden && std::abs(c.shift) > 0.01f) {
            const glm::vec3 right = rot * glm::vec3(-1, 0, 0);
            const bool grounded = rw->HasContact() || fw->HasContact();
            // (On a motorbike the rider also hauls on the bars, sliding back on the seat: more of a lever.)
            const float arm = (hasEngine(d) ? 0.32f : 0.16f) * (grounded ? 1.0f : 0.35f);
            // Torque about the bike's right axis: + pitches the nose down.
            bi.AddTorque(b.body, toJolt(right * (c.shift * d.riderMass * kG * arm)), JPH::EActivation::Activate);
        }
        // Bunny hop: the rider springs up and pulls the bike with them.
        if (b.ridden && c.hop && rw->HasContact() && fw->HasContact() && v > 0.8f) {
            const glm::vec3 up = rot * glm::vec3(0, 1, 0);
            bi.AddImpulse(b.body, toJolt(up * (total * 2.6f)));
            const glm::vec3 right = rot * glm::vec3(-1, 0, 0);
            bi.AddAngularImpulse(b.body, toJolt(-right * (total * 0.16f)));
        }
        b.controls.hop = false;

        // --- Holding a line (motorbikes): the trail of a raked fork steers the front into any slide of the
        // back end and the rider's hands follow it, so the bike yaws at the rate its bars ask for
        // (v tan(steer) / wheelbase) and not faster; without it a hard stop on a light rear end swaps ends.
        const float straight = std::clamp(1.0f - std::abs(c.steer) / 0.08f, 0.0f, 1.0f); // bars (near enough) straight (the rider's hands, not the capped fork)
        if (hasEngine(d) && b.ridden && rw->HasContact() && fw->HasContact() && std::abs(v) > 1.0f && straight > 0.0f) {
            const float steerNow = rig.constraint->GetWheel(0)->GetSteerAngle();
            const float wantYaw = -v * std::tan(steerNow) / d.wheelbase;
            const float yawRate = glm::dot(b.angularVelocity, rot * glm::vec3(0, 1, 0));
            const float inertia = total * (d.wheelbase * d.wheelbase + 0.25f) / 12.0f;
            const float k = 25.0f; // 1/s
            bi.AddTorque(b.body, toJolt(rot * glm::vec3(0, 1, 0) * (straight * k * inertia * (wantYaw - yawRate))), JPH::EActivation::Activate);
        }

        // --- Carving at speed (motorbikes): above ~30 km/h a rider doesn't turn the bars into a bend, they push on
        // them to tip the bike over and the leaned-over tyres (camber thrust) carry it round, up to about the lean
        // they're happy with: full bars at 100 km/h is a ~90 m bend on a sportbike, not the few degrees of fork a
        // car-style steer would give (which, with no camber thrust in the tyre model, left bikes barely turning).
        // So: the bend the bars ask for sets a sideways pull at the tyres (capped at what the rubber holds) and the
        // heading follows the path; the balance below then leans the bike for the turn it is really making.
        if (hasEngine(d) && b.ridden && rw->HasContact() && fw->HasContact() && dt > 0.0f) {
            const float vv = std::max(v, 0.0f);
            const float fade = std::clamp((vv - 6.0f) / 6.0f, 0.0f, 1.0f); // (slow, the fork steers it as it is)
            const float comfy = deg(d.maxLeanDegrees) * (isScooter(d) ? 0.55f : 0.85f);
            const float aMost = kG * std::tan(comfy);
            const float input = std::clamp(c.steer, -1.0f, 1.0f);
            const float kinematic = vv * std::tan(deg(d.maxSteerDegrees)) / std::max(d.wheelbase, 0.5f);
            const float asked = input * std::min(aMost / std::max(vv, 1.0f), kinematic);
            rig.carve += (asked - rig.carve) * std::min(1.0f, dt * 3.0f); // (about a third of a second to tip in)
            if (fade > 0.0f) {
                const glm::vec3 up(0, 1, 0);
                glm::vec3 vel = b.velocity;
                vel.y = 0.0f;
                // The pull that turns the path at the asked rate, less what the tread is already giving (its own
                // slip turn, read from the yaw it makes), within the tyres' grip.
                const float have = glm::dot(b.angularVelocity, up);
                const float need = std::abs(rig.carve) < 1e-3f ? 0.0f : (rig.carve + 1.5f * (rig.carve - have)) * fade;
                glm::vec3 pull = glm::cross(up * need, vel) * total;
                const float most = total * kG * 0.95f;
                if (glm::length(pull) > most)
                    pull *= most / glm::length(pull);
                // (At the centre of mass: on a real bike it acts at the patch, but the lean the balance holds already
                // stands for the roll that would make, and pushed low here it would just flip the bike.)
                bi.AddForce(b.body, toJolt(pull), JPH::EActivation::Activate);
                // The heading follows the bend.
                const float inertia = total * (d.wheelbase * d.wheelbase + 0.25f) / 12.0f;
                bi.AddTorque(b.body, toJolt(up * (std::abs(rig.carve) < 1e-3f ? 0.0f : fade * 80.0f * inertia * (rig.carve - have))), JPH::EActivation::Activate);
            }
        } else {
            rig.carve = 0.0f;
        }

        // --- Balance: the rider holds the lean the turn needs. ---
        // The turn the bike is actually making (forward speed x yaw rate = the sideways acceleration)
        // says how far it must lean so the ground's push goes through the centre of mass:
        // tan(lean) = v w / g = v^2 / g r. The rider leans the bike there, as they do by steering and
        // shifting their hips; at a standstill they hold it upright (a foot down).
        if (b.ridden && rw->HasContact() && fw->HasContact()) {
            const float yawRate = glm::dot(b.angularVelocity, glm::vec3(0, 1, 0));
            rig.turn = rig.turn + (yawRate - rig.turn) * std::min(1.0f, dt * 12.0f);
            float target = std::atan(-std::max(v, 0.0f) * rig.turn / kG);
            // Braking hard in a straight line a motorbike rider holds it bolt upright.
            if (hasEngine(d))
                target *= 1.0f - straight * std::clamp(std::max(c.brake, c.rearBrake) * 2.0f, 0.0f, 1.0f);
            const float maxLean = deg(d.maxLeanDegrees);
            target = std::clamp(target, -maxLean, maxLean);
            const float rollRate = glm::dot(b.angularVelocity, fwd);
            const float k = 55.0f * total, damp = 11.0f * total;
            const float torque = k * (target - b.lean) - damp * rollRate;
            bi.AddTorque(b.body, toJolt(fwd * torque), JPH::EActivation::Activate);
        } else {
            rig.turn = 0.0f;
        }
    }
}

void BikeSystem::afterPhysics(float dt)
{
    JPH::BodyInterface& bi = m_physics.bodies();
    std::vector<Bike*> toThrow;
    std::vector<float> throwStrength;
    for (size_t i = 0; i < m_bikes.size(); ++i) {
        Bike& b = *m_bikes[i];
        Rig& rig = *m_rigs[i];
        const BikeDesign& d = design(b);
        b.previous = b.current;
        b.previousWheels = b.wheels;
        JPH::RVec3 p;
        JPH::Quat q;
        bi.GetPositionAndRotation(b.body, p, q);
        b.current.position = toGlm(JPH::Vec3(p));
        b.current.rotation = toGlm(q);
        b.velocity = toGlm(bi.GetLinearVelocity(b.body));
        b.angularVelocity = toGlm(bi.GetAngularVelocity(b.body));
        if (dt <= 0.0f)
            b.previous = b.current;
        const glm::quat rot = b.current.rotation;
        const glm::vec3 fwd = rot * glm::vec3(0, 0, 1), left = rot * glm::vec3(1, 0, 0);
        b.lean = std::asin(std::clamp(left.y, -1.0f, 1.0f));
        b.pitch = std::asin(std::clamp(fwd.y, -1.0f, 1.0f));

        bool anyDown = false;
        for (int w = 0; w < 2; ++w) {
            const JPH::Wheel* wh = rig.constraint->GetWheel(JPH::uint(w));
            const auto* wv = static_cast<const JPH::WheelWV*>(wh);
            BikeWheel& bw = b.wheels[size_t(w)];
            const JPH::RMat44 t = rig.constraint->GetWheelWorldTransform(JPH::uint(w), JPH::Vec3::sAxisX(), JPH::Vec3::sAxisY());
            bw.centre = toGlm(JPH::Vec3(t.GetTranslation()));
            bw.rotation = toGlm(t.GetQuaternion());
            bw.spin = wh->GetRotationAngle();
            bw.steer = wh->GetSteerAngle();
            const JPH::WheelSettings* st = wh->GetSettings();
            bw.suspension = (wh->GetSuspensionLength() - st->mSuspensionMinLength) /
                            std::max(st->mSuspensionMaxLength - st->mSuspensionMinLength, 1e-3f);
            bw.onGround = wh->HasContact() && !b.parked;
            bw.slip = bw.onGround ? wv->mLongitudinalSlip : 0.0f;
            bw.lateralSlip = bw.onGround ? wv->mLateralSlip : 0.0f;
            if (bw.onGround) {
                bw.contact = toGlm(JPH::Vec3(wh->GetContactPosition()));
                anyDown = true;
            }
            const bool skid = bw.onGround && std::abs(bw.slip) > 0.35f && glm::length(b.velocity) > 2.0f;
            if (skid && !b.skidding[size_t(w)])
                m_events.push_back({BikeEventKind::Skid, b.id, bw.contact, b.velocity, std::abs(bw.slip)});
            b.skidding[size_t(w)] = skid;
        }
        if (b.parked) {
            // Asleep on its stand: draw the wheels where they rest.
            for (int w = 0; w < 2; ++w) {
                const float r = w == 0 ? d.frontRadius : d.rearRadius;
                b.wheels[size_t(w)].centre = b.current.position + rot * glm::vec3(0.0f, r, (w == 0 ? 0.5f : -0.5f) * d.wheelbase);
                b.wheels[size_t(w)].rotation = rot;
                b.wheels[size_t(w)].onGround = true;
            }
            continue;
        }
        if (!anyDown) {
            b.airTime += dt;
        } else {
            if (b.airTime > 0.25f) {
                const float down = std::max(-b.velocityBefore.y, 0.0f);
                m_events.push_back({BikeEventKind::Landed, b.id, b.current.position, b.velocity, down});
                // Came down on the front wheel, nose low: over the bars.
                if (b.ridden && b.wheels[0].onGround && !b.wheels[1].onGround && b.pitch < -0.35f && down > 2.0f) {
                    toThrow.push_back(&b);
                    throwStrength.push_back(down);
                }
            }
            b.airTime = 0.0f;
        }
        if (b.ridden && dt > 0.0f) {
            // A hit: the speed changed faster than any brake can (a wall, a car, a kerb at speed).
            const float dv = glm::length(b.velocity - b.velocityBefore);
            const bool hit = dv > kThrowDeltaV;
            const bool laidDown = std::abs(b.lean) > kThrowLean;
            const bool looped = std::abs(b.pitch) > kThrowPitch;
            if (hit || laidDown || looped) {
                toThrow.push_back(&b);
                throwStrength.push_back(hit ? dv : glm::length(b.velocityBefore));
            }
        } else if (!b.ridden) {
            b.riderlessTime += dt;
            const bool lying = std::abs(b.lean) > 1.0f;
            if (lying && !b.down && glm::length(b.velocity) < 0.5f)
                b.down = true;
        }
        b.speedBefore = glm::dot(b.velocity, fwd);
    }
    for (size_t k = 0; k < toThrow.size(); ++k)
        throwRider(*toThrow[k], throwStrength[k]);
}

} // namespace sandbox::bikes
