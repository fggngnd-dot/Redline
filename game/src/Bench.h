#pragma once
#include <redline/Renderer.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace sandbox {

// Benchmark runs (--bench FILE): after the warm-up, records every frame's
// time and what the renderer drew, and at the end writes a short report
// (average / 1% low FPS, where the CPU time went, draws, triangles). Used to
// measure each performance step before and after, on any machine.
class Bench {
public:
    void start(std::string path, std::string label) { m_path = std::move(path); m_label = std::move(label); }
    bool active() const { return !m_path.empty(); }
    // Call once per frame after rendering. `measuring` = past the warm-up.
    void frame(const redline::RenderStats& stats, size_t submitted);
    void frameTime(float ms, bool measuring);
    // Hitch detector: true if a frame this long (ms) stands out from the run
    // so far (over 33 ms, or 2.5x the recent median); then call hitch() with
    // what the frame was spent on.
    bool isHitch(float ms) const;
    void hitch(float ms, const std::string& cause);
    // Meshes uploaded to the GPU during a measured frame (first-use work).
    void uploads(uint32_t meshes, uint64_t bytes);
    // World streaming during a measured frame: chunks near the camera with
    // nothing drawn, and the main thread's time handing chunks to the GPU.
    void streaming(size_t holes, float uploadMs);
    // Writes the report (also to the log). Safe to call when not active.
    void finish(const std::string& apiName, const std::string& gpuName);

private:
    std::string m_path, m_label;
    bool m_measuring = false;
    std::vector<float> m_frameMs;
    struct Hitch {
        float atSeconds = 0.0f; // into the measured run
        float ms = 0.0f;
        std::string cause;
    };
    std::vector<Hitch> m_hitches;
    double m_elapsedMs = 0.0;
    uint64_t m_uploadedMeshes = 0, m_uploadedBytes = 0;
    size_t m_holeFrames = 0, m_holesMax = 0;
    float m_uploadWorstMs = 0.0f;
    uint64_t m_copyWaits = 0;
    double m_draws = 0, m_triangles = 0, m_shadowTriangles = 0, m_culled = 0, m_submitted = 0, m_drawn = 0, m_batches = 0, m_occluded = 0, m_occludedTriangles = 0, m_occluders = 0, m_probeTriangles = 0, m_probeFaces = 0, m_clusterTriangles = 0, m_clusterShadowTriangles = 0, m_clusterRanges = 0, m_gpuClusterMeshes = 0, m_gpuClustersEarly = 0, m_gpuClustersLate = 0, m_gpuClustersTested = 0, m_gpuClusterTriangles = 0;
    size_t m_samples = 0;
    float m_vram = 0.0f;
    float m_vramSystem = 0.0f, m_vramTotal = 0.0f, m_meshMB = 0.0f; // peaks
    uint64_t m_framesShown = 0; // frames on screen, generated ones too (0 = the renderer doesn't count them)
    std::string m_upscaler; // last frame's: "DLSS Quality 1707x960 -> 2560x1440", "TAA 1920x1080"...
    // GPU pass times (Direct3D 12): sum and worst per pass, in first-seen order.
    std::vector<std::string> m_gpuOrder;
    std::map<std::string, std::pair<double, float>> m_gpu;
    double m_gpuFrame = 0.0;
    size_t m_gpuSamples = 0;
};

} // namespace sandbox
