#pragma once
// Cars in the world: the ones parked along every city street (each one
// a real physics vehicle once you're near it: push it, crash into it, get
// in and drive it away), and whatever the player is driving.
//
// Pure simulation, like Player: nothing here draws or plays sounds. The
// game reads cars() to do that.

#include "CarModels.h"
#include "World.h"
#include "vehicles/VehicleControls.h"

#include <redline/physics/Coupling.h>
#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/Vehicle.h>

#include <array>
#include <functional>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace sandbox {

namespace softbody {
class CarCrash;
class CrashSystem;
} // namespace softbody

// A spot where a car is parked when nobody has touched it. Worked out from
// the world plan, so the same street always has the same cars.
struct ParkedSlot {
    uint64_t id = 0;
    glm::vec3 position{0.0f}; // on the road, under the car's centre
    float yaw = 0.0f;         // radians, the way its nose points (0 = +Z)
    int model = 0;            // index into carCatalogue()
    uint32_t paint = 0;       // for carPaint()
    // The block face it's parked against: the block, and which side of it
    // (0 low Z, 1 high Z, 2 low X, 3 high X). Street cleaning goes by face.
    int faceBx = 0, faceBz = 0, faceSide = 0;
};

// Parked cars along the roads on the low-X and low-Z sides of a block.
void parkedCarsForBlock(const World& world, int bx, int bz, std::vector<ParkedSlot>& out);
// Every spot along those kerbs, whatever the year, the filter or the settings say (old Shy Town's own parked cars).
void kerbSlotsForBlock(const World& world, int bx, int bz, std::vector<ParkedSlot>& out);

// Who decides a slot stays empty today (city/CityServices.h: on street
// cleaning day people move their cars, apart from the odd one who forgot).
// Return false to leave the slot empty. nullptr: every slot is used.
using ParkingFilter = bool (*)(const void* context, const ParkedSlot& slot);
void setParkingFilter(ParkingFilter filter, const void* context);
// Leaves every kerb empty (--noparked, for shots of the past until period cars exist).
void setParkedCarsShown(bool shown);
// One spot of kerb no parked car takes (the hidden time car's: timetravel/TimeCarEgg.h). A radius of 0 frees it.
void keepKerbClear(const glm::vec3& at, float radius);

// A dent: where the body was hit (car frame), which way it was pushed, how deep and how wide.
struct Dent {
    glm::vec3 point{0.0f};
    glm::vec3 direction{0.0f};
    float depth = 0.0f;
    float radius = 0.0f;
    float shatter = 0.0f; // glass and lights within this distance break, however shallow the dent (a bullet)
    // Fire (a car burning, EmergencyServices::updateFires): within this distance the paint blisters and chars
    // in patches (soot black, grey ash, rust brown where it burnt hottest), the glass crazes and the lamps go.
    float scorch = 0.0f;
    // A fire that has had the whole car (0..1, once it has burnt about a minute and a half): the
    // shell everywhere goes to grey-white ash and rust with soot in the creases, the glass is gone.
    float gutted = 0.0f;
};

// What one tyre is running on (winter S2, filled in by the simulation before
// each step from the weather): for spray, tracks and sounds.
struct WheelRoad {
    float wet = 0.0f;    // 0..1
    float snow = 0.0f;   // 0..1 packed snow on the road, or loose snow over open ground
    float depth = 0.0f;  // m of loose snow (off the road)
    float slush = 0.0f;  // 0..1
    bool ice = false;    // on a black ice patch
    bool offRoad = false;
    float grip = 1.0f;   // what the physics was given (1 = dry asphalt)
};

// A semi: the tractor and the trailer on its fifth wheel share one of these.
struct Hitch {
    uint32_t tractor = 0, trailer = 0; // car ids
    std::unique_ptr<redline::physics::FifthWheel> joint; // null once uncoupled (or either car is gone)
    bool coupled() const { return joint != nullptr; }
};

// The miles a car has done when the game first meets it: about 12,000 a year since its model year (fleet cars
// more, heavy trucks far more, a kept Collection car or a supercar a few thousand), spread by `pick` (0..1) so two
// of a kind differ, the same every time for the same pick; after a working life a classic's 1,500 a year. `today`
// is the streets' year (kOdometerToday, or a time-travel world's).
constexpr int kOdometerToday = 2026;
double carStartMiles(const CarDesign& design, bool heavy, float pick, int wear, int today = kOdometerToday);

struct Car {
    Car() = default;
    ~Car(); // lets go of the trailer (or tractor) first: the coupling holds both bodies
    Car(const Car&) = delete;
    Car& operator=(const Car&) = delete;
    uint32_t id = 0;
    int model = 0;
    CarPaint paint;
    uint32_t paintPick = 0; // the pick carPaint() made `paint` from (to save the car)
    uint64_t slot = 0; // the parked spot it came from (0 = none)
    std::unique_ptr<redline::physics::Vehicle> vehicle;
    // Where it was at the last two steps (for smooth drawing between them).
    redline::physics::BoneTransform previous, current;
    std::array<redline::physics::WheelState, 4> previousWheels{}, wheels{};
    std::array<WheelRoad, 4> road{};
    std::vector<Dent> dents;
    uint32_t damageVersion = 0; // goes up whenever dents change
    float damage = 0.0f;        // 0 = new, 1 = wrecked
    bool headlights = false;
    bool driven = false;        // someone is at the wheel (the player or a traffic driver)
    glm::vec3 spawnPosition{0.0f};
    // Traffic (Traffic.h): an AI driver works the controls through aiInput.
    bool traffic = false;       // owned by the traffic system (not tidied away as a parked car)
    bool aiDriving = false;
    redline::physics::DriverInput aiInput;
    bool keep = false;          // a mission's car (story/Missions.h): never tidied away, however far
    // The driver's switches (vehicles/VehicleControls.h): engine, lights, signals, windows, trunk, roof...
    vehicles::VehicleControls controls;
    // A rollback tow truck Teo drives (gigs J4, story `winch`): the car riding on its deck
    // (drawn by city/CityView towedCars; -1 = an empty deck).
    int deckModel = -1;
    uint32_t deckPaint = 0;
    // The doors (front left, front right, rear left, rear right, as softbody::PartKind): how far
    // open (0 shut .. 1 wide), where each is going and how long it's held open before it swings shut.
    std::array<float, 4> door{}, doorSpeed{}, doorTarget{}, doorHold{};
    void openDoor(int which, float hold) { if (which >= 0 && which < 4) { doorTarget[size_t(which)] = 1.0f; doorHold[size_t(which)] = hold; } }
    bool anyDoorOpen() const { return door[0] > 0.002f || door[1] > 0.002f || door[2] > 0.002f || door[3] > 0.002f; }
    float dirt = 0.0f;          // 0 just washed .. 1 filthy (drawn as road grime on the paint; past ~0.6 a mud wash)
    // The odometer: miles on the clock (the wheels' own, driven or pushed), kept with the car in a garage, a save,
    // the impound lot. It starts where carStartMiles puts it, or a few test-drive miles for a new one (markNew).
    double miles = 0.0;
    int age = 0;                // wear: 0 showroom, 1 a few years (stone chips), 2 tired (faded, pitted chrome),
                                // 3 a rust bucket (rust at the arches and sills, peeling clear coat). Draw bits 22-23.
    bool someoneIn = false;     // someone sitting in it though it isn't being driven (waiting at the kerb): drawn in the seat
    // Winter look (weather/CarSnow.h): m of snow lying on it; -1 until the weather first sees it.
    float snow = -1.0f;
    float snowClock = 0.0f; // s since its snow was last stepped

    // Soft-body crash damage (vehicles/softbody/CrashSystem.h): made the first time it's hit hard.
    std::shared_ptr<softbody::CarCrash> crash;

    // Semis: the coupling to the trailer behind (a tractor) or the tractor in front (a trailer).
    std::shared_ptr<Hitch> hitch;
    std::shared_ptr<Hitch> towing; // a cart in a train: the cart it pulls (`hitch` is the one ahead of it)
    std::unique_ptr<redline::physics::TankSlosh> slosh; // a tanker's part-filled load
    bool isTrailer() const { return hitch && hitch->trailer == id; }
    // Heavy trucks and trailers (CarModelData::workNames): each job control's place (0..1; a fifth wheel's rock
    // -1..1) and where it's going, and how far the engine fan and the prop shafts have turned (degrees, drawn).
    std::array<float, 8> work{}, workTarget{};
    // A working machine's levers this step (-1..1: lift, swing, reach, tilt, swing2, reach2; the player's keys, Simulation): each
    // moves its arm_ job control while it's held, and it stays where it's left. Read and cleared by stepWork.
    std::array<float, 6> levers{};
    float kneeled = 0.0f; // a bus: how far down its front corner is let now (m)
    // Job controls the game drives by name (a site crew tipping its dump body: "hoist", "fill"), over the defaults.
    std::unordered_map<std::string, float> jobs;
    bool dumped = false, workStarted = false; // its body tipped empty; job controls placed once
    float loadCarried = 1.0f; // the share of its body's load the physics has on board (a dump truck's)
    float engineTurn = 0.0f, driveTurn = 0.0f, wheelTurn = 0.0f;
    // Its load leaving it this step (CarDesign::pourKind): m3 a second (0 = not pouring), where it leaves (world),
    // the way it's moving as it goes, and for a mixer the line it runs down (drum mouth, chute hinges, lip).
    float pourRate = 0.0f;
    glm::vec3 pourAt{0.0f}, pourVelocity{0.0f};
    std::array<glm::vec3, 3> pourPath{};
    float lastFill = -1.0f;
    // A walk-in vehicle's pieces that open by hand (vehicles/WalkIn.h, its plan's uses): how far each is open
    // (0..1) and where it's going.
    std::vector<float> use, useTarget;
};

// What a truck tipped or poured on the road: a heap of stone (a cone at its angle of repose, solid: cars climb it
// or stop) or a spread of wet concrete. It stays a while (a crew or the next truck shovels it up).
struct LoadHeap {
    glm::vec3 at{0.0f};     // the middle of its foot
    float volume = 0.0f;    // m3
    int kind = 1;           // 1 stone, 2 concrete
    float age = 0.0f;       // seconds since anything was last added
    float bodyVolume = 0.0f; // the size its solid body was made at (0 = none yet)
    JPH::BodyID body;
    float radius() const;
    float height() const;
    static constexpr float kStays = 900.0f; // fifteen minutes
};

// Job controls set on every heavy truck at once, "hoist=0.8,tarp=0" (--heavy-work; or REDLINE_HEAVY_WORK): stills.
std::string& heavyWorkOverride();

// What a car model has to switch and work (siren, tailgate, roof...), for its VehicleControls.
vehicles::Capabilities carCapabilities(const CarDesign& design);
// A fresh set of controls for a car of this design.
vehicles::VehicleControls carControls(const CarDesign& design);

// A car's Kaskaw licence plate, made up from its id (seven characters, no
// space: "7KXD418"; a digit, three letters, three digits). Same id, same plate.
std::string plateOf(uint32_t carId);

// A crash worth hearing, for the audio.
struct CrashEvent {
    glm::vec3 position{0.0f};
    float speed = 0.0f;      // closing speed, m/s
    bool glass = false;      // a window broke
    bool involvesPlayer = false;
    uint32_t carA = 0, carB = 0; // the cars in it (0: a wall, a pole, a person)
};

// A tyre burst, shed its tread, went down to the rim or tripped on a kerb (for sound and effects).
struct CarTyreEvent {
    uint32_t car = 0;
    redline::physics::TyreEvent event;
};

class CarSystem {
public:
    CarSystem(redline::physics::PhysicsWorld& physics, const std::vector<CarModelData>& models);
    ~CarSystem();

    // Spawns and tidies away parked cars around `centre` (the player).
    void updateParked(const World& world, const glm::vec3& centre);
    // The year the streets are in (a time-travel world's, else kOdometerToday): cars' starting miles count to it.
    int odometerToday = kOdometerToday;
    bool parkedCars = true; // false: none of the street's own (the car show, --one-offs)
    void clear();

    Car* spawn(int model, uint32_t paint, const glm::vec3& position, float yaw, uint64_t slot = 0);
    // Off the showroom floor or out of the dev menu: 5 to 25 test-drive miles on it.
    static void markNew(Car& car);
    // A semi: the tractor at `position` facing `yaw`, the trailer coupled behind it, straight.
    // Returns the tractor (its hitch names the trailer).
    Car* spawnRig(int tractorModel, int trailerModel, uint32_t paint, const glm::vec3& position, float yaw);
    // Drops the kingpin out of the fifth wheel (the trailer stands on its landing gear).
    void uncouple(Car& car);
    // Couples a tractor to a standing trailer where they are now: the kingpin locks into the fifth wheel at
    // the tractor's plate and the landing gear winds up (false: either one is already in a rig).
    bool couple(Car& tractor, Car& trailer);
    // Backing a tractor under a standing trailer, once a step: lined up and close, the plate slides in under
    // the trailer's nose (the two let each other pass) and the jaws lock on the kingpin when it's there.
    void stepCoupling();
    // A heavy truck's or trailer's job pieces, once a step: landing legs down when it stands alone, the fifth
    // wheel rocking with the trailer, the rest easing to their targets.
    void stepWork(Car& car, float dt);
    // The other half of a rig: the trailer behind a tractor, the tractor in front of a trailer (null: none).
    Car* coupledTo(const Car& car);
    void remove(Car* car);

    // Before the physics step.
    void beforePhysics(Car* driven, const redline::physics::DriverInput& input, float dt);
    // After it: positions, wheels, crashes and dents (and the soft-body crash simulation).
    void afterPhysics(float dt = 1.0f / 60.0f);
    // A bullet into a car's bodywork (car frame): engine and fuel tank damage.
    void bulletHit(Car& car, const glm::vec3& localPoint);
    softbody::CrashSystem& crashes() { return *m_crash; }
    void finishCrashes(); // waits for the crash jobs and applies them (tests)
    void rebuildCrashStructures(); // the handling file changed the crash strengths
    const softbody::CrashSystem& crashes() const { return *m_crash; }

    // The nearest car within `reach` of `point` (for getting in).
    Car* nearest(const glm::vec3& point, float reach);
    Car* find(JPH::BodyID body);
    Car* byId(uint32_t id);

    const std::vector<std::unique_ptr<Car>>& cars() const { return m_cars; }
    // Slots currently stood in by a real car (or left empty because it was driven off).
    bool slotTaken(uint64_t slot) const { return !parkedCars || m_slots.count(slot) != 0; }
    std::vector<CrashEvent> takeCrashes();
    // The crashes of the last physics step only (for people who see them).
    const std::vector<CrashEvent>& stepCrashes() const { return m_stepCrashes; }
    // What the cars' tyres did since the last call (bursts, flung tread, rims, kerb trips).
    std::vector<CarTyreEvent> takeTyreEvents();
    // Physics cars spawn this far from the player; parked cars further away are only drawn.
    static constexpr float kPhysicsRange = 85.0f;
    static constexpr float kDespawnRange = 140.0f;
    // At most this many wrecks (damage past kWreckDamage) are kept: the furthest go first.
    // Only wrecks out of sight go; with every one in view, up to kHardMaxWrecks stay.
    static constexpr int kMaxWrecks = 10;
    static constexpr int kHardMaxWrecks = 24;
    static constexpr float kWreckDamage = 0.3f;

    // The camera (main.cpp, each frame): wrecks and their pieces are only tidied away out of sight.
    void setView(const glm::vec3& position, const glm::vec3& forward);
    void setNightLights(bool on) { m_night = on; }
    // How light it is (0 night .. 1 noon) and whether it's pouring: the automatic headlights' sensor.
    void setAmbient(float daylight, bool heavyRain)
    {
        m_daylight = daylight;
        m_heavyRain = heavyRain;
    }
    // A car is under a roof here (a tunnel, a garage): automatic headlights come on. Set by the simulation.
    std::function<bool(const glm::vec3&)> covered;
    uint32_t playerCarId = 0; // whose crashes count as the player's
    uint32_t lastCarId = 0;   // the car the player last got out of: kept wherever they go (it can still be towed: city/)
    // The last car while the player is far from it (not a physics car then: put back as they come near).
    struct RememberedCar {
        bool active = false;
        int model = 0;
        uint32_t paint = 0;
        double miles = -1.0;
        glm::vec3 position{0.0f};
        float yaw = 0.0f;
        float damage = 0.0f;
    };
    const RememberedCar& rememberedLastCar() const { return m_remembered; }
    const std::vector<LoadHeap>& heaps() const { return m_heaps; }
    void forgetLastCar() { m_remembered.active = false; lastCarId = 0; }

private:
    void addDent(Car& car, const glm::vec3& worldPoint, const glm::vec3& worldDirection, float speed);
    void pour(Car& car, float volume, float dt);
    void stepHeaps(float dt);
    std::vector<LoadHeap> m_heaps;

    redline::physics::PhysicsWorld& m_physics;
    const std::vector<CarModelData>& m_models;
    std::unique_ptr<softbody::CrashSystem> m_crash;
    glm::vec3 m_focus{0.0f};
    std::vector<std::unique_ptr<Car>> m_cars;
    std::unordered_set<uint64_t> m_slots;          // spawned, or driven away
    std::unordered_map<uint64_t, uint32_t> m_slotCar; // slot -> car id while spawned
    std::vector<CrashEvent> m_crashes;
    std::vector<CrashEvent> m_stepCrashes;
    std::vector<CarTyreEvent> m_tyreEvents;
    std::vector<ParkedSlot> m_scratch;
    RememberedCar m_remembered;
    uint32_t m_nextId = 1;
    int m_scanCountdown = 0;
    bool m_night = false;
    float m_daylight = 1.0f;
    bool m_heavyRain = false;
    uint64_t m_stepCount = 0;
    // A tractor backing under a trailer: the pairs whose bodies let each other through for now (car ids).
    std::vector<std::pair<uint32_t, uint32_t>> m_passing;
    std::vector<std::pair<uint32_t, uint32_t>> m_letGo; // just uncoupled, still lined up: not coupled again until they part
    float m_highestPlate = 0.0f; // the highest fifth wheel of any tractor: standing trailers' kingpins wait just above it
};

// Applies dents to a copy of a car's mesh: pushes the panels in, breaks
// glass and lights near hard hits, and tilts normals so the dents show.
void applyDents(const redline::MeshData& original, const std::vector<Dent>& dents, redline::MeshData& out);

// How a person sits in a car seat (hands on the wheel).
redline::physics::HumanoidPose seatedPose();
// A passenger with nothing to hold: sat back, palms down on the thighs.
redline::physics::HumanoidPose passengerSeatedPose();

// The supercars on the street: only in the wealthy districts (The Mile, The Ring, Gold Shore, Linden Park,
// Beverly Chills), and rare there. Returns an exotic model at p for a draw u (0..1) that falls under chance,
// else -1. Traffic asks with 1 in 40, parked cars with 1 in 150.
int exoticModelAt(const World& world, glm::vec2 p, float u, float chance);
// A quad, the trike or the side-by-side for the kerb spot at `at`, about one spot in 250, else -1 (by the spot itself,
// so it draws nothing from the street's own random numbers).
int powersportModelAt(const glm::vec3& at);
// The vans and trucks that work the streets (CarDesign::commercial): a commercial model for a draw u (0..1) that
// falls under chance, else -1. Its light copy is read on demand: until it is in, -1 (an everyday car stands in).
int commercialModelAt(float u, float chance);

} // namespace sandbox
