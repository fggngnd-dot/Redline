#pragma once
// Live stress-test data: while the game runs, one line a second goes to
// bin/logs/live-stats.csv (next to RedlineSandbox.exe; a fresh file each
// session, the last session's kept as live-stats-previous.csv). Written and
// flushed line by line so another program (or a person in Excel) can read it
// while the game is still open. Events (a stress test starting or stopping,
// the benchmark's result) get rows of their own with the `event` column set.
//
// Columns (see kHeader in LiveStats.cpp): time, FPS, frame-time average and
// percentiles over that second, CPU time per profiler section, GPU time per
// pass (Direct3D 12), draw calls, triangles, video memory, what is loaded and
// alive (chunks, people, cars, physics bodies), where the player is and which
// way the camera looks, and the stress test running.
//
// On by default; settings.ini "debug.live_stats = 0", the dev menu or
// --no-live-stats turn it off.

#include <redline/Renderer.h>

#include <cstdio>
#include <string>
#include <vector>

namespace sandbox {

// The video memory breakdown, one log line: what the card holds (and what Windows moved out to system RAM),
// the meshes by kind (redline::MeshKind: car bodies near and far, full-detail cars, boats, aircraft, world chunks,
// people...), textures, render targets and ray tracing, and the rest (DLSS, the driver, the swap chain, buffers
// not counted). `topKinds` mesh kinds are named; the rest are summed as "the rest".
std::string videoMemoryBreakdown(const redline::RenderStats& rs, size_t topKinds = 14);
// The mesh kinds alone, short, for the live stats (the biggest few, "kind=MB;...").
std::string meshKindsShort(size_t topKinds = 6);

// What the game knows about this second, beyond the renderer's stats.
struct LiveWorldStats {
    size_t chunks = 0;
    float chunkMegabytes = 0.0f;
    int people = 0;
    int cars = 0;          // driving (physics) + far-off ghosts
    int carsPhysics = 0;
    size_t bodies = 0;     // physics bodies in the world
    size_t activeBodies = 0; // of those, awake and moving
    glm::vec3 player{0.0f};
    glm::vec3 camera{0.0f};
    float headingDeg = 0.0f; // camera, 0 = north (-Z), 90 = east (+X)
    bool inCar = false;
    std::string stressTest; // empty = none
    float stressSeconds = 0.0f;
    uint32_t meshesUploaded = 0; // meshes put on the GPU during this second (first-use work)
    float uploadMegabytes = 0.0f;
    // World streaming (WorldStreamer): chunks near you with nothing drawn now,
    // frames that had any (since start), the worst main-thread upload this
    // second, layers waiting for their copy, the chunk cache, the detailed
    // level's reach (1 = full; less under video memory pressure), speed.
    size_t streamHoles = 0;
    size_t streamHoleFrames = 0;
    float streamUploadWorstMs = 0.0f;
    size_t streamWaitingCopies = 0;
    float streamCacheMB = 0.0f;
    float streamDetailScale = 1.0f;
    float speedKmh = 0.0f;
    // See-through effects (fx/EffectBudget.h) in the last frame: puffs drawn
    // and left out, and the screens of overdraw kept (budget 5).
    size_t effectPuffs = 0;
    size_t effectDropped = 0;
    float effectScreens = 0.0f;
    float effectDetail = 1.0f; // share of smoke puffs and flame cards drawn (fewer when over budget)
};

class LiveStats {
public:
    ~LiveStats();
    // Opens <dir>/live-stats.csv (dir is created). Returns false (and logs) if it can't.
    bool open(const std::string& dir, const std::string& apiName, const std::string& gpuName);
    bool isOpen() const { return m_file != nullptr; }
    void close();
    const std::string& path() const { return m_path; }

    // Every frame: its time (ms, as measured, uncapped).
    void frame(float ms) { if (m_file) m_frameMs.push_back(ms); }
    // True once a second (game clock `now`, seconds): then call write().
    bool due(double now);
    void write(double now, const redline::RenderStats& rs, const LiveWorldStats& w);
    // A row of its own, now: "stress start: Body pile-up", "benchmark: 61 FPS"...
    void mark(double now, const std::string& event);

private:
    std::FILE* m_file = nullptr;
    std::string m_path;
    double m_start = -1.0, m_last = -1.0;
    std::vector<float> m_frameMs;
};

// bin/logs next to the executable (where the assets folder is).
std::string liveStatsFolder();

} // namespace sandbox
