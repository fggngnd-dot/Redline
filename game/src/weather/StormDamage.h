#pragma once
// Storm damage (SD1, wind): what Kaskaw's storms knock down. Plan and the
// numbers behind it: "Redline storm damage: research and build plan"
// (project doc).
//
// The weather (WeatherSystem) says how hard the wind blows where; this
// decides what gives way, the way real storms do it:
//
//   - Trees snap at about 42 m/s whatever their size or species (Virot et
//     al. 2016: a bigger trunk also catches more wind), oaks a little later,
//     pines a little sooner. In soaked ground they go over whole, root plate
//     and all, at lower speeds. Each tree has its own strength, and failing
//     is a chance per second of gust, so a 30 m/s gust front takes the odd
//     tree and a 45 m/s downburst most of them.
//   - Wooden utility poles hold to about 55 m/s on their own; trees falling
//     across the wires bring the wires down long before that, and a pole
//     that goes takes the spans either side with it.
//   - Wires on the ground stay live, arcing and buzzing, until the utility
//     makes them safe; the streets they fed go dark (PowerGrid line outages).
//   - A tree across a road blocks it: traffic goes round or waits.
//
// Everything that comes down is a small fact (which tree, which way it
// fell, how long ago), saved, and stays down until a crew deals with it:
// the jobs list is for the city's crews (city/), and anything nobody comes
// for is dealt with by itself out of sight after a while, like the glass.
//
// Only the ground round the player (kCheckRadius) is tested, a few blocks a
// frame; the rest of the island is spared (for now) rather than settled in bulk.

#include "PowerLines.h"
#include "weather/Lightning.h"
#include "power/PowerGrid.h"
#include "trees/Species.h"
#include "weather/Tornadoes.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <functional>
#include <iosfwd>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::weather {

class WeatherSystem;

enum class DownKind : uint8_t {
    StreetTree, // a street, park or lakefront tree (baked into the city's chunks)
    WildTree,   // a tree of the woods (trees/TreeField)
    Pole,       // a wooden utility pole
};
const char* downKindName(DownKind k);

// Something that fell (or is falling).
struct Downed {
    uint32_t id = 0;
    DownKind kind = DownKind::StreetTree;
    uint64_t key = 0;          // treeKey(base) for trees, the PoleSite id for poles
    glm::vec3 base{0.0f};      // where it stands(stood): the pivot it falls about
    glm::vec2 dir{1.0f, 0.0f}; // which way it falls (horizontal, unit)
    float height = 9.0f;       // m, base to top
    float radius = 0.2f;       // m, the trunk or pole at the bottom
    float pivot = 0.0f;        // m above the base it breaks at (0: uprooted / a pole snapped at the ground line)
    float angle = 0.0f;        // rad from upright, now
    float spin = 0.0f;         // rad/s
    float rest = 1.5f;         // rad: where it comes to rest (lying, propped by its crown)
    bool uprooted = false;     // over with its root plate (soaked ground) rather than snapped
    bool landed = false;
    bool onRoad = false;       // lying across a road (traffic goes round, a crew comes first)
    float since = 0.0f;        // seconds since it started to go
    float outOfSight = 0.0f;   // seconds the player has been far from it (self-clearing)
    bool restChecked = false;  // the game has looked for what it lands on (checkRests)
    // A crew's progress on it (city/StormCrews.cpp). Trees: 0 as it fell .. 0.5 limbed (the crown
    // fed through the chipper, the bare trunk left) .. 1 bucked into rounds. Not saved: a crew
    // coming back after a load starts over.
    float worked = 0.0f;
    // What it looks like.
    uint64_t seed = 0;         // street trees: broadleafTree's seed
    float size = 1.0f;         // street trees: broadleafTree's size
    trees::Species species = trees::Species::Spruce; // wild trees: the library tree
    uint8_t variant = 0;
    float scale = 1.0f, yaw = 0.0f;
    bool transformer = false;  // poles: carrying a transformer drum
    glm::vec3 along{1.0f, 0.0f, 0.0f}; // poles: the road's direction
    // The top of the trunk (or pole) now.
    glm::vec3 top() const;
    // Where the falling part's foot is (base raised by `pivot`).
    glm::vec3 foot() const { return base + glm::vec3(0.0f, pivot, 0.0f); }
};

// A span of wires down between two poles.
struct DownedSpan {
    uint64_t id = 0;            // the first pole's id (FelledKind::Span)
    glm::vec3 a{0.0f}, b{0.0f}; // the two poles' bases
    glm::vec3 along{1.0f, 0.0f, 0.0f};
    glm::vec3 topA{0.0f}, topB{0.0f}; // their tops as they stood
    glm::vec3 ground{0.0f};     // where the broken ends lie (sparking)
    bool live = true;           // still energised (arcing) until the utility makes it safe
    float since = 0.0f;
    float outOfSight = 0.0f;
    float arcIn = 0.5f;         // seconds to the next arc
    glm::vec2 outMin{0.0f}, outMax{0.0f}; // the streets it fed (dark)
};

// Work for the city's crews.
struct StormJob {
    enum class Kind : uint8_t {
        CutTree,   // a fallen tree to saw up and chip (forestry)
        MakeSafe,  // live wires down: cut them dead (line crew, first)
        Restring,  // put the pole back up and string the wires again (line crew)
        Transformer, // lightning blew a pole-top transformer: hang a new one (line crew, bucket truck); span = the pole's key
        PumpOut,     // floodwater standing in a trench or a low street after the storm: pump it out (water dept. pump
                     // trucks; while the job is crewed the water drains there); target = the mess id
        Manhole,     // a manhole lid a surcharged sewer threw off: put it back (sewer crew; a hole in the road till then)
    };
    uint32_t id = 0;
    Kind kind = Kind::CutTree;
    glm::vec3 at{0.0f};
    bool road = false;        // blocking a road (comes first)
    uint32_t target = 0;      // the Downed id (CutTree), or 0
    uint64_t span = 0;        // the span (MakeSafe / Restring)
    bool crewed = false;      // a crew has it in hand (the self-clearing waits)
};

struct StormEvent {
    enum class Kind : uint8_t {
        TreeCrack,  // a trunk giving way (or a root plate tearing)
        TreeLands,  // a tree hitting the ground
        PoleSnaps,
        PoleLands,
        WiresDown,  // a span of wires coming down
        Arc,        // live wires on the ground arcing (a blue flash, a crack)
        PowerOut,   // streets going dark
        PowerBack,
        Cleared,    // a crew (or time) cleared something
        Strike,     // lightning came down here (strength: peak current / 31 kA)
        TransformerBlows, // a pole-top transformer blowing: a blue-white flash, a bang, sparks
    };
    Kind kind = Kind::TreeCrack;
    glm::vec3 position{0.0f};
    float strength = 1.0f;    // TreeLands: the tree's height / 10; Arc: 0.5..1.5
    uint32_t id = 0;
};

// A wind a test, a flag or the dev menu adds on top of the weather's: a
// downburst at `centre`, strongest in the middle and fading out to `radius`.
struct ForcedGust {
    glm::vec2 centre{0.0f};
    float radius = 200.0f;
    float speed = 45.0f;        // m/s at the centre
    glm::vec2 dir{1.0f, 0.0f};  // the way it blows
    float seconds = 180.0f;     // left (a real downburst blows for minutes)
};

class StormDamage {
public:
    explicit StormDamage(std::shared_ptr<const World> world);
    ~StormDamage();

    // A transformer lightning blew: the streets it fed stay dark until a crew hangs a new one.
    struct BlownTransformer {
        uint64_t pole = 0;          // the pole's key
        glm::vec3 at{0.0f};         // the can, up on the pole
        glm::vec2 outMin{0.0f}, outMax{0.0f};
        float since = 0.0f, outOfSight = 0.0f;
    };

    // One step: `time` the sim clock (s), `focus` where damage is tested
    // round (the player), `viewer` the camera (things clear themselves only
    // out of its sight).
    void step(float dt, const WeatherSystem& weather, const glm::vec3& focus, const glm::vec3& viewer);

    // The wind (m/s, horizontal) a thing at `p` feels: the weather's and any forced gust.
    glm::vec2 windAt(const WeatherSystem& weather, const glm::vec3& p) const;

    const std::vector<Downed>& downed() const { return m_downed; }
    const std::vector<DownedSpan>& spans() const { return m_spans; }
    const std::vector<StormJob>& jobs() const { return m_jobs; }
    std::vector<StormEvent> takeEvents() { return std::exchange(m_events, {}); }
    // Tornadoes, their warnings and the sirens (SD2): stepped with the rest.
    TornadoSystem& tornadoes() { return *m_tornado; }
    const TornadoSystem& tornadoes() const { return *m_tornado; }
    std::vector<TornadoEvent> takeTornadoEvents() { return m_tornado->takeEvents(); }
    // The game clock (hours since day 1, a Monday): the warnings' times, the monthly siren test.
    double clockHours = 8.0;
    // Areas (world xz) whose chunks must be built again: something baked there fell or went back up.
    std::vector<std::pair<glm::vec2, glm::vec2>> takeRebuilds() { return std::exchange(m_rebuilds, {}); }
    // The streets with no power because of wires down (for PowerGrid::setLineOutages).
    std::vector<power::BlackoutZone> outages() const;
    // Bumped whenever outages() changes.
    uint32_t outageVersion() const { return m_outageVersion; }

    // Mess a flood leaves (SD4): standing water to pump out, manhole lids to put back.
    // The simulation reports them (it owns the water); crews clear them through
    // their jobs, or they clear themselves out of sight.
    struct Mess {
        enum class Kind : uint8_t { Floodwater, ManholeOpen };
        uint32_t id = 0;
        Kind kind = Kind::Floodwater;
        glm::vec3 at{0.0f};
        uint32_t key = 0;        // the manhole's own (ManholeOpen)
        float since = 0.0f, outOfSight = 0.0f;
        float lidBack = 0.0f;    // ManholeOpen: a sewer crew dragging the lid back over the hole (0 where it was thrown .. 1 home)
    };
    Mess* messById(uint32_t id);
    // Adds one (or finds the same one already there: a manhole by its key, water within 60 m). Its id.
    uint32_t reportMess(Mess::Kind kind, const glm::vec3& at, uint32_t key = 0);
    const std::vector<Mess>& messes() const { return m_messes; }
    // Messes cleared since the last call (the simulation drains the water, the view puts the lid back).
    std::vector<Mess> takeClearedMesses() { return std::exchange(m_clearedMesses, {}); }
    bool crewedJobFor(uint32_t messId) const;
    // Gone by itself (the water soaked away): cleared without a crew.
    void resolveMess(uint32_t messId);
    float pumpOutAfter = 1800.0f; // out of sight, nobody came: pumped out anyway (or soaked away)
    float manholeAfter = 1200.0f;

    // The city's crews: a job taken in hand, and finished.
    void setCrewed(uint32_t jobId, bool crewed);
    bool finishJob(uint32_t jobId);
    const StormJob* job(uint32_t jobId) const;
    // A crew's hands on what fell (city/StormCrews.cpp): how far a tree's been cut up (Downed::worked),
    // or a pole being stood back up by the line truck's winch (`angle` from upright, never past
    // where it lay). False if it's gone.
    Downed* downedById(uint32_t id);
    bool setWorked(uint32_t downedId, float worked);
    bool raisePole(uint32_t downedId, float angle);

    // Tests, flags, the dev menu.
    void addGust(const ForcedGust& g) { m_gusts.push_back(g); }
    const std::vector<ForcedGust>& gusts() const { return m_gusts; }
    // Knock down the nearest standing tree (any kind) / pole within `reach`
    // of `p`, falling along `dir` (zero: away from p). False if none.
    bool fellNearestTree(const glm::vec3& p, float reach, glm::vec2 dir = glm::vec2(0.0f));
    bool fellNearestPole(const glm::vec3& p, float reach, glm::vec2 dir = glm::vec2(0.0f));
    // Everything that fell lands now (screenshots, tests).
    void settle();
    // What a falling thing comes to rest on (a house, a car, a wall): the game
    // casts against its physics and returns the angle from upright it stops at
    // (or the lying angle if nothing is in the way). Asked once per fall.
    void checkRests(const std::function<float(const Downed&)>& restAngle);
    // Wild trees and stumps the woods should draw as stumps (cleared off the roads).
    struct Stump {
        DownKind kind = DownKind::WildTree;
        uint64_t key = 0;
        glm::vec3 base{0.0f};
        float radius = 0.2f, height = 0.6f;
    };
    const std::vector<Stump>& stumps() const { return m_stumps; }
    // Puts everything back up and forgets it (a new game, the checks).
    void clear();

    bool enabled = true;
    // How quickly things are put right when nobody comes for them (seconds
    // out of the player's sight): live wires made safe, a road tree cleared,
    // a line back up, any other tree cleared (wild trees off the roads stay).
    float makeSafeAfter = 240.0f;
    float roadClearAfter = 480.0f;
    float restringAfter = 900.0f;
    float yardClearAfter = 2400.0f;
    static constexpr float kCheckRadius = 420.0f; // m round the focus
    static constexpr float kOutOfSight = 90.0f;   // m from the viewer

    // The chance (0..1) a tree of median strength gives way over `seconds`
    // of wind `speed` m/s (the failure curve, for the checks and tuning).
    static float treeFailChance(float speed, float seconds, float soak = 0.0f);
    static float poleFailChance(float speed, float seconds);

    // Save lines: "sdown <kind> <key> <x> <y> <z> <dirx> <dirz> <pivot> <uprooted> <onRoad> <since>",
    // "sspan <id> <ax> <az> <live> <since>", "sstump <key>" (trees cleared: only the stump is left).
    void save(std::ostream& f) const;
    bool loadLine(const std::string& line);

    // Lightning (SD3): ground flashes near the focus find the tallest thing in reach
    // and do what lightning does to it. strikes() are the recent ones (for the
    // bolts, the flash, burning trees); takeNewStrikes() the ones since last asked
    // (the simulation sets roofs alight, knocks people down, kills car electrics).
    const std::vector<Strike>& strikes() const { return m_strikes; }
    float time() const { return m_time; } // the clock strikes are timed on (s)
    std::vector<Strike> takeNewStrikes() { return std::exchange(m_newStrikes, {}); }
    const std::vector<BlownTransformer>& transformers() const { return m_blown; }
    // Things the storm doesn't keep that could take a strike near p (people, cars):
    // the simulation fills it in.
    std::function<void(glm::vec3 p, float radius, std::vector<StrikeTarget>& out)> extraTargets;
    // A ground flash coming down at p now (the dev menu, flags, the checks); peakKA <= 0 rolls one.
    const Strike& strikeAt(const WeatherSystem& weather, glm::vec3 p, float peakKA = -1.0f);
    // Fires lightning starts in a tree burn this long (s) at most; a split tree comes down.
    static constexpr float kStrikeReach = 2500.0f; // m from the focus: further off, just seen and heard
    float transformerAfter = 1200.0f; // out of sight, nobody came: a new one hung anyway

    // Diagnostics.
    struct Stats {
        size_t blocksCached = 0, candidates = 0, checked = 0;
        float windMax = 0.0f; // strongest wind seen at a block last pass
    };
    const Stats& stats() const { return m_stats; }

private:
    struct Candidate {
        DownKind kind;
        uint64_t key;
        glm::vec3 base;
        float height, radius, strength; // strength: x the median failure speed
        uint64_t seed = 0;
        float size = 1.0f;
        trees::Species species = trees::Species::Spruce;
        uint8_t variant = 0;
        float scale = 1.0f, yaw = 0.0f;
        bool transformer = false;
        glm::vec3 along{1.0f, 0.0f, 0.0f};
        PoleSite site; // poles
        int bx = 0, bz = 0, spot = -1; // wild trees: their block and index in it (trees::markFelled)
    };
    struct BlockCache {
        int bx = 0, bz = 0;
        std::vector<Candidate> items;
        float checkedAt = -1.0f;
        float usedAt = 0.0f;
    };
    static uint64_t blockKey(int bx, int bz) { return (uint64_t(uint32_t(bx)) << 32) | uint32_t(bz); }
    BlockCache& block(int bx, int bz);
    void fill(BlockCache& b);
    void checkBlock(BlockCache& b, const WeatherSystem& weather);
    void fall(const Candidate& c, glm::vec2 dir, bool uprooted);
    void land(Downed& d);
    void downSpan(const PoleSite& s, const glm::vec3& ground);
    void downPoleSpans(const Downed& pole);
    bool findPole(uint64_t id, const glm::vec3& near, PoleSite& out);
    bool findCandidate(DownKind kind, uint64_t key, const glm::vec3& near, Candidate& out);
    void fallPole(const PoleSite& site, glm::vec2 dir);
    bool standing(DownKind kind, uint64_t key) const;
    bool standing(const Candidate& c) const;
    void spansHitBy(const Downed d);
    void makeJobs();
    void clearDowned(size_t i, bool leaveStump);
    void restoreSpan(size_t i);
    bool onRoad(glm::vec2 p) const;
    float unit();
    void rebuildAround(glm::vec3 p, float r);
    // A block first loaded after a tornado went through it: what its track would have brought down there is down.
    void applyTrack(BlockCache& b);
    Strike& strike(const WeatherSystem& weather, glm::vec3 p, float peakKA, bool near, uint32_t seed);
    void gatherTargets(glm::vec3 p, float radius, std::vector<StrikeTarget>& out, std::vector<Candidate>& cands);
    void blowTransformer(const Candidate& pole);

    std::shared_ptr<const World> m_world;
    std::unique_ptr<TornadoSystem> m_tornado;
    std::unordered_map<uint64_t, BlockCache> m_blocks;
    std::vector<uint64_t> m_queue; // blocks round the focus still to check this pass
    std::vector<Downed> m_downed;
    std::vector<DownedSpan> m_spans;
    std::vector<Stump> m_stumps;
    std::vector<StormJob> m_jobs;
    std::vector<StormEvent> m_events;
    std::vector<std::pair<glm::vec2, glm::vec2>> m_rebuilds;
    std::vector<ForcedGust> m_gusts;
    std::vector<Strike> m_strikes, m_newStrikes;
    std::vector<BlownTransformer> m_blown;
    std::vector<Mess> m_messes, m_clearedMesses;
    uint32_t m_nextMess = 1;
    void clearMess(size_t i);
    uint32_t m_nextStrike = 1;
    uint64_t m_rng = 0x5707D4A9E5ULL;
    uint32_t m_nextId = 1;
    uint32_t m_nextJob = 1;
    uint32_t m_outageVersion = 0;
    float m_time = 0.0f;
    bool m_loading = false;
    Stats m_stats;
};

} // namespace sandbox::weather
