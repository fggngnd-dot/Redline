#pragma once
// Fish (wildlife W8): the species in Kaskaw's waters, where each lives, how big
// they grow and what they weigh at a length (real length-weight curves), when
// they feed and what they bite on; and the fish themselves, swimming under the
// water round the player: cruising, schooling, darting off from a splash,
// following a lure in and taking it, and fighting on the line.

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <random>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::wildlife {

enum class FishKind : uint8_t {
    Bluegill,
    YellowPerch,
    BlackCrappie,
    LargemouthBass,
    SmallmouthBass,
    Walleye,
    NorthernPike,
    Muskellunge,
    ChannelCatfish,
    CommonCarp,
    LakeTrout,
    BrookTrout,
    RainbowTrout,
    LakeSturgeon,
    Bowfin,
    LongnoseGar,
    RedDrum,
    Snook,
    Tarpon,
    StripedBass,
    Count
};
constexpr int kFishKindCount = int(FishKind::Count);

// Kinds of water (bit flags, a fish lives in several).
enum Waters : uint8_t {
    WaterNone = 0,
    WaterLake = 1,    // Lake Kaskaw: big, cold, deep, fresh
    WaterTarn = 2,    // the mountain lakes: cold and clear
    WaterStream = 4,  // the streams running out of them: cold, quick, shallow
    WaterRiver = 8,   // the lowland rivers: warm, slow, muddy
    WaterSea = 16,    // the ocean round the island: salt
    WaterMarsh = 32,  // salt marsh creeks and the bays behind the barrier isles
};

// What a fish takes (bit flags).
enum Lure : uint8_t {
    LureWorm = 0,     // a nightcrawler under a bobber: everything bites a worm
    LureSpinner,      // an inline spinner: flash and thump, trout and bass and pike
    LureCrankbait,    // a diving plug: bass, walleye, pike, muskie
    LureJig,          // a lead-head jig with a soft tail, bounced on the bottom
    LureSpoon,        // a wobbling metal spoon: pike, trout, lake trout, cast far
    LureCutbait,      // a chunk of fish on the bottom: catfish, sturgeon, drum
    LureCount
};

enum class FishPattern : uint8_t {
    Plain,
    Bars,       // dark vertical bars (perch, bluegill, young bass)
    Stripe,     // a dark line down the side (largemouth, snook)
    Spots,      // dark spots (crappie, rainbow, gar)
    PaleSpots,  // pale spots on a dark side (pike, lake trout, brook trout)
    Lines,      // thin dark lines along the body (striped bass)
    Tiger,      // muskie's dark tiger bars
    EyeSpot,    // a black spot at the tail (red drum, bowfin)
};

struct FishInfo {
    const char* name;
    uint8_t waters;            // Waters flags
    float minCm, maxCm;        // a typical catch .. a big one
    float recordCm;            // the very biggest (a legend of the lake)
    float lwA, lwB;            // weight (g) = a * length (cm) ^ b
    float depth;               // body depth / length
    float girth;               // body width / depth
    glm::vec3 back, side, belly, mark;
    FishPattern pattern;
    float tail;                // 0 rounded (bowfin) .. 1 deeply forked (tuna-like)
    bool longSnout;            // pike, muskie, gar
    bool whiskers;             // catfish, sturgeon
    float coldC, warmC;        // the water temperature it likes best
    float prefDepth;           // m below the surface where it holds
    float dawnDusk, day, night;// how keen to feed at each time
    uint8_t lures;             // Lure flags it takes (1 << Lure)
    float power;               // fights: pull per kg (0.6 sunfish .. 1.4 a smallmouth, tarpon)
    bool jumper;               // leaps clear of the water on the line (bass, trout, tarpon)
    bool schools;              // swims in schools (perch, crappie, bluegill)
    float pricePerKg;          // Earl's price for the fish (a few are catch-and-release only)
    float minKeepCm;           // under this, it goes back (the law)
};

const FishInfo& fishInfo(FishKind kind);
// Weight in kg at this length.
float fishWeightKg(FishKind kind, float cm);
// The kinds of water at p (Waters flags; 0 on land), and the surface height there.
uint8_t watersAt(const World& world, glm::vec2 p, float* surface = nullptr);
// How deep the water is at p (0 on land).
float waterDepth(const World& world, glm::vec2 p);
// The water's temperature (C) by kind and day of the year (lakes lag the air by weeks).
float waterTempC(uint8_t waters, float dayOfYear);
// How keen a fish is to feed now: time of day, water temperature, the lure (0..1).
float feedingChance(FishKind kind, float hour, float waterC, int lure);
const char* lureName(int lure);
// The nearest spot on dry land within `maxRadius` of `from` with fishable water in front: open
// water from a metre or two out, deep enough to hold fish 10 m out. `out` = toward the water.
bool findShore(const World& world, glm::vec2 from, glm::vec2& shore, glm::vec2& out, float maxRadius = 16000.0f);

enum class FishState : uint8_t {
    Cruise,   // wandering at its depth
    School,   // keeping station on the school's leader
    Flee,     // darting off from a splash or a boat
    Follow,   // trailing a lure, deciding
    Strike,   // going for it
    Hooked,   // on the line
    Landed,   // out of the water, in the player's hands
};

struct Fish {
    uint32_t id = 0;
    FishKind kind = FishKind::Bluegill;
    FishState state = FishState::Cruise;
    float cm = 20.0f, kg = 0.1f;
    glm::vec3 position{0.0f}, previous{0.0f};
    glm::vec3 velocity{0.0f};
    float yaw = 0.0f, pitch = 0.0f;
    float targetDepth = 1.0f;   // below the surface
    float timer = 0.0f;
    float tailPhase = 0.0f;     // the swimming beat
    float beat = 1.0f;          // how hard the tail is working (0..1)
    uint32_t leader = 0;        // in a school: who to follow
    float stamina = 1.0f;       // on the line: 1 fresh .. 0 played out
    float interest = 0.0f;      // following a lure: how taken with it
    bool legend = false;        // a record fish
    float roll = 0.0f;          // on its side when played out
    float jump = 0.0f;          // > 0: in the air (s left)
    glm::vec3 run{0.0f};        // on the line: which way it's pulling
    float sinceSeen = 0.0f;
};

// Frogs and basking turtles at the water's edge (W8).
enum class HerpKind : uint8_t { Bullfrog, GreenFrog, LeopardFrog, PaintedTurtle, Slider, Count };
constexpr int kHerpKindCount = int(HerpKind::Count);
struct HerpInfo {
    const char* name;
    bool turtle;
    float length;            // m: a frog's body, a turtle's shell
    glm::vec3 back, belly, mark;
    float spook;             // m: how close you get before it goes
    float minWaterC;         // active above this (frogs bury in the mud, turtles brumate, below)
};
const HerpInfo& herpInfo(HerpKind kind);

enum class HerpState : uint8_t {
    Sit,     // a frog on the bank, facing the water (calling at night)
    Bask,    // a turtle hauled out on the bank in the sun
    Hop,     // in the air
    Slide,   // a turtle sliding off into the water
    Swim,    // under the water, getting away
    Float,   // at the surface, eyes and nostrils out
};

struct Herp {
    uint32_t id = 0;
    HerpKind kind = HerpKind::GreenFrog;
    HerpState state = HerpState::Sit;
    glm::vec3 position{0.0f}, previous{0.0f}, velocity{0.0f};
    float yaw = 0.0f;
    float timer = 0.0f;
    float size = 1.0f;       // times the kind's length
    float calling = 0.0f;    // > 0: throat puffed, calling (frogs at night)
    float legs = 0.0f;       // 0 folded .. 1 kicked out (hops, swimming)
    glm::vec2 water{0.0f};   // toward the water from where it sits
    glm::vec3 home{0.0f};    // its spot on the bank
};

// What the angler's lure is doing, for the fish to react to.
struct LureState {
    bool inWater = false;
    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    int lure = LureWorm;
    float splash = 0.0f;   // > 0 the step it lands (how hard)
    uint32_t hooked = 0;   // fish on (0 none)
};

class FishSystem {
public:
    FishSystem();

    // Keeps fish in the water round the player (within `radius`), at most `maxFish`.
    void step(const World& world, glm::vec3 player, float hour, float dayOfYear, const LureState& lure, float dt);
    void clear();
    const std::vector<Fish>& fish() const { return m_fish; }
    const std::vector<Herp>& herps() const { return m_herps; }
    // A frog's plop or a turtle's slide this step (for sound): where, and how big.
    struct Plop {
        glm::vec3 at;
        float size;
        bool turtle;
    };
    std::vector<Plop> takePlops();
    // Puts a frog or turtle on the bank at p (on land, the water toward `water`).
    uint32_t spawnHerp(const World& world, HerpKind kind, glm::vec2 p, glm::vec2 water);
    int maxFrogs = 10, maxTurtles = 6;
    std::vector<Fish>& fish() { return m_fish; }
    Fish* find(uint32_t id);
    // A fish taking the lure this step (0: none). The game sets the hook (or misses it).
    uint32_t takeStrike();
    // A splash at p (a cast landing hard, a rock, a person jumping in): fish close by scatter.
    void splash(glm::vec3 p, float strength);
    // Puts one fish of this kind (cm; 0 = a typical one) at p, for tests and the camera.
    uint32_t spawn(const World& world, FishKind kind, glm::vec3 p, float cm = 0.0f);
    void remove(uint32_t id);
    // The fish's own dice, for the angler's luck (setting the hook, throwing it): one stream, repeatable.
    float rand01Shared() { return rand01(); }

    bool enabled = true;
    int maxFish = 40;
    float radius = 55.0f;
    float waterC = 12.0f; // at the player, last step

private:
    void populate(const World& world, glm::vec3 player, float dayOfYear);
    void populateHerps(const World& world, glm::vec3 player, float hour);
    void stepHerp(const World& world, Herp& h, glm::vec3 player, float hour, float dt);
    void think(const World& world, Fish& f, float hour, const LureState& lure, float dt);
    float rand01() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(m_rng); }
    float randRange(float lo, float hi) { return lo + (hi - lo) * rand01(); }

    std::vector<Fish> m_fish;
    std::vector<Herp> m_herps;
    std::vector<Plop> m_plops;
    std::mt19937 m_rng{8061u};
    uint32_t m_nextId = 1;
    uint32_t m_strike = 0;
    float m_populateTimer = 0.0f;
    float m_hour = 12.0f;
    float m_day = -1.0f;
};

} // namespace sandbox::wildlife
