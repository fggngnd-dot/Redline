#pragma once
#include <redline/Renderer.h>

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
    // Writes the report (also to the log). Safe to call when not active.
    void finish(const std::string& apiName, const std::string& gpuName);

private:
    std::string m_path, m_label;
    bool m_measuring = false;
    std::vector<float> m_frameMs;
    double m_draws = 0, m_triangles = 0, m_shadowTriangles = 0, m_culled = 0, m_submitted = 0, m_drawn = 0, m_batches = 0, m_occluded = 0, m_occludedTriangles = 0, m_occluders = 0, m_probeTriangles = 0, m_probeFaces = 0;
    size_t m_samples = 0;
    float m_vram = 0.0f;
    // GPU pass times (Direct3D 12): sum and worst per pass, in first-seen order.
    std::vector<std::string> m_gpuOrder;
    std::map<std::string, std::pair<double, float>> m_gpu;
    double m_gpuFrame = 0.0;
    size_t m_gpuSamples = 0;
};

} // namespace sandbox
