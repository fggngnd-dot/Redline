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

#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <Jolt/Physics/Vehicle/VehicleDifferential.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>
#include <utility>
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
    // Solid boxes added to the hull, each a centre and half extents in the body's frame: parts that
    // would spoil the convex hull's shape (a trailer's landing gear legs).
    std::vector<std::pair<glm::vec3, glm::vec3>> extraBoxes;
    // A trailer's landing gear (extraBoxes[0]) winds down this far before it's dropped (m; 0: none).
    float landingGearReach = 0.0f;
    float centerOfMassHeight = 0.50f;     // above the ground: lower = harder to roll over
    float centerOfMassForward = 0.05f;    // + toward the front (front-engined cars are nose-heavy)

    // Wheels (front pair, rear pair)
    float wheelbase = 2.75f;              // front axle to rear axle
    float axleCenter = 0.0f;              // z of the point halfway between the axles
    float frontTrack = 1.58f, rearTrack = 1.58f; // centre of left tyre to centre of right tyre
    float wheelRadius = 0.33f;
    float wheelWidth = 0.22f;
    float rearWheelRadius = 0.0f, rearWheelWidth = 0.0f; // staggered rear wheels; 0 = the same as the front
    float wheelMass = 20.0f;              // kg per wheel and tyre (a truck's dual pair: ~200)
    // The wheels have weight of their own under the springs (the wheel and tyre, hub, brake and half the arm:
    // ~2.2 x wheelMass). Pushed back down only by its spring against its damper, a wheel can't drop faster than
    // that lets it, so off the top of a bump or a crest at speed it leaves the road for a moment and comes back down
    // onto it, and over a run of bumps it skips and the body bounces, as a real car's does. Off: it follows the
    // road down at once (it weighed nothing). REDLINE_WHEEL_HOP=0 turns it off everywhere (to compare).
    bool wheelHop = true;
    float rimRadius = 0.0f;               // the alloy's outer lip (what's left to roll on once the tyre is gone); 0 = 68% of wheelRadius
    float suspensionTravel = 0.24f;       // how far a wheel can move up and down
    // Droop past the spring's free length (m): a linear spring with no preload goes slack one sag below the
    // ride height, so that is all the wheel could drop; a real wheel hangs further, on the damper's stop (its
    // spring loose or on a helper). 0 = none. With it, a wheel follows the road down off the back of a bump
    // instead of leaving it (a low car's front wheels were in the air for a sixth of a second after a
    // parking-lot bump at 10 km/h).
    float extraDroop = 0.0f;
    // How far each axle's tyres can rise from rest before they meet the inside of their arches (m; measured from the
    // body: sandbox::archRoom). The bump stop comes down to it, so a kerb or a pothole's far edge pushes a wheel up
    // into its arch and no further, never through the fender (vvslov 01-01). 0 = the travel's own.
    float frontBumpRoom = 0.0f, rearBumpRoom = 0.0f;
    float rideHeight = 0.10f;             // how far the springs sit compressed at rest
    float frontSpringHz = 1.45f, rearSpringHz = 1.55f; // stiffness, as a bounce frequency
    float damping = 0.42f;                // 0..1 of critical damping
    // What each wheel of an axle carries at rest (kg; front, rear). 0: worked out from the body
    // (right for anything that carries only itself). A trailer's tandem carries only part of its
    // weight (the kingpin takes the rest), so its springs are rated for that.
    float frontWheelLoad = 0.0f, rearWheelLoad = 0.0f;
    // Rate the springs for each axle's static share of the weight (from the centre of mass, by levers about the
    // axles) when no loads are given. Without it Jolt rates them by the mass it sees at each wheel, which isn't
    // the load they carry: a nose-heavy pickup's front sat 2 cm off its bump stops at rest. (The handed-over cars.)
    bool axleLoadSprings = false;
    // A nose (or whole-car) lift, as low supercars have: below liftKmh the springs carry the body this much
    // higher (m, front and rear) for kerbs, ramps and speed bumps; past it they let it down to its own ride
    // height. It moves at a lift's pace (~1.5 cm a second) and only while driven, so a parked car sits at its
    // design height. 0 = none.
    float liftFront = 0.0f, liftRear = 0.0f;
    float liftKmh = 40.0f;
    // Air ride with a levelling valve on the rear axle (a tractor's drive tandem): the bags pump
    // up under the trailer's weight on the fifth wheel and the ride height comes back over a second or two.
    bool rearAirRide = false;
    // The front anti-roll bar, N per metre of difference between its two springs, and the rear's
    // as a share of it: resists leaning in corners (a stiffer front bar pushes the nose wide).
    float antiRollStiffness = 18000.0f;   // a family car's
    float rearAntiRollShare = 0.6f;
    // Most the body may lean (roll or pitch) away from upright, degrees. 180: it can roll over.
    float maxPitchRollDegrees = 180.0f;
    float maxSteerDegrees = 34.0f;
    // Roll-over mitigation (as a three-wheeler's stability system has): the front wheels never turn further than
    // asks for more than this many g of turn at the speed it's going, so it can't be flicked onto its side. 0 = off.
    float lateralLimitG = 0.0f;
    // Steered by the back wheels instead (a street sweeper's single steered twin wheel at the tail): the front pair
    // runs straight, the back pair turns the other way for the same turn.
    bool rearSteer = false;
    // A crawler (an excavator, a dozer): it goes on two tracks, steered by running one faster than the other (on the
    // spot, one forward and one back). Its four wheels only carry it: Vehicle::driveTracked pushes each side by what
    // its track would, toward governedSpeed (its top speed); the wheels don't steer, nor drive.
    bool tracked = false;
    // A snowmobile: skis in front, a track behind, made for snow (WheelSurface::snow). On bare ground its skis skate
    // and scrape, so it steers poorly, its track's slide rails drag, and it's held to bareSpeed (m/s, 0 = no limit)
    // as a rider would to keep the rails from melting: snowRunnerSurface.
    bool snowRunner = false;
    float bareSpeed = 0.0f;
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
    // The crank, flywheel and clutch's turning inertia (kg m2). A car's ~0.25; a quad's or a bike's single or twin
    // ~0.03: through a quad's short overall gearing (20+ : 1 in first) a car's flywheel would weigh it down like
    // two tonnes more, and the engine's own drag (it scales with this) would eat most of its torque at the top.
    float engineInertia = 0.25f;
    // How hard the clutch bites (Nm per rad/s of slip across it). 0 = a car's (12). Big diesels need
    // far more: a weak clutch can only pass their torque by slipping the engine up to its limiter.
    float clutchStrength = 0.0f;
    float dragCoefficient = 0.32f;        // aerodynamic drag (Cd)
    float frontalArea = 2.2f;             // m²
    // Downforce: the lift coefficient times its area (Cl·A, m², 0 = none), pressing the car down with the
    // square of speed like drag. downforceFront is the share on the front axle; the rest goes on the rear.
    float downforceArea = 0.0f;
    float downforceFront = 0.4f;
    // How far apart a driven axle's two wheels may turn (fastest over slowest, Jolt's limited-slip ratio): 1.4 is
    // a mild street limited-slip; a supercar's locking (electronic) differential is ~1.1, so a launch doesn't
    // spin up the tyre that the engine's torque reaction lightens while the other one stands still.
    float diffLock = 1.4f;
    // Launch control (0 = the car has none): held at a standstill with brake and throttle both floored, the
    // engine sits at this many rpm with the clutch open; let go of the brake and it drops the clutch, the
    // traction control holding the driven tyres at their best slip. A car without it does a burnout instead.
    float launchRpm = 0.0f;

    // A semi-trailer: no engine and no steering. Both "axles" are its tandem at
    // the back; the nose rides on a tractor's fifth wheel (physics/Coupling.h),
    // and its air brakes follow the tractor's pedal (Vehicle::tow).
    bool trailer = false;
    // A full trailer on a drawbar (the airport's power cart): it stands on its own two axles and its front axle
    // turns on a turntable, free like a castor: Vehicle::tow points it the way that axle is moving.
    bool dolly = false;
    bool tractionControl = true; // asks the engine for no more torque than the driven tyres can put down
    bool stabilityControl = true; // brakes a wheel to pull the car straight when it slides sideways (off with the handbrake)
    // Road-speed governor (m/s, 0 = none): fleet trucks are set at 105-115 km/h. The throttle fades
    // over the last 3 km/h below it and is shut above it, as an engine computer does.
    float governedSpeed = 0.0f;

    // Tyres: grip (friction coefficient) against slip, as points of a curve.
    // Longitudinal: x = slip ratio (0 rolling .. 1 locked or spinning);
    // lateral: x = slip angle in degrees. Empty = the default street tyre
    // (defaultLongitudinalGrip / defaultLateralGrip).
    std::vector<glm::vec2> longitudinalGrip, lateralGrip;
    static std::vector<glm::vec2> defaultLongitudinalGrip();
    static std::vector<glm::vec2> defaultLateralGrip();
    // Pacejka's Magic Formula, y = D sin(C atan(Bx - E(Bx - atan Bx))), sampled into a curve
    // from 0 to xMax (dense near the peak, where it bends): B stiffness, C shape, D peak grip,
    // E how it falls off past the peak.
    static std::vector<glm::vec2> magicFormula(float B, float C, float D, float E, float xMax, int samples = 40);
};

// Crash damage that reaches the drivetrain and steering (game/src/vehicles/softbody).
struct DrivetrainDamage {
    int topGear = 0;          // highest forward gear that still engages (0 = all of them)
    float clutch = 1.0f;      // clutch grip left: 1 as new .. 0 slips completely (engine revs, car doesn't go)
    std::array<bool, 2> axleBroken{}; // front, rear: a driveshaft or half-shaft gone, no drive to that axle
    float steering = 1.0f;    // steering lock left (a bent rack or tie rod)
    bool operator==(const DrivetrainDamage&) const = default;
};

// A tyre's life after it's hurt, in the order it happens (tyres are real: a
// bullet lets the air out over a couple of seconds, a flat run fast tears
// itself to pieces, and then the car is on its metal rim).
enum class TyreCondition : uint8_t {
    Inflated,
    Leaking,   // holed: the air going out over 1-4 s, the corner sinking
    Flat,      // sidewall folded under the rim: little cornering grip, drags, pulls to that side
    Shredding, // a flat run fast: rubber tearing off in strips
    Rim,       // bare metal on asphalt: sparks, slides, and the edge can dig in and trip the car over
};

struct TyreState {
    TyreCondition condition = TyreCondition::Inflated;
    float pressure = 1.0f;  // 1 = inflated .. 0 = no air
    float wear = 0.0f;      // flat: heat and damage building up (1 = starts to shred); shredding: how much rubber is gone
    bool sparking = false;  // a bare rim grinding along the road right now
    bool digging = false;   // the rim's edge gouging the road (a sideways slide on the rim)
};

// Something a tyre did this step, for sound and effects.
enum class TyreEventKind : uint8_t {
    Burst,     // a blowout: a bang and a jolt
    Shed,      // a strip of tread flung off
    RimDown,   // the last of the tyre gone: on the rim from here
    KerbTrip,  // slid sideways into a kerb (or step) hard enough to be tripped
};
struct TyreEvent {
    TyreEventKind kind = TyreEventKind::Burst;
    int wheel = 0;
    glm::vec3 position{0.0f};  // world
    glm::vec3 velocity{0.0f};  // world: of the wheel (a flung strip of tread starts with it)
    float strength = 0.0f;     // Burst: road speed m/s; KerbTrip: how fast it hit the kerb sideways (m/s)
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
    float radius = 0.0f;       // rolling radius now (smaller as the tyre goes down)
    float spinRate = 0.0f;     // rad/s around the axle (+ rolling forward): a shaft geared to it turns with it
    TyreState tyre;
};

// What a tyre is running on, set by the game before each step (rain, snow,
// slush, ice). Scales the tyre curves' grip and adds rolling drag.
struct WheelSurface {
    float grip = 1.0f;    // peak friction against dry asphalt (wet ~0.75, packed snow ~0.3, black ice ~0.1)
    float rolling = 0.0f; // extra rolling resistance coefficient (loose snow and slush to push through)
    float snow = 0.0f;    // 0..1 how much of what's under it is snow or ice (a snowmobile's skis and track want it)
};

// What a snowmobile's ski (front) or track (back) gets from a surface: on snow the ski's keel and the track's paddles
// bite better than a tyre does; on bare ground the ski skates and the track's slide rails drag.
WheelSurface snowRunnerSurface(const WheelSurface& tyre, bool ski);

struct VehicleState {
    glm::vec3 position{0.0f};
    glm::quat rotation{1, 0, 0, 0};
    glm::vec3 velocity{0.0f};
    float forwardSpeed = 0.0f; // m/s along the car's nose (negative backing up)
    float rpm = 0.0f;
    int gear = 0;              // -1 reverse, 0 neutral, 1.. forward gears
    float throttle = 0.0f;     // what the engine is actually being asked for (0..1)
    float engineTorque = 0.0f; // Nm the engine makes at the crank now (its block feels the same twist back)
    bool stability = false;    // stability control is braking a wheel to pull a slide straight (the dash light)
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
    bool noPower = false;  // the engine isn't running: the pedals only brake, nothing drives it either way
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
    // A trailer behind a tractor: its brakes follow the tractor's (the air line),
    // and its spring brakes come on when the tractor is parked.
    // A dolly (VehicleSettings::dolly) also turns its front axle the way it's being pulled.
    void tow(const Vehicle& tractor, float dt);
    // Winds a trailer's landing gear down (to stand on when it's dropped) or up (to drive).
    void lowerLandingGear(bool down);
    bool landingGearDown() const { return m_gearDown; }
    // What the brake pedal and handbrake are doing now (0..1), as the controller sees them.
    float brakeInput() const;
    bool parked() const { return m_parked; }
    // After each physics step: reads back state() and the wheels.
    void afterPhysics();

    void teleport(const glm::vec3& position, const glm::quat& rotation);
    // A car put into the world already moving (traffic spawned at speed, a test launch): its wheels roll
    // at the road speed too, or they'd scrub the car down while they spin up (a truck's heavy wheels a lot).
    void rollWheelsAt(float forwardSpeed);
    // And in the gear a driver would be in at that speed, clutch home, engine turning to match: without it
    // the automatic starts in a low gear and the engine drags the car down until it has shifted up.
    void gearFor(float forwardSpeed);

    // A bullet through a tyre: it leaks down over a couple of seconds, or
    // bursts outright when the car is going fast (the hot, loaded tyre lets go).
    void shootTyre(int wheel);
    // A blowout (spike strip, crash, kerb): flat at once, with a bang and a
    // tug toward that corner at speed.
    void puncture(int wheel);
    // Let down without a bang (spike-strip quills, a slashed tyre): flat, quietly.
    void deflate(int wheel);
    // Puts a tyre straight into a state (tests, screenshots, the dev menu).
    void setTyreCondition(int wheel, TyreCondition condition);
    // Down on that corner: leaking badly, flat, shredding or on the rim.
    bool flat(int wheel) const;
    const TyreState& tyre(int wheel) const { return m_tyres[size_t(std::clamp(wheel, 0, 3))]; }
    // What the tyres did since the last call (bursts, flung tread, kerb trips).
    std::vector<TyreEvent> takeTyreEvents();
    // Bulletproof run-flats (armoured cars, a paid upgrade): bullets don't hole them.
    void setBulletproofTyres(bool on) { m_bulletproof = on; }
    bool bulletproofTyres() const { return m_bulletproof; }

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
    // A load put on or taken off (a dump truck tipping its gravel): the new mass and centre of mass, at once.
    void setLoad(float mass, float centerOfMassHeight, float centerOfMassForward);
    // Torn off: the corner drops onto its hub, no grip, no drive, no brake.
    void detachWheel(int wheel);
    bool wheelDetached(int wheel) const { return wheel >= 0 && wheel < 4 && m_detached[size_t(wheel)]; }

    // The road under one tyre (front left, front right, rear left, rear right).
    void setWheelSurface(int wheel, const WheelSurface& surface);
    const WheelSurface& wheelSurface(int wheel) const { return m_surface[size_t(std::clamp(wheel, 0, 3))]; }

    const VehicleState& state() const { return m_state; }
    const std::array<WheelState, 4>& wheels() const { return m_wheels; } // front left, front right, rear left, rear right
    const VehicleSettings& settings() const { return m_settings; }
    float lift() const { return m_lift; } // the nose lift's share up (0 = down)
    JPH::BodyID body() const { return m_body; }
    // The wheels don't touch this body (a semi's tractor and trailer overlap at the fifth wheel:
    // the drive tyres would find the trailer's underside). Invalid ID: touch everything again.
    void ignoreForWheels(JPH::BodyID other) { m_wheelFilter.other = other; }
    float steerAngleSmoothed() const { return m_steer; }

private:
    PhysicsWorld& m_world;
    VehicleSettings m_settings;
    JPH::BodyID m_body;
    JPH::Ref<JPH::VehicleConstraint> m_constraint;
    JPH::Ref<JPH::VehicleCollisionTester> m_tester;
    struct WheelFilter : JPH::BodyFilter {
        JPH::BodyID self, other;
        bool ShouldCollide(const JPH::BodyID& id) const override { return id != self && id != other; }
    } m_wheelFilter;
    JPH::WheeledVehicleController* m_controller = nullptr;
    VehicleState m_state;
    std::array<WheelState, 4> m_wheels{};
    std::array<JPH::WheelSettingsWV*, 4> m_wheelSettings{}; // owned by the constraint; changed when a tyre goes flat
    std::array<TyreState, 4> m_tyres{};
    std::array<float, 4> m_fullRadius{};    // the tyre's radius when inflated
    std::array<float, 4> m_tripCooldown{};
    std::array<glm::vec3, 4> m_edges{};
    std::array<float, 4> m_squash{}; // how far each sidewall gives over a step's corner (the wheel tester) // the step corner each tyre met head on this step (the wheel tester; 0 = none)
    std::vector<TyreEvent> m_tyreEvents;
    bool m_bulletproof = false;
    float m_lastDt = 1.0f / 60.0f;
    std::vector<Scrape> m_scrapes; // (scratch for applyScrapes)
    float rimRadius() const;
    // Before each step: the floor's push back off the ledges it slid over (PhysicsWorld::setSoftUnderside).
    void applyScrapes();
    void burst(int wheel);
    // Before each step: air out, wear, radius, drag of a hurt tyre, and kerb trips.
    void updateTyres(float dt);
    std::array<bool, 4> m_detached{};
    std::array<WheelSurface, 4> m_surface{};
    std::array<WheelSurface, 4> m_tyreSurface{}; // as the game set it (a snowmobile's m_surface is its runners' take on it)
    bool m_trackTurn = false; // a crawler being steered this step (driveTracked): its wheels slide sideways
    std::array<glm::vec3, 4> m_wheelRest{}; // mounting points as built (car frame)
    std::array<glm::quat, 4> m_wheelTilt{glm::quat(1, 0, 0, 0), glm::quat(1, 0, 0, 0), glm::quat(1, 0, 0, 0), glm::quat(1, 0, 0, 0)};
    void applyDrivetrain();
    DrivetrainDamage m_drivetrain;
    std::vector<JPH::VehicleDifferentialSettings> m_baseDifferentials; // as built (one per driven axle)
    float m_baseTorque = 0.0f;
    float m_peakLongitudinal = 1.15f; // top of the longitudinal tyre curve (anti-lock brakes hold the tyre there)
    float m_clutch = 12.0f; // the clutch when engaged, wear and damage included (let go while braking at idle)
    float m_peakLongSlip = 0.1f;      // the slip ratio at that peak
    float m_peakLateral = 1.14f;      // top of the lateral curve, and the slip angle (degrees) it's at
    float m_peakLatSlip = 6.0f;
    float m_upshiftWait = 0.0f;
    float m_lastBeta = 0.0f;          // sideslip last step (stability control)
    bool m_launchHeld = false; // launch control holding the revs, waiting for the brake to come off
    std::array<float, 4> m_driveFriction{}; // tyre grip at the slip the engine turned each wheel to this step
    std::array<float, 4> m_gripForce{};     // drive force (N) each tyre can take at its peak (traction control)       // how long the box has wanted a higher gear that wheelspin kept it from
    float m_enginePower = 1.0f;
    float m_steer = 0.0f;          // smoothed steering (-1..1)
    float m_dollySteer = 0.0f;     // a dolly's turntable (VehicleSettings::dolly), held at a standstill
    float m_direction = 1.0f;      // +1 driving forward, -1 backing up
    bool m_parked = true;
    void engineBraking(); // off the throttle in gear: the crank's drag on the wheels
    void driveTracked(const DriverInput& in, float dt); // a crawler's two tracks (VehicleSettings::tracked)
    bool m_rollingOn = false; // driven until now: left to roll on (park) rather than braked
    bool m_gearDown = false;
    // Air ride: the levelling valve's slow view of the rear axle's spring length, and the bags' extra pressure (as preload).
    float m_rearLevel = 0.0f, m_rearPreload = 0.0f, m_levelClock = 0.0f, m_rearTarget = 0.0f;
    void levelAirRide(float dt);
    void moveLift(float dt);
    float m_lift = 0.0f;   // the lift's share, 0 (down) .. 1 (up)
    std::array<float, 4> m_baseMaxLength{}; // each wheel's longest suspension with the lift down
    std::array<float, 4> m_freeLength{};    // each wheel's spring free length, as a suspension length (lift down)
    // The wheels' own weight (VehicleSettings::wheelHop): each one's suspension length and how fast it is
    // dropping, and how much of its travel it can't reach this step (taken off its longest length).
    std::array<float, 4> m_hopLength{}, m_hopSpeed{}, m_hopCut{};
    bool m_hopReady = false;
    void stepWheelHop();
    void applyAntiRollBars();
public:
    float airRidePreload() const { return m_rearPreload; }
private:
};

} // namespace redline::physics
