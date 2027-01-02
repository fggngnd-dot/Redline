#pragma once
// The countryside's trees, drawn as copies of a small library of prepared
// trees instead of being baked one by one into the map's chunks.
//
// TreeLibrary builds, once, kVariants trees of each kind at three levels of
// detail: 0 the full tree (bark trunk, limbs, a few hundred leaf cards), 1 a
// light one (a few big cards), 2 the distant shape (the same one the far
// chunks use). Every tree in the woods is one of these, turned and scaled
// (TreeSpot), so a forest costs a few hundred thousand triangles of shared
// meshes instead of millions of one-off ones, and the renderer draws each
// prepared tree's copies together (instancing).
//
// TreeField covers the ground the near and middle chunk levels cover (out to
// about 450 m): blocks close to the camera draw each tree as its own copy,
// picking its level of detail by distance with a dithered cross-fade between
// levels; blocks further off draw all their trees as one merged mesh of
// distant shapes. Where the chunks hand over to their far level the trees
// fade out with them (WorldStreamer::shareAtOrFiner), and the far chunks'
// own distant trees take over.

#include "trees/TreeSpots.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <redline/WorldStreamer.h>
#include <redline/physics/PhysicsWorld.h>

namespace sandbox::trees {

constexpr int kTreeLods = 3;

// Distances (metres, along the ground) where a tree changes level, and the
// band before each over which the two levels cross-fade.
constexpr float kLod1From = 90.0f;
constexpr float kLod2From = 160.0f;
constexpr float kLodBand = 10.0f;
// Blocks whose nearest point is further than this draw their trees merged
// (every tree there is at level 2 by then).
constexpr float kMergedFrom = 170.0f;
// A card under 3 GB (the game sets it; the GTX 1050 laptop's forest: 2,591 draws, shadows 51 ms): levels change
// this many times sooner (1.6: level 1 from 56 m, level 2 from 100 m), with no cross-fades (each fade is two
// draws), and every shadow cascade draws the distant shape.
inline float treeLodScale = 1.0f;
inline bool leanTrees = false;

// The level of detail for a tree `distance` metres away, and the fade toward
// the next level: fade 0 = only `lod`; fade t in (0, 1) = `lod` drawn with
// MeshInstance::fade -t and lod + 1 with +t.
struct LodPick {
    int lod = 0;
    float fade = 0.0f;
};
LodPick pickLod(float distance);

// The library's tree geometry (CPU side): species x variant x level, in a
// season. Needs the game's surfaces (texture sets) registered. Level 2 of a
// broadleaf is its level 1 (already a distant shape).
redline::MeshData buildTree(Species species, int variant, int lod, Season season = Season::Summer);

class TreeLibrary {
public:
    void build(Season season); // makes every mesh (needs the renderer)
    bool built() const { return m_built; }
    Season season() const { return m_season; }
    const redline::Mesh* mesh(Species species, int variant, int lod) const
    {
        return m_meshes[size_t(int(species) * kVariants + variant)][size_t(lod)].get();
    }
    const redline::MeshData& farShape(Species species, int variant) const
    {
        return m_far[size_t(int(species) * kVariants + variant)];
    }
    size_t triangles(int lod) const; // over every species and variant
    void clear();

private:
    std::array<std::array<std::shared_ptr<redline::Mesh>, kTreeLods>, kSpecies * kVariants> m_meshes;
    std::array<redline::MeshData, kSpecies * kVariants> m_far;
    Season m_season = Season::Summer;
    bool m_built = false;
};

// Something moving through the woods that can knock into trees: the player,
// a car, an animal. Speeds over about a metre a second shake what they hit.
struct Bumper {
    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    float radius = 0.4f; // metres, around its centre
};

// The wind a tree or a patch of grass at `p` feels: the weather's local wind
// (storm gusts, gust fronts) or, with a forced wind, that. xz = m/s, y = how
// deep in a gust front (0..1).
glm::vec3 localWindAt(const glm::vec3& p, float time, const glm::vec3* forced);

// A tree that was knocked shakes like a spring and settles in a few seconds:
// the extra "wind" (m/s, xz) it bends by `seconds` after a knock of
// `strength` (the knocker's speed, m/s) pushing along `dir`.
glm::vec2 shakeWind(glm::vec2 dir, float strength, float seconds);

// Snow on the boughs (T8). A conifer crown catches falling snow until it is
// full (Hedstrom & Pomeroy 1998: the more it holds, the less of the next
// snowfall sticks; capacity is largest for sticky snow near 0 C) and sheds it
// slowly in still cold air (about half a day), fast in wind and faster still
// once it thaws. Amounts are mm of water held per m2 of crown.
struct BoughWeather {
    float snowRate = 0.0f;     // mm/h of snow (as water)
    float temperature = 20.0f; // C
    float wind = 0.0f;         // m/s
};
float boughSnowCapacity(float temperature);                   // mm the crown can hold
float boughSnowStep(float held, const BoughWeather& w, float dt); // mm held `dt` s later
// What a crown holds when the woods come into view (no history yet): a guess
// from the snow lying on the ground, how fresh it is and the temperature.
float boughSnowGuess(float groundDepth, float fresh, float temperature);
// mm held -> 0..1, how laden the boughs look (and sag).
inline float boughSnowLoad(float held) { return std::clamp(held / 6.0f, 0.0f, 1.0f); }
// The instance params.z of a tree: the gust front (0..1) in the fraction and
// the bough snow (0..1) in hundredths above it; flag 4096 says it's packed so.
inline float packGustSnow(float gust, float load)
{
    return std::clamp(gust, 0.0f, 0.99f) + std::floor(std::clamp(load, 0.0f, 1.0f) * 100.0f + 0.5f);
}

class TreeField {
public:
    // Works out the trees of blocks near `view` (up to `budget` new blocks a
    // frame, nearest first; merged meshes too) and forgets blocks left far behind.
    void update(const World& world, const redline::WorldStreamer& streamer, const glm::vec3& view, int budget);
    // Trees touched by anything moving start to shake (call once a frame).
    void bump(const World& world, const std::vector<Bumper>& movers, float time);
    // Adds this frame's trees, each bending in the wind where it stands
    // (`forcedWind`: the same wind everywhere instead, e.g. --wind).
    void draw(const World& world, const redline::WorldStreamer& streamer, const glm::vec3& view,
              std::vector<redline::MeshInstance>& instances, float time = 0.0f,
              const glm::vec3* forcedWind = nullptr) const;
    void clear(); // a new world: forgets the woods and any fallen trees

    // Felled trees (T8). A tree brought down is struck out of the woods
    // (markFelled), its trunk leaves the chunk's collision (built again),
    // and then it falls for real: a Jolt body the size and weight of its
    // trunk, tipped the way the wind (or whatever hit it) pushed, the tree
    // drawn on it. Once it has come to rest it stays where it lies, solid.
    struct FellHooks {
        redline::physics::PhysicsWorld* physics = nullptr;
        std::function<void(glm::vec2 lo, glm::vec2 hi)> rebuildCollision; // drop the baked trunks there
        std::function<bool(glm::vec2 p)> collisionPending;                // still being built again?
    };
    void setFellHooks(FellHooks hooks)
    {
        m_hooks = std::move(hooks);
        fellHooksSet = true;
    }
    bool fellHooksSet = false;
    // Snow on the boughs, worked out in storm() once a second: the woods'
    // mean (mm of water), which the far woods wear.
    float boughSnow() const { return m_farBoughSnow; }
    // Brings down up to `count` standing trees within `radius` of `centre`
    // (nearest first), falling along `dir`. Returns how many. For storms,
    // blasts, a truck through the woods.
    int fell(glm::vec2 centre, float radius, glm::vec2 dir, int count, float time);
    // Windthrow: in a storm's strongest gusts (over ~20 m/s) trees round the
    // camera start to come down, tall and shallow-rooted ones first.
    void storm(const glm::vec3& view, float time, float dt, const glm::vec3* forcedWind = nullptr);
    // Once a frame after the physics step: starts the falls whose collision
    // is clear, and lays to rest the ones that have stopped.
    void stepFallen(float time);
    size_t fallenCount() const { return m_fallen.size(); }
    // The season the trees are dressed for (from the weather's month):
    // changing it rebuilds the library and the merged far blocks.
    void setSeason(Season season);

    struct Stats {
        size_t blocks = 0, trees = 0;
        size_t copies[kTreeLods] = {0, 0, 0}; // drawn last frame, per level
        size_t mergedBlocks = 0;              // drawn last frame as one mesh
        size_t farChunks = 0;                 // far chunks' thinned woods drawn last frame
        size_t farTriangles = 0;
        size_t shaking = 0;                   // trees still shaking from a knock
    };
    const Stats& stats() const { return m_stats; }
    const TreeLibrary& library() const { return m_library; }

private:
    struct Shake {
        uint32_t spot = 0;
        glm::vec2 dir{1.0f, 0.0f};
        float strength = 0.0f;
        float start = 0.0f;
    };
    struct Block {
        std::vector<TreeSpot> spots;
        std::vector<Shake> shakes;
        std::unique_ptr<redline::Mesh> merged; // level-2 shapes of every tree (built when first needed far off)
        bool mergedBuilt = false;
        glm::vec2 lo{0.0f}, hi{0.0f};
        float boughSnow = -1.0f; // mm of water on its conifers' boughs (-1: not worked out yet)
    };
    // A far chunk's woods: every other tree's picture (a little bigger, so
    // the canopy stays closed), all its blocks in one mesh.
    struct FarChunk {
        std::unique_ptr<redline::Mesh> mesh;
        bool built = false;
        glm::vec2 lo{0.0f}, hi{0.0f};
        float groundY = 0.0f;
    };
    static uint64_t key(int bx, int bz) { return (uint64_t(uint32_t(bx)) << 32) | uint32_t(bz); }
    float range(const redline::WorldStreamer& streamer) const;    // the near and middle chunks' reach
    float farRange(const redline::WorldStreamer& streamer) const; // the far chunks' reach

    struct Fallen {
        TreeSpot spot;
        glm::vec2 dir{1.0f, 0.0f};
        float since = 0.0f;   // when it was brought down
        float still = 0.0f;   // seconds it has lain still
        int stage = 0;        // 0 waiting for its trunk's collision to go, 1 falling, 2 lying at rest
        JPH::BodyID body;
        glm::mat3 rotation{1.0f}; // the tree's turn (with its scale) on the body
        glm::vec3 position{0.0f}; // the foot of the trunk
        float lift = 0.0f;        // body centre above the foot, along the trunk
    };
    std::vector<Fallen> m_fallen;
    FellHooks m_hooks;
    float m_stormClock = 1.0f; // (full: the first call works the snow out at once)
    float m_farBoughSnow = 0.0f; // mean snow on the woods' boughs (mm of water)
    TreeLibrary m_library;
    Season m_season = Season::Summer;
    std::unordered_map<uint64_t, Block> m_blocks;
    std::unordered_map<uint64_t, FarChunk> m_farChunks;
    mutable Stats m_stats;
};

// The merged far mesh of a block's trees (absolute positions), from the
// library's far shapes. Empty if there are no trees.
redline::MeshData mergeFarShapes(const TreeLibrary& library, const std::vector<TreeSpot>& spots);

// A felled tree's trunk as a falling body (a capsule its size and weight,
// tipped along `dir`) in `physics`. `lift`: the body's centre above the foot.
JPH::BodyID spawnFallingTrunk(redline::physics::PhysicsWorld& physics, const TreeSpot& spot, glm::vec2 dir, float& lift);

// The instance rotation (turn + uniform scale) for a spot.
glm::mat3 spotRotation(const TreeSpot& s);

} // namespace sandbox::trees

