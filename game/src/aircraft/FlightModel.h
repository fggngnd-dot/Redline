#pragma once
// Fixed-wing flight (fleet F6): the aerodynamic forces and moments on an aeroplane from its stability and control
// derivatives, the way flight simulators for training do it (a "derivative" model: each force is a coefficient
// that grows with the angle of attack, sideslip, turn rates and control deflections, times the dynamic pressure),
// with a stall past the wing's maximum lift, the high-lift devices, landing gear, spoilers and the engines.
//
// Numbers for the Solstice come from the Boeing 747 it was studied from:
//   - geometry, mass and inertia, and every derivative at low-altitude cruise: Heffley & Jewell, "Aircraft
//     Handling Qualities Data", NASA CR-2144 (1972), the 747 at 636,636 lb (as the UIUC/FlightGear linear model
//     quotes it);
//   - flap detents 1-5-10-20-25-30, Vref about 150 kt at a typical landing weight (CLmax with flaps 30 about 2.5);
//   - four Pratt & Whitney PW4062-class engines, 63,300 lbf (281.6 kN) of take-off thrust each, about 5 s from
//     idle to take-off thrust (the certification rule for engine acceleration, 14 CFR 33.73).
//
// Frames: the aircraft frame is +Z the nose, +Y up, +X the left wing. The usual flight-mechanics body axes
// (x forward, y right wing, z down) are used inside for the coefficients: p roll right, q pitch up, r yaw right.
//
// Pure maths: no Jolt, no game. Aircraft.cpp applies the result to the body every physics step.

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <vector>

namespace sandbox::aircraft {

struct FlightSpec {
    // Geometry and mass.
    // (The reference area and span are the 747-100's that the derivatives were measured on; the -400's
    // winglets add 6 m of span and little else to these numbers.)
    float wingArea = 511.0f;     // m^2 (reference area)
    float span = 59.7f;          // m (reference span)
    float chord = 8.32f;         // m (mean aerodynamic chord)
    float mass = 288773.0f;      // kg (as flown in the game: a light landing weight)
    glm::vec3 inertia{24.68e6f, 44.88e6f, 67.38e6f}; // kg m^2 about the body x (roll), y (pitch), z (yaw)
    float inertiaXZ = 1.315e6f;
    glm::vec3 centreOfMass{0.0f, 0.5f, 4.3f}; // aircraft frame: on the fuselage's axis, 7% of the weight on the nosewheel
    // Lift and drag, clean.
    float CL0 = 0.21f, CLalpha = 4.4f, CLq = 6.6f, CLadot = 7.0f, CLde = 0.32f;
    float CLmax = 1.45f;         // clean wing
    float CD0 = 0.0164f, inducedK = 0.048f, CDmach = 0.0f;
    // Pitch.
    float Cm0 = 0.0f, Cmalpha = -1.0f, Cmq = -20.5f, Cmadot = -4.0f, Cmde = -1.3f;
    // Lateral-directional.
    float CYbeta = -0.90f, CYdr = 0.12f;
    float Clbeta = -0.16f, Clp = -0.34f, Clr = 0.13f, Clda = 0.013f, Cldr = 0.008f;
    float rollSpoilerCl = 0.025f; // the flight spoilers rising on the down-going wing (the 747 rolls on both)
    float Cnbeta = 0.16f, Cnp = -0.026f, Cnr = -0.28f, Cnda = 0.0018f, Cndr = -0.10f;
    // Control travel (radians): elevator, ailerons, rudder.
    float elevatorMax = 0.35f, aileronMax = 0.35f, rudderMax = 0.35f;
    // High lift: each detent's flap angle (degrees, what the game shows), added lift, drag, max lift and pitch.
    struct Detent {
        int degrees = 0;
        float dCL = 0.0f, dCD = 0.0f, CLmax = 0.0f, dCm = 0.0f;
        float maxSpeed = 999.0f; // placard (m/s): above it the flaps blow back up a notch
    };
    std::vector<Detent> detents;
    float gearCD = 0.012f, gearMaxSpeed = 139.0f; // 270 kt
    float spoilerCL = -0.55f, spoilerCD = 0.075f; // fully up (on the ground)
    // Engines.
    int engines = 4;
    float thrust = 281600.0f;    // N each, static, sea level, take-off
    float idleShare = 0.045f;    // of take-off thrust at idle
    float reverseShare = 0.38f;  // reverse thrust at full reverse, of take-off thrust
    float spoolUp = 5.0f, spoolDown = 3.5f; // s idle to take-off and back
    // A piston engine on a propeller (when propPower > 0): `thrust` is its static pull at full power, falling
    // off with speed as the propeller's efficiency and the engine's power allow (W at full power, sea level).
    float propPower = 0.0f, propEfficiency = 0.8f;
    bool fixedGear = false;      // the wheels stay down (the G key does nothing)
    // Wheels dropped in the air for good (a rocket plane's take-off trolley, the 1903 flyer's launch trolley): G
    // in the air lets them go, and it lands on its skids; stopped on the ground a while, the crew fits them again.
    bool dropsGear = false;
    // A rocket motor (when rocketBurn > 0): `thrust` at full throttle whatever the speed or height, off at idle,
    // for rocketBurn seconds' worth of fuel at full (less throttle, longer); then it glides.
    float rocketBurn = 0.0f;
    float surfaceRate = 0.7f;    // how fast the control surfaces move (rad/s: hydraulics; a hand on a stick is quicker)
    bool tailwheel = false;      // a taildragger: it sits nose up on a steerable tail wheel
    float restPitch = 0.0f;      // its attitude parked on its wheels (radians, + nose up)
    // On the ground.
    float brakeMu = 0.42f;       // best braking with anti-skid on a dry runway (friction share of the load)
    float rollingMu = 0.015f;
    float tillerMax = 1.22f, pedalSteerMax = 0.12f; // nosewheel: 70 deg by the tiller, 7 deg by the pedals
    // Typical speeds the crew's pilot cruises at and tours at (m/s), and the tour's height over the ground.
    float cruiseSpeed = 115.0f, tourHeight = 600.0f;
    // A helicopter's rotor (Rotorcraft.h): when `present`, it flies by the rotor, not by the wing above.
    struct Rotor {
        bool present = false;
        glm::vec3 hub{0.0f};        // aircraft frame
        float radius = 5.5f;        // m
        float omega = 40.0f;        // rad/s at 100% rotor speed
        float thrustShare = 1.55f;  // full collective's thrust over the weight, sea level, out of ground effect
        float cyclicMax = 0.14f;    // rad the disc tilts at full cyclic
        float hubStiffness = 30.0e3f; // N m per rad of disc tilt (the flapping hinges' offset)
        float rollDamping = 15.0e3f, pitchDamping = 27.0e3f, yawDamping = 10.0e3f; // N m per rad/s
        float pedalYaw = 12.0e3f;   // N m at full pedal (the tail rotor)
        float blowback = 0.0015f;   // rad the disc flaps back per m/s through it (speed stability)
        float climbLoss = 0.035f;   // thrust lost per m/s of climb through the disc (the inflow)
        float flatPlate = 1.6f, verticalArea = 14.0f, sideArea = 9.0f; // m^2 of drag (times Cd) along each axis
        float finYaw = 0.9f, stabPitch = 0.5f; // m^3: the fin's and the tailplane's turn into the airflow
        float spinUp = 22.0f, spinDown = 40.0f; // s from stopped to flying speed and back
    } rotor;
    // An airship's envelope (Airship.h): when `present`, it floats on its gas and flies by its hull and fins.
    struct Envelope {
        bool present = false;
        float volume = 5740.0f;      // m^3 of gas
        float heaviness = 120.0f;    // kg it's flown heavy by (weight over the gas's lift), crew and fuel aboard
        float pressureHeight = 2300.0f; // m: above it the gas valves vent and the lift falls with the air
        glm::vec3 buoyancy{0.0f};    // the centre of the gas's lift (aircraft frame)
        glm::vec3 hullCentre{0.0f};  // where the hull's own lift acts (aft of the buoyancy)
        glm::vec3 fins{0.0f};        // the fins' centre of pressure
        glm::vec3 nose{0.0f};        // the nose cone (the mooring mast's cup)
        float finArea = 30.0f;       // m^2 for each pair (horizontal, vertical)
        float finLift = 3.2f;        // per rad (with the hull's carry-over), on the fin area
        float controlLift = 0.9f;    // per rad of elevator or rudder, on the fin area
        float hullLift = 0.25f;      // per rad, on volume^(2/3)
        float axialCD = 0.042f;      // on volume^(2/3), with the gondola, fins and lines
        float crossCD = 0.4f, crossArea = 600.0f; // the hull broadside
        float addedMass = 0.81f;     // k2 - k1 (Lamb's added mass factors for its fineness)
        float munkShare = 0.22f;     // of the potential-flow Munk moment that the real (viscous) hull keeps
        float rollDamping = 1.2e5f, pitchDamping = 2.0e5f, yawDamping = 2.0e5f; // N m per rad/s beyond the fins
        glm::vec3 props[2]{};        // the propellers' hubs (aircraft frame)
        float thrustFade = 0.3f;     // the propellers' thrust lost from standing to 25 m/s
        float mastStiffness = 3.0e4f, mastDamping = 3.0e4f; // the mooring mast's hold on the nose (N/m, N s/m)
    } envelope;
};

// The Solstice's numbers (Boeing 747-400 class).
const FlightSpec& solsticeFlight();
// The Zephyrine's (Learjet 45 class).
const FlightSpec& leewardFlight();
const FlightSpec& flurryFlight();
const FlightSpec& bramblingFlight();
const FlightSpec& cloudbreakFlight();
const FlightSpec& zephyrineFlight();
// The Whinchat's (Cessna 172S class).
const FlightSpec& whinchatFlight();
// The Goldcrest's (Extra 300L class aerobatic two-seater).
const FlightSpec& goldcrestFlight();

// What the pilot asks for this step (each -1..1 unless said).
struct FlightInput {
    float pitch = 0.0f;   // + pull back (nose up)
    float roll = 0.0f;    // + roll right
    float yaw = 0.0f;     // + right rudder (and right on the nosewheel)
    float throttle = 0.0f; // + more thrust, - less (rate of the levers), held
    bool throttleIdle = false, throttleFull = false;
    float tiller = 0.0f;  // the nosewheel tiller (taxiing), + right
    float brakes = 0.0f;  // 0..1 toe brakes, both
    bool parkingBrake = false; // pressed: set or release
    bool gear = false;    // pressed: gear lever up or down
    int flaps = 0;        // pressed: +1 a detent down, -1 a detent up
    bool spoilers = false; // pressed: speed brake lever out / in (on the ground: arms the ground spoilers)
    bool reverse = false; // held: reverse thrust (on the ground, levers at idle)
    bool assistToggle = false; // pressed: the flight assist on or off (FlightAssist.h; the player's keys only)
    float tug = 0.0f;     // the pushback tug at the nose wheel: how fast it pushes the aircraft backwards (m/s)
};

// Everything that moves and its own pace: the levers, the surfaces, the gear, the engines.
struct FlightState {
    // Levers.
    float throttleLever = 0.0f;  // 0 idle .. 1 take-off
    int flapLever = 0;           // detent index
    bool gearLeverDown = true;
    bool speedBrake = false;     // lever out
    bool groundSpoilersArmed = true;
    bool parkingBrake = true;
    // Surfaces (radians): elevator trailing edge down +, each aileron trailing edge down +, rudder + = nose right.
    float elevator = 0.0f, aileronL = 0.0f, aileronR = 0.0f, rudder = 0.0f;
    float pitchTrim = 0.0f;      // radians of elevator the trim holds
    float flapDegrees = 0.0f;    // the flaps' actual position (degrees, follows the lever at their own speed)
    float slats = 0.0f;          // 0..1
    float spoilers = 0.0f;       // 0..1 (speed brake or ground spoilers)
    float spoilerRollL = 0.0f, spoilerRollR = 0.0f; // flight spoilers helping a roll (0..1)
    float gear = 1.0f;           // 0 up and locked .. 1 down and locked
    float refit = 0.0f;          // s stopped on the ground with its dropped wheels gone (FlightSpec::dropsGear)
    float rocketUsed = 0.0f;     // s of full-throttle fuel burned (FlightSpec::rocketBurn)
    float gearDoors = 0.0f;      // 0 shut .. 1 open
    float nosewheel = 0.0f;      // radians, + right
    float brakes = 0.0f;
    std::array<float, 4> n1{};   // each engine's spool 0 (idle) .. 1 (take-off)
    std::array<float, 4> fanAngle{}; // radians, for the fans' turn
    float reverse = 0.0f;        // 0..1 reversers deployed
    bool onGround = true;
    // Readings (for the HUD, sounds and checks).
    float airspeed = 0.0f, alpha = 0.0f, beta = 0.0f, mach = 0.0f;
    float lift = 0.0f;           // N
    float alphaPrev = 0.0f;      // (for the rate of change of the angle of attack)
    bool stalled = false;
    bool overspeedFlaps = false, overspeedGear = false;
    // Rotorcraft: the collective (0 down .. 1 up), the rotor's speed (0 stopped .. 1 flying), its blades' and the
    // tail rotor's turn (radians), and the disc's tilt (forward and to the right, radians) for the view.
    float collective = 0.0f, rotorSpeed = 0.0f, rotorAngle = 0.0f, tailRotorAngle = 0.0f;
    // Damage (AircraftDamage.cpp): blades torn off the main rotor (it gives no lift worth having), the tail
    // rotor gone (nothing holds the yaw against the rotor's torque), and the share of the propellers' pull left.
    bool rotorGone = false, tailRotorGone = false;
    float thrustLeft = 1.0f;
    float discForward = 0.0f, discRight = 0.0f, thrust = 0.0f;
    float wingAgl = 100.0f;      // the wing's height over the ground (ground effect), set by the aircraft each step
    float hubAgl = 100.0f;       // the hub's height over the ground (ground effect), set by the aircraft each step
};

// Moves the levers and everything they drive by one step.
void stepControls(const FlightSpec& spec, const FlightInput& in, FlightState& s, float dt);

struct AeroForces {
    glm::vec3 force{0.0f};   // world, at the centre of mass (aerodynamics + thrust)
    glm::vec3 torque{0.0f};  // world, about the centre of mass
};

// Air at a height (International Standard Atmosphere): density (kg/m^3) and the speed of sound (m/s).
float airDensity(float altitude);
float speedOfSound(float altitude);

// The forces on the aircraft this step. rot: aircraft frame to world; velocity, angularVelocity: world (of the
// centre of mass); wind: world (m/s). Fills s's readings.
AeroForces aeroForces(const FlightSpec& spec, FlightState& s, const glm::quat& rot, const glm::vec3& velocity,
                      const glm::vec3& angularVelocity, const glm::vec3& wind, float altitude, float dt);

// The engines' thrust (N, all of them, along the nose; negative in reverse).
float totalThrust(const FlightSpec& spec, const FlightState& s, float airspeed, float altitude);

} // namespace sandbox::aircraft
