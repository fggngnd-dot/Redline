#include "redline/physics/CollisionStreamer.h"
#include "redline/Log.h"
#include "redline/physics/SurfaceTags.h"

#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

namespace redline::physics {

CollisionStreamer::CollisionStreamer(PhysicsWorld& world, CollisionStreamerSettings settings,
                                     CollisionGenerator generator)
    : m_world(world), m_settings(settings),
      m_generator(std::make_shared<const CollisionGenerator>(std::move(generator)))
{
    const int threads = std::max(1, m_settings.workerThreads);
    for (int i = 0; i < threads; ++i)
        m_workers.emplace_back([this] { workerLoop(); });
}

CollisionStreamer::~CollisionStreamer()
{
    {
        std::lock_guard lock(m_mutex);
        m_stopping = true;
        m_queue.clear();
    }
    m_wake.notify_all();
    m_idle.notify_all();
    for (std::thread& t : m_workers)
        t.join();
    clearLoaded();
}

uint64_t CollisionStreamer::key(ChunkCoord c)
{
    return (uint64_t(uint32_t(c.x)) << 32) | uint64_t(uint32_t(c.z));
}

ChunkCoord CollisionStreamer::chunkAt(const glm::vec3& p) const
{
    return {int(std::floor((p.x - m_settings.origin.x) / m_settings.chunkSize)),
            int(std::floor((p.z - m_settings.origin.y) / m_settings.chunkSize))};
}

float CollisionStreamer::distanceToChunk(const glm::vec3& p, ChunkCoord c) const
{
    const float x0 = m_settings.origin.x + float(c.x) * m_settings.chunkSize;
    const float z0 = m_settings.origin.y + float(c.z) * m_settings.chunkSize;
    const float dx = std::max({x0 - p.x, 0.0f, p.x - (x0 + m_settings.chunkSize)});
    const float dz = std::max({z0 - p.z, 0.0f, p.z - (z0 + m_settings.chunkSize)});
    return std::sqrt(dx * dx + dz * dz);
}

void CollisionStreamer::workerLoop()
{
    for (;;) {
        ChunkCoord chunk;
        uint64_t generation = 0;
        std::shared_ptr<const CollisionGenerator> generator;
        {
            std::unique_lock lock(m_mutex);
            m_wake.wait(lock, [&] { return m_stopping || !m_queue.empty(); });
            if (m_stopping)
                return;
            chunk = m_queue.back(); // the queue is sorted nearest-last
            m_queue.pop_back();
            generation = m_generation;
            generator = m_generator;
            ++m_busy;
        }

        Result r;
        r.chunk = chunk;
        r.generation = generation;
        const MeshData data = (*generator)(chunk);
        r.origin = data.origin;
        if (!data.empty()) {
            JPH::VertexList vertices;
            vertices.reserve(data.vertices.size());
            for (const Vertex& v : data.vertices)
                vertices.push_back(JPH::Float3(v.position.x, v.position.y, v.position.z));
            JPH::IndexedTriangleList triangles;
            triangles.reserve(data.indices.size() / 3);
            for (size_t i = 0; i + 2 < data.indices.size(); i += 3)
            {
                // Each triangle remembers what it's made of (the render material of its first
                // corner) so bullets can tell drywall from brick (SurfaceTags.h).
                const uint32_t tag = std::min(uint32_t(data.vertices[data.indices[i]].material + 0.5f), kSurfaceTags - 1);
                triangles.push_back(JPH::IndexedTriangle(data.indices[i], data.indices[i + 1], data.indices[i + 2], tag));
            }
            r.triangles = triangles.size();
            JPH::Ref<JPH::MeshShapeSettings> settings =
                new JPH::MeshShapeSettings(std::move(vertices), std::move(triangles), surfaceMaterials());
            JPH::ShapeSettings::ShapeResult result = settings->Create();
            if (result.HasError())
                log::warn("Collision for a chunk failed: " + std::string(result.GetError().c_str()));
            else
                r.shape = result.Get();
        }

        {
            std::lock_guard lock(m_mutex);
            --m_busy;
            if (generation == m_generation)
                m_finished.push_back(std::move(r));
            if (m_busy == 0 && m_queue.empty())
                m_idle.notify_all();
        }
    }
}

void CollisionStreamer::schedule(const std::vector<glm::vec3>& focus, float range)
{
    std::vector<std::pair<float, ChunkCoord>> wanted;
    const int reach = int(std::ceil(range / m_settings.chunkSize)) + 1;
    for (const glm::vec3& p : focus) {
        const ChunkCoord centre = chunkAt(p);
        for (int dz = -reach; dz <= reach; ++dz)
            for (int dx = -reach; dx <= reach; ++dx) {
                const ChunkCoord c{centre.x + dx, centre.z + dz};
                if (c.x < m_settings.minChunk.x || c.z < m_settings.minChunk.y || c.x > m_settings.maxChunk.x ||
                    c.z > m_settings.maxChunk.y)
                    continue;
                const float d = distanceToChunk(p, c);
                if (d > range)
                    continue;
                const uint64_t k = key(c);
                if (m_loaded.count(k) || m_requested.count(k))
                    continue;
                wanted.push_back({d, c});
                m_requested.insert(k);
            }
    }
    if (wanted.empty())
        return;
    std::lock_guard lock(m_mutex);
    for (const auto& w : wanted)
        m_queue.push_back(w.second);
    // Nearest to the first focus point (the player) last, so it's built first.
    const glm::vec3 first = focus.front();
    std::sort(m_queue.begin(), m_queue.end(), [&](ChunkCoord a, ChunkCoord b) {
        return distanceToChunk(first, a) > distanceToChunk(first, b);
    });
    m_wake.notify_all();
}

void CollisionStreamer::drain()
{
    std::unique_lock lock(m_mutex);
    m_idle.wait(lock, [&] { return m_stopping || (m_queue.empty() && m_busy == 0); });
}

void CollisionStreamer::collectFinished()
{
    if (m_settings.synchronous)
        drain();
    std::vector<Result> done;
    {
        std::lock_guard lock(m_mutex);
        done.swap(m_finished);
    }
    // Added in chunk order, not in the order the threads happened to finish.
    std::sort(done.begin(), done.end(), [](const Result& a, const Result& b) { return key(a.chunk) < key(b.chunk); });
    for (Result& r : done) {
        const uint64_t k = key(r.chunk);
        m_requested.erase(k);
        m_rebuilding.erase(k);
        if (auto old = m_loaded.find(k); old != m_loaded.end())
            m_world.removeAndDestroy(old->second.body); // a rebuilt chunk replaces the old one
        Loaded l;
        l.triangles = r.triangles;
        if (r.shape)
            l.body = m_world.addStatic(r.shape.GetPtr(), r.origin);
        m_loaded[k] = l;
    }
    // Chunks asked to be rebuilt while they were still being built the first time.
    std::vector<ChunkCoord> again;
    for (const auto& [k, c] : m_rebuildAfter)
        if (m_loaded.count(k))
            again.push_back(c);
    for (const ChunkCoord& c : again) {
        m_rebuildAfter.erase(key(c));
        rebuild(c);
    }
}

void CollisionStreamer::rebuild(ChunkCoord c)
{
    const uint64_t k = key(c);
    if (!m_loaded.count(k)) {
        if (m_requested.count(k))
            m_rebuildAfter[k] = c; // being built now, maybe from before the change
        return;                    // not loaded: it'll be built fresh when it's wanted
    }
    if (m_requested.count(k))
        return; // already queued again
    m_requested.insert(k);
    m_rebuilding.insert(k);
    {
        std::lock_guard lock(m_mutex);
        m_queue.push_back(c); // last = next to be built
        m_wake.notify_all();
    }
    if (m_settings.synchronous)
        collectFinished();
}

bool CollisionStreamer::rebuilding(ChunkCoord c) const
{
    const uint64_t k = key(c);
    return m_rebuilding.count(k) != 0 || m_rebuildAfter.count(k) != 0;
}

void CollisionStreamer::update(const std::vector<glm::vec3>& focusPoints)
{
    if (focusPoints.empty())
        return;
    collectFinished();
    schedule(focusPoints, m_settings.loadRange);
    if (m_settings.synchronous)
        collectFinished(); // what was just asked for is solid now

    // Unload chunks no focus point is near any more.
    const float keep = m_settings.loadRange + m_settings.unloadMargin;
    for (auto it = m_loaded.begin(); it != m_loaded.end();) {
        const ChunkCoord c{int(int32_t(uint32_t(it->first >> 32))), int(int32_t(uint32_t(it->first & 0xffffffffu)))};
        bool needed = false;
        for (const glm::vec3& p : focusPoints)
            if (distanceToChunk(p, c) <= keep) {
                needed = true;
                break;
            }
        if (needed) {
            ++it;
            continue;
        }
        m_world.removeAndDestroy(it->second.body);
        it = m_loaded.erase(it);
    }
    // Drop queued chunks that are no longer wanted.
    std::lock_guard lock(m_mutex);
    std::erase_if(m_queue, [&](ChunkCoord c) {
        for (const glm::vec3& p : focusPoints)
            if (distanceToChunk(p, c) <= keep)
                return false;
        m_requested.erase(key(c));
        return true;
    });
}

void CollisionStreamer::preload(const glm::vec3& pos, float radius, float timeoutSeconds)
{
    const auto start = std::chrono::steady_clock::now();
    schedule({pos}, radius);
    for (;;) {
        collectFinished();
        bool all = true;
        const int reach = int(std::ceil(radius / m_settings.chunkSize)) + 1;
        const ChunkCoord centre = chunkAt(pos);
        for (int dz = -reach; dz <= reach && all; ++dz)
            for (int dx = -reach; dx <= reach && all; ++dx) {
                const ChunkCoord c{centre.x + dx, centre.z + dz};
                if (c.x < m_settings.minChunk.x || c.z < m_settings.minChunk.y || c.x > m_settings.maxChunk.x ||
                    c.z > m_settings.maxChunk.y || distanceToChunk(pos, c) > radius)
                    continue;
                if (!m_loaded.count(key(c)))
                    all = false;
            }
        if (all)
            break;
        if (std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count() > timeoutSeconds) {
            log::warn("Collision preload timed out");
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    m_world.optimizeBroadPhase();
}

bool CollisionStreamer::isLoaded(const glm::vec3& pos) const
{
    return m_loaded.count(key(chunkAt(pos))) != 0;
}

void CollisionStreamer::clearLoaded()
{
    for (auto& [k, l] : m_loaded)
        m_world.removeAndDestroy(l.body);
    m_loaded.clear();
    m_requested.clear();
    m_rebuilding.clear();
    m_rebuildAfter.clear();
}

void CollisionStreamer::reset(CollisionGenerator generator)
{
    {
        std::lock_guard lock(m_mutex);
        m_queue.clear();
        m_finished.clear();
        ++m_generation;
        m_generator = std::make_shared<const CollisionGenerator>(std::move(generator));
    }
    clearLoaded();
}

CollisionStats CollisionStreamer::stats() const
{
    CollisionStats s;
    s.chunksLoaded = m_loaded.size();
    for (const auto& [k, l] : m_loaded)
        s.trianglesLoaded += l.triangles;
    std::lock_guard lock(m_mutex);
    s.pending = m_queue.size() + m_busy + m_finished.size();
    return s;
}

} // namespace redline::physics
