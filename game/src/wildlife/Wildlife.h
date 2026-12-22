#pragma once
// The animals of Kaskaw's wild country: herds of deer and elk grazing at
// the woods' edge, wolf packs working the mountains, bears, boar, foxes,
// coyotes and rabbits, and flocks of birds overhead. They spawn around the
// player where they'd really live, look, listen and smell (mind the wind),
// flee as a herd, hunt each other, charge when cornered, leave tracks and
// blood trails, and go limp as ragdolls when shot or hit by a car.
//
// Pure simulation (stepped at 60 Hz with the rest of it): it never draws.
// AnimalMeshes.h draws the animals; the hunting code skins them.

#include "AnimalBody.h"
#include "AnimalRagdoll.h"
#include "Critters.h"
#include "Species.h"
#include "combat/CombatEvents.h"

#include <redline/physics/PhysicsWorld.h>

#include <array>
#include <deque>
#include <memory>
#include <random>
#include <vector>

namespace sandbox {
class World;
class CarSystem;
} // namespace sandbox

namespace sandbox::wildlife {

enum class AnimalState : uint8_t {
    Graze,   // head down, eating; drifting along
    Wander,  // walking somewhere (following the herd's leader)
    Alert,   // head up, staring at something it noticed
    Flee,    // running from danger
    Stalk,   // a predator closing in quietly
    Chase,   // running something down
    Attack,  // biting, swiping, goring
    Feed,    // predators at a kill
    Retreat, // walking off after a scuffle
    Dead,
};
const char* stateName(AnimalState s);

// The few animals with a name and a story. Bigger, tougher, rarer, worth much more.
struct LegendaryInfo {
    const char* name;
    const char* blurb;
    SpeciesId species;
    float scale;
    glm::vec3 tint;
    bool albino;
    int antlerPoints;
    float healthMultiplier;
    int peltValue;
};
constexpr int kLegendaryCount = 2;
const LegendaryInfo& legendary(int index);

struct TrackPrint {
    glm::vec2 position{0.0f};
    float yaw = 0.0f;
    float time = 0.0f;       // when it was made (simulation seconds)
    float size = 0.1f;       // print length, metres
    SpeciesId species = SpeciesId::Whitetail;
    bool blood = false;      // a drop of blood rather than a print
    uint32_t animal = 0;
};

// One build of animal (species, sex, legendary): its skeleton and ragdoll, shared by everyone built the same.
struct AnimalBuild {
    AnimalLook look;
    AnimalSkeleton skeleton;
    std::unique_ptr<AnimalRagdollSettings> ragdoll;
    int legendary = -1;
};

struct Animal {
    uint32_t id = 0;
    int build = 0;
    SpeciesId species = SpeciesId::Whitetail;
    bool male = false;
    int legendary = -1;
    int group = -1;
    bool leader = false;

    AnimalState state = AnimalState::Graze;
    float stateTime = 0.0f;
    glm::vec3 position{0.0f}; // feet, on the ground
    float yaw = 0.0f;         // heading (0 = +Z)
    float speed = 0.0f, targetSpeed = 0.0f;
    float turn = 0.0f;
    glm::vec2 goal{0.0f};
    glm::vec3 threat{0.0f};
    bool threatIsPlayer = false;
    uint32_t target = 0;      // prey being hunted (animal id), 0 = none / the player
    bool targetPlayer = false;
    float sinceNoticed = 99.0f;
    float attackCooldown = 0.0f;
    float senseTimer = 0.0f;
    float lastCarHit = -100.0f; // big animals survive a car: one knock per collision

    float health = 100.0f, maxHealth = 100.0f;
    float bleed = 0.0f;       // health lost per second while wounded
    float limp = 0.0f;        // 0..1 slower from a leg hit
    float bloodTimer = 0.0f;

    AnimalMotion motion;
    glm::quat facing{1, 0, 0, 0};
    AnimalBones bones{}, previous{};

    // Dead.
    std::unique_ptr<AnimalRagdoll> ragdoll;
    float deadTime = 0.0f;
    bool killedByPlayer = false;
    bool roadkill = false;
    int hits = 0;             // bullets / arrows / blows that landed
    bool cleanKill = false;   // one well-placed shot (head or heart)
    combat::WeaponClass killedWith = combat::WeaponClass::None;
    bool skinned = false;
    bool carried = false;     // over someone's shoulders (the bones are posed by carry())
    float droppedAt = 0.0f;   // deadTime when it last went limp (killed, or put down)

    float strideTravel = 0.0f;
    bool printLeft = false;
    float lastSeen = 0.0f;    // the last time the player was within draw range (for tidying up)
    bool posing = false;      // stands still for the camera (screenshots): no thinking, no moving
};

struct WildlifeInputs {
    glm::vec3 player{0.0f};
    glm::vec3 playerVelocity{0.0f};
    bool playerInCar = false;
    bool playerDown = false;   // lying on the ground (a predator leaves them be)
    const combat::CombatNoise* noise = nullptr;
    CarSystem* cars = nullptr;
};

// A predator's bite or a bear's swipe landing on the player.
struct AnimalAttack {
    uint32_t animal = 0;
    SpeciesId species = SpeciesId::Whitetail;
    float damage = 0.0f;
    glm::vec3 push{0.0f};
    bool knockDown = false;
    const char* name = nullptr; // set for snakes (and venom): what bit you
    glm::vec3 from{0.0f};       // where it came from
    bool venom = false;         // poison working through you, not a fresh bite
};

struct AnimalDeath {
    uint32_t animal = 0;
    SpeciesId species = SpeciesId::Whitetail;
    int legendary = -1;
    bool byPlayer = false;
    bool roadkill = false;
    glm::vec3 where{0.0f};
};

// Birds: simple flocking flyers (or walkers) that land where their kind
// would and burst up at a gunshot. Kinds and looks are in Critters.h.
struct Bird {
    uint32_t id = 0;
    BirdKind kind = BirdKind::Crow;
    int flock = 0;
    glm::vec3 position{0.0f}, velocity{0.0f};
    glm::vec3 previousPosition{0.0f};
    float flap = 0.0f;      // wing beat phase
    float flapRate = 4.0f;  // beats per second (0 = gliding)
    bool landed = false;
    bool dead = false;
    float deadTime = 0.0f;
    float yaw = 0.0f, previousYaw = 0.0f;
    float bank = 0.0f;
    float walk = 0.0f;      // walking phase (legs), when landed
    float walkSpeed = 0.0f; // m/s on the ground
    float display = 0.0f;   // 0..1 a turkey or peacock fanning its tail
};

// Snakes: a chain of points that follows the head through the grass.
constexpr int kSnakePoints = 18;
enum class SnakeState : uint8_t { Slither, Bask, Coil, Strike, Flee, Dead };
struct Snake {
    uint32_t id = 0;
    SnakeKind kind = SnakeKind::RatSnake;
    std::array<glm::vec3, kSnakePoints> points{}, previous{};
    float yaw = 0.0f;
    float wiggle = 0.0f;    // slithering phase
    float scale = 1.0f;
    SnakeState state = SnakeState::Slither;
    float stateTime = 0.0f;
    float health = 20.0f;
    float strikeCooldown = 0.0f;
    float rattle = 0.0f;    // 0..1 rattling / hood spread
    float deadTime = 0.0f;
    glm::vec2 goal{0.0f};
};

class WildlifeSystem {
public:
    explicit WildlifeSystem(redline::physics::PhysicsWorld& physics);
    ~WildlifeSystem();

    void step(const World& world, const WildlifeInputs& in, float dt);
    void afterPhysics();
    void clear();

    bool enabled = true;
    int maxAnimals = 64;
    float spawnRadius = 330.0f;
    float despawnRadius = 470.0f;
    float ragdollRange = 150.0f; // closer than this a dead animal is a ragdoll (the ground has collision)

    const std::vector<std::unique_ptr<Animal>>& animals() const { return m_animals; }
    Animal* find(uint32_t id);
    // The fireman's carry (motion/Carry.h): hoist() takes a whole carcass up
    // off the ground (false if it's skinned, alive or too heavy for one person);
    // carry() poses it on the carrier each step (see carriedPose); putDown()
    // lets it go as a ragdoll, sliding off with `velocity`.
    bool hoist(uint32_t id, float maxKg);
    // `lift` 0..1: on the way up from where it lay (`from`) to his shoulders.
    void carry(uint32_t id, const glm::vec3& shoulders, const glm::quat& carrier, const glm::vec3& gripFront,
               const glm::vec3& gripHind, const glm::vec2& sway, float lift, const AnimalBones& from);
    void putDown(uint32_t id, const glm::vec3& velocity);
    const Animal* find(uint32_t id) const;
    const AnimalBuild& build(int index) const { return *m_builds[size_t(index)]; }
    int buildCount() const { return int(m_builds.size()); }
    const std::vector<Bird>& birds() const { return m_birds; }

    // Shooting.
    bool raycast(const glm::vec3& from, const glm::vec3& dir, float maxDistance, uint32_t& who, int& bone, float& distance,
                 glm::vec3& normal) const;
    bool findBody(const JPH::BodyID& body, uint32_t& who, int& bone) const;
    // A hit (damage on a 100 scale, the push in N·s). True if it killed it.
    bool hurt(Animal& a, int bone, float damage, const glm::vec3& impulse, const glm::vec3& point,
              combat::WeaponClass weapon, bool melee);
    // Birds: ids have kBirdBit set; snakes kSnakeBit.
    static constexpr uint32_t kBirdBit = 0x40000000u;
    static constexpr uint32_t kSnakeBit = 0x20000000u;
    bool hurtBird(uint32_t id, const glm::vec3& impulse);
    Bird* findBird(uint32_t id);
    void removeBird(uint32_t id); // picked up
    bool hurtSnake(uint32_t id, float damage);
    Snake* findSnake(uint32_t id);
    void removeSnake(uint32_t id); // picked up
    const std::vector<Snake>& snakes() const { return m_snakes; }
    uint32_t spawnSnake(const World& world, SnakeKind kind, const glm::vec2& at, float yaw);
    // A flock of a kind of bird at `at` (landed if it's a ground bird or a wader).
    void spawnFlock(const World& world, BirdKind kind, const glm::vec2& at, int count, bool landed);
    int maxFlocks = 6;
    int maxSnakes = 5;

    // Spawning (mostly automatic; these are for tests, screenshots and the story).
    uint32_t spawn(const World& world, SpeciesId species, const glm::vec2& at, float yaw, bool male, int group = -1,
                   int legendary = -1);
    void spawnGroup(const World& world, SpeciesId species, const glm::vec2& at, int count);
    // Drops it where it stands (tests and screenshots: a carcass to work with).
    void killNow(uint32_t id, const glm::vec3& player);
    uint32_t spawnLegendary(const World& world, int which, const glm::vec2& at);
    // Species standing in a row (for screenshots): `centre`, facing `yaw`. `page` 0-4 shows one group
    // (0 small, 1 medium natives, 2 big natives, 3 exotic hunters, 4 exotic giants), -1 all of them in rows,
    // -2 the original eight.
    void spawnShowcase(const World& world, const glm::vec3& centre, float yaw, int page = -1);
    bool autoSpawn = true;

    // What a hunter reads.
    const std::deque<TrackPrint>& tracks() const { return m_tracks; }
    glm::vec2 wind() const { return m_wind; } // where the wind blows toward; length = speed (m/s)
    float time() const { return m_time; }
    std::vector<AnimalAttack> takeAttacks();
    std::vector<AnimalDeath> takeDeaths();
    // How visible and audible the player is right now, 0..1 (for the HUD).
    float playerNoise() const { return m_playerNoise; }
    float playerVisibility() const { return m_playerVisibility; }

private:
    int buildFor(SpeciesId species, bool male, int legendary);
    void autoSpawnAround(const World& world, const glm::vec3& player);
    float habitat(const World& world, SpeciesId species, glm::vec2 p) const;
    float remoteness(const World& world, glm::vec2 p) const;
    bool walkable(const World& world, glm::vec2 p) const;
    void think(const World& world, Animal& a, const WildlifeInputs& in, float dt);
    void move(const World& world, Animal& a, float dt);
    void pose(const World& world, Animal& a, float dt);
    void kill(Animal& a, const glm::vec3& impulse, int bone, const glm::vec3& point, const glm::vec3& player);
    void setState(Animal& a, AnimalState s);
    void alarmGroup(const Animal& a, const glm::vec3& threat, bool player);
    void dropPrints(Animal& a, float travelled);
    void hitByCars(Animal& a, const WildlifeInputs& in);
    void stepBirds(const World& world, const WildlifeInputs& in, float dt);
    void stepSnakes(const World& world, const WildlifeInputs& in, float dt);
    bool nearWater(const World& world, glm::vec2 p) const;
    float rand01() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(m_rng); }
    float randRange(float lo, float hi) { return lo + (hi - lo) * rand01(); }

    redline::physics::PhysicsWorld& m_physics;
    std::vector<std::unique_ptr<AnimalBuild>> m_builds;
    std::vector<std::unique_ptr<Animal>> m_animals;
    std::vector<Bird> m_birds;
    std::vector<Snake> m_snakes;
    float m_snakeTimer = 0.0f;
    float m_venom = 0.0f, m_venomTick = 0.0f; // poison in the player
    const char* m_venomFrom = nullptr;
    struct Flock {
        BirdKind kind;
        glm::vec3 target{0.0f};
        float retarget = 0.0f;
        bool landing = false;
        float landedFor = 0.0f;
    };
    std::vector<Flock> m_flocks;
    std::deque<TrackPrint> m_tracks;
    std::vector<AnimalAttack> m_attacks;
    std::vector<AnimalDeath> m_deaths;
    glm::vec2 m_wind{1.5f, 0.5f};
    float m_windAngle = 0.4f;
    float m_time = 0.0f;
    float m_spawnTimer = 0.0f;
    bool m_firstSpawn = true;
    uint32_t m_nextId = 1;
    int m_nextGroup = 1;
    double m_heardUpTo = -1.0;
    float m_playerNoise = 0.0f, m_playerVisibility = 0.0f;
    std::mt19937 m_rng{20261217u};
};

} // namespace sandbox::wildlife
