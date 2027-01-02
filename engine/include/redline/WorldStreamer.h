#pragma once
#include "redline/Mesh.h"

#include <array>
#include <chrono>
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
    // ...with their simpler detail levels (virtual geometry G3). Off saves the
    // levels' index data (about a third more memory per clustered mesh) when
    // the renderer won't use them (Renderer::clusterLod off from the start).
    bool clusterLevels = true;

    // Speed-aware streaming: chunks are also loaded for where the camera
    // will be this many seconds ahead at its present velocity (at most
    // prefetchMaxMetres away), so driving fast or flying low finds the city
    // already built. 0 = off.
    float prefetchSeconds = 1.5f;
    float prefetchMaxMetres = 450.0f;

    // Chunk layers that leave their range are kept on the GPU for a while
    // (most recently left first), so turning round or driving back shows
    // them at once instead of building them again. With a video memory
    // budget (useBudget) the cache takes what room there is, up to
    // cacheMaxMegabytes, and is the first thing given back under pressure;
    // without one it keeps to cacheMegabytesNoBudget.
    float cacheMaxMegabytes = 1024.0f;
    float cacheMegabytesNoBudget = 256.0f;

    // Under video memory pressure (the cache already gone) the detailed
    // level's reach is pulled in, down to this share of its setting, and let
    // back out once there's room again.
    float minDetailScale = 0.6f;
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
    float lastUploadMs = 0.0f; // the part of it spent handing finished chunks to the GPU
    float worstUploadMs = 0.0f;
    // Holes: chunks within the detailed level's reach with nothing drawn yet
    // (the streamer fell behind). Now, frames that had any, and chunk-frames.
    size_t holes = 0;
    size_t holeFrames = 0;
    size_t holeChunkFrames = 0;
    size_t waitingForCopy = 0;   // layers built and handed over, waiting for their copy to land
    size_t cachedLayers = 0;     // kept after leaving their range (StreamerSettings::cacheMaxMegabytes)
    float cacheMegabytes = 0.0f;
    float cacheLimitMegabytes = 0.0f;
    size_t cacheHits = 0;        // layers brought back from the cache instead of built again, since start
    size_t cacheDropped = 0;     // layers given up by the cache, since start
    float detailScale = 1.0f;    // the detailed level's reach now, as a share of its setting
    float speed = 0.0f;          // camera speed the prefetch works from (m/s)
    float prefetchMetres = 0.0f; // how far ahead it looks
};

class VideoMemoryBudget;

// A chunk layer something has asked to have loaded ahead of time (a camera
// cut coming up in a cutscene or montage, where a teleport will land...),
// whether or not the camera is near it. See redline/StreamRequests.h.
struct StreamRequest {
    ChunkCoord chunk;
    int layer = 0;
    float deadline = 0.0f; // seconds until it's needed: sooner = built first
};

// A camera the streamer can be asked about: what would it need to show its
// picture? (wantedFrom). Position, where it looks, and its lens.
struct StreamView {
    glm::vec3 position{0.0f};
    glm::vec3 forward{0.0f, 0.0f, -1.0f};
    float fovYDegrees = 60.0f;
    float aspect = 16.0f / 9.0f;
    // Height (world Y) of the ground under it, as WorldStreamer::groundLevel.
    float groundLevel = 0.0f;
};

// How a request list is doing now (StreamRequests' stats come from this).
struct RequestStats {
    size_t requested = 0; // layers asked for
    size_t loaded = 0;    // of them, on the GPU now
    size_t building = 0;  // being built or copied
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

    // cameraForward lets chunks in front of the camera load first. dt is
    // the time since the last update (for the camera's velocity: speed-aware
    // prefetch); < 0 = measure it with the clock, 0 = paused.
    void update(const glm::vec3& cameraPos, const glm::vec3& cameraForward, float dt = -1.0f);

    // Video memory: the cache registers itself as the first thing to shrink,
    // and the detailed level's reach follows the pressure. Null = none.
    // The budget must outlive the streamer (or be unset first).
    void useBudget(VideoMemoryBudget* budget);
    // Where the prefetch is looking (the camera, when still).
    const glm::vec3& predictedPosition() const { return m_predicted; }
    // Frees cached layers, oldest first, until about `megabytes` are gone; returns MB freed.
    double shrinkCache(double megabytes);

    // Ahead-of-time loading (Rockstar's "streaming request lists": the
    // research doc "How Rockstar cuts across the map instantly"). Replaces
    // the list from last time. Each requested layer is built (soonest
    // deadline first, ahead of everything but what's right round the camera),
    // and kept loaded for as long as it stays on the list, wherever the
    // camera is. Requests outside the world are ignored.
    void setRequests(std::vector<StreamRequest> requests);
    const std::vector<StreamRequest>& requests() const { return m_requestList; }
    // How much of a list is loaded (on the GPU, ready to draw).
    RequestStats requestStats(const std::vector<StreamRequest>& requests) const;
    // Share of a list loaded, 0..1 (1 for an empty list).
    float readiness(const std::vector<StreamRequest>& requests) const;
    // Every layer a camera here would draw (the same choice of detail level
    // as collectMeshes, cross-fade partners and extra layers included), on
    // screen or within `around` metres, appended to `out` with `deadline`.
    // Fast and only reads settings: works for places far from the camera.
    void wantedFrom(const StreamView& view, float deadline, std::vector<StreamRequest>& out, float around = 0.0f) const;

    // Blocks until everything within `radius` of `pos` is loaded at the right
    // detail (or until timeoutSeconds). Use it at startup / after teleporting.
    void preload(const glm::vec3& pos, float radius, float timeoutSeconds = 20.0f);
    // Without waiting: how much of what preload() would wait for is on the GPU (0..1; 1 = all of it).
    // update() keeps loading it at its own pace, a frame at a time.
    float areaReady(const glm::vec3& pos, float radius) const;
    // The camera jumped there (a teleport): no speed to look ahead with.
    void jumped(const glm::vec3& pos);
    // Time per frame for moving finished chunks to the GPU (StreamerSettings::uploadBudgetMs):
    // raised while a teleport's black screen hides the loading.
    void setUploadBudget(float ms) { m_settings.uploadBudgetMs = ms; }
    // The detailed level reaches no further than this (metres; <= 0: no cap), on
    // top of the memory budget's pull-in. Deep inside a building nothing outside
    // can be seen, so the game caps it and the outside drops to its mid level.
    void setDetailCap(float metres)
    {
        if (metres == m_detailCap)
            return;
        m_detailCap = metres;
        applyDetailScale();
    }
    float detailCap() const { return m_detailCap; }
    // An extra layer's reach (index into StreamerSettings::extraLayerRanges), metres.
    void setExtraLayerRange(int i, float range)
    {
        if (i >= 0 && size_t(i) < m_settings.extraLayerRanges.size())
            m_settings.extraLayerRanges[size_t(i)] = range;
    }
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
    // Cheap, every frame: main-thread time handing chunks to the GPU in the last update().
    float lastUploadMs() const { return m_lastUploadMs; }
    // Chunks within the detailed level's reach with nothing drawn, at the last update().
    size_t holesNow() const { return m_holes; }
    const StreamerSettings& settings() const { return m_settings; }
    // Changes how far one detail level reaches (takes effect as chunks are
    // re-picked). settings().lodRanges is the reach in effect, which under
    // video memory pressure can be shorter for the detailed level.
    void setLodRange(int lod, float range)
    {
        if (lod >= 0 && size_t(lod) < m_baseLodRanges.size()) {
            m_baseLodRanges[size_t(lod)] = range;
            applyDetailScale();
        }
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
        // Per part: its upload, prepared on the worker (null = do it all on the main thread).
        std::vector<std::unique_ptr<PreparedUpload>> prepared;
    };
    using LayerMeshes = std::vector<std::unique_ptr<Mesh>>; // empty = not loaded
    struct LoadedChunk {
        std::array<LayerMeshes, kMaxLayers> layers;
        std::array<bool, kMaxLayers> loaded{};
        // Handed to the GPU, waiting for their copies: they replace `layers`
        // once every mesh is resident (until then the old ones stay drawn).
        std::array<LayerMeshes, kMaxLayers> pending;
        std::array<bool, kMaxLayers> hasPending{};
        bool any() const;
    };
    struct Cached {
        LayerMeshes meshes;
        uint64_t bytes = 0;
        uint64_t lastUsed = 0; // update() count when it left its range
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
    void promoteResident();
    void trackVelocity(const glm::vec3& cameraPos, float dt);
    void applyBudget(float dt);
    void applyDetailScale();
    void trimCache(uint64_t limitBytes);
    void countHoles(const glm::vec3& cameraPos);
    // Distance that decides whether a chunk is wanted: to the camera or to
    // where it is heading, whichever is nearer.
    float needDistance(const glm::vec3& cameraPos, ChunkCoord c) const;
    static uint64_t layerBytes(const LayerMeshes& meshes);
    // Requested (setRequests): kept loaded wherever the camera is.
    static float requestPriority(float deadline);
    bool isRequested(uint64_t jobKey) const { return !m_requested.empty() && m_requested.count(jobKey) != 0; }

    StreamerSettings m_settings;

    // Main thread only.
    std::unordered_map<uint64_t, LoadedChunk> m_loaded;
    std::unordered_map<uint64_t, ChunkCoord> m_coords; // key -> coord for m_loaded
    std::unordered_set<uint64_t> m_rebuild;            // job keys to build again (main thread)
    float m_worstUpdateMs = 0.0f;
    float m_lastUpdateMs = 0.0f;
    float m_lastUploadMs = 0.0f, m_worstUploadMs = 0.0f;
    std::vector<float> m_baseLodRanges;              // as set (setLodRange); m_settings.lodRanges = in effect
    std::unordered_map<uint64_t, std::pair<uint64_t, int>> m_pendingKeys; // job key -> chunk key, layer (LoadedChunk::hasPending)
    std::unordered_map<uint64_t, Cached> m_cache;    // job key -> layer that left its range
    uint64_t m_cacheBytes = 0, m_cacheLimit = 0;
    size_t m_cacheHits = 0, m_cacheDropped = 0;
    uint64_t m_tick = 0;
    size_t m_holes = 0, m_holeFrames = 0, m_holeChunkFrames = 0;
    // Ahead-of-time requests: job key -> deadline, and the list as given.
    std::unordered_map<uint64_t, float> m_requested;
    struct RequestedLayer {
        ChunkCoord chunk;
        int layer = 0;
    };
    std::unordered_map<uint64_t, RequestedLayer> m_requestedLayers; // (a job key can't be split back)
    std::vector<StreamRequest> m_requestList;
    // Prefetch.
    bool m_havePosition = false;
    glm::vec3 m_lastPosition{0.0f}, m_velocity{0.0f}, m_predicted{0.0f};
    std::chrono::steady_clock::time_point m_lastClock{};
    // Video memory.
    VideoMemoryBudget* m_budget = nullptr;
    int m_budgetId = 0;
    float m_detailScale = 1.0f;
    float m_detailCap = 0.0f; // setDetailCap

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
