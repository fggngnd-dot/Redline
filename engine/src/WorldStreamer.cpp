#include "redline/WorldStreamer.h"
#include "redline/Log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <glm/geometric.hpp>
#include <stdexcept>
#include <string>

namespace redline {

namespace {
using Clock = std::chrono::steady_clock;

float msSince(Clock::time_point start)
{
    return std::chrono::duration<float, std::milli>(Clock::now() - start).count();
}
} // namespace

bool WorldStreamer::LoadedChunk::any() const
{
    for (const auto& m : layers)
        if (m) return true;
    return false;
}

uint64_t WorldStreamer::key(ChunkCoord c)
{
    return (uint64_t(uint32_t(c.x)) << 32) | uint64_t(uint32_t(c.z));
}

WorldStreamer::WorldStreamer(StreamerSettings settings, ChunkGenerator generator)
    : m_settings(std::move(settings)), m_generator(std::make_shared<const ChunkGenerator>(std::move(generator)))
{
    if (m_settings.lodRanges.empty())
        throw std::invalid_argument("WorldStreamer needs at least one LOD range");
    if (layerCount() > kMaxLayers)
        throw std::invalid_argument("WorldStreamer: too many layers");

    int threads = m_settings.workerThreads;
    if (threads <= 0) {
        // Leave a couple of cores for the main thread and the graphics driver.
        const int cores = int(std::thread::hardware_concurrency());
        threads = std::clamp(cores - 2, 1, 6);
    }
    for (int i = 0; i < threads; ++i)
        m_workers.emplace_back([this] { workerLoop(); });
    log::info("World streamer: " + std::to_string(threads) + " background thread(s), chunks " +
              std::to_string(int(m_settings.chunkSize)) + " m");
}

WorldStreamer::~WorldStreamer()
{
    {
        std::lock_guard lock(m_mutex);
        m_stopping = true;
    }
    m_wake.notify_all();
    for (std::thread& t : m_workers)
        t.join();
}

float WorldStreamer::layerRange(int layer) const
{
    const int lods = int(m_settings.lodRanges.size());
    return layer < lods ? m_settings.lodRanges[size_t(layer)] : m_settings.extraLayerRanges[size_t(layer - lods)];
}

bool WorldStreamer::inWorld(ChunkCoord c) const
{
    return c.x >= m_settings.minChunk.x && c.x <= m_settings.maxChunk.x && c.z >= m_settings.minChunk.y &&
           c.z <= m_settings.maxChunk.y;
}

ChunkCoord WorldStreamer::chunkAt(const glm::vec3& p) const
{
    return {int(std::floor((p.x - m_settings.origin.x) / m_settings.chunkSize)),
            int(std::floor((p.z - m_settings.origin.y) / m_settings.chunkSize))};
}

float WorldStreamer::distanceToChunk(const glm::vec3& p, ChunkCoord c) const
{
    const float x0 = m_settings.origin.x + float(c.x) * m_settings.chunkSize;
    const float z0 = m_settings.origin.y + float(c.z) * m_settings.chunkSize;
    const float dx = std::max({x0 - p.x, 0.0f, p.x - (x0 + m_settings.chunkSize)});
    const float dz = std::max({z0 - p.z, 0.0f, p.z - (z0 + m_settings.chunkSize)});
    // Most detail is near the ground, so height only counts above rooftop level.
    const float dy = std::max(0.0f, std::abs(p.y) - 60.0f);
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// ---- Background threads -----------------------------------------------------

void WorldStreamer::workerLoop()
{
    for (;;) {
        Job job;
        std::shared_ptr<const ChunkGenerator> generator;
        uint64_t generation = 0;
        {
            std::unique_lock lock(m_mutex);
            m_wake.wait(lock, [this] { return m_stopping || !m_queue.empty(); });
            if (m_stopping)
                return;
            job = m_queue.back();
            m_queue.pop_back();
            m_inFlight.insert(jobKey(job.chunk, job.layer));
            generator = m_generator;
            generation = m_generation;
        }

        Result result{job.chunk, job.layer, generation, {}};
        try {
            result.data = (*generator)(job.chunk, job.layer);
        } catch (const std::exception& e) {
            log::error(std::string("Chunk generation failed: ") + e.what());
        }
        // Store positions relative to the chunk's corner (see MeshData::origin).
        result.data.rebase({m_settings.origin.x + float(job.chunk.x) * m_settings.chunkSize, 0.0f,
                            m_settings.origin.y + float(job.chunk.z) * m_settings.chunkSize});

        std::lock_guard lock(m_mutex);
        if (generation == m_generation)
            m_finished.push_back(std::move(result));
        else
            m_inFlight.erase(jobKey(job.chunk, job.layer)); // made for an old world: drop it
    }
}

// ---- Main thread ------------------------------------------------------------

void WorldStreamer::update(const glm::vec3& cameraPos, const glm::vec3& cameraForward)
{
    const auto start = Clock::now();
    unloadFar(cameraPos);
    scheduleJobs(cameraPos, cameraForward);
    uploadFinished(cameraPos, m_settings.uploadBudgetMs);
    m_lastUpdateMs = msSince(start);
    m_worstUpdateMs = std::max(m_worstUpdateMs, m_lastUpdateMs);
}

void WorldStreamer::scheduleJobs(const glm::vec3& cameraPos, const glm::vec3& cameraForward)
{
    const int lods = int(m_settings.lodRanges.size());
    const int layers = layerCount();
    float maxRange = 0.0f;
    for (int l = 0; l < layers; ++l)
        maxRange = std::max(maxRange, layerRange(l));

    const ChunkCoord centre = chunkAt(cameraPos);
    const int reach = int(std::ceil(maxRange / m_settings.chunkSize)) + 1;
    const glm::vec2 fwd = glm::length(glm::vec2(cameraForward.x, cameraForward.z)) > 1e-4f
                              ? glm::normalize(glm::vec2(cameraForward.x, cameraForward.z))
                              : glm::vec2(0.0f);

    std::vector<Job> jobs;
    std::lock_guard lock(m_mutex);
    for (int z = centre.z - reach; z <= centre.z + reach; ++z)
        for (int x = centre.x - reach; x <= centre.x + reach; ++x) {
            const ChunkCoord c{x, z};
            if (!inWorld(c))
                continue;
            const float d = distanceToChunk(cameraPos, c);
            if (d >= maxRange)
                continue;

            // Chunks behind the camera can wait a little.
            const glm::vec2 mid{m_settings.origin.x + (float(x) + 0.5f) * m_settings.chunkSize,
                                m_settings.origin.y + (float(z) + 0.5f) * m_settings.chunkSize};
            const glm::vec2 toChunk = mid - glm::vec2(cameraPos.x, cameraPos.z);
            const bool behind = d > m_settings.chunkSize && glm::dot(toChunk, fwd) < 0.0f;
            const float base = d * (behind ? 2.5f : 1.0f);

            const auto found = m_loaded.find(key(c));
            for (int l = 0; l < layers; ++l) {
                if (d >= layerRange(l))
                    continue;
                if (found != m_loaded.end() && found->second.layers[size_t(l)])
                    continue;
                if (m_inFlight.count(jobKey(c, l)))
                    continue;
                // The coarsest LOD is cheap and fills holes, so it goes first.
                float priority = base;
                if (l == lods - 1) priority *= 0.4f;
                else if (l >= lods) priority += 40.0f;
                jobs.push_back({c, l, priority});
            }
        }

    // Best job last, so workers can pop_back.
    std::sort(jobs.begin(), jobs.end(), [](const Job& a, const Job& b) { return a.priority > b.priority; });
    // Rebuilt from scratch every frame, so chunks we've flown away from
    // before a worker got to them simply drop out.
    m_queue = std::move(jobs);
    if (!m_queue.empty())
        m_wake.notify_all();
}

void WorldStreamer::uploadFinished(const glm::vec3& cameraPos, float budgetMs)
{
    std::vector<Result> ready;
    {
        std::lock_guard lock(m_mutex);
        ready.swap(m_finished);
    }
    if (ready.empty())
        return;

    // Closest first.
    std::sort(ready.begin(), ready.end(), [&](const Result& a, const Result& b) {
        return distanceToChunk(cameraPos, a.chunk) < distanceToChunk(cameraPos, b.chunk);
    });

    const auto start = Clock::now();
    std::vector<uint64_t> done;
    size_t i = 0;
    for (; i < ready.size(); ++i) {
        if (i > 0 && msSince(start) > budgetMs)
            break; // the rest waits for next frame: no long pauses
        Result& r = ready[i];
        done.push_back(jobKey(r.chunk, r.layer));
        const float d = distanceToChunk(cameraPos, r.chunk);
        if (d > layerRange(r.layer) + m_settings.unloadMargin)
            continue; // we've moved away while it was being built
        LoadedChunk& slot = m_loaded[key(r.chunk)];
        m_coords[key(r.chunk)] = r.chunk;
        slot.layers[size_t(r.layer)] = std::make_unique<Mesh>(r.data);
    }

    std::lock_guard lock(m_mutex);
    for (uint64_t k : done)
        m_inFlight.erase(k);
    for (; i < ready.size(); ++i)
        m_finished.push_back(std::move(ready[i]));
}

void WorldStreamer::unloadFar(const glm::vec3& cameraPos)
{
    for (auto it = m_loaded.begin(); it != m_loaded.end();) {
        const ChunkCoord c = m_coords[it->first];
        const float d = distanceToChunk(cameraPos, c);
        for (int l = 0; l < layerCount(); ++l)
            if (it->second.layers[size_t(l)] && d > layerRange(l) + m_settings.unloadMargin)
                it->second.layers[size_t(l)].reset();
        if (!it->second.any()) {
            m_coords.erase(it->first);
            it = m_loaded.erase(it);
        } else {
            ++it;
        }
    }
}

void WorldStreamer::collectMeshes(const glm::vec3& cameraPos, std::vector<const Mesh*>& out) const
{
    const int lods = int(m_settings.lodRanges.size());
    for (const auto& [k, chunk] : m_loaded) {
        const float d = distanceToChunk(cameraPos, m_coords.at(k));

        // The LOD we'd like: the most detailed one whose range covers this chunk.
        int want = lods - 1;
        for (int l = 0; l < lods; ++l)
            if (d < m_settings.lodRanges[size_t(l)]) {
                want = l;
                break;
            }
        // If it isn't loaded yet, show a coarser one, or failing that a finer one.
        const Mesh* pick = nullptr;
        for (int l = want; l < lods && !pick; ++l)
            pick = chunk.layers[size_t(l)].get();
        for (int l = want - 1; l >= 0 && !pick; --l)
            pick = chunk.layers[size_t(l)].get();
        if (pick && d < m_settings.lodRanges.back() + m_settings.unloadMargin)
            out.push_back(pick);

        for (int l = lods; l < layerCount(); ++l)
            if (const Mesh* m = chunk.layers[size_t(l)].get())
                out.push_back(m);
    }
}

void WorldStreamer::preload(const glm::vec3& pos, float radius, float timeoutSeconds)
{
    const auto start = Clock::now();
    const int lods = int(m_settings.lodRanges.size());
    const ChunkCoord centre = chunkAt(pos);
    const int reach = int(std::ceil(radius / m_settings.chunkSize)) + 1;

    for (;;) {
        unloadFar(pos);
        scheduleJobs(pos, {0.0f, 0.0f, -1.0f});
        uploadFinished(pos, 1e9f);

        bool ready = true;
        for (int z = centre.z - reach; z <= centre.z + reach && ready; ++z)
            for (int x = centre.x - reach; x <= centre.x + reach && ready; ++x) {
                const ChunkCoord c{x, z};
                const float d = distanceToChunk(pos, c);
                if (!inWorld(c) || d >= radius)
                    continue;
                const auto it = m_loaded.find(key(c));
                for (int l = 0; l < layerCount() && ready; ++l) {
                    const bool wanted = l < lods ? (d < layerRange(l) && (l == 0 || d >= layerRange(l - 1)))
                                                 : d < layerRange(l);
                    if (wanted && (it == m_loaded.end() || !it->second.layers[size_t(l)]))
                        ready = false;
                }
            }
        if (ready)
            break;
        if (msSince(start) > timeoutSeconds * 1000.0f) {
            log::warn("World streamer: preload timed out");
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    log::info("World streamer: area ready in " + std::to_string(int(msSince(start))) + " ms");
}

void WorldStreamer::reset(ChunkGenerator generator)
{
    {
        std::lock_guard lock(m_mutex);
        ++m_generation;
        m_generator = std::make_shared<const ChunkGenerator>(std::move(generator));
        m_queue.clear();
        for (const Result& r : m_finished)
            m_inFlight.erase(jobKey(r.chunk, r.layer));
        m_finished.clear();
    }
    m_loaded.clear();
    m_coords.clear();
}

StreamerStats WorldStreamer::stats() const
{
    StreamerStats s;
    s.chunksLoaded = m_loaded.size();
    size_t bytes = 0;
    for (const auto& [k, c] : m_loaded)
        for (const auto& m : c.layers)
            if (m) {
                ++s.meshesLoaded;
                bytes += m->vertexCount() * sizeof(Vertex) + m->triangleCount() * 3 * sizeof(uint32_t);
            }
    s.gpuMegabytes = float(double(bytes) / (1024.0 * 1024.0));
    {
        std::lock_guard lock(m_mutex);
        s.queued = m_queue.size();
        s.readyToUpload = m_finished.size();
        s.generating = m_inFlight.size() - m_finished.size();
    }
    s.lastUpdateMs = m_lastUpdateMs;
    s.worstUpdateMs = m_worstUpdateMs;
    return s;
}

} // namespace redline
