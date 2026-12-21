#pragma once
// Two-wheelers (fleet milestone F1): bicycles first, then e-scooters,
// mopeds, motorbikes and dirt bikes on the same code. Each one is a real
// two-wheeled rigid body on Jolt's motorcycle controller: springs and tyres
// on both wheels, a lean that balances the turn (tan lean = v^2 / g r), and
// brakes, throttle and the rider's weight acting on the real centre of mass,
// so stoppies and wheelies happen on their own when the forces say so.
//
// Pure simulation like BoatSystem: nothing here draws or plays sounds.
//
// Bike frame: +Z forward, +Y up, +X to the rider's left; y = 0 on the ground
// under the bike when it stands upright at rest.

#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace JPH {
class VehicleConstraint;
class MotorcycleController;
class VehicleCollisionTester;
class WheelSettingsWV;
} // namespace JPH

namespace sandbox::bikes {

enum class BikeKind : int {
    Bicycle,   // pedalled
    EBike,     // pedalled, with a motor that helps up to a cut-off speed
    Scooter,   // stand-up electric kick scooter
    Moped,     // small engine, twist-and-go
    Motorbike, // engine, clutch and gears
    DirtBike,  // off-road motorbike
};

// How a bike looks (BikeMeshes): which frame it is built on.
enum class FrameStyle : int {
    DockBike,  // step-through share bike: fenders, chain guard, basket, dynamo lamps
    Hybrid,    // diamond frame, flat bar, rack
    Bmx,       // 20 in, tall bars, pegs, gyro-less brake
    Mountain,  // full suspension, wide bar, knobblies
    Road,      // drop bars, skinny tyres
    CargoBox,  // long-john: box ahead of the rider, small front wheel
    // Stand-up scooters (fleet F2): a deck between two small wheels, a folding stem to a T-bar.
    ShareScooter,    // rental: heavy cast frame, swappable battery in the deck, phone mount, QR plate, double stand
    FoldingScooter,  // owned commuter: folding stem latch, battery in the deck, side stand
    DualScooter,     // performance: a motor in each wheel, swingarms on springs, wide deck, big lights
    KickScooter,     // no motor: polyurethane wheels, a foot brake over the back wheel
};

struct BikeDesign {
    std::string name;  // "Divvy-Up"
    std::string maker; // parody maker
    std::string style; // "share bike"
    BikeKind kind = BikeKind::Bicycle;
    FrameStyle frame = FrameStyle::Hybrid;
    // Bike alone, and the rider it is weighed with (the physics body carries both).
    float mass = 13.0f;        // kg
    float riderMass = 75.0f;   // kg
    // Rider plus bike, bike frame: where the combined centre of mass sits.
    float comHeight = 1.0f;    // above the ground
    float comForward = -0.05f; // + toward the front axle, from the middle of the wheelbase
    // Wheels.
    float wheelbase = 1.08f;
    float frontRadius = 0.35f, rearRadius = 0.35f; // to the outside of the tyre
    float tyreWidth = 0.04f;
    float rakeDegrees = 18.0f;  // the steering axis tilted back from vertical (90 - head angle)
    float trail = 0.06f;        // m, for the record (it comes from the rake and fork offset)
    float frontTravel = 0.03f, rearTravel = 0.02f; // suspension travel (a rigid bike still has its tyres)
    float frontHz = 3.0f, rearHz = 3.2f;           // spring rate as a bounce frequency
    float damping = 0.5f;
    float maxSteerDegrees = 40.0f;
    float maxLeanDegrees = 45.0f; // tyres and pedals/pegs: past this it slides or scrapes
    float frontBrakeTorque = 220.0f, rearBrakeTorque = 90.0f; // Nm at the wheel
    float tyreGrip = 1.0f;      // friction multiplier on the tyre curves
    float dragArea = 0.5f;      // CdA, m²: rider upright on a town bike ~0.6, tucked on a road bike ~0.3
    float rolling = 0.006f;     // rolling resistance coefficient (Crr)
    // Pedalling.
    float crankLength = 0.17f;
    std::vector<float> gears{1.6f, 2.0f, 2.4f, 2.8f, 3.3f}; // chainring teeth / cog teeth, low to high
    float crankTorqueMax = 140.0f; // Nm the rider can stand on the pedals with (about 1.1 x body weight on a 17 cm crank)
    float cruisePower = 180.0f;    // W a fit rider holds pedalling along
    float sprintPower = 600.0f;    // W out of the saddle for a while (a fit amateur, not a pro)
    // Motor help (e-bikes): up to `assistPower`, fading out over the 2 km/h before `assistCutoff`.
    float assistPower = 0.0f;      // W
    float assistCutoff = 0.0f;     // m/s
    bool throttle = false;         // a twist/thumb throttle runs the motor without pedalling (US class 2)
    // Stand-up scooters: a hub motor (or two), a governor, and kicking off by foot.
    float motorPower = 0.0f;       // W the motor(s) hold on the throttle (rated)
    float motorPeak = 0.0f;        // W in the sport mode (Shift), for as long as the battery lasts
    float motorForce = 0.0f;       // N at the tyre(s) from a standstill (the controller's current limit)
    int motorWheels = 1;           // 1 = the rear hub, 2 = both
    float topSpeed = 0.0f;         // m/s the controller holds it to (share fleets are capped by the city)
    float cruiseTopSpeed = 0.0f;   // m/s in the everyday mode (0 = the same); Shift picks the sport mode
    float batteryWh = 0.0f;        // pack size (e-bikes and scooters)
    float kickStart = 0.0f;        // m/s the rider has to kick it up to before the motor will engage
    float deckHeight = 0.0f;       // top of the deck (rider's feet)
    float deckFront = 0.0f, deckRear = 0.0f; // where the front and back foot stand on it (z)
    bool standing = false;         // stood on, not sat on
    // Aboard (bike frame).
    glm::vec3 saddle{0.0f, 0.95f, -0.18f};  // the rider's hips
    glm::vec3 grips{0.0f, 1.05f, 0.42f};    // middle of the handlebar
    float barWidth = 0.58f;                 // grip to grip
    glm::vec3 bottomBracket{0.0f, 0.28f, 0.0f}; // the crank axle
    bool share = false;    // a dock share bike: unlocks with the phone
    // Looks.
    glm::vec3 frameColour{0.1f, 0.4f, 0.75f};
    glm::vec3 accentColour{0.9f, 0.9f, 0.9f};
};

enum class BikeModel : int {
    DivvyUp = 0,      // share bike
    PedaltonCommuter, // hybrid
    StreetfangBmx,    // BMX
    SwitchrockTrail,  // full-suspension mountain bike
    VelocitronAero,   // road bike
    HaulsomeLongJohn, // cargo bike
    DivvyUpE,         // share e-bike
    BurdOne,          // share e-scooter
    LameGen4,         // share e-scooter
    NinenotMax,       // folding commuter e-scooter
    Dualthrone,       // dual-motor performance e-scooter
    RazzleKick,       // kick scooter
    Plodrunner,       // fat-tyre utility e-bike with a throttle
    TurboLethargo,    // electric mountain bike
    Count
};
const std::vector<BikeDesign>& bikeCatalogue();

struct BikeControls {
    float pedal = 0.0f;    // 0..1: W / right trigger (pedal or throttle)
    float brake = 0.0f;    // 0..1: S / left trigger: both brakes, front doing most of it
    float rearBrake = 0.0f; // 0..1: Space: rear brake alone (skids, slides the back round)
    float steer = 0.0f;    // -1 full left .. +1 full right
    float shift = 0.0f;    // the rider's weight: -1 back over the rear wheel .. +1 forward over the bars
    bool sprint = false;   // Shift: out of the saddle
    bool hop = false;      // pressed this step: bunny hop / pop the front up
};

// What one wheel is doing, for drawing and sound.
struct BikeWheel {
    glm::vec3 centre{0.0f};       // world
    glm::quat rotation{1, 0, 0, 0}; // world: body x steering x spin
    float spin = 0.0f;            // radians around the axle
    float steer = 0.0f;           // radians (+ = toward the rider's left)
    float suspension = 0.0f;      // 0 = fully compressed .. 1 = fully extended
    bool onGround = false;
    float slip = 0.0f;            // longitudinal slip (skidding or spinning up)
    float lateralSlip = 0.0f;     // radians
    glm::vec3 contact{0.0f};
};

// Something that happened to a bike this step (for the game: throw the rider, play a sound).
enum class BikeEventKind : int {
    Thrown,     // the rider came off (a hit, a slide, over the bars, a bad landing)
    Skid,       // a wheel locked and started sliding
    Landed,     // came back down after leaving the ground
    Bell,
    StandDown,  // the kickstand went down (left standing)
    StandUp,    // ... and came up (taken off its stand)
    Knocked,    // something hit it while nobody was on it
    Kick,       // a foot pushed off the ground (scooters)
};
struct BikeEvent {
    BikeEventKind kind = BikeEventKind::Thrown;
    uint32_t bike = 0;
    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f}; // the rider's (Thrown) or the bike's
    float strength = 0.0f;    // Thrown: the speed change that did it (m/s); Landed: m/s downward
};

struct Bike {
    uint32_t id = 0;
    int model = 0;
    JPH::BodyID body;
    redline::physics::BoneTransform previous, current; // bike frame origin, for drawing between steps
    glm::vec3 velocity{0.0f}, angularVelocity{0.0f};
    BikeControls controls;
    std::array<BikeWheel, 2> wheels{}; // front, rear
    std::array<BikeWheel, 2> previousWheels{};
    bool ridden = false;
    bool parked = true;       // on its stand (or in a dock): held still until someone takes it or hits it
    bool down = false;        // lying on its side with nobody aboard
    bool docked = false;      // a share bike locked in its dock
    // Pedalling.
    int gear = 2;             // index into BikeDesign::gears
    float crank = 0.0f;       // radians, the crank's angle (drives the rider's legs)
    float cadence = 0.0f;     // rpm the rider is turning the pedals
    float power = 0.0f;       // W going into the pedals right now
    float assist = 0.0f;      // W the motor adds
    float stamina = 1.0f;     // 1 fresh .. 0 spent (sprinting drains it)
    float battery = 1.0f;     // e-bikes and scooters: state of charge
    float motor = 0.0f;       // W the scooter's motor is putting out right now
    float kick = -1.0f;       // a kick under way: 0..1 through it (foot plants, pushes, comes back), else -1
    float kickRest = 0.0f;    // s gliding before the next kick
    float pullAway = -1.0f;   // s since it set off from a stop, -1 while stopped (the rider's free arm goes out, then back to the bar)
    // How it is moving.
    float lean = 0.0f;        // radians, + = leaning right
    float pitch = 0.0f;       // radians, + = nose up (a wheelie)
    float airTime = 0.0f;     // s with neither wheel down
    float speedBefore = 0.0f; // last step's velocity, for crash detection
    glm::vec3 velocityBefore{0.0f};
    float riderlessTime = 0.0f;
    std::array<bool, 2> skidding{};
};

class BikeSystem {
public:
    explicit BikeSystem(redline::physics::PhysicsWorld& physics);
    ~BikeSystem();

    // A bike standing on its wheels at `position` (on the ground) heading `yaw` (radians, 0 = +Z).
    Bike* spawn(int model, const glm::vec3& position, float yaw);
    // Parked on its kickstand, or locked in a dock: held still till someone takes it or knocks it.
    Bike* spawnParked(int model, const glm::vec3& position, float yaw, bool docked = false);
    void remove(Bike* bike);
    void clear();

    // Before the physics step: pedals, motor, brakes, steering, drag. dt = the step.
    void beforePhysics(float dt);
    // After it: positions for drawing, lean and pitch, and whether the rider stays aboard.
    void afterPhysics(float dt);

    // Someone gets on (the stand goes up, the dock lets go) / off (it's left standing on its stand
    // if it's slow and upright, else it falls over).
    void take(Bike& b);
    void leave(Bike& b);
    // Knocked by something: off its stand, and it falls.
    void knock(Bike& b, const glm::vec3& impulse);

    Bike* nearest(const glm::vec3& point, float reach);
    Bike* find(JPH::BodyID body);
    const std::vector<std::unique_ptr<Bike>>& bikes() const { return m_bikes; }
    const BikeDesign& design(const Bike& b) const { return bikeCatalogue()[size_t(b.model)]; }
    std::vector<BikeEvent> takeEvents();
    void ringBell(const Bike& b);

    // Where the rider's hips go, and the bike's rotation (world).
    glm::vec3 saddlePosition(const Bike& b) const;
    float speed(const Bike& b) const; // m/s along the bike's nose
    // The seat's world position through the frame between steps.
    // Grip size for the rider is design().barWidth.

    // Tunables the checks read back.
    static constexpr float kThrowDeltaV = 5.5f;   // m/s lost in one step (a hit): the rider goes flying
    static constexpr float kThrowLean = 1.15f;    // rad (66 deg): past this the tyres have gone, the bike is down
    static constexpr float kThrowPitch = 1.2f;    // rad (69 deg): looped the wheelie, or over the bars

    // Throws the rider off now (a crash, a hit kerb): emits Thrown and leaves the bike. Public for scripted
    // scenes and the checks, which can't count on a crash at whatever speed the bike got up to.
    void throwRider(Bike& b, float strength);

private:
    struct Rig;
    redline::physics::PhysicsWorld& m_physics;
    std::vector<std::unique_ptr<Bike>> m_bikes;
    std::vector<std::unique_ptr<Rig>> m_rigs; // same order as m_bikes
    std::vector<BikeEvent> m_events;
    uint32_t m_nextId = 1;
    Rig& rigOf(const Bike& b);
    void build(Bike& b, const glm::vec3& position, float yaw);
    void setParked(Bike& b, bool parked);
};

// The scooter's motor: force at the tyre (N) for a throttle (0..1) at speed v (m/s), sport mode or not,
// held under the governor (pure function, for the checks).
float scooterDrive(const BikeDesign& d, float throttle, float v, bool sport);
bool isScooter(const BikeDesign& d);
// What a rider calls it: "Burd One", "Ninenot Max"; the maker is left off when the name already says it ("Divvy-Up").
std::string displayName(const BikeDesign& d);

// Rider power at a cadence (rpm): a person is strongest near 80-90 rpm and
// can do little turning the cranks much faster or slower (pure function, for the checks).
float pedalEfficiency(float cadence);

} // namespace sandbox::bikes
