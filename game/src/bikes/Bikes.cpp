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
        BikeDesign d = base("Divvy-Up", "Divvy-Up Bike Share", "share bike", FrameStyle::DockBike);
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
        BikeDesign d = base("Commuter", "Pedalton", "hybrid", FrameStyle::Hybrid);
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
        d.name = "Divvy-Up E";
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
        // Burd One: the black share scooter. Cast aluminium frame, 10 in solid-core tyres, a swappable pack.
        BikeDesign d = scooter("One", "Burd", "share e-scooter", FrameStyle::ShareScooter);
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
        // Lame Gen 4: the green one. Bigger 11 in tyres, dual brakes, a wide textured deck, a double stand.
        BikeDesign d = scooter("Gen 4", "Lame", "share e-scooter", FrameStyle::ShareScooter);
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
        // Ninenot Max: the commuter everyone owns. 19 kg, 10 in tubeless tyres, a 551 Wh pack in the deck,
        // the motor in the back wheel; 18.6 mph in sport mode, a little slower in drive.
        BikeDesign d = scooter("Max", "Ninenot", "folding e-scooter", FrameStyle::FoldingScooter);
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
        // Dualthrone: a motor in each wheel, swingarms on springs both ends, hydraulic discs, a wide grip-taped
        // deck and a 60 V pack: 40 mph with the rider tucked behind the bars.
        BikeDesign d = scooter("Thunderclap", "Dualthrone", "dual-motor e-scooter", FrameStyle::DualScooter);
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
        // Razzle kick scooter: 200 mm polyurethane wheels, no motor, a spring fender brake under the heel.
        BikeDesign d = scooter("A5 Lux", "Razzle", "kick scooter", FrameStyle::KickScooter);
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
        // Plodrunner: a fat-tyre utility e-bike on 20 x 3.3 in tyres, a 750 W rear hub and a thumb throttle
        // (US class 2: the motor stops helping at 20 mph), a rack and a 672 Wh pack on the down tube.
        BikeDesign d = c[size_t(BikeModel::PedaltonCommuter)];
        d.name = "Plodrunner";
        d.maker = "Sadpower";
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
        // Turbo Lethargo: the trail bike with a mid-drive that multiplies the rider's own effort (US class 1).
        BikeDesign d = c[size_t(BikeModel::SwitchrockTrail)];
        d.name = "Turbo Lethargo";
        d.maker = "Generalized";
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
    float frontEase = 1.0f; // how much of the front lever the rider dares use (eases off as the rear lifts)
    float driveEase = 1.0f; // how much of a scooter's throttle the rider dares use (eases off as the front lifts)
    bool motorOn = false;   // a scooter's motor engaged (it stays engaged below the kick-start speed once running)
    bool lastDown = false;
};

namespace {

// The body: the frame (and the rider while someone is aboard), with the centre of mass put where
// the design says. Riderless it is just the bike: lower, lighter, its weight between the wheels.
JPH::RefConst<JPH::Shape> bodyShape(const BikeDesign& d, bool withRider)
{
    const float halfLen = d.wheelbase * 0.5f + 0.5f * (d.frontRadius + d.rearRadius) * 0.55f;
    // Seated, a rider's head is ~1.62 m up; stood on a scooter's deck, a whole person's height above it.
    const float top = withRider ? (d.standing ? d.deckHeight + 1.78f : 1.62f) : std::max(d.grips.y, d.saddle.y) + 0.04f;
    const float bottom = d.standing ? std::max(d.deckHeight - 0.05f, 0.06f) : 0.22f;
    JPH::RefConst<JPH::Shape> box =
        JPH::RotatedTranslatedShapeSettings(JPH::Vec3(0.0f, 0.5f * (top + bottom), 0.0f), JPH::Quat::sIdentity(),
                                            new JPH::BoxShape(JPH::Vec3(withRider ? 0.24f : 0.14f, 0.5f * (top - bottom), halfLen), 0.03f))
            .Create()
            .Get();
    const float comY = withRider ? d.comHeight : 0.55f * (d.frontRadius + d.rearRadius) + 0.15f;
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
        const float rear = std::max(c.brake, c.rearBrake);
        const bool braking = front > 0.0f || rear > 0.0f;
        rig.wheels[0]->mMaxBrakeTorque = d.frontBrakeTorque * front;
        rig.wheels[1]->mMaxBrakeTorque = d.rearBrakeTorque * rear;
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

        // --- Air and rolling drag ---
        const glm::vec3 vel = b.velocity;
        const float sp = glm::length(vel);
        if (sp > 0.05f) {
            const float area = d.dragArea * (b.ridden ? 1.0f : 0.35f) * (c.sprint ? 0.92f : 1.0f);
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
        if (b.ridden && std::abs(c.shift) > 0.01f) {
            const glm::vec3 right = rot * glm::vec3(-1, 0, 0);
            const bool grounded = rw->HasContact() || fw->HasContact();
            const float arm = 0.16f * (grounded ? 1.0f : 0.35f);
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

        // --- Balance: the rider holds the lean the turn needs. ---
        // The turn the bike is actually making (forward speed x yaw rate = the sideways acceleration)
        // says how far it must lean so the ground's push goes through the centre of mass:
        // tan(lean) = v w / g = v^2 / g r. The rider leans the bike there, as they do by steering and
        // shifting their hips; at a standstill they hold it upright (a foot down).
        if (b.ridden && rw->HasContact() && fw->HasContact()) {
            const float yawRate = glm::dot(b.angularVelocity, glm::vec3(0, 1, 0));
            rig.turn = rig.turn + (yawRate - rig.turn) * std::min(1.0f, dt * 12.0f);
            float target = std::atan(-std::max(v, 0.0f) * rig.turn / kG);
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
