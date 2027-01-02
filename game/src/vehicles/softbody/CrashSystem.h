#pragma once

// Soft-body crash damage for every physics car (Cars.h).
//
// The rigid body and Jolt's vehicle constraint still drive the car, so it
// handles exactly as before. Alongside it, each car that has been hit carries
// its own node-and-beam lattice (CarStructure.h):
//
//   - A crash is replayed on the lattice as a crash pulse: in the frame of
//     what it hit, every node starts moving at the car's share of the closing
//     speed and the obstacle's face stops them. The rails fold, the cabin
//     holds (mostly), and the energy goes into bending beams for good. A wall
//     at 56 km/h folds the front ~half a metre, like a real car.
//   - The crumpled body gets a new collision hull, so it hits things where
//     it now is, and the car is moved up against what it crumpled into.
//   - Wheels on bent mounts are knocked out of line (the car pulls, scrubs,
//     sits low); torn mounts tear the wheel off.
//   - The engine loses power as the radiator and the block are pushed in:
//     steam, then smoke, then it dies, and a wrecked one catches fire. A
//     crushed or shot fuel tank leaks; a leaking car on fire goes up sooner.
//   - Hood, trunk lid, doors and bumpers pop their latches and swing on their
//     hinges in real time (gravity, braking, cornering, the wind at speed),
//     and come off when the hinges tear. Pieces that come off are real
//     physics bodies on the road.
//
// The lattice work runs on worker threads (one job per car, results picked
// up the next step), so it is deterministic and costs the main thread almost
// nothing. Level of detail: the nearest cars swing their loose panels every
// step; the rest only crumple when hit (also on the workers); traffic further
// out is never physics and never crashes.

#include "../../Cars.h"
#include "CarStructure.h"
#include "Skin.h"
#include "WorkerPool.h"

#include <array>
#include <atomic>
#include <limits>
#include <memory>
#include <mutex>
#include <vector>

namespace sandbox::softbody {

class CarCrash {
public:
    explicit CarCrash(const CarStructure& structure);

    const CarStructure& structure() const { return *m_structure; }
    const DamageSnapshot& view() const { return m_view; }

    float engineHealth = 1.0f; // 1 new .. 0 dead
    float shotDamage = 0.0f;   // engine damage from bullets
    bool tankHoled = false;
    float fuel = 1.0f;         // left in the tank (0..1)
    bool exploded = false;
    float severity = 0.0f;     // 0..1: how wrecked it looks (for the game's own `damage`)
    float lastCrush = 0.0f;    // deepest fold of the last crash (m)

    // What the crash did past the bodywork (see CrashSystem::apply):
    float cabinIntrusion = 0.0f; // how far the safety cell was pushed in (m): footwell, pillars, roof
    float coolant = 1.0f;        // left in the radiator (1 full .. 0 dry)
    float coolantLeak = 0.0f;    // 0 sealed .. 1 split wide open
    float heat = 0.0f;           // engine temperature: 0 normal, 1 overheating (power fades), kSeizeHeat seized
    bool seized = false;         // cooked dry: dead for good
    float gearbox = 1.0f;        // 1 as new .. 0 wrecked (gears strip, the clutch slips)
    std::array<bool, 2> axleBroken{}; // front, rear drive shafts
    float steering = 1.0f;       // steering lock left (bent rack)
    static constexpr float kSeizeHeat = 1.35f;
    // How far metal can ever fold from where it was built (m): panels (hood,
    // doors, bumpers, trunk) and the body shell. GTA-style: deep dents, never spikes.
    static constexpr float kMaxPanelFold = 0.9f;
    static constexpr float kMaxBodyFold = 0.75f;
    // The last crash solved for this car (CrashSystem time) and how hard it was:
    // a heap of cars grinding on each other doesn't re-crush them every step.
    float lastHitAt = -1e9f;
    float lastHitSpeed = 0.0f;
    float shardsAt = -1e9f, shardSpeed = 0.0f; // the last spray of glass and bits (CrashSystem::spray)
    // The hardest hit of the last moment (world): how the car was moving just before it, which way what it hit lay,
    // and whether that stood still (a wall, a post). What tears off in the crash carries on with that.
    glm::vec3 impactBefore{0.0f}, impactToward{0.0f};
    float impactAt = -1e9f, impactSpeed = 0.0f;
    bool impactStatic = false;    // The engine's power fraction for the vehicle (crash, bullets and heat together).
    float enginePower() const;

    // How much work the last job did (for the cost report).
    float lastJobMs = 0.0f;
    int lastSubsteps = 0;

private:
    friend class CrashSystem;
    struct Hit {
        glm::vec3 point{0.0f}, normal{0.0f}; // car frame; normal points into the car
        glm::vec3 velocity{0.0f};            // car frame: how the car's nodes move toward what it hit
        float speed = 0.0f;                  // this car's share of the closing speed (m/s)
        glm::vec2 footprint{2.5f};           // half size of what hit it, across the normal
        bool blast = false;                  // an explosion: nodes pushed out from `point`
        float blastStrength = 0.0f;
        bool selfBlast = false;              // its own tank and engine going up
        bool shiftToward = false;            // a wall or another heavy thing: close the gap the crumple leaves
        bool boxed = false;                  // what it hit, as a box (car frame), if it's small enough to matter
        glm::vec3 boxCenter{0.0f}, boxHalf{0.0f};
        glm::vec3 boxAxis[3]{};
    };
    struct Motion {
        glm::vec3 accel{0.0f};     // what the body feels (car frame), gravity included
        glm::vec3 omega{0.0f};     // spin (car frame)
        glm::vec3 airflow{0.0f};   // the wind over the car (car frame)
        float dt = 0.0f;
        bool swing = false;        // near enough to swing loose panels this step
    };
    struct Result {
        bool crashed = false;
        bool shapeChanged = false;
        glm::vec3 shift{0.0f};               // move the car this far (car frame) to close the crumple gap
        std::vector<glm::vec3> hull;         // a new collision hull (empty = keep)
        std::vector<int> detachedParts;      // fell off this job
        std::vector<int> poppedParts;        // latches popped this job
        std::vector<int> wheelsOff;
        std::array<WheelDamage, 4> wheels{};
        bool wheelsChanged = false;
        float engineHealth = 1.0f;
        float radiatorSplit = 0.0f;          // radiator pushed back into the fan (m)
        float engineShove = 0.0f;            // engine block pushed back toward the gearbox and tunnel (m)
        int mountsBroken = 0;
        float cabinIntrusion = 0.0f;
        std::array<bool, 4> hubBent{};       // a wheel knocked far enough out of line to snap its shaft
        float frontHubsBack = 0.0f;          // front hubs shoved back (m): the steering rack bends
        bool tankRuptured = false;
        float crashSpeed = 0.0f;
    };

    void run(std::vector<Hit> hits, const Motion& motion, Result& out);
    void solveHit(const Hit& hit, Result& out);
    void swing(const Motion& motion);
    void align();
    void clampFolds(); // no node further from where it was built than kMax*Fold
    void publish(Result& out, bool shapeChanged);
    void updateParts(Result& out);

    const CarStructure* m_structure;
    Lattice m_lattice;
    std::vector<PartState> m_parts;
    std::array<bool, 4> m_wheelOff{};
    DamageSnapshot m_work;  // built by the job
    DamageSnapshot m_view;  // what the game reads
    std::vector<Hit> m_pending;
    std::vector<glm::vec3> m_extraAccel;
    glm::vec3 m_lastVelocity{0.0f};
    bool m_haveVelocity = false;
    bool m_busy = false;
    bool m_ignitionSent = false;
    float m_leakClock = 0.0f;
    int m_tankShots = 0;
    std::vector<glm::vec3> m_partVelocity; // car frame, as they came off (per part)

public:
    std::vector<glm::vec3> puddles;     // fuel on the ground (world), oldest first
    bool leaking() const { return tankHoled && fuel > 0.0f; }
    Result m_result;
    float m_tankStrain = 0.0f;
    uint32_t m_shapeVersion = 0;
    float m_swingSettle = 0.0f; // seconds the loose parts have been still (stop swinging them when settled)
};

// A piece that came off a car: a real physics body until it's tidied away.
struct Debris {
    JPH::BodyID body;
    uint32_t carId = 0;
    int model = 0;
    int part = -1;                  // a PartDef index, or -1 for a wheel
    int wheel = -1;
    CarPaint paint;
    float burnt = 0.0f;
    std::vector<glm::vec3> nodes;   // the part's nodes as it came off, in its own rest frame (for its bent shape)
    glm::vec3 centre{0.0f};         // its rest centre (car frame): the body sits there
    redline::physics::BoneTransform previous, current;
    float age = 0.0f;
    uint32_t id = 0;
};

// The small stuff a hard hit sprays over the road: tempered side glass in pebbles (it breaks into ~1 cm
// cubes by design), shards of headlamp and tail-lamp lens, black grille and bumper plastic, flakes of paint
// and bits of metal. Looks only, but it flies on the car's momentum and the hit's push, bounces once and lies
// where it lands, the debris field a crash investigator reads. One cheap instanced mesh per kind.
enum class ShardKind : uint8_t { Glass, HeadLens, TailLens, Amber, Plastic, Paint, Metal, Count };
struct Shard {
    glm::vec3 position{0.0f}, velocity{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 spinAxis{0.0f, 1.0f, 0.0f};
    float spin = 0.0f;        // rad/s while flying
    float groundY = 0.0f;     // where it comes to rest
    float size = 0.05f;       // m across
    float age = 0.0f;
    glm::vec3 paint{0.5f};    // Paint flakes: the car's colour (linear)
    ShardKind kind = ShardKind::Glass;
    uint8_t bounces = 0;
    bool resting = false;
};

// The car crash simulation for a CarSystem.
class CrashSystem {
public:
    CrashSystem(redline::physics::PhysicsWorld& physics, const std::vector<CarModelData>& models);
    ~CrashSystem();

    // A hit reported by the physics (one side of it: `car`, with `normal` pointing from the car toward what it
    // hit and `velocity` the car's velocity relative to it, just before).
    // `before`: the car's own velocity just before the hit (what its loose parts carry on with); NaN = not known.
    void impact(Car& car, const glm::vec3& point, const glm::vec3& normal, const glm::vec3& velocity, float closingSpeed,
                float otherMass, JPH::BodyID other, const glm::vec3& before = glm::vec3(std::numeric_limits<float>::quiet_NaN()));
    // A bullet into the bodywork (car frame): engine and tank damage, fuel leaks.
    void bullet(Car& car, const glm::vec3& localPoint);
    // An explosion nearby (world): dents and blows panels off; at the car's own centre it's the car going up.
    void blast(Car& car, const glm::vec3& centre, float radius, float strength, bool self);

    // After each physics step: collect the last jobs' results (crumpled hulls,
    // wheels, engines, parts that came off), then start this step's jobs.
    // `focus` = where the player is (who gets the full simulation).
    void update(std::vector<std::unique_ptr<Car>>& cars, const glm::vec3& focus, float dt);
    // Finishes every running job and applies it (tests, and before cars are removed).
    void finish(std::vector<std::unique_ptr<Car>>& cars);

    const std::vector<Debris>& debris() const { return m_debris; }
    const std::vector<Shard>& shards() const { return m_shards; }
    // Sprays glass and bits from `point` (world): `push` = which way the hit drove them (world, m/s),
    // `carVelocity` what they carry from the car, `count` how many, `where` the car-frame spot (picks
    // what breaks there: lamps at the ends, side glass and trim along the sides).
    // `blocked`: the way to what it hit (world, unit; zero for none): nothing flies on through it.
    void spray(Car& car, const glm::vec3& point, const glm::vec3& push, const glm::vec3& carVelocity, int count,
               const glm::vec3& where, const glm::vec3& blocked = glm::vec3(0.0f));
    // Where the camera is and looks (main.cpp, each frame): pieces and wrecks are only tidied away
    // where nobody can see them go. Unset (tests), the player's spot stands in, looking all round.
    void setView(const glm::vec3& position, const glm::vec3& forward)
    {
        m_viewPos = position;
        m_viewDir = glm::length(forward) > 1e-3f ? glm::normalize(forward) : glm::vec3(0.0f);
        m_viewSet = true;
    }
    // Could the player see something here? Close by always; further, only in front of the camera.
    bool inSight(const glm::vec3& p) const;
    const CarStructure& structure(int model) const { return m_structures[size_t(model)]; }
    // The models' crash strengths changed (handling file): rebuilds the structures for cars
    // that crash from now on (a car already dented keeps the lattice it has).
    void rebuildStructures(std::vector<std::unique_ptr<Car>>& cars);

    // Fires to start and explosions to hurry, for the emergency services (Simulation reads them).
    struct Ignition {
        uint32_t carId = 0;
        float smoulder = 0.0f;   // seconds of smoke first
        bool hurry = false;      // leaking fuel: it goes up much sooner
    };
    std::vector<Ignition> takeIgnitions();
    // Parts falling off, wheels tearing away: for the crash sounds.
    std::vector<CrashEvent> takeEvents();

    // How much it all costs (for the report): ms of lattice work on the workers in the last step, and in all.
    float lastStepWorkMs() const { return m_lastStepWorkMs; }
    float totalWorkMs() const { return m_totalWorkMs; }
    int crashesSolved() const { return m_crashesSolved; }
    int swingingCars() const { return m_swinging; }

    static constexpr float kMinCrashSpeed = 4.0f;   // m/s: below this only the paint dents
    static constexpr float kSwingRange = 70.0f;     // loose panels swing within this distance
    static constexpr int kMaxSwinging = 12;
    // Pieces lying about: up to kMaxDebris stay, and past that the oldest out of sight go. Only past
    // kHardMaxDebris (a whole street blown up in view) does the oldest go wherever it is.
    static constexpr int kMaxDebris = 160;
    static constexpr int kHardMaxDebris = 260;
    // Glass and bits: this many lie about (the oldest out of sight go first), never more than the hard cap.
    static constexpr int kMaxShards = 2400;
    static constexpr int kHardMaxShards = 3600;
    static constexpr float kSightRange = 150.0f; // beyond this a piece is too small to miss
    // After a crash is solved, the same car ignores contacts for this long unless
    // they're clearly harder (a second, bigger crash), so cars resting on each
    // other in a pile-up don't fold a little more every step.
    static constexpr float kHitGap = 0.6f;

private:
    void apply(Car& car, CarCrash& crash);
    void applyDrivetrain(Car& car, CarCrash& crash);
    // What a piece torn off in the last crash flies off with: the car's speed now, plus what it had before the hit
    // that the thing it hit didn't take off it (a part carries on past a stopped car, up and over a wall).
    glm::vec3 carried(const Car& car, const glm::vec3& now, uint32_t seed) const;
    void spawnPartDebris(Car& car, CarCrash& crash, int part);
    void spawnWheelDebris(Car& car, int wheel);

    redline::physics::PhysicsWorld& m_physics;
    const std::vector<CarModelData>& m_models;
    std::vector<CarStructure> m_structures;
    std::vector<Debris> m_debris;
    std::vector<Shard> m_shards;
    void stepShards(float dt);
    std::vector<Ignition> m_ignitions;
    std::vector<CrashEvent> m_events;
    std::vector<std::shared_ptr<CarCrash>> m_running;
    WorkerPool& m_pool;
    float m_lastStepWorkMs = 0.0f, m_totalWorkMs = 0.0f;
    std::atomic<int> m_workMicros{0};
    int m_crashesSolved = 0;
    int m_swinging = 0;
    uint32_t m_nextDebris = 1;
    float m_time = 0.0f;
    glm::vec3 m_focus{0.0f}, m_viewPos{0.0f}, m_viewDir{0.0f};
    bool m_viewSet = false;
    void trimDebris(); // keep within the budget (out of sight first)
};

} // namespace sandbox::softbody
