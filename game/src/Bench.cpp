#include "Bench.h"

#include <redline/Log.h>
#include <redline/Profiler.h>

#include <algorithm>
#include <cstdio>

namespace sandbox {

void Bench::frameTime(float ms, bool measuring)
{
    if (!active())
        return;
    if (measuring && !m_measuring)
        redline::profile::resetTotals(); // the CPU sections count from here too
    m_measuring = measuring;
    if (measuring)
        m_frameMs.push_back(ms);
}

void Bench::frame(const redline::RenderStats& stats, size_t submitted)
{
    if (!active() || !m_measuring)
        return;
    m_draws += double(stats.drawCalls);
    m_triangles += double(stats.triangles);
    m_shadowTriangles += double(stats.shadowTriangles);
    m_culled += double(stats.meshesCulled);
    m_drawn += double(stats.meshesDrawn);
    m_batches += double(stats.batches);
    m_occluded += double(stats.meshesOccluded);
    m_occludedTriangles += double(stats.trianglesOccluded);
    m_occluders += double(stats.occluders);
    m_probeTriangles += double(stats.probeTriangles);
    m_probeFaces += double(stats.probeFaces);
    m_submitted += double(submitted);
    m_vram = std::max(m_vram, stats.gpuMemoryMB);
    ++m_samples;
    if (!stats.gpuPasses.empty()) {
        for (const redline::RenderStats::GpuPass& p : stats.gpuPasses) {
            auto [it, fresh] = m_gpu.try_emplace(p.name, 0.0, 0.0f);
            if (fresh)
                m_gpuOrder.push_back(p.name);
            it->second.first += double(p.ms);
            it->second.second = std::max(it->second.second, p.ms);
        }
        m_gpuFrame += double(stats.gpuFrameMs);
        ++m_gpuSamples;
    }
}

void Bench::finish(const std::string& apiName, const std::string& gpuName)
{
    if (!active())
        return;
    std::vector<float> sorted = m_frameMs;
    std::sort(sorted.begin(), sorted.end());
    double sum = 0.0;
    for (float f : sorted)
        sum += f;
    const size_t n = sorted.size();
    const double avgMs = n ? sum / double(n) : 0.0;
    // "1% low": the average of the slowest 1% of frames, as FPS.
    double lowSum = 0.0;
    const size_t lowCount = std::max<size_t>(1, n / 100);
    for (size_t i = 0; i < lowCount && i < n; ++i)
        lowSum += sorted[n - 1 - i];
    const double lowMs = n ? lowSum / double(std::min(lowCount, n)) : 0.0;
    const double s = m_samples ? double(m_samples) : 1.0;

    std::string out;
    char line[512];
    std::snprintf(line, sizeof line, "Redline benchmark: %s\nRenderer: %s on %s\nFrames measured: %zu\n", m_label.c_str(),
                  apiName.c_str(), gpuName.c_str(), n);
    out += line;
    std::snprintf(line, sizeof line, "Frame time: %.2f ms average (%.1f FPS), 1%% low %.1f FPS, median %.2f ms, slowest %.2f ms\n",
                  avgMs, avgMs > 0 ? 1000.0 / avgMs : 0.0, lowMs > 0 ? 1000.0 / lowMs : 0.0, n ? double(sorted[n / 2]) : 0.0,
                  n ? double(sorted.back()) : 0.0);
    out += line;
    std::snprintf(line, sizeof line,
                  "Per frame: %.0f things submitted, %.0f drawn, %.0f culled, %.0f draw calls (%.0f of them instanced batches), "
                  "%.0fk triangles (+ %.0fk in the shadow maps)\n",
                  m_submitted / s, m_drawn / s, m_culled / s, m_draws / s, m_batches / s, m_triangles / s / 1000.0,
                  m_shadowTriangles / s / 1000.0);
    out += line;
    std::snprintf(line, sizeof line, "Occlusion culling: %.0f buildings as occluders, %.0f meshes hidden (%.0fk triangles not drawn)\n",
                  m_occluders / s, m_occluded / s, m_occludedTriangles / s / 1000.0);
    out += line;
    std::snprintf(line, sizeof line, "Reflection probe: %.1f faces a frame, %.0fk triangles\n", m_probeFaces / s, m_probeTriangles / s / 1000.0);
    out += line;
    if (m_vram > 0.0f) {
        std::snprintf(line, sizeof line, "Video memory: %.0f MB at most\n", double(m_vram));
        out += line;
    }
    if (m_gpuSamples > 0) {
        const double g = double(m_gpuSamples);
        std::snprintf(line, sizeof line, "GPU time per frame: %.2f ms average\n", m_gpuFrame / g);
        out += line;
        for (const std::string& name : m_gpuOrder) {
            const auto& [total, worst] = m_gpu[name];
            std::snprintf(line, sizeof line, "  %-16s %7.2f ms average, %7.2f ms worst\n", name.c_str(), total / g, double(worst));
            out += line;
        }
    }
    out += "CPU time per frame (main thread):\n";
    for (const redline::profile::Section& sec : redline::profile::totals().sections) {
        std::snprintf(line, sizeof line, "  %-16s %7.2f ms average, %7.2f ms worst\n", sec.name, double(sec.ms), double(sec.worstMs));
        out += line;
    }
    redline::log::info(out);
    if (std::FILE* f = std::fopen(m_path.c_str(), "w")) {
        std::fputs(out.c_str(), f);
        std::fclose(f);
    } else {
        redline::log::error("Could not write the benchmark report " + m_path);
    }
}

} // namespace sandbox
