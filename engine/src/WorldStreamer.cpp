#include "redline/WorldStreamer.h"
#include "redline/Clusters.h"
#include "redline/Frustum.h"
#include "redline/Profiler.h"
#include "redline/Log.h"
#include "redline/VideoMemoryBudget.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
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
    for (bool p : hasPending)
        if (p) return true;
    return false;
}

namespace {
constexpr double kMB = 1024.0 * 1024.0;
}

uint64_t WorldStreamer::layerBytes(const LayerMeshes& meshes)
{
    uint64_t bytes = 0;
    for (const auto& m : meshes)
        bytes += m->vertexCount() * sizeof(GpuVertex) + m->triangleCount() * 3 * sizeof(uint32_t);
    return bytes;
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
    m_baseLodRanges = m_settings.lodRanges;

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
    useBudget(nullptr);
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
                buildClusters(part, kClusterMinTriangles, m_settings.clusterLevels);
        // Pack each piece for the GPU and reserve its video memory here too
        // (Direct3D 12): the main thread then only records the copy.
        result.prepared.reserve(result.parts.size());
        for (const MeshData& part : result.parts)
            result.prepared.push_back(part.empty() ? nullptr : prepareMeshUpload(part));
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

void WorldStreamer::update(const glm::vec3& cameraPos, const glm::vec3& cameraForward, float dt)
{
    const auto start = Clock::now();
    trackVelocity(cameraPos, dt);
    applyBudget(dt < 0.0f ? 1.0f / 60.0f : dt);
    unloadFar(cameraPos);
    scheduleJobs(cameraPos, cameraForward);
    uploadFinished(cameraPos, m_settings.uploadBudgetMs);
    promoteResident();
    countHoles(cameraPos);
    ++m_tick;
    m_lastUpdateMs = msSince(start);
    m_worstUpdateMs = std::max(m_worstUpdateMs, m_lastUpdateMs);
}

void WorldStreamer::trackVelocity(const glm::vec3& cameraPos, float dt)
{
    const auto now = Clock::now();
    float step = dt;
    if (step < 0.0f)
        step = m_havePosition ? std::chrono::duration<float>(now - m_lastClock).count() : 0.0f;
    m_lastClock = now;
    if (!m_havePosition) {
        m_havePosition = true;
        m_lastPosition = m_predicted = cameraPos;
        m_velocity = glm::vec3(0.0f);
        return;
    }
    if (step > 1e-4f) {
        const glm::vec3 moved = (cameraPos - m_lastPosition) / step;
        if (glm::length(moved) > 1500.0f) {
            m_velocity = glm::vec3(0.0f); // a teleport (or a cut), not a speed
        } else {
            // Smoothed over about a third of a second: camera shake and
            // single slow frames don't throw the prefetch around.
            const float k = 1.0f - std::exp(-step / 0.35f);
            m_velocity += (moved - m_velocity) * k;
        }
    }
    m_lastPosition = cameraPos;
    glm::vec3 ahead = m_velocity * m_settings.prefetchSeconds;
    const float len = glm::length(ahead);
    if (m_settings.prefetchSeconds <= 0.0f || glm::length(m_velocity) < 3.0f)
        ahead = glm::vec3(0.0f); // walking pace: nothing to get ahead of
    else if (len > m_settings.prefetchMaxMetres)
        ahead *= m_settings.prefetchMaxMetres / len;
    m_predicted = cameraPos + ahead;
}

float WorldStreamer::needDistance(const glm::vec3& cameraPos, ChunkCoord c) const
{
    const float d = distanceToChunk(cameraPos, c);
    if (m_predicted == cameraPos)
        return d;
    return std::min(d, distanceToChunk(m_predicted, c));
}

void WorldStreamer::useBudget(VideoMemoryBudget* budget)
{
    if (m_budget)
        m_budget->remove(m_budgetId);
    m_budget = budget;
    m_budgetId = 0;
    if (budget) {
        VideoMemoryBudget::Category cache;
        cache.name = "world cache";
        cache.order = 0; // the cheapest thing to lose
        cache.usedMB = [this] { return double(m_cacheBytes) / kMB; };
        cache.shrink = [this](double want) { return shrinkCache(want); };
        m_budgetId = budget->add(std::move(cache));
    }
}

void WorldStreamer::applyBudget(float dt)
{
    const float before = m_detailScale;
    if (!m_budget || !m_budget->known()) {
        m_cacheLimit = uint64_t(double(m_settings.cacheMegabytesNoBudget) * kMB);
        m_detailScale = 1.0f;
    } else {
        // The cache may take half the room left under the target, so a burst
        // of new chunks still fits.
        const double cacheMB = double(m_cacheBytes) / kMB;
        const double limit = std::clamp(cacheMB + m_budget->headroomMB() * 0.5, 0.0, double(m_settings.cacheMaxMegabytes));
        m_cacheLimit = uint64_t(limit * kMB);
        // Still over with the cache gone: the detailed level pulls in
        // (10% of its reach a second), and eases back out (4% a second)
        // once well under.
        const double pressure = m_budget->pressure();
        if (pressure > 1.0 && m_cacheBytes == 0)
            m_detailScale = std::max(m_settings.minDetailScale, m_detailScale - 0.10f * dt);
        else if (pressure < 0.92)
            m_detailScale = std::min(1.0f, m_detailScale + 0.04f * dt);
    }
    if (m_detailScale != before)
        applyDetailScale();
}

void WorldStreamer::applyDetailScale()
{
    m_settings.lodRanges = m_baseLodRanges;
    if (m_settings.lodRanges.empty())
        return;
    float& detailed = m_settings.lodRanges[0];
    detailed *= m_detailScale;
    if (m_detailCap > 0.0f)
        detailed = std::min(detailed, m_detailCap);
    if (m_settings.lodRanges.size() > 1)
        detailed = std::min(detailed, m_settings.lodRanges[1] - 1.0f);
}

double WorldStreamer::shrinkCache(double megabytes)
{
    const uint64_t before = m_cacheBytes;
    const double want = std::max(0.0, megabytes) * kMB;
    trimCache(want >= double(m_cacheBytes) ? 0 : m_cacheBytes - uint64_t(want));
    return double(before - m_cacheBytes) / kMB;
}

void WorldStreamer::trimCache(uint64_t limitBytes)
{
    if (m_cacheBytes <= limitBytes)
        return;
    // Oldest first.
    std::vector<std::pair<uint64_t, uint64_t>> byAge; // lastUsed, job key
    byAge.reserve(m_cache.size());
    for (const auto& [k, c] : m_cache)
        byAge.push_back({c.lastUsed, k});
    std::sort(byAge.begin(), byAge.end());
    for (const auto& [age, k] : byAge) {
        if (m_cacheBytes <= limitBytes)
            break;
        const auto it = m_cache.find(k);
        m_cacheBytes -= std::min(m_cacheBytes, it->second.bytes);
        m_cache.erase(it);
        ++m_cacheDropped;
    }
    if (m_cache.empty())
        m_cacheBytes = 0;
}

void WorldStreamer::promoteResident()
{
    for (auto it = m_pendingKeys.begin(); it != m_pendingKeys.end();) {
        // (a job key can't be split back: key(c) * kMaxLayers drops the top bits)
        const uint64_t ck = it->second.first;
        const size_t layer = size_t(it->second.second);
        const auto found = m_loaded.find(ck);
        if (found == m_loaded.end() || !found->second.hasPending[layer]) {
            it = m_pendingKeys.erase(it);
            continue;
        }
        LoadedChunk& slot = found->second;
        bool ready = true;
        for (const auto& m : slot.pending[layer])
            if (!m->resident()) {
                ready = false;
                break;
            }
        if (!ready) {
            ++it;
            continue;
        }
        slot.layers[layer] = std::move(slot.pending[layer]); // the old ones go (retired until the GPU is done)
        slot.pending[layer].clear();
        slot.hasPending[layer] = false;
        slot.loaded[layer] = true;
        it = m_pendingKeys.erase(it);
    }
}

void WorldStreamer::countHoles(const glm::vec3& cameraPos)
{
    if (m_settings.lodRanges.empty())
        return;
    const float range = m_settings.lodRanges[0];
    const ChunkCoord centre = chunkAt(cameraPos);
    const int reach = int(std::ceil(range / m_settings.chunkSize)) + 1;
    size_t holes = 0;
    for (int z = centre.z - reach; z <= centre.z + reach; ++z)
        for (int x = centre.x - reach; x <= centre.x + reach; ++x) {
            const ChunkCoord c{x, z};
            if (inWorld(c) && distanceToChunk(cameraPos, c) < range && !chunkShown(c))
                ++holes;
        }
    m_holes = holes;
    if (holes > 0) {
        ++m_holeFrames;
        m_holeChunkFrames += holes;
    }
}

void WorldStreamer::scheduleJobs(const glm::vec3& cameraPos, const glm::vec3& cameraForward)
{
    const int lods = int(m_settings.lodRanges.size());
    const int layers = layerCount();
    float maxRange = 0.0f;
    for (int l = 0; l < layers; ++l)
        maxRange = std::max(maxRange, layerRange(l));

    // Round the camera and round where it's heading (speed-aware prefetch).
    const ChunkCoord here = chunkAt(cameraPos), ahead = chunkAt(m_predicted);
    const int reach = int(std::ceil(maxRange / m_settings.chunkSize)) + 1;
    const float aheadMetres = glm::length(glm::vec2(m_predicted.x - cameraPos.x, m_predicted.z - cameraPos.z));
    // Moving fast, "in front" is where you're going, not where you look
    // (driving while looking round, or the camera turned on the car).
    const glm::vec2 velocity{m_velocity.x, m_velocity.z};
    const glm::vec2 look{cameraForward.x, cameraForward.z};
    const glm::vec2 fwd = glm::length(velocity) > 8.0f ? glm::normalize(velocity)
                          : glm::length(look) > 1e-4f  ? glm::normalize(look)
                                                       : glm::vec2(0.0f);

    struct Restore {
        ChunkCoord chunk;
        int layer;
    };
    std::vector<Restore> restores;
    std::vector<Job> jobs;
    std::unordered_set<uint64_t> seen; // job keys the camera pass looked at (only kept with requests)
    std::lock_guard lock(m_mutex);
    for (int z = std::min(here.z, ahead.z) - reach; z <= std::max(here.z, ahead.z) + reach; ++z)
        for (int x = std::min(here.x, ahead.x) - reach; x <= std::max(here.x, ahead.x) + reach; ++x) {
            const ChunkCoord c{x, z};
            if (!inWorld(c))
                continue;
            const float d = distanceToChunk(cameraPos, c);
            const float dn = needDistance(cameraPos, c);
            if (dn >= maxRange)
                continue;

            // Chunks behind the camera can wait a little.
            const glm::vec2 mid{m_settings.origin.x + (float(x) + 0.5f) * m_settings.chunkSize,
                                m_settings.origin.y + (float(z) + 0.5f) * m_settings.chunkSize};
            const glm::vec2 toChunk = mid - glm::vec2(cameraPos.x, cameraPos.z);
            const bool behind = d > m_settings.chunkSize && glm::dot(toChunk, fwd) < 0.0f;
            float base = d * (behind ? 2.5f : 1.0f);
            // Ones on the way ahead count as about as near as they'll be
            // halfway through the look-ahead.
            if (aheadMetres > 0.0f)
                base = std::min(base, distanceToChunk(m_predicted, c) + aheadMetres * 0.5f);

            const auto found = m_loaded.find(key(c));
            for (int l = 0; l < layers; ++l) {
                if (dn >= layerRange(l))
                    continue;
                const uint64_t jk = jobKey(c, l);
                if (!m_requested.empty())
                    seen.insert(jk); // (the request pass below leaves it to this one)
                const bool again = !m_rebuild.empty() && m_rebuild.count(jk) != 0;
                if (m_inFlight.count(jk))
                    continue; // (a rebuild waits for the build in flight to land)
                if (found != m_loaded.end() && found->second.hasPending[size_t(l)])
                    continue; // built, its copy on the way (a rebuild waits for it to land)
                if (found != m_loaded.end() && found->second.loaded[size_t(l)]) {
                    if (!again)
                        continue;
                    m_rebuild.erase(jk);
                    jobs.push_back({c, l, -1.0f}); // the change should show right away
                    continue;
                }
                if (again)
                    m_rebuild.erase(jk); // not loaded: it'll be built fresh anyway
                else if (m_cache.count(jk)) {
                    restores.push_back({c, l}); // left a moment ago: still on the GPU
                    continue;
                }
                // The coarsest LOD is cheap and fills holes, so it goes first.
                float priority = base;
                if (l == lods - 1) priority *= 0.4f;
                else if (l >= lods) priority += 40.0f;
                if (const auto r = m_requested.find(jk); r != m_requested.end())
                    priority = std::min(priority, requestPriority(r->second));
                jobs.push_back({c, l, priority});
            }
        }

    // Requested ahead of time (setRequests), wherever they are: the next
    // shot of a cutscene across town, where a teleport will land.
    for (const auto& [jk, deadline] : m_requested) {
        if (seen.count(jk) || m_inFlight.count(jk))
            continue;
        const RequestedLayer& rl = m_requestedLayers.at(jk);
        const auto found = m_loaded.find(key(rl.chunk));
        if (found != m_loaded.end() && (found->second.loaded[size_t(rl.layer)] || found->second.hasPending[size_t(rl.layer)]))
            continue;
        if (m_cache.count(jk)) {
            restores.push_back({rl.chunk, rl.layer});
            continue;
        }
        jobs.push_back({rl.chunk, rl.layer, requestPriority(deadline)});
    }

    // Best job last, so workers can pop_back.
    std::sort(jobs.begin(), jobs.end(), [](const Job& a, const Job& b) { return a.priority > b.priority; });
    // Rebuilt from scratch every frame, so chunks we've flown away from
    // before a worker got to them simply drop out.
    m_queue = std::move(jobs);
    if (!m_queue.empty())
        m_wake.notify_all();

    for (const Restore& r : restores) {
        const uint64_t jk = jobKey(r.chunk, r.layer);
        const auto it = m_cache.find(jk);
        LoadedChunk& slot = m_loaded[key(r.chunk)];
        m_coords[key(r.chunk)] = r.chunk;
        slot.layers[size_t(r.layer)] = std::move(it->second.meshes);
        slot.loaded[size_t(r.layer)] = true;
        m_cacheBytes -= std::min(m_cacheBytes, it->second.bytes);
        m_cache.erase(it);
        ++m_cacheHits;
    }
}

float WorldStreamer::requestPriority(float deadline)
{
    // In the same units as the camera's own jobs (metres away): a layer
    // needed right now counts as one 30 m away, one needed in 4 s as one
    // ~510 m away, so what's round the camera still comes first.
    return 30.0f + std::max(0.0f, deadline) * 120.0f;
}

void WorldStreamer::setRequests(std::vector<StreamRequest> requests)
{
    m_requested.clear();
    m_requestedLayers.clear();
    const int layers = layerCount();
    for (const StreamRequest& r : requests) {
        if (!inWorld(r.chunk) || r.layer < 0 || r.layer >= layers)
            continue;
        const uint64_t jk = jobKey(r.chunk, r.layer);
        const auto [it, fresh] = m_requested.try_emplace(jk, r.deadline);
        if (!fresh)
            it->second = std::min(it->second, r.deadline);
        m_requestedLayers[jk] = {r.chunk, r.layer};
    }
    m_requestList = std::move(requests);
}

RequestStats WorldStreamer::requestStats(const std::vector<StreamRequest>& requests) const
{
    RequestStats st;
    std::unordered_set<uint64_t> counted;
    const int layers = layerCount();
    std::lock_guard lock(m_mutex);
    for (const StreamRequest& r : requests) {
        if (!inWorld(r.chunk) || r.layer < 0 || r.layer >= layers)
            continue;
        const uint64_t jk = jobKey(r.chunk, r.layer);
        if (!counted.insert(jk).second)
            continue;
        ++st.requested;
        const auto it = m_loaded.find(key(r.chunk));
        if (it != m_loaded.end() && it->second.loaded[size_t(r.layer)])
            ++st.loaded;
        else if (m_inFlight.count(jk) || (it != m_loaded.end() && it->second.hasPending[size_t(r.layer)]))
            ++st.building;
    }
    return st;
}

float WorldStreamer::readiness(const std::vector<StreamRequest>& requests) const
{
    const RequestStats st = requestStats(requests);
    return st.requested == 0 ? 1.0f : float(st.loaded) / float(st.requested);
}

void WorldStreamer::wantedFrom(const StreamView& view, float deadline, std::vector<StreamRequest>& out, float around) const
{
    const int lods = int(m_settings.lodRanges.size());
    const int layers = layerCount();
    if (lods == 0)
        return;
    float maxRange = 0.0f;
    for (int l = 0; l < layers; ++l)
        maxRange = std::max(maxRange, layerRange(l));

    // The camera's view volume, out to the farthest level (a little wider
    // than the lens: the operator's sway, shadows and reflections of what's
    // just off screen).
    glm::vec3 fwd = view.forward;
    if (glm::length(fwd) < 1e-5f)
        fwd = {0.0f, 0.0f, -1.0f};
    fwd = glm::normalize(fwd);
    const glm::vec3 up = std::abs(fwd.y) > 0.98f ? glm::vec3(0.0f, 0.0f, -1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const float fov = glm::radians(std::clamp(view.fovYDegrees * 1.25f + 6.0f, 10.0f, 170.0f));
    const glm::mat4 proj = glm::perspective(fov, std::max(0.1f, view.aspect) * 1.1f, 0.5f, maxRange + 200.0f);
    const Frustum frustum(proj * glm::lookAt(view.position, view.position + fwd, up));

    // distanceToChunk with the view's own ground level.
    auto distanceTo = [&](ChunkCoord c) {
        const float x0 = m_settings.origin.x + float(c.x) * m_settings.chunkSize;
        const float z0 = m_settings.origin.y + float(c.z) * m_settings.chunkSize;
        const float dx = std::max({x0 - view.position.x, 0.0f, view.position.x - (x0 + m_settings.chunkSize)});
        const float dz = std::max({z0 - view.position.z, 0.0f, view.position.z - (z0 + m_settings.chunkSize)});
        const float dy = std::max(0.0f, std::abs(view.position.y - view.groundLevel) - 60.0f);
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    };
    const float roundCamera = std::max(around, m_settings.chunkSize * 0.75f);
    const ChunkCoord centre = chunkAt(view.position);
    const int reach = int(std::ceil(maxRange / m_settings.chunkSize)) + 1;
    for (int z = centre.z - reach; z <= centre.z + reach; ++z)
        for (int x = centre.x - reach; x <= centre.x + reach; ++x) {
            const ChunkCoord c{x, z};
            if (!inWorld(c))
                continue;
            const float d = distanceTo(c);
            if (d >= maxRange)
                continue;
            if (d > roundCamera) {
                // Ground to the tops of the tallest towers (and a hill under them).
                Bounds box;
                box.min = {m_settings.origin.x + float(x) * m_settings.chunkSize, view.groundLevel - 80.0f,
                           m_settings.origin.y + float(z) * m_settings.chunkSize};
                box.max = box.min + glm::vec3(m_settings.chunkSize, 680.0f, m_settings.chunkSize);
                if (!frustum.intersects(box))
                    continue;
            }
            // The level collectMeshes would pick, and the next one in its cross-fade band.
            int want = lods - 1;
            for (int l = 0; l < lods; ++l)
                if (d < m_settings.lodRanges[size_t(l)]) {
                    want = l;
                    break;
                }
            if (d < m_settings.lodRanges.back() + m_settings.unloadMargin)
                out.push_back({c, want, deadline});
            if (m_settings.lodFadeBand > 0.0f && want + 1 < lods && d > m_settings.lodRanges[size_t(want)] - m_settings.lodFadeBand)
                out.push_back({c, want + 1, deadline});
            for (int l = lods; l < layers; ++l)
                if (d < layerRange(l))
                    out.push_back({c, l, deadline});
        }
}

void WorldStreamer::rebuild(ChunkCoord c)
{
    for (int l = 0; l < layerCount(); ++l) {
        const uint64_t jk = jobKey(c, l);
        m_rebuild.insert(jk);
        // A cached copy is out of date now.
        const auto it = m_cache.find(jk);
        if (it != m_cache.end()) {
            m_cacheBytes -= std::min(m_cacheBytes, it->second.bytes);
            m_cache.erase(it);
        }
    }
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
    bool handed = false;
    for (; i < ready.size(); ++i) {
        if (i > 0 && msSince(start) > budgetMs)
            break; // the rest waits for next frame: no long pauses
        Result& r = ready[i];
        const uint64_t jk = jobKey(r.chunk, r.layer);
        done.push_back(jk);
        const float d = needDistance(cameraPos, r.chunk);
        if (d > layerRange(r.layer) + m_settings.unloadMargin && !isRequested(jk))
            continue; // we've moved away while it was being built (its prepared uploads are given back)
        LoadedChunk& slot = m_loaded[key(r.chunk)];
        m_coords[key(r.chunk)] = r.chunk;
        const size_t l = size_t(r.layer);
        LayerMeshes fresh;
        bool resident = true;
        static const char* const kLayerKinds[] = {"world: detailed chunks", "world: mid chunks", "world: far chunks",
                                                  "world: extra chunk layers"};
        MeshKind kind(kLayerKinds[std::min<size_t>(l, 3)]);
        for (size_t k = 0; k < r.parts.size(); ++k) {
            if (r.parts[k].empty())
                continue;
            std::unique_ptr<PreparedUpload> prepared = k < r.prepared.size() ? std::move(r.prepared[k]) : nullptr;
            fresh.push_back(std::make_unique<Mesh>(r.parts[k], std::move(prepared)));
            resident = resident && fresh.back()->resident();
            handed = true;
        }
        if (const auto cached = m_cache.find(jk); cached != m_cache.end()) {
            m_cacheBytes -= std::min(m_cacheBytes, cached->second.bytes);
            m_cache.erase(cached); // (built again while a copy waited: the new one wins)
        }
        if (resident) {
            slot.layers[l] = std::move(fresh);
            slot.loaded[l] = true;
            slot.pending[l].clear();
            slot.hasPending[l] = false;
        } else {
            // Its copy is on the way: whatever was there stays drawn until it lands.
            slot.pending[l] = std::move(fresh);
            slot.hasPending[l] = true;
            m_pendingKeys[jk] = {key(r.chunk), r.layer};
        }
    }
    if (handed)
        flushMeshUploads(); // start the copies now rather than with the frame
    m_lastUploadMs = msSince(start);
    m_worstUploadMs = std::max(m_worstUploadMs, m_lastUploadMs);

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
        const float d = needDistance(cameraPos, c);
        LoadedChunk& slot = it->second;
        for (int l = 0; l < layerCount(); ++l) {
            // (Under a detail cap, setDetailCap, the detailed level goes into the cache right past
            // it: nothing of it can be seen, and the budget may then take it back.)
            const float margin = l == 0 && m_detailCap > 0.0f ? 0.0f : m_settings.unloadMargin;
            if (d <= layerRange(l) + margin)
                continue;
            const size_t li = size_t(l);
            const uint64_t jk = jobKey(c, l);
            if (isRequested(jk))
                continue; // asked for ahead of time: stays while it's on the list
            if (slot.hasPending[li]) {
                slot.pending[li].clear();
                slot.hasPending[li] = false;
                m_pendingKeys.erase(jk);
            }
            if (!slot.loaded[li])
                continue;
            // Kept on the GPU for a while in case we come back (most recent last to go).
            const uint64_t bytes = layerBytes(slot.layers[li]);
            if (m_cacheLimit > 0 && bytes > 0 && bytes <= m_cacheLimit) {
                Cached& entry = m_cache[jk];
                m_cacheBytes -= std::min(m_cacheBytes, entry.bytes);
                entry.meshes = std::move(slot.layers[li]);
                entry.bytes = bytes;
                entry.lastUsed = m_tick;
                m_cacheBytes += bytes;
            }
            slot.layers[li].clear();
            slot.loaded[li] = false;
        }
        if (!slot.any()) {
            m_coords.erase(it->first);
            it = m_loaded.erase(it);
        } else {
            ++it;
        }
    }
    trimCache(m_cacheLimit);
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
            if (d < layerRange(l) + m_settings.unloadMargin) // (prefetched ahead: not yet)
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

float WorldStreamer::areaReady(const glm::vec3& pos, float radius) const
{
    const int lods = int(m_settings.lodRanges.size());
    const ChunkCoord centre = chunkAt(pos);
    const int reach = int(std::ceil(radius / m_settings.chunkSize)) + 1;
    int wantedCount = 0, haveCount = 0;
    for (int z = centre.z - reach; z <= centre.z + reach; ++z)
        for (int x = centre.x - reach; x <= centre.x + reach; ++x) {
            const ChunkCoord c{x, z};
            const float d = distanceToChunk(pos, c);
            if (!inWorld(c) || d >= radius)
                continue;
            const auto it = m_loaded.find(key(c));
            for (int l = 0; l < layerCount(); ++l) {
                const bool wanted = l < lods ? (d < layerRange(l) && (l == 0 || d >= layerRange(l - 1)))
                                             : d < layerRange(l);
                if (!wanted)
                    continue;
                ++wantedCount;
                if (it != m_loaded.end() && it->second.loaded[size_t(l)])
                    ++haveCount;
            }
        }
    return wantedCount > 0 ? float(haveCount) / float(wantedCount) : 1.0f;
}

void WorldStreamer::jumped(const glm::vec3& pos)
{
    // A jump, not a journey: no velocity to carry over.
    m_havePosition = false;
    trackVelocity(pos, 0.0f);
}

void WorldStreamer::preload(const glm::vec3& pos, float radius, float timeoutSeconds)
{
    // A deliberate wait (teleports, loading a save): named so the hitch log says so.
    profile::Scope scope("area preload");
    const auto start = Clock::now();
    jumped(pos);

    for (;;) {
        unloadFar(pos);
        scheduleJobs(pos, {0.0f, 0.0f, -1.0f});
        uploadFinished(pos, 1e9f);
        promoteResident();

        const float ready = areaReady(pos, radius);
        if (ready >= 1.0f)
            break;
        if (whilePreloading)
            whilePreloading(ready);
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
    m_pendingKeys.clear();
    m_cache.clear();
    m_cacheBytes = 0;
    m_havePosition = false;
    m_requested.clear();
    m_requestedLayers.clear();
    m_requestList.clear();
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
    s.lastUploadMs = m_lastUploadMs;
    s.worstUploadMs = m_worstUploadMs;
    s.holes = m_holes;
    s.holeFrames = m_holeFrames;
    s.holeChunkFrames = m_holeChunkFrames;
    s.waitingForCopy = m_pendingKeys.size();
    s.cachedLayers = m_cache.size();
    s.cacheMegabytes = float(double(m_cacheBytes) / kMB);
    s.cacheLimitMegabytes = float(double(m_cacheLimit) / kMB);
    s.cacheHits = m_cacheHits;
    s.cacheDropped = m_cacheDropped;
    s.detailScale = m_detailScale;
    s.speed = glm::length(m_velocity);
    s.prefetchMetres = glm::length(m_predicted - m_lastPosition);
    return s;
}

} // namespace redline
