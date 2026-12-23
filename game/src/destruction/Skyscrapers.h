#pragma once
// Whole skyscrapers coming down (destruction S1-S2).
//
// Every city tower that isn't one of the small breakable walk-ups can come
// down now, from a corner torn off to the whole thing pancaking into a pile
// of rubble a fifth of its height. Thousands of chunks for every tower would
// sink any frame, so a tower is simulated the way engineers check one:
//
//   * a coarse structure graph: the tower cut into storeys and, across its
//     plan, a grid of bays ~8 m square (a "cell" is one bay of one storey).
//     Each cell's columns carry the weight of the cells over it, and were
//     built for a little over twice that (more in the core); that is the
//     root proxy's whole cost until something hits it, and the city keeps
//     drawing its own baked mesh till then;
//   * damage: a charge takes columns like it takes El columns (contact
//     kg against what the column needs, falling off with the cube of
//     charge-scaled distance; heavier columns lower down need more), a fire
//     burning long on a floor softens that floor's columns (Plasco, WTC 7),
//     and small hits add up (internal strain);
//   * the alternate-path check (US DoD UFC 4-023-03): when a column goes,
//     its load jumps onto its neighbours, doubled for the shock of it; any
//     that can't carry it go too. A single interior column is bridged by
//     the floors around it; at the edge, a corner, or more than one, the
//     bays over the gap come down (Ronan Point, Murrah);
//   * the fall itself is a crush front, not a pile of bodies (Bazant's
//     crush-down / crush-up): the block over the failure drops a storey,
//     hits the storey below with far more than it can take (a floor holds
//     ~6 falling storeys, not ~11 standing ones), crushes it to a fifth of
//     its height, carries it along, and keeps going at about 0.7 g; at the
//     ground it crushes itself. A block that lost one side first leans
//     over toward it as it goes (WTC 2's top tipped ~20 degrees). A tall
//     tower's concrete core can stand a while after the floors go round
//     it, then topple (the WTC "spires", 15-25 s);
//   * what you see: the city's own building cut into its cells, the cells
//     still standing drawn per storey with the cut faces open (floor slabs,
//     dark rooms), each falling block moving as one, chunks thrown out at
//     the crush front as real Jolt bodies near the camera (a budget for
//     all towers together, frozen solid once they settle: a pile never
//     sleeps on its own), dust rolling out, and rubble piling where it fell,
//     spilling out into the street.
//
// Saved: which cells are gone and the rubble. Construction clears and
// rebuilds the lot (SiteKind::Rebuild) like any other ruin.

#include "destruction/DestructionSystem.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <atomic>
#include <future>
#include <iosfwd>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sandbox {
class World;
class PedestrianSystem;
} // namespace sandbox

namespace sandbox::destruction {

// One storey of one bay of the city's own building mesh, cut out of it
// (positions relative to the tower's origin, the middle of its lot at street level).
struct TowerSlice {
    std::vector<redline::Vertex> vertices;
    std::vector<uint32_t> indices;
};

// The building cut into its cells (built on a worker when a tower wakes).
struct TowerMesh {
    std::vector<TowerSlice> cells; // by cell index
};

enum class TowerCell : uint8_t {
    None = 0,  // outside the building (a setback, above the roof)
    Standing,  // carrying its load
    Falling,   // part of a falling block
    Gone,      // crushed into the rubble
};

// A block coming down: the cells over a failure, moving as one.
struct TowerBlock {
    std::vector<int> cells;       // the block's cells (crush-up takes them off the bottom)
    int lowest = 0;               // its lowest storey now
    int front = 0;                // the next storey under it to crush (-1: at the ground, crushing itself)
    float drop = 0.0f;            // how far it has come down (m)
    float speed = 0.0f;           // m/s, downward
    float mass = 0.0f;            // kg, with the rubble it carries
    float carried = 0.0f;         // rubble riding under it (m)
    float delay = 0.0f;           // seconds of groaning before it lets go
    glm::vec3 pivot{0.0f};        // lean: about this line (tower frame, at the failure)
    glm::vec3 axis{1, 0, 0};
    float lean = 0.0f, leanMax = 0.0f; // radians
    bool partial = false;         // a corner or a slot, not the whole tower
    bool done = false;
    uint32_t version = 1;         // bumps when its cells change
    JPH::BodyID body;             // kinematic, for what it lands on
    // Where it is: tower frame to world is origin + (rotation * (local - pivot) + pivot) - drop.
    glm::quat rotation{1, 0, 0, 0};
};

// The concrete core left standing after the floors went: falls a while later.
struct TowerSpire {
    std::vector<int> cells;
    float wait = 0.0f;            // seconds until it goes
    float angle = 0.0f, rate = 0.0f;
    glm::vec3 axis{1, 0, 0};      // it topples about this, at its foot
    glm::vec3 foot{0.0f};         // tower frame
    bool falling = false, down = false;
    uint32_t version = 1;
};

// A chunk thrown off the crush front.
struct TowerChunk {
    glm::vec3 half{0.5f};
    glm::vec3 position{0.0f};
    glm::quat rotation{1, 0, 0, 0};
    glm::vec3 colour{0.6f};
    JPH::BodyID body;             // invalid once frozen
    float still = 0.0f, age = 0.0f;
};

struct Skyscraper {
    uint64_t seed = 0;            // the lot's
    int bx = 0, bz = 0, lot = 0;
    glm::vec3 origin{0.0f};       // middle of the lot at street level
    glm::vec2 lo{0.0f}, hi{0.0f}; // the lot (world)
    int floors = 0, gx = 2, gz = 2;
    bool glass = false;
    enum class Phase : uint8_t { Damaged, Waking, Live, Down } phase = Phase::Damaged;
    std::vector<TowerCell> cell;  // (k * gz + j) * gx + i
    std::vector<float> damage;    // 0..1 of each cell's columns gone (blasts, hits)
    std::vector<float> fire;      // 0..1 of its strength lost to fire
    std::vector<float> extra;     // load thrown onto it by neighbours that failed (N)
    std::vector<float> pile;      // rubble height per bay column (gx * gz), m
    float spill = 0.0f;           // rubble spilled into the street round it (m, at the walls)
    std::vector<TowerBlock> blocks;
    std::vector<TowerSpire> spires;
    std::vector<TowerChunk> chunks;
    std::vector<JPH::BodyID> standing; // static boxes for the cells still standing
    std::vector<JPH::BodyID> rubble;   // static boxes for the piles
    std::shared_ptr<TowerMesh> mesh;
    std::shared_ptr<std::future<std::shared_ptr<TowerMesh>>> building; // while waking
    std::vector<uint32_t> storeyVersion; // bumps when what stands on that storey changes
    uint32_t rubbleVersion = 1;
    std::vector<int16_t> owner;   // which block a Falling cell rides in (-1: none), -2 - spire
    int failStorey = -1;          // the storey whose columns just went (waiting for the mesh)
    std::vector<int> failCells;
    bool loaded = false;          // from a save: a ruin, nothing to start
    float t = 0.0f;               // seconds since it woke
    float groan = 0.0f;
    bool everFell = false;
    bool standingDirty = false;   // storeys crushed this step: rebuild the standing collision once
    int crushedStoreys = 0;

    int cells() const { return floors * gx * gz; }
    int index(int i, int j, int k) const { return (k * gz + j) * gx + i; }
    float cellW() const { return (hi.x - lo.x) / float(gx); }
    float cellD() const { return (hi.y - lo.y) / float(gz); }
    // Storey k's floor above street level, and its height.
    static float storeyY(int k);
    static float storeyH(int k);
    // A cell's box in the tower frame (x, z about the lot's middle; y from the street).
    void cellBox(int c, glm::vec3& lo, glm::vec3& hi) const;
    glm::vec3 cellCentre(int c) const;
    bool core(int i, int j) const { return i > 0 && j > 0 && i < gx - 1 && j < gz - 1; }
    float cellMass(int c) const;
    float height() const { return storeyY(floors); }
};

class SkyscraperSystem {
public:
    SkyscraperSystem(redline::physics::PhysicsWorld& physics, std::shared_ptr<const World> world);
    ~SkyscraperSystem();

    // A charge of `tntKg` (TNT equivalent) at `centre`: columns in reach take it.
    // Returns how many towers started coming down.
    int blast(const glm::vec3& centre, float tntKg, bool highExplosive);
    // Something hit a tower's columns at `point` (a truck, a bullet): energy in J.
    void hit(const glm::vec3& point, float joules);
    // A fire has been burning on storey `floor` of the tower on lot `lotSeed`, at
    // `at`, with this share (0..1+) of what the frame is rated for.
    void fireExposure(uint64_t lotSeed, int bx, int bz, const glm::vec3& at, int floor, float share);
    // Dev / tests / --skyscraper: bring the tower nearest `at` down. how:
    // "whole" (the columns of one storey all go), "corner", "side" (one face:
    // it leans as it goes), "slot" (one bay column, Murrah). `storey` < 0: a
    // third of the way up for "whole", the ground floor otherwise. Its name, or empty.
    std::string bringDownNearest(const glm::vec3& at, float reach, const std::string& how, int storey = -1, int minFloors = 10);

    void step(float dt, PedestrianSystem* people, const glm::vec3& playerPos, float& playerDamage, glm::vec3& playerPush);
    std::vector<DestructionEvent> takeEvents() { return std::exchange(m_events, {}); }
    std::vector<redline::ChunkCoord> takeChunkRebuilds() { return std::exchange(m_rebuilds, {}); }
    std::vector<std::pair<glm::vec3, std::string>> takeMessages() { return std::exchange(m_messages, {}); }

    const std::vector<std::unique_ptr<Skyscraper>>& towers() const { return m_towers; }
    const Skyscraper* tower(uint64_t seed) const;
    // Is anything still moving?
    bool busy() const;
    int activeChunks() const { return m_activeChunks; }

    // Construction: the rubble hauled away (Cleared), then the tower back up (Finishing).
    void clearRuin(uint64_t seed);
    void restore(uint64_t seed);

    // "skyscraper <seed> <bx> <bz> <lot> <hex gone-cells> <spill> <pile...>"
    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);
    void clear();

    // Tests and the dev menu: wait for a waking tower's mesh instead of carrying on.
    bool synchronous = false;

    // Most thrown chunks moving at once, every tower together (the physics
    // budget: ~0.4 ms per 100 in a heap on a cloud CPU, they never sleep on their own).
    static constexpr int kMaxActiveChunks = 420;
    static constexpr float kCellKgPerM2 = 1000.0f;  // a floor of a tower, everything on it (dead + live)
    static constexpr float kColumnReserve = 2.2f;   // columns are built for this many times their load
    static constexpr float kCoreReserve = 3.2f;     // the core's walls, more
    static constexpr float kDynamic = 2.0f;         // a column's load landing on its neighbours, doubled (UFC 4-023-03)
    // How much of a failed bay's load the floors hand to the columns round it
    // before they tear free: the rest goes down with the bay (partial collapse,
    // the common real outcome: Ronan Point, Murrah, Surfside's first stage).
    static constexpr float kHandedOn = 0.35f;
    static constexpr float kCrushResist = 0.14f;    // a storey's columns crushing resist this share of their capacity (buckled)
    static constexpr float kRubbleShare = 0.2f;     // a crushed storey packs down to a fifth of its height

private:
    Skyscraper* find(uint64_t seed);
    Skyscraper& touch(int bx, int bz, int lot);
    float loadOn(const Skyscraper& s, int c) const;   // N
    float capacity(const Skyscraper& s, int c) const; // N, what it can take now
    bool settleLoads(Skyscraper& s);                  // the cascade: true if something has to come down
    void wake(Skyscraper& s);
    void goLive(Skyscraper& s);
    void startFalls(Skyscraper& s);
    void stepBlock(Skyscraper& s, TowerBlock& b, float dt);
    void crushStorey(Skyscraper& s, TowerBlock& b, int k);
    void crushOwn(Skyscraper& s, TowerBlock& b);
    void stepSpire(Skyscraper& s, TowerSpire& sp, float dt);
    void stepChunks(Skyscraper& s, float dt);
    void throwChunks(Skyscraper& s, int c, const glm::vec3& push, int count);
    void rebuildStanding(Skyscraper& s);
    void rebuildRubble(Skyscraper& s);
    void blockBody(Skyscraper& s, TowerBlock& b);
    void finish(Skyscraper& s);
    std::vector<redline::ChunkCoord> chunksOf(const Skyscraper& s) const;
    void rebuildChunks(const Skyscraper& s);

    redline::physics::PhysicsWorld& m_physics;
    std::shared_ptr<const World> m_world;
    std::vector<std::unique_ptr<Skyscraper>> m_towers;
    std::vector<DestructionEvent> m_events;
    std::vector<redline::ChunkCoord> m_rebuilds;
    std::vector<std::pair<glm::vec3, std::string>> m_messages;
    int m_activeChunks = 0;
    uint64_t m_seed = 0x5C1A5C2Aull;
};

// Where a block / spire is: the transform from the tower frame to the world.
glm::mat4 blockTransform(const Skyscraper& s, const TowerBlock& b);
glm::mat4 spireTransform(const Skyscraper& s, const TowerSpire& sp);

// Cuts the city's building on a lot into the tower's cells (on a worker).
std::shared_ptr<TowerMesh> cutTower(const World& world, int bx, int bz, int lot, glm::vec3 origin, glm::vec2 lo, glm::vec2 hi, int floors,
                                    int gx, int gz);

// Draws the towers that have woken: what stands (per storey), what falls, the chunks, the rubble.
class SkyscraperView {
public:
    SkyscraperView();
    ~SkyscraperView();
    void draw(const SkyscraperSystem& system, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);
    void clear();
    size_t meshCount() const;
    // The geometry of what stands on storey k (cells + open faces), tower frame (tests).
    static redline::MeshData standingMesh(const Skyscraper& s, int k);
    static redline::MeshData rubbleMesh(const Skyscraper& s);

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

} // namespace sandbox::destruction
