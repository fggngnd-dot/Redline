// Headless checks of streaming request lists (redline/StreamRequests.h, the
// research doc "How Rockstar cuts across the map instantly"), no window or
// graphics card:
//
//   * WorldStreamer::wantedFrom picks what a camera would draw: the level
//     collectMeshes would use, what's on screen (and right round it), not
//     what's behind;
//   * setRequests loads chunks far from the camera, soonest deadline first,
//     keeps them while they're asked for and lets them go after;
//   * the .srl text form reads back exactly;
//   * recording: cards need nothing of their own, needs are due at the cut;
//   * playing a montage that cuts kilometres at a time: every cut lands with
//     its place loaded, cards are held when loading is slow, and the list
//     looks further ahead when there's room;
//   * compare() finds a recorded list that no longer matches.
//
// Run RedlineStreamRequestChecks; non-zero exit if any check failed.

#include "redline/Mesh.h"
#include "redline/StreamRequests.h"
#include "redline/WorldStreamer.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <map>
#include <mutex>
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

class FakeGpu final : public GpuMesh {
public:
    void updateVertices(const Vertex*, size_t) override {}
    bool resident() const override { return true; }
};

class FakeUploader final : public MeshUploader {
public:
    std::unique_ptr<GpuMesh> upload(const MeshData&, MeshUsage) override { return std::make_unique<FakeGpu>(); }
};

std::mutex g_lock;
std::map<std::tuple<int, int, int>, int> g_built;
std::vector<std::tuple<int, int, int>> g_order;
std::atomic<int> g_buildMs{0}; // > 0: each build takes this long (slow storage)

MeshData quadChunk(ChunkCoord c, int layer)
{
    if (const int ms = g_buildMs.load(); ms > 0)
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    {
        std::lock_guard lock(g_lock);
        ++g_built[{c.x, c.z, layer}];
        g_order.push_back({c.x, c.z, layer});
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

int built(ChunkCoord c, int layer)
{
    std::lock_guard lock(g_lock);
    const auto it = g_built.find({c.x, c.z, layer});
    return it == g_built.end() ? 0 : it->second;
}

StreamerSettings testSettings(int workers = 2)
{
    StreamerSettings s;
    s.chunkSize = 100.0f;
    s.lodRanges = {150.0f, 400.0f};
    s.extraLayerRanges = {120.0f};
    s.unloadMargin = 20.0f;
    s.workerThreads = workers;
    s.minChunk = {-100, -100};
    s.maxChunk = {100, 100};
    s.clusters = false;
    s.uploadBudgetMs = 50.0f;
    s.lodFadeBand = 30.0f;
    s.prefetchSeconds = 0.0f;
    s.cacheMegabytesNoBudget = 0.0f;
    return s;
}

bool loaded(const WorldStreamer& w, ChunkCoord c, int layer)
{
    return w.readiness({{c, layer, 0.0f}}) >= 1.0f;
}

template <typename F>
bool pump(WorldStreamer& w, const glm::vec3& at, F done, int seconds = 5)
{
    const auto start = std::chrono::steady_clock::now();
    for (;;) {
        w.update(at, {0.0f, 0.0f, -1.0f}, 0.016f);
        if (done())
            return true;
        if (std::chrono::steady_clock::now() - start > std::chrono::seconds(seconds))
            return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

bool has(const std::vector<StreamRequest>& list, ChunkCoord c, int layer)
{
    for (const StreamRequest& r : list)
        if (r.chunk == c && r.layer == layer)
            return true;
    return false;
}

void wantedChecks()
{
    WorldStreamer w(testSettings(), quadChunk);
    StreamView v;
    v.position = {75.0f, 2.0f, 50.0f}; // in chunk (0, 0)
    v.forward = {1.0f, 0.0f, 0.0f};    // looking east (+X)
    v.fovYDegrees = 50.0f;
    std::vector<StreamRequest> out;
    w.wantedFrom(v, 1.5f, out);
    check(has(out, {0, 0}, 0) && has(out, {0, 0}, 2), "wanted: the chunk under the camera, detailed level and its extra layer");
    check(has(out, {3, 0}, 1) && !has(out, {3, 0}, 0), "wanted: 300 m ahead, the coarser level only");
    check(has(out, {2, 0}, 0) && has(out, {2, 0}, 1), "wanted: in the cross-fade band (125 m), both levels");
    check(!has(out, {-3, 0}, 1) && !has(out, {-2, 0}, 1), "wanted: nothing well behind the camera");
    check(has(out, {-1, 0}, 0) || has(out, {-1, 0}, 1), "wanted: right round the camera, even behind it");
    check(!has(out, {6, 0}, 1), "wanted: nothing past the farthest level");
    bool deadlines = true;
    for (const StreamRequest& r : out)
        deadlines = deadlines && r.deadline == 1.5f;
    check(deadlines, "wanted: every request carries the deadline given");

    // Looking straight down from high up: all round, far levels.
    StreamView down;
    down.position = {50.0f, 300.0f, 50.0f};
    down.forward = {0.0f, -1.0f, 0.0f};
    down.fovYDegrees = 70.0f;
    out.clear();
    w.wantedFrom(down, 0.0f, out);
    check(has(out, {0, 0}, 1) && has(out, {1, 1}, 1) && has(out, {-1, -1}, 1),
          "wanted: from 300 m up, looking down, the coarse level all round (height above rooftops counts)");
}

void requestChecks()
{
    WorldStreamer w(testSettings(1), quadChunk);
    const glm::vec3 home{50.0f, 2.0f, 50.0f};
    pump(w, home, [&] { return w.holesNow() == 0 && w.stats().queued == 0 && w.stats().generating == 0; });

    // 5 km east, far outside every range.
    const ChunkCoord farA{50, 0}, farB{-50, 30};
    check(!loaded(w, farA, 1), "requests: a chunk 5 km away isn't loaded by the camera");
    std::vector<const Mesh*> ownDrawn;
    w.collectMeshes(home, ownDrawn);
    {
        std::lock_guard lock(g_lock);
        g_order.clear();
    }
    w.setRequests({{farB, 1, 8.0f}, {farA, 1, 0.5f}, {farA, 0, 0.5f}, {{500, 500}, 0, 0.0f}});
    const bool got = pump(w, home, [&] { return loaded(w, farA, 0) && loaded(w, farA, 1) && loaded(w, farB, 1); });
    check(got, "requests: far chunks asked for are built and loaded, wherever the camera is");
    check(w.requestStats(w.requests()).requested == 3, "requests: ones outside the world are ignored");
    size_t posA = 0, posB = 0;
    {
        std::lock_guard lock(g_lock);
        for (size_t i = 0; i < g_order.size(); ++i) {
            if (g_order[i] == std::make_tuple(farA.x, farA.z, 1))
                posA = i + 1;
            if (g_order[i] == std::make_tuple(farB.x, farB.z, 1))
                posB = i + 1;
        }
    }
    check(posA > 0 && posB > 0 && posA < posB, "requests: the soonest deadline is built first");
    std::vector<const Mesh*> drawn;
    w.collectMeshes(home, drawn);
    check(drawn.size() == ownDrawn.size(), "requests: kept loaded but not drawn from the camera (" + std::to_string(drawn.size()) + " drawn)");
    for (int k = 0; k < 30; ++k)
        w.update(home, {0.0f, 0.0f, -1.0f}, 0.016f);
    check(loaded(w, farA, 0) && loaded(w, farB, 1), "requests: still loaded while they're on the list");
    check(w.readiness({{farA, 0, 0.0f}, {farB, 1, 0.0f}}) == 1.0f, "requests: readiness 1 when all are loaded");
    w.setRequests({});
    w.update(home, {0.0f, 0.0f, -1.0f}, 0.016f);
    check(!loaded(w, farA, 0) && !loaded(w, farB, 1), "requests: let go once off the list");
    check(w.readiness({}) == 1.0f && w.readiness({{farA, 0, 0.0f}}) == 0.0f, "requests: readiness of an empty list is 1, of a gone one 0");
}

// A montage: four places kilometres apart, cards between some, one straight cut.
srl::Sequence montage(const WorldStreamer& w)
{
    srl::Recorder rec("test montage", w);
    struct Place {
        const char* name;
        glm::vec3 at, look;
        bool card;
        float seconds;
    };
    const Place places[] = {
        {"card 1", {4050.0f, 40.0f, 50.0f}, {1.0f, -0.1f, 0.0f}, true, 2.0f},
        {"east docks", {4050.0f, 40.0f, 50.0f}, {1.0f, -0.1f, 0.0f}, false, 3.0f},
        {"north hills", {50.0f, 60.0f, -4050.0f}, {0.0f, -0.2f, -1.0f}, false, 3.0f}, // a straight cut, 5.7 km
        {"card 2", {-4050.0f, 400.0f, 2050.0f}, {0.3f, -0.9f, 0.1f}, true, 2.0f},
        {"west from above", {-4050.0f, 400.0f, 2050.0f}, {0.3f, -0.9f, 0.1f}, false, 3.0f},
    };
    float t = 0.0f;
    for (const Place& p : places) {
        rec.shot(p.name, t, p.card);
        for (float k = 0.0f; k < p.seconds; k += 0.25f) {
            srl::CameraSample c;
            c.t = t + k;
            c.position = p.at + glm::vec3(k * 4.0f, 0.0f, 0.0f); // a slow drift
            c.forward = p.look;
            c.fovY = 55.0f;
            rec.sample(c);
        }
        t += p.seconds;
    }
    return rec.finish(t);
}

void sequenceChecks()
{
    WorldStreamer w(testSettings(), quadChunk);
    const srl::Sequence seq = montage(w);
    check(seq.shots.size() == 5 && seq.needs.size() == 5, "record: five shots, needs for each");
    check(seq.needs[0].empty() && seq.needs[3].empty(), "record: cards need nothing of their own");
    check(!seq.needs[1].empty() && !seq.needs[2].empty() && !seq.needs[4].empty(), "record: every view has needs");
    check(seq.needs[2].front().from == seq.shots[2].start, "record: a shot's first needs are due at the cut");
    check(seq.shotAt(0.5f) == 0 && seq.shotAt(6.0f) == 2 && seq.shotAt(99.0f) == -1, "record: shotAt");
    check(seq.longestCut() > 5000.0f, "record: the longest cut is " + std::to_string(int(seq.longestCut())) + " m");
    check(seq.distinctLayers() > 30, "record: " + std::to_string(seq.distinctLayers()) + " distinct chunk layers");

    // Text form.
    const std::string text = srl::save(seq);
    srl::Sequence back;
    std::string err;
    const bool ok = srl::load(text, back, &err);
    check(ok, "file: reads back" + (err.empty() ? std::string() : " (" + err + ")"));
    check(back.name == seq.name && back.shots.size() == seq.shots.size() && back.distinctLayers() == seq.distinctLayers() &&
              back.shots[4].card == false && back.shots[3].card && back.shots[2].cameras.size() == seq.shots[2].cameras.size(),
          "file: same shots, cameras and needs");
    check(back.shape.matches(w.settings()), "file: the streamer shape matches the settings it was recorded with");
    check(!srl::compare(seq, back).any(), "drift: a list read back matches its sequence");
    check(srl::save(back) == text, "file: saving again gives the same text");
    srl::Sequence bad;
    err.clear();
    const bool rejected = !srl::load("hello\n", bad, &err);
    check(rejected && !err.empty(), "file: rejects something that isn't a list (" + err + ")");

    // Drift: the north shot's camera moved 30 m and turned.
    srl::Sequence moved = seq;
    for (srl::CameraSample& c : moved.shots[2].cameras) {
        c.position.x += 300.0f;
        c.forward = {1.0f, -0.2f, -1.0f};
    }
    srl::derive(moved, w);
    const srl::Drift d = srl::compare(seq, moved);
    check(d.shots.size() == 1 && d.shots[0].name == "north hills" && d.shots[0].missing > 0,
          "drift: a moved shot is found (" + d.report() + ")");
    StreamerSettings other = testSettings();
    other.lodRanges = {150.0f, 500.0f};
    WorldStreamer w2(other, quadChunk);
    srl::Sequence reshaped = seq;
    srl::derive(reshaped, w2);
    check(srl::compare(seq, reshaped).shapeChanged && !seq.shape.matches(other), "drift: new detail ranges are noticed");
}

struct PlayResult {
    size_t cuts = 0, late = 0;
    float held = 0.0f, worst = 1.0f;
    size_t peak = 0;
};

// Plays the montage in real time (dt 1/60 s), the camera following the samples.
PlayResult play(WorldStreamer& w, const srl::Sequence& seq, srl::PlayerSettings ps)
{
    srl::Player player(ps);
    player.start(&seq);
    float t = 0.0f;
    const float dt = 1.0f / 60.0f;
    while (t < seq.length()) {
        player.update(w, t);
        const int shot = seq.shotAt(t);
        const srl::Shot& s = seq.shots[size_t(std::max(0, shot))];
        const srl::CameraSample* cam = &s.cameras.front();
        for (const srl::CameraSample& c : s.cameras)
            if (c.t <= t)
                cam = &c;
        w.update(cam->position, cam->forward, dt);
        std::this_thread::sleep_for(std::chrono::microseconds(16667));
        if (!player.hold(w, t, dt))
            t += dt;
    }
    player.stop(w);
    PlayResult r;
    r.cuts = player.stats().cuts;
    r.late = player.stats().lateCuts;
    r.held = player.stats().holdSeconds;
    r.worst = player.stats().worstReadiness;
    r.peak = player.stats().requestedPeak;
    return r;
}

void playerChecks()
{
    {
        WorldStreamer w(testSettings(), quadChunk);
        const srl::Sequence seq = montage(w);
        const PlayResult r = play(w, seq, {});
        check(r.cuts == 3, "play: three cuts to views (" + std::to_string(r.cuts) + ")");
        check(r.late == 0, "play: every cut lands with its place loaded, the 5.7 km straight cut too (worst " +
                               std::to_string(int(r.worst * 100.0f)) + "%)");
        check(r.held == 0.0f, "play: fast loading, no card held");
        check(w.requests().empty(), "play: stop() clears the request list");
    }
    {
        // Slow storage (each chunk layer takes 40 ms on one thread): cards hold, the straight cut may come in late.
        g_buildMs = 40;
        WorldStreamer w(testSettings(1), quadChunk);
        const srl::Sequence seq = montage(w);
        srl::PlayerSettings ps;
        ps.maxHold = 6.0f;
        const PlayResult r = play(w, seq, ps);
        g_buildMs = 0;
        check(r.held > 0.0f, "play: slow loading holds a card (" + std::to_string(r.held) + " s)");
        check(r.late <= 1, "play: and the cuts after cards land loaded (" + std::to_string(r.late) + " late)");
    }
    {
        // Room: a tight layer cap only looks the minimum ahead; plenty looks further.
        WorldStreamer w(testSettings(), quadChunk);
        const srl::Sequence seq = montage(w);
        srl::PlayerSettings tight;
        tight.maxLayers = 1;
        tight.minLookahead = 2.0f;
        srl::Player a(tight), b({});
        a.start(&seq);
        b.start(&seq);
        a.update(w, 0.5f);
        const size_t fewer = a.stats().requested;
        b.update(w, 0.5f);
        const size_t more = b.stats().requested;
        check(fewer > 0 && more > fewer && b.stats().lookahead > a.stats().lookahead,
              "play: with room the list reaches further ahead (" + std::to_string(fewer) + " -> " + std::to_string(more) + " layers, " +
                  std::to_string(int(a.stats().lookahead)) + " -> " + std::to_string(int(b.stats().lookahead)) + " s)");
        b.stop(w);
    }
}

} // namespace

int main()
{
    FakeUploader uploader;
    setMeshUploader(&uploader);
    wantedChecks();
    requestChecks();
    sequenceChecks();
    playerChecks();
    setMeshUploader(nullptr);
    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
