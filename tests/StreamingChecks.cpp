// Headless checks of hitch-free streaming and the video memory budget
// (perf round 2, milestone Q1), no window or graphics card:
//
//   * RangeAllocator (geometry heaps, the upload ring): thousands of random
//     allocations and frees against a byte map: never overlapping, always
//     aligned, freed pieces merge back into one;
//   * VideoMemoryBudget: the target under Windows' budget, categories asked
//     to shrink cheapest first and only for what's over;
//   * WorldStreamer with a stand-in renderer whose copies land when the
//     check says so:
//       - a layer whose copy hasn't landed is never drawn, and the old one
//         stays drawn through a rebuild until the new one has;
//       - layers that leave their range wait in the cache and come back
//         without being built again; the budget empties the cache first;
//       - under pressure with the cache gone the detailed reach pulls in,
//         then eases back out;
//       - moving fast, chunks ahead are built before the camera gets there;
//         a teleport is not a speed;
//       - no holes once loaded, standing still;
//       - a teleport (12-26 night playtest: 990 ms in one frame) loads over
//         frames: no update() spends much more than the upload budget, and
//         areaReady() says when it's all in, as preload() would.
//
// Run RedlineStreamingChecks; non-zero exit if any check failed.

#include "redline/Mesh.h"
#include "redline/RangeAllocator.h"
#include "redline/Textures.h"
#include "redline/VideoMemoryBudget.h"
#include "redline/WorldStreamer.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <cstdio>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

using namespace redline;

namespace {

int g_failed = 0;
int g_passed = 0;

void check(bool ok, const std::string& what)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    (ok ? g_passed : g_failed)++;
}

// ---- RangeAllocator ----------------------------------------------------------

void rangeAllocatorChecks()
{
    constexpr uint64_t kSize = 1 << 20;
    RangeAllocator ranges(kSize);
    std::vector<uint8_t> owner(kSize, 0); // 0 = free, else which allocation (mod 255) + 1
    struct Piece {
        uint64_t offset, bytes;
    };
    std::map<uint64_t, Piece> live;
    std::mt19937 rng(7);
    bool overlap = false, misaligned = false, outside = false, usedRight = true;
    uint64_t expectUsed = 0;
    int made = 0, failed = 0;
    for (int step = 0; step < 20000; ++step) {
        const bool alloc = live.empty() || (rng() % 100) < 55;
        if (alloc) {
            const uint64_t bytes = 1 + rng() % 9000;
            const uint64_t align = uint64_t(1) << (rng() % 10); // 1..512
            const uint64_t at = ranges.allocate(bytes, align);
            if (at == RangeAllocator::kInvalid) {
                ++failed;
                continue;
            }
            ++made;
            if (at % align != 0)
                misaligned = true;
            if (at + bytes > kSize) {
                outside = true;
                continue;
            }
            for (uint64_t b = at; b < at + bytes; ++b) {
                if (owner[b])
                    overlap = true;
                owner[b] = 1;
            }
            live[at] = {at, bytes};
            expectUsed += bytes;
        } else {
            auto it = live.begin();
            std::advance(it, rng() % live.size());
            for (uint64_t b = it->second.offset; b < it->second.offset + it->second.bytes; ++b)
                owner[b] = 0;
            expectUsed -= it->second.bytes;
            ranges.free(it->first);
            live.erase(it);
        }
        if (ranges.used() != expectUsed)
            usedRight = false;
    }
    check(made > 5000, "range allocator: " + std::to_string(made) + " allocations made (" + std::to_string(failed) + " didn't fit)");
    check(!overlap, "range allocator: no two pieces overlap");
    check(!misaligned, "range allocator: every piece aligned as asked");
    check(!outside, "range allocator: every piece inside the block");
    check(usedRight, "range allocator: used() matches the pieces handed out");
    for (const auto& [at, p] : live)
        ranges.free(at);
    check(ranges.empty() && ranges.used() == 0, "range allocator: empty after freeing everything");
    check(ranges.freePieces() == 1 && ranges.largestFree() == kSize,
          "range allocator: freed pieces merge back into one (" + std::to_string(ranges.freePieces()) + " free pieces)");
    ranges.free(12345); // unknown: ignored
    check(ranges.freePieces() == 1, "range allocator: freeing an unknown offset changes nothing");

    // Best fit: a small piece goes into the small gap, not the big one.
    RangeAllocator fit(1000);
    const uint64_t a = fit.allocate(100, 1), b = fit.allocate(50, 1), c = fit.allocate(100, 1);
    (void)c;
    fit.free(b); // a 50-byte gap at 100, and 750 free at the end
    const uint64_t small = fit.allocate(40, 1);
    check(a == 0 && small == 100, "range allocator: best fit fills the small gap first");
    check(fit.allocate(2000, 1) == RangeAllocator::kInvalid, "range allocator: too big = kInvalid");
}

// ---- VideoMemoryBudget -------------------------------------------------------

void budgetChecks()
{
    VideoMemoryBudget budget;
    budget.update(0.0, 0.0);
    check(!budget.known() && budget.pressure() == 0.0, "budget: unknown without numbers (OpenGL)");

    std::vector<std::string> asked;
    double cacheMB = 300.0, tilesMB = 200.0;
    VideoMemoryBudget::Category tiles{"tiles", 1, [&] { return tilesMB; }, [&](double want) {
                                          asked.push_back("tiles");
                                          const double f = std::min(want, tilesMB);
                                          tilesMB -= f;
                                          return f;
                                      }};
    VideoMemoryBudget::Category cache{"cache", 0, [&] { return cacheMB; }, [&](double want) {
                                          asked.push_back("cache");
                                          const double f = std::min(want, cacheMB);
                                          cacheMB -= f;
                                          return f;
                                      }};
    budget.add(tiles);
    const int cacheId = budget.add(cache);

    // An 8 GB card: Windows gives the game about 7.4 GB.
    budget.update(5000.0, 7400.0);
    check(budget.known(), "budget: known with numbers");
    check(std::abs(budget.targetMB() - (7400.0 - 370.0)) < 1e-6, "budget: target = budget less 5% (more than the 320 MB floor)");
    check(asked.empty(), "budget: nobody asked to shrink under the target");
    check(budget.headroomMB() > 2000.0, "budget: headroom left under the target");

    budget.update(7030.0 + 100.0, 7400.0); // 100 MB over
    check(asked.size() == 1 && asked[0] == "cache", "budget: the cheapest category is asked first");
    check(std::abs(cacheMB - 200.0) < 1e-6 && tilesMB == 200.0, "budget: only what is over is freed (100 MB from the cache)");

    asked.clear();
    budget.update(7030.0 + 450.0, 7400.0); // 450 over: cache 200, then tiles 200, 50 short
    check(asked.size() == 2 && asked[1] == "tiles", "budget: the next category is asked once the first is empty");
    check(cacheMB == 0.0 && tilesMB == 0.0, "budget: both gave all they had");
    check(budget.pressure() > 1.0, "budget: pressure past 1 while over");

    budget.remove(cacheId);
    check(budget.summary().find("cache") == std::string::npos && budget.summary().find("tiles") != std::string::npos,
          "budget: a removed category is gone from the summary");

    VideoMemoryBudget small;
    small.update(1000.0, 2000.0);
    check(std::abs(small.targetMB() - (2000.0 - 320.0)) < 1e-6, "budget: small cards keep the 320 MB reserve");
}

// ---- A stand-in renderer -----------------------------------------------------

std::atomic<uint64_t> g_landed{0};    // copies up to this ticket have landed
std::atomic<uint64_t> g_tickets{0};   // tickets given out by finish()
std::atomic<int> g_prepared{0};       // prepare() calls (any thread)
std::atomic<int> g_preparedLive{0};   // prepared uploads not yet finished or thrown away
bool g_holdCopies = false;            // true: copies land only when the check says
int g_finishCostUs = 0;               // finish() takes this long (a real copy's main-thread cost)

class FakeGpu final : public GpuMesh {
public:
    explicit FakeGpu(uint64_t t) : ticket(t) {}
    void updateVertices(const Vertex*, size_t) override {}
    bool resident() const override { return ticket == 0 || g_landed.load() >= ticket; }
    uint64_t ticket;
};

class FakePrepared final : public PreparedUpload {
public:
    FakePrepared() { ++g_preparedLive; }
    ~FakePrepared() override { --g_preparedLive; }
};

class FakeUploader final : public MeshUploader {
public:
    std::unique_ptr<GpuMesh> upload(const MeshData&, MeshUsage) override { return std::make_unique<FakeGpu>(0); }
    std::unique_ptr<PreparedUpload> prepare(const MeshData&) override
    {
        ++g_prepared;
        return std::make_unique<FakePrepared>();
    }
    std::unique_ptr<GpuMesh> finish(std::unique_ptr<PreparedUpload> p) override
    {
        if (!dynamic_cast<FakePrepared*>(p.get()))
            return nullptr;
        if (g_finishCostUs > 0) {
            // Busy, not asleep: a sleep on Windows lasts up to a timer tick (~15 ms), whatever it asked for (this
            // check's 12-27 red on Windows CI: worst 17 ms).
            const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(g_finishCostUs);
            while (std::chrono::steady_clock::now() < until) {
            }
        }
        return std::make_unique<FakeGpu>(++g_tickets);
    }
    void flushPrepared() override
    {
        ++flushes;
        if (!g_holdCopies)
            g_landed = g_tickets.load();
    }
    int flushes = 0;
};

// Chunks built so far, by (x, z, layer).
std::mutex g_builtLock;
std::map<std::tuple<int, int, int>, int> g_built;

int builtCount(ChunkCoord c, int layer)
{
    std::lock_guard lock(g_builtLock);
    const auto it = g_built.find({c.x, c.z, layer});
    return it == g_built.end() ? 0 : it->second;
}

int totalBuilt()
{
    std::lock_guard lock(g_builtLock);
    int n = 0;
    for (const auto& [k, v] : g_built)
        n += v;
    return n;
}

MeshData quadChunk(ChunkCoord c, int layer)
{
    {
        std::lock_guard lock(g_builtLock);
        ++g_built[{c.x, c.z, layer}];
    }
    MeshData m;
    const float s = 100.0f;
    const glm::vec3 o{float(c.x) * s, float(layer), float(c.z) * s};
    for (int k = 0; k < 4; ++k) {
        Vertex v{};
        v.position = o + glm::vec3(k & 1 ? s : 0.0f, 0.0f, k & 2 ? s : 0.0f);
        v.normal = {0.0f, 1.0f, 0.0f};
        m.vertices.push_back(v);
        m.bounds.include(v.position);
    }
    m.indices = {0, 2, 1, 1, 2, 3};
    return m;
}

StreamerSettings testSettings()
{
    StreamerSettings s;
    s.chunkSize = 100.0f;
    s.lodRanges = {150.0f, 400.0f};
    s.unloadMargin = 20.0f;
    s.workerThreads = 2;
    s.minChunk = {-60, -60};
    s.maxChunk = {60, 60};
    s.clusters = false;
    s.uploadBudgetMs = 50.0f;
    s.prefetchSeconds = 1.5f;
    s.prefetchMaxMetres = 450.0f;
    s.cacheMegabytesNoBudget = 64.0f;
    return s;
}

// Updates (dt = `dt`) until `done` or 5 s pass.
template <typename F>
bool pump(WorldStreamer& w, const glm::vec3& at, float dt, F done)
{
    const auto start = std::chrono::steady_clock::now();
    for (;;) {
        w.update(at, {0.0f, 0.0f, -1.0f}, dt);
        if (done())
            return true;
        if (std::chrono::steady_clock::now() - start > std::chrono::seconds(5))
            return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

size_t drawn(const WorldStreamer& w, const glm::vec3& at)
{
    std::vector<const Mesh*> out;
    w.collectMeshes(at, out);
    return out.size();
}

bool everyDrawnResident(const WorldStreamer& w, const glm::vec3& at)
{
    std::vector<const Mesh*> out;
    w.collectMeshes(at, out);
    for (const Mesh* m : out)
        if (!m->resident())
            return false;
    return true;
}

void streamerChecks()
{
    FakeUploader uploader;
    setMeshUploader(&uploader);
    const glm::vec3 home{50.0f, 2.0f, 50.0f}; // middle of chunk (0, 0)

    // --- Copies that haven't landed are never drawn ---
    {
        g_holdCopies = true;
        WorldStreamer w(testSettings(), quadChunk);
        const bool handed = pump(w, home, 0.0f, [&] { return w.stats().waitingForCopy >= 9; });
        check(handed, "streamer: built layers are handed over and wait for their copies (" +
                          std::to_string(w.stats().waitingForCopy) + " waiting)");
        check(g_prepared.load() > 0, "streamer: uploads are prepared on the worker threads");
        check(drawn(w, home) == 0, "streamer: nothing is drawn before its copy lands");
        check(!w.chunkShown({0, 0}) && w.holesNow() > 0, "streamer: the chunk under the camera counts as a hole meanwhile");
        g_landed = g_tickets.load();
        pump(w, home, 0.0f, [&] { return w.holesNow() == 0 && w.stats().waitingForCopy == 0; });
        check(w.chunkShown({0, 0}) && drawn(w, home) > 0, "streamer: drawn once the copies land");
        check(everyDrawnResident(w, home), "streamer: everything drawn is resident");
        const size_t holeFrames = w.stats().holeFrames;
        for (int k = 0; k < 20; ++k)
            w.update(home, {0.0f, 0.0f, -1.0f}, 0.016f);
        check(w.holesNow() == 0 && w.stats().holeFrames == holeFrames, "streamer: standing still, no new hole frames");

        // A rebuild: the old meshes stay drawn until the new ones have landed.
        std::vector<const Mesh*> before;
        w.collectMeshes(home, before);
        const int builds = builtCount({0, 0}, 0);
        w.rebuild({0, 0});
        const bool rebuilt = pump(w, home, 0.0f, [&] { return builtCount({0, 0}, 0) > builds && w.stats().waitingForCopy > 0; });
        std::vector<const Mesh*> during;
        w.collectMeshes(home, during);
        check(rebuilt && during == before, "streamer: through a rebuild the old meshes stay drawn until the copy lands");
        // (Every copy lands as soon as it's asked for: the rest of the rebuilt chunk's layers may only be
        // handed over after this, and a ticket past g_landed would wait for ever.)
        pump(w, home, 0.0f, [&] {
            g_landed = g_tickets.load();
            return w.stats().waitingForCopy == 0;
        });
        std::vector<const Mesh*> after;
        w.collectMeshes(home, after);
        check(after != before && everyDrawnResident(w, home), "streamer: then the new ones replace them");
        g_holdCopies = false;
    }
    check(g_preparedLive.load() == 0, "streamer: no prepared upload is left behind (finished or given back)");

    // --- The cache: leave and come back without building again ---
    {
        WorldStreamer w(testSettings(), quadChunk);
        pump(w, home, 0.0f, [&] { return w.holesNow() == 0 && w.stats().queued == 0 && w.stats().generating == 0; });
        const int builtHome = builtCount({0, 0}, 0);
        const glm::vec3 away{50.0f + 3000.0f, 2.0f, 50.0f};
        pump(w, away, 0.0f, [&] { return w.holesNow() == 0; });
        const StreamerStats left = w.stats();
        check(left.cachedLayers > 0 && left.cacheMegabytes > 0.0f,
              "streamer: layers that left their range wait in the cache (" + std::to_string(left.cachedLayers) + ")");
        check(left.cacheMegabytes <= 64.0f + 1e-3f, "streamer: the cache keeps to its limit without a budget");
        pump(w, home, 0.0f, [&] { return w.holesNow() == 0; });
        check(w.stats().cacheHits > 0, "streamer: coming back takes them from the cache (" + std::to_string(w.stats().cacheHits) + " hits)");
        check(builtCount({0, 0}, 0) == builtHome, "streamer: the chunk under the camera wasn't built again");

        // Rebuild drops a cached copy (it's out of date).
        pump(w, away, 0.0f, [&] { return w.holesNow() == 0; });
        const size_t cachedBefore = w.stats().cachedLayers;
        w.rebuild({0, 0});
        check(w.stats().cachedLayers < cachedBefore, "streamer: rebuild() throws out a cached copy");

        // The budget asks the cache first.
        VideoMemoryBudget budget;
        w.useBudget(&budget);
        budget.update(1000.0, 7400.0);
        w.update(away, {0.0f, 0.0f, -1.0f}, 0.016f);
        check(w.stats().cacheLimitMegabytes > 64.0f, "streamer: with room under the budget the cache may grow");
        const float cached = w.stats().cacheMegabytes;
        budget.update(7400.0, 7400.0); // over the target
        check(cached > 0.0f && w.stats().cacheMegabytes == 0.0f && budget.freedMB() > 0.0,
              "streamer: over budget, the cache is given back first");
        check(budget.summary().find("world cache") != std::string::npos, "streamer: the cache is listed in the budget");

        // Still over with the cache gone: the detailed reach pulls in.
        const float full = w.settings().lodRanges[0];
        for (int k = 0; k < 10; ++k) {
            budget.update(7400.0, 7400.0);
            w.update(away, {0.0f, 0.0f, -1.0f}, 1.0f);
        }
        const float pulled = w.settings().lodRanges[0];
        check(pulled < full * 0.7f && pulled >= full * 0.6f - 1e-3f,
              "streamer: under pressure the detailed reach pulls in (" + std::to_string(int(full)) + " -> " +
                  std::to_string(int(pulled)) + " m, never below 60%)");
        w.setLodRange(0, 160.0f);
        check(std::abs(w.settings().lodRanges[0] - 160.0f * w.stats().detailScale) < 1e-3f,
              "streamer: setLodRange keeps the pressure scale");
        w.setLodRange(0, 150.0f);
        for (int k = 0; k < 30; ++k) {
            budget.update(3000.0, 7400.0);
            w.update(away, {0.0f, 0.0f, -1.0f}, 1.0f);
        }
        check(std::abs(w.settings().lodRanges[0] - 150.0f) < 1e-3f, "streamer: with room again it eases back out to full reach");
        w.useBudget(nullptr);
        check(budget.summary().empty(), "streamer: useBudget(nullptr) leaves the budget");
    }

    // --- Prefetch: chunks ahead are built before the camera gets there ---
    {
        WorldStreamer w(testSettings(), quadChunk);
        w.preload(home, 160.0f, 5.0f);
        // Drive east at 60 m/s (216 km/h) in 1/60 s steps for half a second.
        glm::vec3 at = home;
        for (int k = 0; k < 30; ++k) {
            at.x += 1.0f;
            w.update(at, {1.0f, 0.0f, 0.0f}, 1.0f / 60.0f);
        }
        const StreamerStats st = w.stats();
        check(st.speed > 40.0f && st.speed < 61.0f, "streamer: speed tracked (" + std::to_string(int(st.speed)) + " m/s)");
        check(st.prefetchMetres > 60.0f, "streamer: looks ahead (" + std::to_string(int(st.prefetchMetres)) + " m)");
        // A chunk 5 over (x 500-600 m): past the camera's 400 m reach, inside the prediction's.
        const ChunkCoord ahead{5, 0};
        const bool fetched = pump(w, at, 0.0f, [&] { return builtCount(ahead, 1) > 0; });
        check(fetched && w.distanceToChunk(at, ahead) > 400.0f, "streamer: a chunk ahead, out of the camera's reach, is built early");
        const ChunkCoord behind{-5, 0};
        check(builtCount(behind, 1) == 0, "streamer: the same distance behind is not");
        check(drawn(w, at) > 0 && everyDrawnResident(w, at), "streamer: prefetched chunks don't break drawing");

        // A teleport is not a speed.
        const glm::vec3 far{at.x + 5000.0f, 2.0f, at.z};
        w.update(far, {1.0f, 0.0f, 0.0f}, 1.0f / 60.0f);
        check(w.stats().speed < 1.0f, "streamer: a 5 km jump in one frame isn't taken as speed");
        // Standing: the prediction is the camera.
        for (int k = 0; k < 120; ++k)
            w.update(far, {1.0f, 0.0f, 0.0f}, 1.0f / 60.0f);
        check(w.stats().prefetchMetres < 1.0f, "streamer: standing still, no look-ahead");
    }

    // --- A teleport loads over frames, never all in one ---
    {
        StreamerSettings s = testSettings();
        s.uploadBudgetMs = 4.0f;
        WorldStreamer w(s, quadChunk);
        w.preload(home, 400.0f, 5.0f);
        g_finishCostUs = 600; // each copy costs the main thread 0.6 ms: ~30 chunk layers to go is ~20 ms in one go
        const glm::vec3 there{home.x + 3000.0f, 2.0f, home.z + 2000.0f}; // (inside the test world: +-6 km)
        w.jumped(there);
        check(w.areaReady(there, 400.0f) < 0.5f, "teleport: right after the jump most of the place isn't in yet");
        double worstMs = 0.0;
        int frames = 0;
        const auto start = std::chrono::steady_clock::now();
        while (w.areaReady(there, 400.0f) < 1.0f && std::chrono::steady_clock::now() - start < std::chrono::seconds(10)) {
            const auto t0 = std::chrono::steady_clock::now();
            w.update(there, {0.0f, 0.0f, -1.0f}, 1.0f / 60.0f);
            worstMs = std::max(worstMs, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            ++frames;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        check(w.areaReady(there, 400.0f) >= 1.0f, "teleport: the whole place comes in a frame at a time (" + std::to_string(frames) +
                                                       " frames)");
        // The budget, one copy past it and room for a slow machine: the 12-26 freeze was a single 990 ms frame.
        check(worstMs < 4.0 + 0.6 + 12.0, "teleport: no frame spends much more than the 4 ms upload budget on it (worst " +
                                              std::to_string(int(worstMs + 0.5)) + " ms)");
        const auto t0 = std::chrono::steady_clock::now();
        w.preload(there, 400.0f, 5.0f);
        const double preloadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        check(preloadMs < 20.0, "teleport: preload() then has nothing to wait for (same rule as areaReady)");
        g_finishCostUs = 0;
    }

    setMeshUploader(nullptr);
    (void)totalBuilt;
}

// The texture library's hook for a renderer with its own texture cache
// (Direct3D 12 + DirectStorage, perf Q4): cached layers it says it has are
// left out (not read), every layer gets its cache id, and a layer whose files
// are missing gets none (it isn't cached).
void textureCacheChecks()
{
    TextureLibrary lib;
    for (int k = 0; k < 3; ++k) {
        TextureLayerDesc d;
        d.name = "flat " + std::to_string(k);
        d.flatColor = glm::vec3(0.2f * float(k + 1), 0.5f, 0.3f);
        lib.add(d);
    }
    TextureLayerDesc missing;
    missing.name = "missing";
    missing.albedo = "no/such/file.png";
    lib.add(missing);

    const TextureSetData first = lib.build(64);
    check(first.cacheIds.size() == 4 && first.loadedElsewhere.size() == 4, "textures: an id and an elsewhere flag per layer");
    check(!first.cacheIds[0].empty() && first.cacheIds[0].size() == 32 && first.cacheIds[0] != first.cacheIds[1],
          "textures: cached layers get distinct 32-digit ids");
    check(first.cacheIds[3].empty(), "textures: a layer with a missing file gets no id (never cached)");
    check(std::count(first.loadedElsewhere.begin(), first.loadedElsewhere.end(), 1) == 0, "textures: no probe, nothing left out");

    std::mutex asked;
    std::set<std::string> askedIds;
    const TextureSetData second = lib.build(64, 0, [&](const std::string& id) {
        std::lock_guard lock(asked);
        askedIds.insert(id);
        return id == first.cacheIds[1]; // "the renderer has layer 1"
    });
    check(second.cacheIds == first.cacheIds, "textures: the same ids on the second build");
    check(second.loadedElsewhere[1] == 1 && second.loadedElsewhere[0] == 0 && second.loadedElsewhere[2] == 0,
          "textures: only the layer the renderer has is left out");
    const size_t bc1 = second.layerBytes(8);
    const bool zeros = std::all_of(second.albedo.begin() + bc1, second.albedo.begin() + 2 * bc1, [](uint8_t b) { return b == 0; });
    check(zeros, "textures: a left-out layer's pixels aren't read (zeros)");
    check(std::equal(second.albedo.begin(), second.albedo.begin() + bc1, first.albedo.begin()),
          "textures: the other layers are the same pixels as before");
    check(askedIds.count(first.cacheIds[0]) == 1 && askedIds.count("") == 0,
          "textures: the renderer is asked about cached layers only");
}

} // namespace

int main()
{
    // A cache folder of our own (the texture checks write into it).
    const std::string cacheDir = (std::filesystem::temp_directory_path() / "redline-streaming-checks-cache").string();
    std::error_code ec;
    std::filesystem::remove_all(cacheDir, ec);
#if defined(_WIN32)
    _putenv_s("REDLINE_CACHE_DIR", cacheDir.c_str());
#else
    setenv("REDLINE_CACHE_DIR", cacheDir.c_str(), 1);
#endif
    textureCacheChecks();
    rangeAllocatorChecks();
    budgetChecks();
    streamerChecks();
    std::filesystem::remove_all(cacheDir, ec);
    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
