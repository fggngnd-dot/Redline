#include "buildings/KitField.h"

#include "World.h"
#include "WorldMeshes.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <mutex>

namespace sandbox::buildings {

namespace {

std::atomic<bool> g_instancing{false};

struct Entry {
    std::shared_ptr<const std::vector<KitPlacement>> list;
    bool recorded = true;
    uint64_t generation = 0;
};

struct Store {
    std::mutex lock;
    std::map<std::pair<int, int>, Entry> chunks;
    uint64_t generation = 0;
};
Store& store()
{
    static Store s;
    return s;
}

} // namespace

void setKitInstancing(bool on)
{
    static const bool off = [] {
        const char* e = std::getenv("REDLINE_KIT_INSTANCING");
        return e && e[0] == '0';
    }();
    g_instancing = on && !off && facadeKitOn();
}

bool kitInstancing() { return g_instancing.load(std::memory_order_relaxed); }

void publishKitChunk(int chunkX, int chunkZ, std::vector<KitPlacement>&& placements, bool recorded)
{
    Store& s = store();
    auto list = std::make_shared<const std::vector<KitPlacement>>(std::move(placements));
    std::lock_guard<std::mutex> g(s.lock);
    Entry& e = s.chunks[{chunkX, chunkZ}];
    e.list = std::move(list);
    e.recorded = recorded;
    e.generation = ++s.generation;
}

KitField::~KitField()
{
    for (auto& f : m_refetch)
        if (f.valid())
            f.wait();
}

void KitField::clear()
{
    for (auto& f : m_refetch)
        if (f.valid())
            f.wait();
    m_refetch.clear();
    m_refetching.clear();
    m_chunks.clear();
    Store& s = store();
    std::lock_guard<std::mutex> g(s.lock);
    s.chunks.clear();
}

void KitField::update(const World& world, const redline::WorldStreamer& streamer, const glm::vec3& view, float budgetMs)
{
    m_stats = {};
    if (!kitInstancing())
        return;
    const auto start = std::chrono::steady_clock::now();
    const auto& set = streamer.settings();
    const float reach = (set.lodRanges.empty() ? 400.0f : set.lodRanges[0]) + set.lodFadeBand;
    const float keep = reach + 400.0f; // lists kept this far (the streamer's cache may bring a layer back)

    // New and changed lists; drop far ones (from the store too).
    {
        Store& s = store();
        std::lock_guard<std::mutex> g(s.lock);
        for (auto it = s.chunks.begin(); it != s.chunks.end();) {
            const redline::ChunkCoord c{it->first.first, it->first.second};
            if (streamer.distanceToChunk(view, c) > keep) {
                m_chunks.erase(it->first);
                it = s.chunks.erase(it);
                continue;
            }
            Chunk& mine = m_chunks[it->first];
            if (mine.generation != it->second.generation) {
                mine.placements = it->second.list;
                mine.recorded = it->second.recorded;
                mine.generation = it->second.generation;
                mine.ready = false;
            }
            ++it;
        }
    }
    for (auto it = m_chunks.begin(); it != m_chunks.end();)
        it = it->second.generation == 0 ? m_chunks.erase(it) : std::next(it);

    // Finished background builds.
    for (size_t i = 0; i < m_refetch.size();) {
        if (m_refetch[i].wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            m_refetch[i].get();
            m_refetch.erase(m_refetch.begin() + std::ptrdiff_t(i));
            m_refetching.erase(m_refetching.begin() + std::ptrdiff_t(i));
        } else {
            ++i;
        }
    }
    // A chunk drawn at its detailed level with no list (its layer came from the cache after the list
    // was dropped): build its list again in the background, a couple at a time.
    {
        const redline::ChunkCoord at = streamer.chunkAt(view);
        const int r = int(reach / std::max(world.chunkSize(), 1.0f)) + 1;
        for (int dz = -r; dz <= r && m_refetch.size() < 2; ++dz)
            for (int dx = -r; dx <= r && m_refetch.size() < 2; ++dx) {
                const redline::ChunkCoord c{at.x + dx, at.z + dz};
                const std::pair<int, int> key{c.x, c.z};
                if (m_chunks.count(key) || std::find(m_refetching.begin(), m_refetching.end(), key) != m_refetching.end())
                    continue;
                if (!streamer.chunkShown(c) || streamer.shareAtOrFiner(c, view, 0) <= 0.0f)
                    continue;
                m_refetching.push_back(key);
                const World* w = &world;
                m_refetch.push_back(std::async(std::launch::async, [w, c] { (void)buildChunk(*w, c.x, c.z, LayerDetailed); }));
                ++m_stats.refetches;
            }
    }

    // Upload what the chunks need, nearest chunk first.
    std::vector<std::pair<float, Chunk*>> order;
    for (auto& [key, ch] : m_chunks)
        if (!ch.ready && ch.placements)
            order.push_back({streamer.distanceToChunk(view, {key.first, key.second}), &ch});
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    const size_t count = kitVariantCount();
    if (m_meshes.size() < count)
        m_meshes.resize(count);
    bool outOfTime = false;
    const redline::MeshKind kind("world: facade kit copies");
    for (auto& [d, ch] : order) {
        // A chunk the streamer draws at its detailed level now has no walls until its copies are up:
        // those go up whatever the time (the budget is for the ones coming into reach).
        const auto key = std::find_if(m_chunks.begin(), m_chunks.end(), [&](const auto& kv) { return &kv.second == ch; })->first;
        const bool needed = streamer.shareAtOrFiner({key.first, key.second}, view, 0) > 0.0f;
        bool all = true;
        for (const KitPlacement& p : *ch->placements) {
            if (p.variant >= m_meshes.size() || m_meshes[p.variant])
                continue;
            if (outOfTime && !needed) {
                all = false;
                break;
            }
            const redline::MeshData* data = kitVariantData(p.variant);
            if (data && !data->indices.empty()) {
                m_meshes[p.variant] = std::shared_ptr<redline::Mesh>(new redline::Mesh(*data));
                releaseKitVariantData(p.variant);
            }
            // (else nothing is left of it, all mitred away: it stays null and is never drawn)
            if (std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count() > budgetMs)
                outOfTime = true;
        }
        ch->ready = all;
        if (!all)
            ++m_stats.waiting;
    }
    const KitVariantStats vs = kitVariantStats();
    m_stats.variants = vs.variants;
    m_stats.variantTriangles = vs.triangles;
    m_stats.variantBytes = vs.bytes;
    for (const auto& m : m_meshes)
        m_stats.uploaded += m ? 1 : 0;
}

void KitField::draw(const redline::WorldStreamer& streamer, const glm::vec3& view, std::vector<redline::MeshInstance>& out) const
{
    m_stats.chunks = 0;
    m_stats.placements = 0;
    m_stats.drawn = 0;
    if (!kitInstancing())
        return;
    for (const auto& [key, ch] : m_chunks) {
        if (!ch.recorded || !ch.ready || !ch.placements)
            continue;
        ++m_stats.chunks;
        m_stats.placements += ch.placements->size();
        const float share = streamer.shareAtOrFiner({key.first, key.second}, view, 0);
        if (share <= 0.0f)
            continue;
        const float fade = share < 0.999f ? -(1.0f - share) : 0.0f;
        for (const KitPlacement& p : *ch.placements) {
            const redline::Mesh* mesh = p.variant < m_meshes.size() ? m_meshes[p.variant].get() : nullptr;
            if (!mesh)
                continue;
            redline::MeshInstance mi{mesh, glm::mat3(1.0f), p.position, glm::vec4(p.roomSeed, p.roomGlow, 0.0f, 64.0f + kKitUvFlag)};
            mi.fade = fade;
            out.push_back(mi);
            ++m_stats.drawn;
        }
    }
}

} // namespace sandbox::buildings
