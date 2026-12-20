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
#include "Fish.h"
#include "Species.h"
#include "combat/CombatEvents.h"

#include <redline/physics/PhysicsWorld.h>

#include <array>
#include <deque>
#include <memory>
#include <random>
#include <unordered_set>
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
    Rest,    // bedded down: lying with the legs folded under, chewing, watching (W3)
    Spar,    // rutting males squaring up: antlers locked and shoving, or rams backing off and clashing (W4)
    Freeze,  // stock-still in a car's headlights, staring into them, before it bolts (W6)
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

    float strideTravel = 0.0f;
    bool printLeft = false;
    float lastSeen = 0.0f;    // the last time the player was within draw range (for tidying up)
    bool posing = false;      // stands still for the camera (screenshots): no thinking, no moving

    // Wildlife W4: the animal's days and seasons.
    glm::vec2 home{0.0f};     // the middle of the country it lives in
    float homeRange = 800.0f; // metres
    float activity = 1.0f;    // how busy its kind is at this hour, 0..1
    float rut = 0.0f;         // 0..1 how deep in the rut a male is (wary of nothing else)
    uint32_t mother = 0;      // a young one: the mother it follows at heel (0 = grown)
    float young = 0.0f;       // 0 grown .. how small next to an adult (1 - its scale)
    uint32_t rival = 0;       // sparring with this male
    int clashes = 0;          // head-on clashes in this fight (rams)

    // Wildlife W5: carcasses and the animals that clean them up.
    float decay = 0.0f;       // dead: game hours of decay so far, at 20 C (see Ecology.h)
    float eaten = 0.0f;       // dead: 0 whole .. 1 picked clean
    uint32_t scavenging = 0;  // alive: the carcass it has come to eat (0 = none)
    float ate = 0.0f;         // alive: kg eaten at this sitting

    // Wildlife W6: roads and towns.
    bool crossing = false;     // on its way across a road (a.goal is on the far side)
    float hesitate = 0.0f;     // seconds it stands in the road, looking, before it goes on
    bool hesitated = false;    // (once a crossing)
    glm::vec2 fleeDir{0.0f};   // a bolt from a car: this way, not straight away from the threat
    uint32_t lightsOf = 0;     // the car whose lights froze it
    float onRoad = 0.0f;       // seconds on the pavement (drivers see it after a moment)
    bool urban = false;        // lives in town: used to people, sticks to parks, parkways and sidewalks
    float frozenFor = 0.0f;    // how long it'll stand in the lights
    float roadTimer = 0.0f;    // (where the road is: looked up a few times a second)
    bool paved = false;        // standing on the pavement
    float roadDistance = 1e9f; // to the nearest road's centre line (within 40 m)
    glm::vec2 roadPoint{0.0f}, roadAlong{1.0f, 0.0f};
    float roadHalf = 7.0f;

    // Wildlife W7: hunting.
    int grade = 2;             // 1..3 stars: how fine an animal it is (size, age, condition): caps the pelt
    uint32_t hauledBy = 0;     // dead: being dragged by the player (1) or riding in car `inCar`
    uint32_t inCar = 0;        // dead: lying in this car's bed (car id)
    AnimalBones carLocal{};    // ...its bones in the car's frame
    bool dressed = false;      // dead: field dressed (gutted): lighter, cools and keeps longer
};

// An animal standing in the road, for the traffic's drivers (W6).
struct RoadAnimal {
    glm::vec2 position{0.0f}, velocity{0.0f}, forward{0.0f, 1.0f};
    float halfLength = 0.5f, halfWidth = 0.3f;
};

// A carcass lying on or by a road, for the animal control van (W6).
struct RoadCarcass {
    uint32_t id = 0;
    glm::vec3 position{0.0f};
    float kg = 0.0f;
    SpeciesId species = SpeciesId::Whitetail;
};

struct WildlifeInputs {
    glm::vec3 player{0.0f};
    glm::vec3 playerVelocity{0.0f};
    bool playerInCar = false;
    bool playerDown = false;   // lying on the ground (a predator leaves them be)
    const combat::CombatNoise* noise = nullptr;
    CarSystem* cars = nullptr;
    // Wildlife W4: the clock and the season. hour < 0: no clock (tests): always busy, no seasons.
    float hour = -1.0f;        // local clock, 0..24
    float dayOfYear = -1.0f;   // 1..365 (day < 0: no seasons)
    float airC = 10.0f;        // air temperature where the player is
    float snowDepth = 0.0f;    // m of snow on open ground near the player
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
    // Up close (W9): how it holds itself and moves its head, wings and tail.
    float pitch = 0.0f;     // body nose-up (radians): upright on a perch, rearing in a landing flare
    float fold = 0.0f;      // 0 wings spread .. 1 folded along the back
    float flare = 0.0f;     // 0..1 braking to land: wings forward, tail fanned, feet out
    float burst = 0.0f;     // 0..1 the hard first wingbeats of a take-off
    float tailSpread = 0.0f, tailPitch = 0.0f;
    float headYaw = 0.0f, headPitch = 0.0f, headYawTarget = 0.0f, lookTimer = 0.0f;
    float peck = 0.0f;      // 0..1 the head down (pecking, grazing, dabbling, a heron's stab)
    float peckTime = 0.0f, peckLength = 0.0f, peckTimer = 0.0f;
    float bob = 0.0f;       // the walking head-bob (-0.5..0.5)
    bool swimming = false;  // landed on the water
    bool oneLeg = false;    // resting on one leg (waders)
    float idle = 0.0f;      // seconds standing still
    float stretch = 0.0f;   // seconds left of a wing-stretch (rousing its feathers, drying off)
    // Birds that fish (W9): a heron's stab, an osprey's or kingfisher's plunge, a loon's dive.
    float prey = 0.0f;      // seconds left holding a fish (in the bill, or an osprey's talons)
    bool preyInFeet = false;
    float preySize = 0.2f;  // the fish's length (m)
    float underwater = 0.0f; // seconds left of a dive under the surface (loons, cormorants): not drawn
    int dive = 0;           // a plunge from the air: 0 none, 1 hovering over the spot, 2 stooping, 3 in the water
    float diveTime = 0.0f;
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
    const Animal* find(uint32_t id) const;
    const AnimalBuild& build(int index) const { return *m_builds[size_t(index)]; }
    // The fish (W8): stepped by the game after the angler (it needs the lure).
    FishSystem& fishes() { return m_fishes; }
    const FishSystem& fishes() const { return m_fishes; }
    // What a carcass weighs now (W7): the body less what's been eaten, less the guts once it's
    // been field dressed (about a fifth of a deer's live weight).
    float carcassKg(const Animal& a) const;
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
    // Wildlife W5: scavengers come to carcasses within this range of the player.
    float scavengeRange = 450.0f;
    bool scavengers = true;
    int maxCarcasses = 40;
    int maxSnakes = 5;

    // Spawning (mostly automatic; these are for tests, screenshots and the story).
    uint32_t spawn(const World& world, SpeciesId species, const glm::vec2& at, float yaw, bool male, int group = -1,
                   int legendary = -1);
    void spawnGroup(const World& world, SpeciesId species, const glm::vec2& at, int count);
    // How far apart two sparring males of this build stand, root to root, foreheads together (W4).
    static float sparGap(const AnimalSkeleton& sk);
    // A young one of `mother`'s kind, `ageDays` old, at heel (W4).
    uint32_t spawnYoung(const World& world, const Animal& mother, float ageDays);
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

    // Set the clock and season now, before the next step (spawning from a script or a flag
    // straight after loading would otherwise see last step's season).
    void setSeason(float hour, float dayOfYear, float airC, float snowDepth)
    {
        m_hour = hour, m_day = dayOfYear, m_air = airC, m_snow = snowDepth;
    }
    // The season as this system sees it (W4): set at the start of each step.
    float hour() const { return m_hour; }
    float dayOfYear() const { return m_day; }
    bool seasons() const { return m_day >= 0.0f; }
    // How many of a species should be about here and now: dormancy and the hour (W4).
    float presence(SpeciesId species) const;

    // Wildlife W6: roads and towns.
    // A carcass laid out where it is: `decay` game hours gone at 20 C, `eaten` 0..1 (no ragdoll,
    // no death reported: it was dead before the player got here).
    uint32_t spawnCarcass(const World& world, SpeciesId species, const glm::vec2& at, float yaw, float decay, float eaten,
                          bool roadkill);
    // Animals standing in a lane long enough for a driver to have seen them.
    void roadObstacles(std::vector<RoadAnimal>& out) const;
    // Carcasses on or beside a road within `range` of `near`.
    void roadCarcasses(const World& world, const glm::vec3& near, float range, std::vector<RoadCarcass>& out) const;
    // Animal control dragging a carcass to the van (its chest to `to`), and loading it.
    bool dragCarcass(const World& world, uint32_t id, const glm::vec3& to);
    bool removeCarcass(uint32_t id);

    // Wildlife W7: hunting. A carcass laid with its middle at `chestAt`, its head pointing along
    // `headYaw` (dragged by the antlers, laid in a truck bed); `ground` keeps it on the ground.
    bool layCarcass(const World& world, uint32_t id, const glm::vec3& chestAt, float headYaw, bool ground);
    // Ride in a car (its bed): the bones follow the car until taken out.
    bool attachCarcass(uint32_t id, uint32_t carId, const glm::vec3& carPosition, const glm::quat& carRotation);
    void detachCarcass(uint32_t id);
    // Every carcass riding in a car follows it (after the physics step).
    void followCars(const CarSystem& cars);
    bool roadkill = true;          // carcasses found lying by the roads
    int maxRoadkill = 8;           // ...within a kilometre or so
    bool townWildlife = true;      // raccoons, squirrels, possums, skunks and coyotes in town
    int maxTownAnimals = 12;
    int townAnimals() const;

private:
    int buildFor(SpeciesId species, bool male, int legendary, float young = 0.0f);
    void autoSpawnAround(const World& world, const glm::vec3& player);
    void rutAndSpar(const World& world, Animal& a, bool noticed, bool scared);
    void stepCarcasses(const World& world, const WildlifeInputs& in, float dt);
    // A scavenger at a carcass: walks in, eats, gives it up to people. True if it handled the step.
    bool scavenge(const World& world, Animal& a, const WildlifeInputs& in, bool noticed, bool scared, float dt);
    float habitat(const World& world, SpeciesId species, glm::vec2 p) const;
    float remoteness(const World& world, glm::vec2 p) const;
    // townLimit: how built-up a block it will walk into (0.06 = keeps out of towns; W6).
    bool walkable(const World& world, glm::vec2 p, float townLimit = 0.06f) const;
    float townLimit(const Animal& a) const;
    void autoSpawnTown(const World& world, const glm::vec3& player);
    void seedRoadkill(const World& world, const glm::vec3& player);
    // Cars bearing down: freeze in the lights, bolt, or get out of the way (W6).
    void watchTraffic(const World& world, Animal& a, const WildlifeInputs& in, float dt);
    bool roadCrossingGoal(const World& world, Animal& a);
    void alarmGroupFreeze(const Animal& a);
    void think(const World& world, Animal& a, const WildlifeInputs& in, float dt);
    void move(const World& world, Animal& a, float dt);
    void pose(const World& world, Animal& a, float dt);
    void kill(Animal& a, const glm::vec3& impulse, int bone, const glm::vec3& point, const glm::vec3& player);
    void setState(Animal& a, AnimalState s);
    void alarmGroup(const Animal& a, const glm::vec3& threat, bool player);
    void dropPrints(Animal& a, float travelled);
    void hitByCars(Animal& a, const WildlifeInputs& in);
    void stepBirds(const World& world, const WildlifeInputs& in, float dt);
    void stepBirdsWith(const World& world, const WildlifeInputs& in, float dt);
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
        uint32_t carcass = 0;   // W5: carrion birds working this carcass
        float circled = 0.0f;   // seconds spent circling over it
    };
    std::vector<Flock> m_flocks;
    std::deque<TrackPrint> m_tracks;
    std::vector<AnimalAttack> m_attacks;
    std::vector<AnimalDeath> m_deaths;
    glm::vec2 m_wind{1.5f, 0.5f};
    float m_windAngle = 0.4f;
    float m_time = 0.0f;
    float m_hour = -1.0f, m_day = -1.0f, m_air = 10.0f, m_snow = 0.0f;
    float m_scavengeTimer = 5.0f;
    float m_spawnTimer = 0.0f;
    float m_roadkillTimer = 2.0f, m_townTimer = 1.0f;
    std::unordered_set<uint64_t> m_roadkillCells; // road cells already given their roadkill (W6)
    bool m_firstSpawn = true;
    uint32_t m_nextId = 1;
    int m_nextGroup = 1;
    double m_heardUpTo = -1.0;
    float m_playerNoise = 0.0f, m_playerVisibility = 0.0f;
    std::mt19937 m_rng{20261217u};
    std::mt19937 m_birdRng{20261220u}; // birds draw their own numbers (stepBirds swaps it in), so the
                                       // flocks' busy lives don't reshuffle every mammal's dice
    FishSystem m_fishes;
};

} // namespace sandbox::wildlife
