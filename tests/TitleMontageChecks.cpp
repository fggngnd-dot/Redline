// The title montage (ui/TitleScene) and its streaming request list, on the
// real island (seed 1987) with the game's real streamer set-up, headless:
//
//   * the montage covers Kaskaw: Shy Town, the towns, the mountains, the
//     lake; runs of straight cuts with a black card before each run, and
//     cuts kilometres long;
//   * every camera sample is inside the world and above the ground;
//   * every view needs something, and the list stays a sensible size;
//   * played against a stand-in chunk builder as slow as this machine's real
//     one (two threads), at 4x speed with builds 4x quicker: every cut lands
//     with its place loaded, nothing is waited for with a blocking load, and
//     cards hold only if they must; without the list, most cuts would land
//     half-built (the reason for all this);
//   * the list written as a .srl reads back the same and matches the
//     montage (compare()), so a change to the shots or the streamer's ranges
//     is caught here.
//
// Run RedlineTitleMontageChecks; non-zero exit if any check failed.

#include "World.h"
#include "WorldStreaming.h"
#include "ui/TitleScene.h"

#include "redline/Mesh.h"
#include "redline/StreamRequests.h"
#include "redline/WorldStreamer.h"

#include <glm/geometric.hpp>

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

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

constexpr float kSpeed = 4.0f;

// As long as the real builder takes on a cloud CPU (detailed 33 ms, mid 5,
// far 0.4, interiors 4.6), divided by kSpeed.
MeshData standIn(ChunkCoord c, int layer)
{
    static const float kMs[] = {33.0f, 5.0f, 0.4f, 4.6f};
    const float ms = kMs[std::min(layer, 3)] / kSpeed;
    // Spun, not slept: Windows sleeps in ~15 ms steps, which would make a
    // 1 ms build take 15 (and the check wrong about the real builder).
    const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(int(ms * 1000.0f));
    while (std::chrono::steady_clock::now() < until) {
    }
    MeshData m;
    for (int k = 0; k < 3; ++k) {
        Vertex v{};
        v.position = {float(c.x) + float(k & 1), 0.0f, float(c.z) + float(k >> 1)};
        m.vertices.push_back(v);
        m.bounds.include(v.position);
    }
    m.indices = {0, 1, 2};
    return m;
}

} // namespace

int main()
{
    FakeUploader uploader;
    setMeshUploader(&uploader);

    sandbox::WorldSettings ws;
    const sandbox::World world(ws);
    sandbox::ui::TitleScene title(world);
    StreamerSettings settings = sandbox::worldStreamerSettings(world);
    settings.workerThreads = 2;
    settings.clusters = false;
    settings.uploadBudgetMs = 4.0f;
    WorldStreamer streamer(settings, standIn);

    srl::Sequence seq = title.sequence();
    srl::derive(seq, streamer);

    // ---- What the montage covers ----
    size_t views = 0, cards = 0, straight = 0;
    for (size_t i = 0; i < seq.shots.size(); ++i) {
        (seq.shots[i].card ? cards : views)++;
        if (i > 0 && !seq.shots[i].card && !seq.shots[i - 1].card)
            ++straight;
    }
    check(seq.shots.front().card, "montage: opens on a card (the place loads behind it)");
    check(views >= 10 && cards >= 4, "montage: " + std::to_string(views) + " shots, " + std::to_string(cards) + " cards");
    check(straight >= 5, "montage: " + std::to_string(straight) + " straight cuts with no card");
    check(seq.longestCut() > 5000.0f, "montage: the longest cut is " + std::to_string(int(seq.longestCut())) + " m");
    check(seq.length() > 60.0f && seq.length() < 140.0f, "montage: " + std::to_string(int(seq.length())) + " s long");

    bool inside = true, above = true;
    std::string where;
    const glm::vec2 o = world.origin();
    const float size = world.sizeMetres();
    for (const srl::Shot& s : seq.shots)
        for (const srl::CameraSample& c : s.cameras) {
            if (c.position.x < o.x || c.position.z < o.y || c.position.x > o.x + size || c.position.z > o.y + size)
                inside = false, where = s.name;
            if (c.position.y < std::max(0.0f, world.groundHeight({c.position.x, c.position.z})) + 8.0f)
                above = false, where = s.name;
        }
    check(inside, "montage: every camera inside the world" + (inside ? std::string() : " (not '" + where + "')"));
    check(above, "montage: every camera at least 8 m above the ground or water" + (above ? std::string() : " (not '" + where + "')"));

    bool allNeed = true;
    size_t biggest = 0;
    for (size_t i = 0; i < seq.shots.size(); ++i) {
        if (!seq.shots[i].card && seq.needs[i].empty())
            allNeed = false;
        biggest = std::max(biggest, seq.needs[i].size());
    }
    check(allNeed, "list: every shot needs something");
    check(seq.distinctLayers() > 300, "list: " + std::to_string(seq.distinctLayers()) + " distinct chunk layers over the montage");
    check(biggest < 1500, "list: the biggest shot needs " + std::to_string(biggest) + " chunk layers");

    // ---- The file ----
    {
        const std::string text = srl::save(seq);
        srl::Sequence back;
        std::string err;
        check(srl::load(text, back, &err) && !srl::compare(seq, back).any(), "file: reads back and matches the montage");
        sandbox::ui::TitleScene again(world);
        srl::Sequence fresh = again.sequence();
        srl::derive(fresh, streamer);
        const srl::Drift d = srl::compare(back, fresh);
        check(!d.any(), "file: the montage plays the same every time (" + d.report() + ")");
        check(text.size() < 200 * 1024, "file: " + std::to_string(text.size() / 1024) + " KB");
    }

    // ---- Playing it, at 4x speed with 4x quicker builds ----
    {
        srl::Player player;
        player.start(&seq);
        title.restart();
        // As the game does on its very first title frame: the opening shot loads up front.
        streamer.groundLevel = title.groundLevel();
        streamer.preload(title.position(), 450.0f);
        const float dt = 1.0f / 60.0f;
        const auto start = std::chrono::steady_clock::now();
        size_t frames = 0;
        float played = 0.0f;
        bool wrapped = false;
        while (!wrapped) {
            title.update(dt * kSpeed, false);
            wrapped = title.wrapped();
            streamer.groundLevel = title.groundLevel();
            player.update(streamer, title.clock());
            title.setHold(player.hold(streamer, title.clock(), dt * kSpeed));
            streamer.update(title.position(), glm::normalize(title.target() - title.position()), dt * kSpeed);
            std::this_thread::sleep_for(std::chrono::microseconds(int(1e6f * dt)));
            ++frames;
            played += dt * kSpeed;
        }
        const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        const srl::PlayerStats& st = player.stats();
        char buf[240];
        std::snprintf(buf, sizeof buf, "play: %zu cuts, %zu late, worst %.0f%% loaded at a cut, cards held %.1f s, list peak %zu layers (%.0f s of montage in %.0f s)",
                      st.cuts, st.lateCuts, double(st.worstReadiness * 100.0f), double(st.holdSeconds), st.requestedPeak, double(played),
                      wall);
        check(st.cuts == views, buf);
        check(st.lateCuts == 0, "play: every cut lands with its place loaded" + (st.lastLate.empty() ? std::string() : " (late: " + st.lastLate + ")"));
        check(st.holdSeconds < 3.0f, "play: cards held at most a moment");
        player.stop(streamer);
        check(streamer.requests().empty(), "play: the list is cleared when the title goes");
    }

    // ---- The same without the list: only what's round the camera streams ----
    {
        WorldStreamer plain(settings, standIn);
        srl::Player probe; // only asked how ready each shot is; never sets requests
        probe.start(&seq);
        sandbox::ui::TitleScene t2(world);
        const float dt = 1.0f / 60.0f;
        size_t late = 0, cuts = 0;
        int last = -1;
        float worst = 1.0f;
        while (true) {
            t2.update(dt * kSpeed, false);
            if (t2.wrapped())
                break;
            const int now = seq.shotAt(t2.clock());
            if (now != last && now >= 0 && !seq.shots[size_t(now)].card) {
                const float r = probe.readiness(plain, now);
                ++cuts;
                worst = std::min(worst, r);
                if (r < 0.97f)
                    ++late;
            }
            last = now;
            plain.groundLevel = t2.groundLevel();
            plain.update(t2.position(), glm::normalize(t2.target() - t2.position()), dt * kSpeed);
            std::this_thread::sleep_for(std::chrono::microseconds(int(1e6f * dt)));
        }
        check(late > cuts / 2, "without the list: " + std::to_string(late) + " of " + std::to_string(cuts) +
                                   " cuts would land half-built (worst " + std::to_string(int(worst * 100.0f)) + "% loaded)");
    }

    setMeshUploader(nullptr);
    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
