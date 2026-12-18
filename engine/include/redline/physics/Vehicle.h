#pragma once
// A four-wheeled car or truck, driven by Jolt's vehicle constraint: real
// suspension springs, tyres that grip and slide (weight transfer decides how
// much each one can do), an engine with a torque curve, an automatic gearbox,
// a differential, anti-roll bars, brakes and a handbrake.
//
// The body is an ordinary dynamic rigid body, so it collides with the world,
// props, ragdolls and other cars like anything else. Nothing here draws or
// plays sound: the game reads state() and wheel() to do that.

#include "redline/physics/PhysicsWorld.h"

#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <Jolt/Physics/Vehicle/VehicleDifferential.h>

#include <array>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace JPH {
class WheeledVehicleController;
class WheelSettingsWV;
class VehicleCollisionTester;
} // namespace JPH

namespace redline::physics {

enum class DriveLayout { FrontWheel, RearWheel, AllWheel };

// Everything that makes one model of car feel like itself. Lengths in
// metres in the car's own frame: +Z forward, +Y up, +X to the driver's left,
// y = 0 at the ground under the car when it sits at rest.
struct VehicleSettings {
    // Body
    float mass = 1500.0f;                 // kg, kerb weight plus a driver
    std::vector<glm::vec3> hullPoints;    // outline of the body (a convex hull is built around them)
    float centerOfMassHeight = 0.50f;     // above the ground: lower = harder to roll over
    float centerOfMassForward = 0.05f;    // + toward the front (front-engined cars are nose-heavy)

    // Wheels (front pair, rear pair)
    float wheelbase = 2.75f;              // front axle to rear axle
    float axleCenter = 0.0f;              // z of the point halfway between the axles
    float frontTrack = 1.58f, rearTrack = 1.58f; // centre of left tyre to centre of right tyre
    float wheelRadius = 0.33f;
    float wheelWidth = 0.22f;
    float suspensionTravel = 0.24f;       // how far a wheel can move up and down
    float rideHeight = 0.10f;             // how far the springs sit compressed at rest
    float frontSpringHz = 1.45f, rearSpringHz = 1.55f; // stiffness, as a bounce frequency
    float damping = 0.42f;                // 0..1 of critical damping
    float antiRollStiffness = 1000.0f;    // N/m: resists leaning in corners
    // Most the body may lean (roll or pitch) away from upright, degrees. 180: it can roll over.
    float maxPitchRollDegrees = 180.0f;
    float maxSteerDegrees = 34.0f;
    float frontGrip = 1.0f, rearGrip = 1.0f; // tyre friction multipliers
    float brakeTorque = 2200.0f;          // Nm per wheel
    float handbrakeTorque = 3500.0f;      // Nm per rear wheel

    // Engine and gearbox
    DriveLayout drive = DriveLayout::RearWheel;
    float engineTorque = 420.0f;          // Nm at the peak of the curve
    float idleRpm = 800.0f, redlineRpm = 6500.0f;
    std::vector<float> gearRatios{3.6f, 2.19f, 1.41f, 1.0f, 0.83f, 0.69f};
    float reverseRatio = -3.2f;
    float finalDrive = 3.42f;
    float shiftUpRpm = 5600.0f, shiftDownRpm = 2600.0f;
    float shiftTime = 0.22f;
    float dragCoefficient = 0.32f;        // aerodynamic drag (Cd)
    float frontalArea = 2.2f;             // m²

    // Tyres: grip (friction coefficient) against slip, as points of a curve.
    // Longitudinal: x = slip ratio (0 rolling .. 1 locked or spinning);
    // lateral: x = slip angle in degrees. Empty = the default street tyre
    // (defaultLongitudinalGrip / defaultLateralGrip).
    std::vector<glm::vec2> longitudinalGrip, lateralGrip;
    static std::vector<glm::vec2> defaultLongitudinalGrip();
    static std::vector<glm::vec2> defaultLateralGrip();
};

// Crash damage that reaches the drivetrain and steering (game/src/vehicles/softbody).
struct DrivetrainDamage {
    int topGear = 0;          // highest forward gear that still engages (0 = all of them)
    float clutch = 1.0f;      // clutch grip left: 1 as new .. 0 slips completely (engine revs, car doesn't go)
    std::array<bool, 2> axleBroken{}; // front, rear: a driveshaft or half-shaft gone, no drive to that axle
    float steering = 1.0f;    // steering lock left (a bent rack or tie rod)
    bool operator==(const DrivetrainDamage&) const = default;
};

// What one wheel is doing, for drawing and sound.
struct WheelState {
    glm::vec3 position{0.0f};  // centre (world)
    glm::quat steering{1, 0, 0, 0}; // body rotation x steering (no spin): for brakes and calipers
    float spinAngle = 0.0f;    // radians around the axle
    float steerAngle = 0.0f;   // radians, + = toward the car's left
    float suspension = 0.0f;   // 0 = fully up (compressed) .. 1 = fully down
    bool onGround = false;
    float longitudinalSlip = 0.0f; // 0 = rolling; bigger = spinning up or locked and skidding
    float lateralSlip = 0.0f;      // radians: sliding sideways
    glm::vec3 contactPoint{0.0f};
    bool detached = false;     // torn off in a crash: don't draw it on the car
};

struct VehicleState {
    glm::vec3 position{0.0f};
    glm::quat rotation{1, 0, 0, 0};
    glm::vec3 velocity{0.0f};
    float forwardSpeed = 0.0f; // m/s along the car's nose (negative backing up)
    float rpm = 0.0f;
    int gear = 0;              // -1 reverse, 0 neutral, 1.. forward gears
    float throttle = 0.0f;     // what the engine is actually being asked for (0..1)
    bool braking = false;
    bool reversing = false;
    int wheelsOnGround = 0;
};

// What the driver is doing with the controls.
struct DriverInput {
    float throttle = 0.0f; // 0..1: W / right trigger
    float brake = 0.0f;    // 0..1: S / left trigger. Held when stopped: backs up
    float steer = 0.0f;    // -1 full left .. +1 full right
    bool handbrake = false;
};

class Vehicle {
public:
    Vehicle(PhysicsWorld& world, const VehicleSettings& settings, const glm::vec3& position, const glm::quat& rotation);
    ~Vehicle();
    Vehicle(const Vehicle&) = delete;
    Vehicle& operator=(const Vehicle&) = delete;

    // Before each physics step. Turns the keys into pedal, steering and gear
    // commands, the way a driver would (brake to a stop, then reverse).
    void drive(const DriverInput& input, float dt);
    // No one at the wheel: engine idles, handbrake on.
    void park();
    // After each physics step: reads back state() and the wheels.
    void afterPhysics();

    void teleport(const glm::vec3& position, const glm::quat& rotation);

    // A tyre shot out (or torn on a kerb): it goes flat, so the car sits
    // lower on that corner, grips far less, pulls to that side and drags.
    void puncture(int wheel);
    bool flat(int wheel) const { return wheel >= 0 && wheel < 4 && m_flat[size_t(wheel)]; }

    // Crash damage (game/src/vehicles/softbody). A new collision hull for a
    // crumpled body (car frame, same as VehicleSettings::hullPoints; the mass
    // and centre of mass stay as they were).
    void setHull(const std::vector<glm::vec3>& points);
    // How much of the engine's torque is left (0 = dead .. 1 = as new).
    void setEnginePower(float fraction);
    float enginePower() const { return m_enginePower; }
    // A wheel knocked out of line: where its mount moved to (car frame) and
    // how the wheel is now tilted (toe and camber, as a rotation of the car frame).
    void setWheelAlignment(int wheel, const glm::vec3& offset, const glm::quat& tilt);
    // Gearbox, clutch, drive shafts and steering hurt in a crash (kept through retune()).
    void setDrivetrainDamage(const DrivetrainDamage& damage);
    const DrivetrainDamage& drivetrainDamage() const { return m_drivetrain; }
    // No drive reaches the road: every driven axle broken, or the clutch is gone.
    bool driveLost() const;
    // New handling numbers on a live car (the handling file was edited):
    // engine, gearbox, brakes, steering, springs, anti-roll bars, grip, tyre
    // curves and drag change at once. Mass, centre of mass, hull, wheel
    // positions and sizes, suspension travel and drive layout keep their old
    // values until the car is spawned again.
    void retune(const VehicleSettings& settings);
    // Torn off: the corner drops onto its hub, no grip, no drive, no brake.
    void detachWheel(int wheel);
    bool wheelDetached(int wheel) const { return wheel >= 0 && wheel < 4 && m_detached[size_t(wheel)]; }

    const VehicleState& state() const { return m_state; }
    const std::array<WheelState, 4>& wheels() const { return m_wheels; } // front left, front right, rear left, rear right
    const VehicleSettings& settings() const { return m_settings; }
    JPH::BodyID body() const { return m_body; }
    float steerAngleSmoothed() const { return m_steer; }

private:
    PhysicsWorld& m_world;
    VehicleSettings m_settings;
    JPH::BodyID m_body;
    JPH::Ref<JPH::VehicleConstraint> m_constraint;
    JPH::Ref<JPH::VehicleCollisionTester> m_tester;
    JPH::WheeledVehicleController* m_controller = nullptr;
    VehicleState m_state;
    std::array<WheelState, 4> m_wheels{};
    std::array<JPH::WheelSettingsWV*, 4> m_wheelSettings{}; // owned by the constraint; changed when a tyre goes flat
    std::array<bool, 4> m_flat{};
    std::array<bool, 4> m_detached{};
    std::array<glm::vec3, 4> m_wheelRest{}; // mounting points as built (car frame)
    std::array<glm::quat, 4> m_wheelTilt{glm::quat(1, 0, 0, 0), glm::quat(1, 0, 0, 0), glm::quat(1, 0, 0, 0), glm::quat(1, 0, 0, 0)};
    void applyDrivetrain();
    DrivetrainDamage m_drivetrain;
    std::vector<JPH::VehicleDifferentialSettings> m_baseDifferentials; // as built (one per driven axle)
    float m_baseTorque = 0.0f;
    float m_peakLongitudinal = 1.15f; // top of the longitudinal tyre curve (anti-lock brakes hold the tyre there)
    float m_enginePower = 1.0f;
    float m_steer = 0.0f;          // smoothed steering (-1..1)
    float m_direction = 1.0f;      // +1 driving forward, -1 backing up
    bool m_parked = true;
};

} // namespace redline::physics
