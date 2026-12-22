#pragma once
// Buildings that blow apart and fall down (research doc milestones M0-M2).
//
// A building stands as part of the baked city until something hits it hard
// (a blast, a car at speed). Then it is "woken": its lot is struck from the
// city's chunks (rebuilt in the background, so it disappears from the baked
// mesh and the baked collision) and it is replaced by a Structure: the same
// building as pre-fractured chunks held together by bonds. While the chunk
// rebuild runs, the building creaks (the blast's dust hides the swap).
//
// What's standing is one static Jolt body (a compound of every attached
// chunk's convex hull, rebuilt when the building changes). What falls is a
// dynamic body: a whole island of chunks that leans and drops as one piece,
// then shatters into its chunks when it hits the ground; a chunk blown out
// by a blast flies on its own. Small bits become dust, not bodies.
//
// The research doc's budgets are kept here:
//   * at most kMaxPieces dynamic bodies at once (Remedy's Control used 200);
//     past that the oldest piece is frozen where it lies;
//   * pieces settle (go to sleep, slow to a crawl, or 25 s pass) into the
//     building's rubble: one static compound, drawn as one mesh;
//   * a woken building is saved as a few hex digits (which chunks still
//     stand); the ruin is rebuilt from them when the game loads.
//
// Pure simulation: DestructionView draws it, WorldAudio plays it.

#include "World.h"
#include "destruction/BuildingFire.h"
#include "destruction/GlassSystem.h"
#include "destruction/BlastMarks.h"
#include "destruction/Craters.h"
#include "destruction/Facades.h"
#include "destruction/TowerFire.h"
#include "destruction/Structure.h"

#include <redline/WorldStreamer.h> // ChunkCoord
#include <redline/physics/PhysicsWorld.h>

#include <glm/gtc/quaternion.hpp>
#include <functional>
#include <iosfwd>
#include <memory>
#include <string>
#include <map>
#include <vector>

namespace sandbox {
class PedestrianSystem;
}

namespace sandbox::destruction {

// Something to see or hear.
struct DestructionEvent {
    enum class Kind : uint8_t {
        Wake,    // a building was hit hard enough to come apart
        Creak,   // a bond started to fail (groan, trickle of dust)
        Snap,    // a bond gave way (crack)
        Smash,   // a chunk blown or knocked out
        Land,    // a falling piece hit the ground (thud by mass, dust)
        Collapse, // most of a building came down
        // Fire (BuildingFire):
        FireStart,  // a room caught (smoke)
        SmokeAlarm, // its smoke alarm goes off
        Flashover,  // a room went up: the whole room alight
        GlassOut,   // windows failed in the heat
        FireOut,    // a room's fire is out
        Splash,     // a water tower's tank burst on the ground (size: litres / 1000)
        GlassBreak, // windows blown out on one building (size: panes)
        // Bridges and the El (Spans.h):
        SteelGroan, // a span's steel straining (a long low groan)
        SteelSnap,  // rivets and a girder letting go
        SteelLand,  // a steel span or column hitting the street (size: kg)
        // Skyscrapers (Skyscrapers.h):
        DustJet,    // a storey crushed: pulverised concrete jets out of its faces (size: half its width, m)
        DustSurge   // the fall reaching the ground: the cloud that rolls down the streets (size: the tower's height, m)
    };
    Kind kind = Kind::Snap;
    glm::vec3 position{0.0f};
    float size = 1.0f;  // kg for Land/Smash, metres for Collapse
    StructMat mat = StructMat::Brick;
};

// A falling piece (a dynamic body): one chunk or a whole island of them.
struct Piece {
    int structure = 0;
    std::vector<int> chunks;
    std::vector<glm::vec3> offsets; // each chunk's centroid from the body's origin, in the body's frame
    JPH::BodyID body;
    glm::vec3 previous{0.0f}, current{0.0f};
    glm::quat previousRot{1, 0, 0, 0}, currentRot{1, 0, 0, 0};
    float mass = 0.0f, radius = 0.0f;
    float age = 0.0f, still = 0.0f;
    float lastSpeed = 0.0f;
    float hurtCooldown = 0.0f;
};

// A chunk that came to rest (part of the rubble).
struct Settled {
    int chunk = 0;
    glm::vec3 position{0.0f}; // centroid
    glm::quat rotation{1, 0, 0, 0};
};

struct LiveStructure {
    std::unique_ptr<Structure> structure;
    int bx = 0, bz = 0, lot = 0;      // where it stands (for saves)
    bool live = false;                // its baked collision is gone: bodies may move
    float pendingFor = 0.0f;          // seconds waiting for that
    JPH::BodyID standing;             // static compound of the attached chunks
    JPH::BodyID rubbleBody;           // static compound of the settled ones
    std::vector<JPH::Ref<JPH::Shape>> hulls; // per chunk, around its centroid
    std::vector<Settled> rubble;
    bool standingDirty = true, rubbleDirty = false;
    float rubbleTimer = 0.0f;
    uint32_t version = 1;             // bumps when what's standing or settled changes (redraw)
    bool collapsedReported = false;
    std::unique_ptr<BuildingFire> fire; // set once it has been on fire
    float charTimer = 0.0f;             // redraws as it blackens
};

// A building on fire, for the fire department (EmergencyServices) and the view.
struct FireSite {
    uint64_t id = 0;            // the building (its lot's seed)
    glm::vec3 centre{0.0f};     // middle of its footprint, at the ground
    glm::vec3 hottest{0.0f};    // the worst room (where hoses aim)
    glm::vec2 halfSize{5.0f};   // footprint half extents
    int alarm = 0;              // BuildingFire::alarm
    bool burning = false;
    bool house = true;
    int floors = 1;
    int roomsInvolved = 0;
    float heat = 0.0f;          // MW
    float since = 0.0f;         // seconds since it caught
};

struct DestructionStats {
    size_t structures = 0;
    size_t chunksStanding = 0;
    size_t pieces = 0;        // dynamic bodies now
    size_t piecesPeak = 0;
    size_t rubble = 0;
    size_t bodiesAddedThisStep = 0;
    size_t frozenForBudget = 0; // pieces settled early to keep under the cap
    float stepMs = 0.0f;
};

class DestructionSystem {
public:
    static constexpr size_t kMaxPieces = 200;
    static constexpr size_t kMaxStructures = 16;
    static constexpr float kSmallChunk = 0.02f; // m³: below this a smashed chunk is just dust

    DestructionSystem(redline::physics::PhysicsWorld& physics, std::shared_ptr<const World> world);
    ~DestructionSystem();

    // Tells the system whether the baked collision under a footprint is gone
    // yet (the chunk rebuild finished, or the chunk isn't loaded at all).
    std::function<bool(glm::vec2 lo, glm::vec2 hi)> collisionClear;

    // Damage from the rest of the game.
    void blast(const glm::vec3& centre, float radius, float strength, bool highExplosive = false);
    // Overpressure (kPa) at a building's walls that wakes it to break: about
    // where a wood-frame wall section gives (destruction/Blast.h).
    static constexpr float kWakeKpa = 60.0f;
    // ...and close enough to set it alight (a fireball reaches ~this far).
    static constexpr float kIgniteKpa = 200.0f;
    // The share of a fuel explosion's charge its far field (the windows) feels.
    static constexpr float kDeflagrationGlass = 0.08f;
    void carImpact(const glm::vec3& point, float speed, float mass, const glm::vec3& direction);
    // A bullet: chips at whatever it hits (only on buildings already awake).
    // A round landing at `point`: holes the glass it went through, knocks at a
    // standing breakable's chunk, and a long burst into one spot of a house
    // (about 20 rifle rounds within a metre and a half, inside 20 s) wakes it
    // so the wall can come apart. `from` is the muzzle.
    void bulletHit(const glm::vec3& point, const glm::vec3& direction, float damage, const glm::vec3& from = glm::vec3(0.0f));
    static constexpr float kBurstWakeDamage = 560.0f;
    // Storm hook (the weather thread's StormDamage calls it along a tornado's
    // track, a few times a second): wind of `windSpeed` m/s over a circle of
    // `radius` round `centre`, turning counter-clockwise about it (a
    // tornado's) plus `translation` (the storm's own motion). By EF scale:
    // under EF1 (38 m/s) only glass goes; EF1 lifts roof sheathing; EF2 (49)
    // takes roofs off; EF3 (60) brings walls down; EF4 (74) and up level the
    // house. Wrecks become construction sites by themselves. Each house is hit
    // at most once every 2 s. Returns houses woken this call.
    int windDamage(const glm::vec3& centre, float radius, float windSpeed, const glm::vec3& translation = glm::vec3(0.0f));
    // Boxes the static world no longer has (street furniture knocked off its
    // base, see PropKnocks) though the chunk's collision may still be being
    // rebuilt: nothing touches the static world inside them. Set between steps.
    std::vector<std::pair<glm::vec3, glm::vec3>> ghostBoxes;
    // Another filter asked first (bridges and the El falling: Spans.h). false refuses the contact.
    std::function<bool(const JPH::Body& a, const JPH::Body& b, const glm::vec3& point)> extraContact;
    // Dev menu / tests: wake the breakable building nearest `point` (within
    // `reach` m of its footprint) and knock out its ground floor's walls on
    // the side facing `point` (fraction 0..1 of them). Index or -1.
    int demolishNear(const glm::vec3& point, float reach, float fraction = 1.0f);
    // Wakes the breakable building whose footprint is within `reach` of `point`. Index or -1.
    int wakeNear(const glm::vec3& point, float reach);
    // Wakes the breakable buildings a charge (kg TNT equivalent) at centre
    // loads past what their walls stand (overpressure at the building's own
    // footprint, not its yard), nearest first, at most maxWakes. Returns how
    // many it woke.
    int wakeByBlast(const glm::vec3& centre, float tntKg, int maxWakes = 4);
    // The blast itself, by charge: wakes, damages, starts fires.
    // glassKg: the charge the windows feel (a fuel deflagration reaches far fewer than its close-in damage suggests; < 0 = tntKg).
    void blastCharge(const glm::vec3& centre, float tntKg, float glassKg = -1.0f);

    // Fire: sets the breakable building nearest `point` (within `reach`) alight
    // in the room nearest `point`. accelerant: petrol / a blast / a car fire
    // (it goes up fast). Index of the building or -1. With no breakable building
    // there, a framed one (offices, towers, flats over shops) catches instead:
    // kTowerFire + its index in towerFires().
    int igniteNear(const glm::vec3& point, float reach, bool accelerant);
    // A framed building near `point` (within `reach`) catches on storey
    // `floor`, in the zone nearest `point` (screenshots, missions). Index in
    // towerFires() or -1.
    int igniteTower(const glm::vec3& point, float reach, int floor, bool accelerant);
    std::vector<FireSite> fireSites() const;
    // A firefighter's hose on the building `id`, reaching `point`, for `dt` s.
    void hose(uint64_t id, const glm::vec3& point, float dt);
    // Every fire's time to flashover and spread (1 = real; tests speed it up).
    float fireTimeScale = 1.0f;

    void step(float dt, PedestrianSystem* people, const glm::vec3& playerPos, float& playerDamage, glm::vec3& playerPush);
    std::vector<DestructionEvent> takeEvents();
    // Windows on every building (blasts break them; the city boards and re-glazes them).
    GlassSystem& glass() { return *m_glass; }
    const GlassSystem& glass() const { return *m_glass; }
    // Soot, spalling, fragment pocks and cracks on walls and streets round blasts.
    const BlastMarks& marks() const { return m_marks; }
    // Craters a high-explosive charge on the ground blows (Craters.h).
    CraterSystem& craters() { return *m_craters; }
    const CraterSystem& craters() const { return *m_craters; }
    // Framed buildings on fire (TowerFire.h), zone by zone.
    const std::vector<TowerFire>& towerFires() const { return m_towerFires; }
    std::vector<TowerFire>& towerFires() { return m_towerFires; }
    // igniteNear's answer for a framed building: this plus its index in towerFires().
    static constexpr int kTowerFire = 1 << 20;
    FacadeDamage& facades() { return *m_facades; }
    const FacadeDamage& facades() const { return *m_facades; }
    // Events from elsewhere (hero collapses: HeroSystem) for the same dust and sounds.
    void addEvents(const std::vector<DestructionEvent>& events) { m_events.insert(m_events.end(), events.begin(), events.end()); }
    // Chunks of the city whose meshes and collision must be rebuilt (a building left them).
    std::vector<redline::ChunkCoord> takeChunkRebuilds();

    const std::vector<LiveStructure>& structures() const { return m_live; }
    const std::vector<Piece>& pieces() const { return m_pieces; }
    DestructionStats stats() const { return m_stats; }
    // Is this body part of a breakable building (standing, falling or rubble)?
    bool owns(JPH::BodyID body) const;

    // Drops everything (new world, stress-test reset). Ruins stay ruins
    // unless `rebuild`: then every building stands again.
    void clear(bool rebuild);

    // Construction (construction/): what's left of each woken building once
    // it has stopped falling and burning.
    struct Ruin {
        uint64_t id = 0;            // the lot's seed
        glm::vec2 lo{0.0f}, hi{0.0f};
        float baseY = 0.0f, topY = 0.0f;
        int floors = 1;
        bool house = true;
        float standing = 1.0f;      // fraction of it still up
        float charred = 0.0f;       // fraction of what's up that's burnt
        bool quiet = false;         // nothing falling, not burning
        bool damaged = false;       // anything to repair at all
    };
    std::vector<Ruin> ruins() const;
    // The site's been cleared: the ruin and its rubble go. With `restore` the
    // city's baked building comes back too (the rebuild is finished).
    void removeRuin(uint64_t id, bool restore);

    // Save lines: "ruin <bx> <bz> <lot> <hex>", then for a burnt one
    // "burn <bx> <bz> <lot> <rooms>" (BuildingFire::save).
    void save(std::ostream& f) const;
    bool loadLine(const std::string& line);

private:
    int wake(int bx, int bz, int lotIndex, const Lot& lot);
    void goLive(LiveStructure& s);
    void handleEvents(int index);
    void spawnPiece(int structure, const std::vector<int>& chunks, const glm::vec3& velocity, bool single);
    void settlePiece(size_t index);
    void shatter(size_t index);
    void rebuildStanding(LiveStructure& s);
    void rebuildRubble(LiveStructure& s);
    void heapRubble(LiveStructure& s); // a loaded ruin: what fell lies in a heap
    void removeBody(JPH::BodyID& id);
    void requestRebuild(const LiveStructure& s);
    void blowCrater(const glm::vec3& centre, float tntKg);

    redline::physics::PhysicsWorld& m_physics;
    std::shared_ptr<const World> m_world;
    std::unique_ptr<GlassSystem> m_glass;
    BlastMarks m_marks;
    std::unique_ptr<CraterSystem> m_craters;
    std::unique_ptr<FacadeDamage> m_facades;
    std::vector<TowerFire> m_towerFires;
    std::vector<float> m_towerSince; // seconds each has burnt
    // The framed building nearest `point` within `reach` (its tower fire, made if need be), or -1.
    int towerFireNear(const glm::vec3& point, float reach);
    void stepTowerFires(float dt);
    std::vector<LiveStructure> m_live;
    // Where sustained gunfire has been pouring into one bit of a standing
    // house (no structure awake yet): enough of it in one spot wakes it.
    struct BulletSpot {
        glm::vec3 point{0.0f};
        float damage = 0.0f;
        float age = 0.0f;
    };
    std::vector<BulletSpot> m_bulletSpots;
    std::map<uint64_t, float> m_windHit; // lot seed -> m_windClock when the wind last worked on it
    float m_windClock = 0.0f;
    std::vector<Piece> m_pieces;
    std::vector<DestructionEvent> m_events;
    std::vector<redline::ChunkCoord> m_rebuilds;
    float m_logTimer = 0.0f;
    std::vector<float> m_fireSince; // per live structure: seconds since it caught
    // For PhysicsWorld::allowContact: which bodies are falling debris (by
    // body index), and each woken building's footprint (lo.x, lo.z, hi.x,
    // hi.z) with its ground height and its own static bodies.
    struct Zone {
        glm::vec4 rect;
        float baseY;
        JPH::BodyID standing, rubble;
    };
    std::vector<uint8_t> m_isDebris;
    std::vector<Zone> m_zones;
    void markDebris(JPH::BodyID id, bool debris);
    void refreshZones();
    bool allowContact(const JPH::Body& a, const JPH::Body& b, const glm::vec3& point) const;
    DestructionStats m_stats;
};

} // namespace sandbox::destruction
