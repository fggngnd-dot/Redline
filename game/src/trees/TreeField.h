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

#include <array>
#include <memory>
#include <unordered_map>
#include <vector>

#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <redline/WorldStreamer.h>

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
    void clear()
    {
        m_blocks.clear();
        m_farChunks.clear();
    }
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

    TreeLibrary m_library;
    Season m_season = Season::Summer;
    std::unordered_map<uint64_t, Block> m_blocks;
    std::unordered_map<uint64_t, FarChunk> m_farChunks;
    mutable Stats m_stats;
};

// The merged far mesh of a block's trees (absolute positions), from the
// library's far shapes. Empty if there are no trees.
redline::MeshData mergeFarShapes(const TreeLibrary& library, const std::vector<TreeSpot>& spots);

// The instance rotation (turn + uniform scale) for a spot.
glm::mat3 spotRotation(const TreeSpot& s);

} // namespace sandbox::trees
