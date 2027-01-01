#pragma once
// The facade kit's pieces on the buildings near the camera, drawn as shared copies (round 2 of the
// buildings rebuild, 2027-01-01).
//
// Round 1 baked every piece into its chunk's mesh: a near chunk took ~420 ms to build instead of ~40
// and held ~44 MB instead of ~9. Now buildChunk (WorldMeshes.cpp), building the detailed layer,
// records each piece as a placement of a shared variant (FacadeKit.h: KitMode::Record) and hands the
// chunk's list here. KitField uploads each variant once and adds the placements to the frame's
// instances wherever the streamer draws that chunk at its detailed level (shareAtOrFiner), dithered
// with it while it fades. The renderer batches the copies of one variant into one draw.
//
// Chunks whose detailed layer came back from the streamer's cache after their list was dropped
// get theirs again from a background build.

#include "buildings/FacadeKit.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <redline/WorldStreamer.h>

#include <cstdint>
#include <future>
#include <map>
#include <memory>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::buildings {

// Shared copies on (main.cpp turns them on for the game; tests and tools keep baking). Also off
// with REDLINE_KIT_INSTANCING=0.
void setKitInstancing(bool on);
bool kitInstancing();

// From buildChunk: the kit placements of a chunk's detailed layer (replacing any earlier list).
// recorded = false: the pieces were baked into the chunk this time (nothing to draw here).
void publishKitChunk(int chunkX, int chunkZ, std::vector<KitPlacement>&& placements, bool recorded);

class KitField {
public:
    KitField() = default;
    ~KitField();
    KitField(const KitField&) = delete;
    KitField& operator=(const KitField&) = delete;

    // Picks up new chunk lists, uploads new variants (within ~budgetMs), drops far lists.
    void update(const World& world, const redline::WorldStreamer& streamer, const glm::vec3& view, float budgetMs = 4.0f);
    void draw(const redline::WorldStreamer& streamer, const glm::vec3& view, std::vector<redline::MeshInstance>& out) const;
    void clear();

    struct Stats {
        size_t chunks = 0, placements = 0, drawn = 0, variants = 0, uploaded = 0, waiting = 0;
        size_t variantTriangles = 0, variantBytes = 0, refetches = 0;
    };
    const Stats& stats() const { return m_stats; }

private:
    struct Chunk {
        std::shared_ptr<const std::vector<KitPlacement>> placements;
        bool recorded = true;
        bool ready = false; // every variant it uses is on the GPU
        uint64_t generation = 0;
    };
    std::map<std::pair<int, int>, Chunk> m_chunks;
    std::vector<std::shared_ptr<redline::Mesh>> m_meshes; // by variant id (null = not uploaded yet)
    std::vector<std::future<void>> m_refetch;
    std::vector<std::pair<int, int>> m_refetching;
    mutable Stats m_stats;
};

} // namespace sandbox::buildings
