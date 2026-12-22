#pragma once
#include "redline/Mesh.h"

#include <array>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace redline {

// One square cell of the world grid.
struct ChunkCoord {
    int x = 0, z = 0;
    bool operator==(const ChunkCoord&) const = default;
};

// How the world is cut into chunks, and how far away each kind of detail is kept.
struct StreamerSettings {
    float chunkSize = 128.0f;        // metres along each side
    glm::vec2 origin{0.0f};          // world X/Z of chunk (0, 0)'s corner
    glm::ivec2 minChunk{-1000000};   // world limits, inclusive (chunks outside are never made)
    glm::ivec2 maxChunk{1000000};

    // Detail levels ("LODs"), most detailed first. Only one is drawn per chunk:
    // the most detailed one whose range covers the chunk. The last range is
    // how far you can see.
    std::vector<float> lodRanges{400.0f, 1600.0f};

    // Extra layers drawn ON TOP of the LOD, each kept only within its range,
    // e.g. building interiors and small props. They take layer numbers after
    // the LODs (with 2 LODs, the first extra layer is layer 2).
    std::vector<float> extraLayerRanges;

    float unloadMargin = 100.0f;     // keep things this much past their range, so they don't flicker in and out
    int workerThreads = 0;           // background threads; 0 = pick from the CPU core count
    float uploadBudgetMs = 2.0f;     // time per frame spent moving finished chunks to the GPU

    // Cuts a layer's geometry into this many squares per side (by where each
    // triangle's middle is), one mesh each, indexed like the layers (missing
    // = 1). Smaller pieces are culled better (off screen, or hidden behind
    // buildings) at the cost of more draw calls.
    std::vector<int> layerSplit;

    // Metres before each LOD range where a chunk cross-fades into the next,
    // coarser level (dithered: see MeshInstance::fade) instead of popping.
    // Needs the `fading` list of collectMeshes; 0 = switch at once.
    float lodFadeBand = 0.0f;

    // Cut every finished piece into clusters on the background thread
    // (buildClusters, redline/Clusters.h), so the renderer can skip the parts
    // of a chunk that are off screen, facing away or hidden.
    bool clusters = true;
};

// Makes the geometry for one layer of one chunk. Runs on background threads,
// so it must only read shared data (never write it), and must give the same
// result every time for the same chunk.
using ChunkGenerator = std::function<MeshData(ChunkCoord chunk, int layer)>;

struct StreamerStats {
    size_t chunksLoaded = 0;   // chunks with something on the GPU
    size_t meshesLoaded = 0;
    float gpuMegabytes = 0.0f; // geometry memory used by loaded chunks
    // Background work so far, per layer: chunk layers built, total ms building them, MB made.
    std::array<size_t, 8> built{};
    std::array<double, 8> buildMs{};
    std::array<double, 8> builtMegabytes{};
    size_t queued = 0;         // waiting for a background thread
    size_t generating = 0;     // being built right now
    size_t readyToUpload = 0;  // built, waiting for the GPU
    float lastUpdateMs = 0.0f; // main-thread time of the last update()
    float worstUpdateMs = 0.0f;
};

// Keeps the part of a big world around the camera loaded, and nothing else.
//
// Every frame, call update() with the camera position. It works out which
// chunks (and which detail levels) should be loaded, hands missing ones to
// background threads to build, moves finished ones to the GPU a few at a time
// (so there's never a long pause), and frees chunks that are now far away.
class WorldStreamer {
public:
    WorldStreamer(StreamerSettings settings, ChunkGenerator generator);
    ~WorldStreamer();
    WorldStreamer(const WorldStreamer&) = delete;
    WorldStreamer& operator=(const WorldStreamer&) = delete;

    // cameraForward lets chunks in front of the camera load first.
    void update(const glm::vec3& cameraPos, const glm::vec3& cameraForward);

    // Blocks until everything within `radius` of `pos` is loaded at the right
    // detail (or until timeoutSeconds). Use it at startup / after teleporting.
    void preload(const glm::vec3& pos, float radius, float timeoutSeconds = 20.0f);
    // Called over and over while preload() waits, with how much of the area
    // is ready (0..1): the game draws its loading screen from it, so the
    // window keeps answering while the area loads.
    std::function<void(float)> whilePreloading;

    // Appends the meshes to draw this frame for a camera at cameraPos.
    // Chunks in a cross-fade (StreamerSettings::lodFadeBand) go to `fading`
    // instead, both levels, with their MeshInstance::fade value.
    void collectMeshes(const glm::vec3& cameraPos, std::vector<const Mesh*>& out,
                       std::vector<std::pair<const Mesh*, float>>* fading = nullptr) const;

    // A cheaper picture of the same world (the renderer's reflection probe):
    // per chunk, the LOD the camera would get but never finer than `minLod`
    // (and the coarsest one past `coarsestBeyond` metres), no extra layers,
    // no cross-fades. `replaced` gets the finer LODs' meshes
    // that the coarse ones stand in for (to leave them out of the probe).
    void collectCoarse(const glm::vec3& cameraPos, int minLod, float coarsestBeyond, std::vector<const Mesh*>& out,
                       std::vector<const Mesh*>& replaced) const;

    // Throws everything away and starts again with a new generator (e.g. a new seed).
    void reset(ChunkGenerator generator);
    // Builds every loaded layer of a chunk again (its contents changed, e.g. a
    // building was destroyed). The old meshes stay drawn until the new ones land.
    void rebuild(ChunkCoord chunk);
    // Builds every loaded chunk again (the season turned: the street trees
    // changed). Nearest first, as they come; the old meshes stay until then.
    void rebuildAll();

    StreamerStats stats() const;
    const StreamerSettings& settings() const { return m_settings; }
    // Changes how far one detail level reaches (takes effect as chunks are re-picked).
    void setLodRange(int lod, float range)
    {
        if (lod >= 0 && size_t(lod) < m_settings.lodRanges.size())
            m_settings.lodRanges[size_t(lod)] = range;
    }

    // Height (world Y) of the ground the viewer stands on: height only starts
    // to count 60 m above it. Raise it for someone up a skyscraper (the city
    // round them stays detailed); leave it at 0 for an aircraft.
    float groundLevel = 0.0f;
    // How much of a chunk is drawn at detail level `lod` or finer this frame
    // (as collectMeshes picks it): 1 = all of it, 0 = none (coarser, or not
    // loaded), in between = cross-fading out to the next level, drawn on that
    // fraction of the pixels (MeshInstance::fade -(1 - share)). For things
    // drawn alongside the chunks that belong to their finer levels.
    float shareAtOrFiner(ChunkCoord c, const glm::vec3& cameraPos, int lod) const;

    ChunkCoord chunkAt(const glm::vec3& worldPos) const;
    // True once some detail level of the chunk is on the GPU (it is drawn).
    bool chunkShown(ChunkCoord c) const;
    // Distance from a point to the nearest point of a chunk's square (with height).
    float distanceToChunk(const glm::vec3& pos, ChunkCoord c) const;

private:
    static constexpr int kMaxLayers = 8;

    struct Job {
        ChunkCoord chunk;
        int layer = 0;
        float priority = 0.0f; // smaller = sooner
    };
    struct Result {
        ChunkCoord chunk;
        int layer = 0;
        uint64_t generation = 0;
        std::vector<MeshData> parts;
    };
    using LayerMeshes = std::vector<std::unique_ptr<Mesh>>; // empty = not loaded
    struct LoadedChunk {
        std::array<LayerMeshes, kMaxLayers> layers;
        std::array<bool, kMaxLayers> loaded{};
        bool any() const;
    };

    static uint64_t key(ChunkCoord c);
    static uint64_t jobKey(ChunkCoord c, int layer) { return key(c) * kMaxLayers + uint64_t(layer); }
    int layerCount() const { return int(m_settings.lodRanges.size() + m_settings.extraLayerRanges.size()); }
    float layerRange(int layer) const;
    bool inWorld(ChunkCoord c) const;

    void workerLoop();
    void scheduleJobs(const glm::vec3& cameraPos, const glm::vec3& cameraForward);
    void uploadFinished(const glm::vec3& cameraPos, float budgetMs);
    void unloadFar(const glm::vec3& cameraPos);

    StreamerSettings m_settings;

    // Main thread only.
    std::unordered_map<uint64_t, LoadedChunk> m_loaded;
    std::unordered_map<uint64_t, ChunkCoord> m_coords; // key -> coord for m_loaded
    std::unordered_set<uint64_t> m_rebuild;            // job keys to build again (main thread)
    float m_worstUpdateMs = 0.0f;
    float m_lastUpdateMs = 0.0f;

    // Shared with the background threads; guarded by m_mutex.
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::vector<Job> m_queue;                   // sorted, best last
    std::unordered_set<uint64_t> m_inFlight;    // job keys being generated
    std::vector<Result> m_finished;
    std::shared_ptr<const ChunkGenerator> m_generator;
    uint64_t m_generation = 1;
    bool m_stopping = false;
    std::array<size_t, kMaxLayers> m_built{};       // guarded by m_mutex
    std::array<double, kMaxLayers> m_buildMs{};
    std::array<double, kMaxLayers> m_builtMB{};

    std::vector<std::thread> m_workers;
};

} // namespace redline
