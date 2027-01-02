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
    // Engines (fleet F3): a seat, footpegs, an engine in the frame.
    StepThrough,     // a 125 scooter: steel monocoque body, leg shield, floorboard, CVT and swingarm engine
    Supersport,      // full fairing, clip-ons, twin-spar alloy frame, rearsets
    Naked,           // no fairing, trellis frame, round lamp on the forks, wide bar
    Cruiser,         // long and low, raked out, forward controls, floorboards, saddlebags
    Tourer,          // tall screen, wide fairing with mirrors in it, panniers and a top box
    Motocross,       // tall, thin, knobblies, long-travel forks, no lights, number plates
    Enduro,          // a motocross bike plated for the road: lamps, mirrors, a plate
    MiniBike,        // 12 in wheels, upside-down forks, a big bike shrunk
    ElectricNaked,   // a battery where the engine would be, a belt drive
};

// What's in the frame (fleet F3).
enum class EngineLayout : int {
    None,
    Single,     // one cylinder, four-stroke (thump)
    TwoStroke,  // one cylinder, two-stroke (ring-ding, expansion chamber)
    ParallelTwin,
    VTwin,      // 90 deg L-twin (sport) or 45 deg (cruiser)
    Boxer,      // flat twin, cylinders sticking out each side
    InlineFour,
    Electric,   // a motor and a battery
};

struct BikeDesign {
    std::string name;  // "Lake Cycle"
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
    // Motorbikes (F3): rim sizes and the front tyre's section, for the models (tyreWidth is the rear's).
    float frontRimInches = 0.0f, rearRimInches = 0.0f, frontTyreWidth = 0.0f;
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
    // Engines (mopeds, motorbikes, dirt bikes; fleet F3). Torque is at the crank, full throttle,
    // (rpm, Nm) points in rpm order; the wheel gets it through primary x gear x final drive.
    EngineLayout engine = EngineLayout::None;
    int cylinders = 0;
    float displacement = 0.0f;              // cc
    std::vector<glm::vec2> torqueCurve;     // (rpm, Nm)
    float idleRpm = 1200.0f;
    float redlineRpm = 0.0f;                // where the tach goes red: shifts at full throttle happen just short of it
    float limiterRpm = 0.0f;                // the ECU cuts the spark here
    std::vector<float> gearRatios;          // gearbox, 1st to top
    float primaryRatio = 1.0f;              // crank to clutch
    float finalRatio = 1.0f;                // countershaft sprocket to rear sprocket (or the shaft's bevel)
    float driveEfficiency = 0.9f;           // chain ~0.92, shaft ~0.9, belt ~0.93, CVT ~0.8
    bool cvt = false;                       // twist-and-go: a belt variator between cvtLow and cvtHigh (overall ratios)
    float cvtLow = 0.0f, cvtHigh = 0.0f;
    float cvtRpm = 0.0f;                    // rpm the variator holds the engine at, full throttle
    float clutchInRpm = 0.0f;               // a centrifugal clutch bites from here (CVT scooters)
    float launchRpm = 0.0f;                 // rpm a rider slips the clutch at pulling away, full throttle
    float engineBraking = 0.0f;             // Nm of drag at the crank at the redline, throttle shut
    float shiftTime = 0.25f;                // s the drive is cut for an upshift (clutch in, lever, clutch out)
    bool quickshifter = false;              // upshifts flat out in ~60 ms (the ignition cut, no clutch)
    bool abs = false;                       // anti-lock brakes
    bool wheelieControl = false;            // the ECU trims power as the front lifts
    float speedLimiter = 0.0f;              // m/s the ECU stops at (0 = none)
    float bikeComHeight = 0.0f;             // the bike alone (0 = guess from the wheels)
    glm::vec3 pegs{0.18f, 0.33f, -0.12f};   // footpegs (x = each side) or the middle of the floorboards
    bool pillion = false;                   // a passenger seat and pegs
    bool panniers = false;                  // hard cases each side of the rear wheel
    bool topBox = false;
    bool police = false;                    // lights, siren, radio, the livery
    bool knobbly = false;                   // off-road tyres
    bool shaftDrive = false;
    bool beltDrive = false;
    // Aboard (bike frame).
    glm::vec3 saddle{0.0f, 0.95f, -0.18f};  // the rider's hips
    glm::vec3 grips{0.0f, 1.05f, 0.42f};    // middle of the handlebar
    float barWidth = 0.58f;                 // grip to grip
    glm::vec3 bottomBracket{0.0f, 0.28f, 0.0f}; // the crank axle
    bool share = false;    // a dock share bike: unlocks with the phone
    // vvslov's handed-over models (Round 1, BikePacks.h): the pack's slug. Empty = drawn in code (BikeMeshes).
    std::string pack;
    std::string year;      // "2026", for the menus
    int stand = 0;         // what holds it up parked: 0 side stand, 1 centre stand, 2 none (three or four wheels)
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
    Twinbolt,       // dual-motor performance e-scooter
    RazzleKick,       // kick scooter
    Hauler20,        // fat-tyre utility e-bike with a throttle
    TurboLethargo,    // electric mountain bike
    // Fleet F3: engines.
    WaspaPrimadonna,  // 125 cc step-through scooter (CVT)
    RoninRWan,        // 1000 cc inline-four supersport
    KaboomiZinja,     // 400 cc parallel-twin sport (the starter bike)
    BologneseMonstrosity, // 937 cc L-twin naked
    HogwashRoadBaron, // 1868 cc 45-degree V-twin cruiser
    BavariaRT,        // 1250 cc boxer tourer
    BavariaRTPolice,  // ... in police dress
    DirtsuCRUgh,      // 450 cc motocross
    KtnExcess,        // 300 cc two-stroke enduro, plated
    DirtsuGromish,    // 125 cc mini bike
    ZerroVolt,        // electric naked
    // vvslov's Round 1 models (BikeRoster.cpp, drawn from packs: BikePacks.h).
    NightjarV4,       // Montresca Nightjar V4, 2026 V4 streetfighter
    Nightjar900,      // Montresca Nightjar 900, 1994 air-cooled L-twin naked
    PeregrineV4R,     // Montresca Peregrine V4 R, 2026 V4 superbike
    Rondine150,       // Montresca Rondine 150, 1961 two-stroke scooter
    Arashi750,        // Kazehara Arashi 750, 1972 air-cooled four
    Arashi750Cafe,    // Kazehara Arashi 750 Cafe, 1976 factory cafe racer
    Arashi1000R,      // Kazehara Arashi 1000R, 2026 inline-four superbike
    ArashiE,          // Kazehara Arashi E, 2027 electric naked
    Tsubame1350,      // Kazehara Tsubame 1350, 2022 hyperbike
    Reise750,         // Hartwin Reise 750, 1973 boxer tourer
    Reise1300X,       // Hartwin Reise 1300 X, 2026 boxer adventure bike
    SM700,            // Stelvar SM 700, 2025 road supermoto
    MX250,            // Stelvar MX 250, 1978 two-stroke motocrosser
    MX450,            // Stelvar MX 450, 2026 four-stroke motocrosser
    Drifter,          // Ironwake Drifter, 1948 springer V-twin bobber
    Longhorn,         // Ironwake Longhorn, 1971 long-fork chopper
    Highwayman,       // Ironwake Highwayman, 1965 V-twin dresser
    HighwaymanST,     // Ironwake Highwayman ST, 2026 performance bagger
    Nightfall1250,    // Ironwake Nightfall 1250, 2026 performance cruiser
    // vvslov's Motorcycles-01 set (BikeRoster.cpp addMotorcyclesOne, drawn from packs).
    MerloRC,          // Montresca Merlo RC, 2008 sport bike
    Nottola1200,      // Montresca Nottola 1200, 2011 muscle cruiser
    Perno985,         // Montresca Perno 985, 2011 hub-steered cafe racer
    Sentiero800,      // Montresca Sentiero 800, 2015 scrambler
    RondinePostino,   // Montresca Rondine Postino 125, 2011 delivery scooter
    Arashi1000R2009,  // Kazehara Arashi 1000R (2009), the first version
    Arashi1000N,      // Kazehara Arashi 1000N, 2019 neo cafe naked
    Arashi600,        // Kazehara Arashi 600, 1998 naked four
    Sabaku650,        // Minato Sabaku 650, 1993 dual-sport
    Halfmile1200,     // Ironwake Halfmile 1200, 2009 street tracker
    DrifterII,        // Ironwake Drifter II, 2018 bobber
    Stub1200,         // Ironwake Stub 1200, 2015 bobber
    Girder132,        // Ironwake Girder 132, 2014 chopper
    StillwaterE,      // Ironwake Stillwater E, 2020 electric street bike
    Barnacle,         // Ironwake Barnacle, 1972 rat bike
    Longbow,          // Ironwake Longbow, 2023 power cruiser
    Kiir,             // Voltra Kiir, 2019 electric superbike
    TigerBeetle,      // Orlo Tiger Beetle, 2000 turbine superbike
    // vvslov's city set 3 (BikeRoster.cpp addCity3Bikes, drawn from packs).
    Suzume50,         // Minato Suzume 50, 2012 50 cc scooter
    Hashi150,         // Minato Hashi 150, 2018 commuter scooter
    Sparrow50,        // Stelvar Sparrow 50, 1978 pedal moped
    Cicala50,         // Montresca Cicala 50, 1999 moped
    Tiffin,           // Voltra Tiffin, 2024 delivery e-bike
    Magpie,           // Voltra Magpie, 2024 longtail e-bike
    Hamper,           // Voltra Hamper, 2025 box e-bike
    Count
};
const std::vector<BikeDesign>& bikeCatalogue();
// vvslov's Round 1 motorbikes, appended to the catalogue in BikeModel order (BikeRoster.cpp).
void addRoundOneBikes(std::vector<BikeDesign>& c);
// vvslov's Motorcycles-01 set (12-25), appended after them in BikeModel order.
void addMotorcyclesOne(std::vector<BikeDesign>& c);
// vvslov's city set 3's scooters, mopeds and e-bikes (BikeRoster.cpp, drawn from packs).
void addCity3Bikes(std::vector<BikeDesign>& c);
// vvslov's bikes replace nine of the older drawn ones (vvslov, 12-25 and 12-26): the old one's number, wherever it's asked
// for (the dev menu, --bike, a mission or save), gives its replacement when that one's packs are here. Without the
// packs the old drawn bike stands in, as before. Every other number comes back as it is.
int currentBike(int model);
// True for an old drawn bike that a pack bike has replaced (the dev menu leaves it out).
bool replacedBike(int model);

struct BikeControls {
    float pedal = 0.0f;    // 0..1: W / right trigger (pedal or throttle)
    float brake = 0.0f;    // 0..1: S / left trigger: both brakes, front doing most of it
    float rearBrake = 0.0f; // 0..1: Space: rear brake alone (skids, slides the back round)
    float steer = 0.0f;    // -1 full left .. +1 full right
    float shift = 0.0f;    // the rider's weight: -1 back over the rear wheel .. +1 forward over the bars
    bool sprint = false;   // Shift: out of the saddle
    bool hop = false;      // pressed this step: bunny hop / pop the front up
    // Motorbikes: the gearbox shifts itself unless the rider asks (gearUp/gearDown this step).
    bool gearUp = false, gearDown = false;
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
    EngineStart, // the starter turns it over and it catches
    EngineStop,
    Shift,      // a gear change: strength = +1 up, -1 down
    Backfire,   // a pop in the exhaust: throttle snapped shut from high revs
    Limiter,    // bounced off the rev limiter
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
    // Engines (F3).
    bool engineOn = false;
    bool siren = false;       // a police bike's lights and siren (G)
    float rpm = 0.0f;         // crank (or motor) rpm
    float throttle = 0.0f;    // what the twistgrip is at after the rider and the electronics (0..1)
    float clutch = 1.0f;      // 0 = lever in (nothing through it) .. 1 = fully engaged
    float shifting = 0.0f;    // s left of a gear change under way
    float drive = 0.0f;       // N at the rear tyre this step (+ pushing, - engine braking)
    float engineLoad = 0.0f;  // 0..1, how hard the engine is working (for the sound)
    bool absActive = false;   // the ABS is letting a brake off this step
    bool limiting = false;    // on the limiter
    bool wheelspin = false;   // the rear tyre can't put it all down (spinning up, or sliding on engine braking)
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
    void throwRider(Bike& b, float strength);
    void stepEngine(Bike& b, Rig& rig, const BikeDesign& d, const BikeControls& c, float v, float dt);
};

// The scooter's motor: force at the tyre (N) for a throttle (0..1) at speed v (m/s), sport mode or not,
// held under the governor (pure function, for the checks).
float scooterDrive(const BikeDesign& d, float throttle, float v, bool sport);
bool hasEngine(const BikeDesign& d);
// Full-throttle crank torque (Nm) at an rpm, from the design's curve (pure function, for the checks).
float engineTorque(const BikeDesign& d, float rpm);
// Overall ratio, crank to rear wheel, in gear `gear` (0 = 1st).
float overallRatio(const BikeDesign& d, int gear);
// The share of the air drag left with the rider tucked in (Shift), by the kind of bike.
float tuckDrag(const BikeDesign& d);
bool isScooter(const BikeDesign& d);
// What a rider calls it: "Skip One", "Ferro Max"; the maker is left off when the name already says it ("Lake Cycle").
std::string displayName(const BikeDesign& d);

// Rider power at a cadence (rpm): a person is strongest near 80-90 rpm and
// can do little turning the cranks much faster or slower (pure function, for the checks).
float pedalEfficiency(float cadence);

} // namespace sandbox::bikes
