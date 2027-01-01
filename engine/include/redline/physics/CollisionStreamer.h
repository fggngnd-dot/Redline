#pragma once
// Streams the static world's collision around the places that need it.
//
// Collision is only needed near things that move (the player, ragdolls,
// props), so it is loaded in a much smaller radius than the graphics. Each
// chunk's triangles are turned into a Jolt mesh shape on a background
// thread, then added to the physics world on the main thread.

#include "redline/Mesh.h"
#include "redline/WorldStreamer.h" // ChunkCoord
#include "redline/physics/PhysicsWorld.h"

#include <condition_variable>
#include <functional>
#include <glm/vec2.hpp>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace redline::physics {

struct CollisionStreamerSettings {
    float chunkSize = 128.0f;      // must match the world's chunk grid
    glm::vec2 origin{0.0f};        // world X/Z of chunk (0, 0)'s corner
    glm::ivec2 minChunk{-1000000};
    glm::ivec2 maxChunk{1000000};
    float loadRange = 200.0f;      // load chunks within this distance of any focus point
    float unloadMargin = 60.0f;    // and keep them until this much further
    int workerThreads = 2;
    // Every chunk asked for is built and added before update()/preload() return,
    // in a fixed order: the physics world is the same on every run (tests).
    bool synchronous = false;
};

// Makes the solid triangles of one chunk (positions relative to data.origin).
// Runs on background threads: read-only access to shared data only.
using CollisionGenerator = std::function<MeshData(ChunkCoord chunk)>;

struct CollisionStats {
    size_t chunksLoaded = 0;
    size_t trianglesLoaded = 0;
    size_t pending = 0;
};

class CollisionStreamer {
public:
    CollisionStreamer(PhysicsWorld& world, CollisionStreamerSettings settings, CollisionGenerator generator);
    ~CollisionStreamer();
    CollisionStreamer(const CollisionStreamer&) = delete;
    CollisionStreamer& operator=(const CollisionStreamer&) = delete;

    // Call once a frame (main thread) with every point that needs solid ground.
    void update(const std::vector<glm::vec3>& focusPoints);
    // Blocks until the chunks within `radius` of `pos` are solid (startup, teleports).
    void preload(const glm::vec3& pos, float radius, float timeoutSeconds = 15.0f);
    // The same without waiting: asks for those chunks, takes in any that are done, and says
    // whether they're all solid yet (a teleport that loads over several frames).
    bool warm(const glm::vec3& pos, float radius);
    // Is the chunk under this point loaded?
    bool isLoaded(const glm::vec3& pos) const;
    // Drops everything and starts again with a new generator.
    void reset(CollisionGenerator generator);
    // Builds a loaded chunk again (what's in it changed, e.g. a building was
    // destroyed); the old collision stays until the new one is ready.
    void rebuild(ChunkCoord chunk);
    // Is a rebuild of this chunk still on its way?
    bool rebuilding(ChunkCoord chunk) const;
    ChunkCoord chunkOf(const glm::vec3& pos) const { return chunkAt(pos); }

    CollisionStats stats() const;

private:
    struct Result {
        ChunkCoord chunk;
        uint64_t generation = 0;
        JPH::Ref<JPH::Shape> shape; // null if the chunk has nothing solid
        glm::vec3 origin{0.0f};
        size_t triangles = 0;
    };
    struct Loaded {
        JPH::BodyID body;
        size_t triangles = 0;
    };

    static uint64_t key(ChunkCoord c);
    ChunkCoord chunkAt(const glm::vec3& p) const;
    float distanceToChunk(const glm::vec3& p, ChunkCoord c) const;
    void workerLoop();
    void drain(); // synchronous mode: wait for every queued chunk
    void schedule(const std::vector<glm::vec3>& focus, float range);
    void collectFinished();
    void clearLoaded();

    PhysicsWorld& m_world;
    CollisionStreamerSettings m_settings;

    // Main thread only.
    std::unordered_map<uint64_t, Loaded> m_loaded;
    std::unordered_set<uint64_t> m_requested; // scheduled or in flight (main thread's view)
    std::unordered_set<uint64_t> m_rebuilding;  // loaded chunks being built again
    std::unordered_map<uint64_t, ChunkCoord> m_rebuildAfter; // rebuild once the first build lands

    // Shared with workers; guarded by m_mutex.
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::condition_variable m_idle; // the queue ran dry and no worker is busy
    std::vector<ChunkCoord> m_queue;
    std::vector<Result> m_finished;
    std::shared_ptr<const CollisionGenerator> m_generator;
    uint64_t m_generation = 1;
    bool m_stopping = false;
    size_t m_busy = 0;

    std::vector<std::thread> m_workers;
};

} // namespace redline::physics
