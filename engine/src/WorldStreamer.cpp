#include "redline/WorldStreamer.h"
#include "redline/Clusters.h"
#include "redline/Profiler.h"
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
    for (bool l : loaded)
        if (l) return true;
    return false;
}

namespace {
// Cuts a chunk's geometry (positions relative to its corner) into cells x
// cells squares, by each triangle's middle. Each piece gets its own bounds.
std::vector<MeshData> splitMesh(MeshData data, int cells, float chunkSize)
{
    std::vector<MeshData> out;
    if (cells <= 1 || data.empty() || !data.skin.empty()) {
        out.push_back(std::move(data));
        return out;
    }
    const float cell = chunkSize / float(cells);
    const size_t triangles = data.indices.size() / 3;
    std::vector<int> cellOf(triangles);
    std::vector<size_t> count(size_t(cells * cells), 0);
    for (size_t t = 0; t < triangles; ++t) {
        const glm::vec3 c = (data.vertices[data.indices[t * 3]].position + data.vertices[data.indices[t * 3 + 1]].position +
                             data.vertices[data.indices[t * 3 + 2]].position) /
                            3.0f;
        const int cx = std::clamp(int(std::floor(c.x / cell)), 0, cells - 1);
        const int cz = std::clamp(int(std::floor(c.z / cell)), 0, cells - 1);
        cellOf[t] = cz * cells + cx;
        ++count[size_t(cellOf[t])];
    }
    std::vector<uint32_t> remap(data.vertices.size());
    std::vector<int> stamp(data.vertices.size(), -1);
    for (int k = 0; k < cells * cells; ++k) {
        if (count[size_t(k)] == 0)
            continue;
        MeshData part;
        part.origin = data.origin;
        part.indices.reserve(count[size_t(k)] * 3);
        for (size_t t = 0; t < triangles; ++t) {
            if (cellOf[t] != k)
                continue;
            for (int j = 0; j < 3; ++j) {
                const uint32_t v = data.indices[t * 3 + size_t(j)];
                if (stamp[v] != k) {
                    stamp[v] = k;
                    remap[v] = uint32_t(part.vertices.size());
                    part.vertices.push_back(data.vertices[v]);
                    part.bounds.include(data.vertices[v].position + data.origin);
                }
                part.indices.push_back(remap[v]);
            }
        }
        out.push_back(std::move(part));
    }
    return out;
}
} // namespace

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
    const float dy = std::max(0.0f, std::abs(p.y - groundLevel) - 60.0f);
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
        MeshData data;
        const auto buildStart = Clock::now();
        try {
            data = (*generator)(job.chunk, job.layer);
        } catch (const std::exception& e) {
            log::error(std::string("Chunk generation failed: ") + e.what());
        }
        // Store positions relative to the chunk's corner (see MeshData::origin).
        data.rebase({m_settings.origin.x + float(job.chunk.x) * m_settings.chunkSize, 0.0f,
                     m_settings.origin.y + float(job.chunk.z) * m_settings.chunkSize});
        const int split = size_t(job.layer) < m_settings.layerSplit.size() ? m_settings.layerSplit[size_t(job.layer)] : 1;
        const double mb = double(data.vertices.size() * sizeof(GpuVertex) + data.indices.size() * sizeof(uint32_t)) / (1024.0 * 1024.0);
        result.parts = splitMesh(std::move(data), split, m_settings.chunkSize);
        if (m_settings.clusters)
            for (MeshData& part : result.parts)
                buildClusters(part);
        const double ms = msSince(buildStart);

        std::lock_guard lock(m_mutex);
        ++m_built[size_t(job.layer)];
        m_buildMs[size_t(job.layer)] += ms;
        m_builtMB[size_t(job.layer)] += mb;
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
                const uint64_t jk = jobKey(c, l);
                const bool again = !m_rebuild.empty() && m_rebuild.count(jk) != 0;
                if (m_inFlight.count(jk))
                    continue; // (a rebuild waits for the build in flight to land)
                if (found != m_loaded.end() && found->second.loaded[size_t(l)]) {
                    if (!again)
                        continue;
                    m_rebuild.erase(jk);
                    jobs.push_back({c, l, -1.0f}); // the change should show right away
                    continue;
                }
                if (again)
                    m_rebuild.erase(jk); // not loaded: it'll be built fresh anyway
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

void WorldStreamer::rebuild(ChunkCoord c)
{
    for (int l = 0; l < layerCount(); ++l)
        m_rebuild.insert(jobKey(c, l));
}

void WorldStreamer::rebuildAll()
{
    for (const auto& [key, c] : m_coords)
        rebuild(c);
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
        const float d = distanceToChunk(cameraPos, r.chunk);
        if (d > layerRange(r.layer) + m_settings.unloadMargin) {
            done.push_back(jobKey(r.chunk, r.layer));
            continue; // we've moved away while it was being built
        }
        while (r.uploaded < r.parts.size()) {
            MeshData& part = r.parts[r.uploaded++];
            if (!part.empty()) {
                r.made.push_back(std::make_unique<Mesh>(part));
                part = {};
                if (msSince(start) > budgetMs)
                    break;
            }
        }
        if (r.uploaded < r.parts.size())
            break; // the rest of this chunk next frame; what was drawn there stays until then
        done.push_back(jobKey(r.chunk, r.layer));
        LoadedChunk& slot = m_loaded[key(r.chunk)];
        m_coords[key(r.chunk)] = r.chunk;
        slot.layers[size_t(r.layer)] = std::move(r.made);
        slot.loaded[size_t(r.layer)] = true;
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
            if (it->second.loaded[size_t(l)] && d > layerRange(l) + m_settings.unloadMargin) {
                it->second.layers[size_t(l)].clear();
                it->second.loaded[size_t(l)] = false;
            }
        if (!it->second.any()) {
            m_coords.erase(it->first);
            it = m_loaded.erase(it);
        } else {
            ++it;
        }
    }
}

bool WorldStreamer::chunkShown(ChunkCoord c) const
{
    const auto it = m_loaded.find(key(c));
    if (it == m_loaded.end())
        return false;
    for (size_t l = 0; l < m_settings.lodRanges.size(); ++l)
        if (it->second.loaded[l])
            return true;
    return false;
}

void WorldStreamer::collectMeshes(const glm::vec3& cameraPos, std::vector<const Mesh*>& out,
                                  std::vector<std::pair<const Mesh*, float>>* fading) const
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
        int pick = -1;
        for (int l = want; l < lods && pick < 0; ++l)
            if (chunk.loaded[size_t(l)])
                pick = l;
        for (int l = want - 1; l >= 0 && pick < 0; --l)
            if (chunk.loaded[size_t(l)])
                pick = l;
        // Near the end of its range: cross-fade into the next level if that one's ready.
        const float band = m_settings.lodFadeBand;
        if (fading && band > 0.0f && pick == want && want + 1 < lods && chunk.loaded[size_t(want + 1)]) {
            const float t = (d - (m_settings.lodRanges[size_t(want)] - band)) / band;
            if (t > 0.03f && t < 0.97f) {
                for (const auto& m : chunk.layers[size_t(want)])
                    fading->push_back({m.get(), -t});
                for (const auto& m : chunk.layers[size_t(want + 1)])
                    fading->push_back({m.get(), t});
                pick = -1;
            } else if (t >= 0.97f) {
                pick = want + 1;
            }
        }
        if (pick >= 0 && d < m_settings.lodRanges.back() + m_settings.unloadMargin)
            for (const auto& m : chunk.layers[size_t(pick)])
                out.push_back(m.get());

        for (int l = lods; l < layerCount(); ++l)
            for (const auto& m : chunk.layers[size_t(l)])
                out.push_back(m.get());
    }
}

float WorldStreamer::shareAtOrFiner(ChunkCoord c, const glm::vec3& cameraPos, int lod) const
{
    const auto it = m_loaded.find(key(c));
    if (it == m_loaded.end())
        return 0.0f;
    const LoadedChunk& chunk = it->second;
    const int lods = int(m_settings.lodRanges.size());
    const float d = distanceToChunk(cameraPos, c);
    if (d >= m_settings.lodRanges.back() + m_settings.unloadMargin)
        return 0.0f;
    // The same choice as collectMeshes.
    int want = lods - 1;
    for (int l = 0; l < lods; ++l)
        if (d < m_settings.lodRanges[size_t(l)]) {
            want = l;
            break;
        }
    int pick = -1;
    for (int l = want; l < lods && pick < 0; ++l)
        if (chunk.loaded[size_t(l)])
            pick = l;
    for (int l = want - 1; l >= 0 && pick < 0; --l)
        if (chunk.loaded[size_t(l)])
            pick = l;
    const float band = m_settings.lodFadeBand;
    if (band > 0.0f && pick == want && want + 1 < lods && chunk.loaded[size_t(want + 1)]) {
        const float t = (d - (m_settings.lodRanges[size_t(want)] - band)) / band;
        if (t > 0.03f && t < 0.97f)
            return want + 1 <= lod ? 1.0f : want <= lod ? 1.0f - t : 0.0f;
        if (t >= 0.97f)
            pick = want + 1;
    }
    return pick >= 0 && pick <= lod ? 1.0f : 0.0f;
}

void WorldStreamer::collectCoarse(const glm::vec3& cameraPos, int minLod, float coarsestBeyond, std::vector<const Mesh*>& out,
                                  std::vector<const Mesh*>& replaced) const
{
    const int lods = int(m_settings.lodRanges.size());
    minLod = std::clamp(minLod, 0, lods - 1);
    for (const auto& [k, chunk] : m_loaded) {
        const float d = distanceToChunk(cameraPos, m_coords.at(k));
        if (d >= m_settings.lodRanges.back() + m_settings.unloadMargin)
            continue;
        int want = lods - 1;
        for (int l = 0; l < lods; ++l)
            if (d < m_settings.lodRanges[size_t(l)]) {
                want = l;
                break;
            }
        want = std::max(want, d > coarsestBeyond ? lods - 1 : minLod);
        int pick = -1;
        for (int l = want; l < lods && pick < 0; ++l)
            if (chunk.loaded[size_t(l)])
                pick = l;
        if (pick < 0)
            continue; // nothing coarse yet: the probe keeps the finer one
        for (const auto& m : chunk.layers[size_t(pick)])
            out.push_back(m.get());
        for (int l = 0; l < pick; ++l)
            for (const auto& m : chunk.layers[size_t(l)])
                replaced.push_back(m.get());
    }
}

void WorldStreamer::preload(const glm::vec3& pos, float radius, float timeoutSeconds)
{
    // A deliberate wait (teleports, loading a save): named so the hitch log says so.
    profile::Scope scope("area preload");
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
                    if (wanted && (it == m_loaded.end() || !it->second.loaded[size_t(l)]))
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
        for (const auto& layer : c.layers)
            for (const auto& m : layer) {
                ++s.meshesLoaded;
                bytes += m->vertexCount() * sizeof(GpuVertex) + m->triangleCount() * 3 * sizeof(uint32_t);
            }
    s.gpuMegabytes = float(double(bytes) / (1024.0 * 1024.0));
    {
        std::lock_guard lock(m_mutex);
        s.queued = m_queue.size();
        s.readyToUpload = m_finished.size();
        s.generating = m_inFlight.size() - m_finished.size();
        for (size_t l = 0; l < size_t(kMaxLayers) && l < s.built.size(); ++l) {
            s.built[l] = m_built[l];
            s.buildMs[l] = m_buildMs[l];
            s.builtMegabytes[l] = m_builtMB[l];
        }
    }
    s.lastUpdateMs = m_lastUpdateMs;
    s.worstUpdateMs = m_worstUpdateMs;
    return s;
}

} // namespace redline
