#include "Bench.h"

#include <redline/Log.h>
#include <redline/Mesh.h>
#include <redline/Profiler.h>
#include "LiveStats.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>

namespace sandbox {

void Bench::frameTime(float ms, bool measuring)
{
    if (!active())
        return;
    if (measuring && !m_measuring)
        redline::profile::resetTotals(); // the CPU sections count from here too
    m_measuring = measuring;
    if (measuring) {
        m_frameMs.push_back(ms);
        m_elapsedMs += double(ms);
    }
}

bool Bench::isHitch(float ms) const
{
    if (!active() || !m_measuring)
        return false;
    if (ms > 33.4f)
        return true;
    // 2.5x the median of the last 120 frames: a 25 ms frame in a 8 ms run is felt.
    const size_t n = std::min<size_t>(m_frameMs.size(), 120);
    if (n < 30)
        return false;
    std::vector<float> recent(m_frameMs.end() - std::ptrdiff_t(n), m_frameMs.end());
    std::nth_element(recent.begin(), recent.begin() + std::ptrdiff_t(n / 2), recent.end());
    return ms > 2.5f * recent[n / 2] && ms > 12.0f;
}

void Bench::hitch(float ms, const std::string& cause)
{
    if (!active() || !m_measuring)
        return;
    if (m_hitches.size() < 500)
        m_hitches.push_back({float(m_elapsedMs / 1000.0), ms, cause});
}

void Bench::uploads(uint32_t meshes, uint64_t bytes)
{
    if (!active() || !m_measuring)
        return;
    m_uploadedMeshes += meshes;
    m_uploadedBytes += bytes;
}

void Bench::streaming(size_t holes, float uploadMs)
{
    if (!active() || !m_measuring)
        return;
    if (holes > 0)
        ++m_holeFrames;
    m_holesMax = std::max(m_holesMax, holes);
    m_uploadWorstMs = std::max(m_uploadWorstMs, uploadMs);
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
    m_clusterTriangles += double(stats.clusterTrianglesCulled);
    m_clusterShadowTriangles += double(stats.clusterShadowTrianglesCulled);
    m_clusterRanges += double(stats.clusterRanges);
    m_gpuClusterMeshes += double(stats.gpuClusterMeshes);
    m_gpuClustersEarly += double(stats.gpuClustersEarly);
    m_gpuClustersLate += double(stats.gpuClustersLate);
    m_gpuClustersTested += double(stats.gpuClustersTested);
    m_gpuClusterTriangles += double(stats.gpuClusterTriangles);
    m_probeTriangles += double(stats.probeTriangles);
    m_probeFaces += double(stats.probeFaces);
    m_submitted += double(submitted);
    m_vram = std::max(m_vram, stats.gpuMemoryMB);
    m_vramSystem = std::max(m_vramSystem, stats.gpuSystemMemoryMB);
    m_vramTotal = std::max(m_vramTotal, stats.gpuMemoryMB + stats.gpuSystemMemoryMB);
    m_meshMB = std::max(m_meshMB, float(double(redline::liveMeshBytes()) / (1024.0 * 1024.0)));
    m_copyWaits = stats.copyWaits;
    ++m_samples;
    if (stats.renderWidth > 0) {
        char u[96];
        std::snprintf(u, sizeof u, "%s %dx%d -> %dx%d", stats.upscaler, stats.renderWidth, stats.renderHeight,
                      stats.outputWidth, stats.outputHeight);
        m_upscaler = u;
        if (stats.frameGenMultiplier > 1) // DLSS Frame Generation: frames shown per rendered one
            m_upscaler += " + Frame Generation " + std::to_string(stats.frameGenMultiplier) + "x";
    }
    m_framesShown += stats.framesPresented;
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
    std::snprintf(line, sizeof line, "Cluster culling: %.0fk triangles not drawn (+ %.0fk in the shadow maps), %.0f cluster draw runs\n",
                  m_clusterTriangles / s / 1000.0, m_clusterShadowTriangles / s / 1000.0, m_clusterRanges / s);
    out += line;
    if (m_gpuClusterMeshes > 0.0) {
        std::snprintf(line, sizeof line, "GPU cluster culling: %.0f meshes, %.0f of %.0f clusters drawn (%.0f in pass 1, %.0f in pass 2), %.0fk triangles\n",
                      m_gpuClusterMeshes / s, (m_gpuClustersEarly + m_gpuClustersLate) / s, m_gpuClustersTested / s,
                      m_gpuClustersEarly / s, m_gpuClustersLate / s, m_gpuClusterTriangles / s / 1000.0);
        out += line;
    }
    std::snprintf(line, sizeof line, "Reflection probe: %.1f faces a frame, %.0fk triangles\n", m_probeFaces / s, m_probeTriangles / s / 1000.0);
    out += line;
    if (m_vram > 0.0f) {
        std::snprintf(line, sizeof line, "Video memory: %.0f MB at most\n", double(m_vram));
        out += line;
    }
    if (!m_upscaler.empty())
        out += "Upscaler: " + m_upscaler + "\n";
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

    // Stutter: how often and how badly the frame time jumps, beyond the average.
    auto over = [&](float ms) { return size_t(sorted.end() - std::upper_bound(sorted.begin(), sorted.end(), ms)); };
    const double medianMs = n ? double(sorted[n / 2]) : 0.0;
    const double p99 = n ? double(sorted[std::min(n - 1, size_t(double(n) * 0.99))]) : 0.0;
    double lowestSum = 0.0; // 0.1% low
    const size_t lowestCount = std::max<size_t>(1, n / 1000);
    for (size_t i = 0; i < lowestCount && i < n; ++i)
        lowestSum += sorted[n - 1 - i];
    const double lowestMs = n ? lowestSum / double(std::min(lowestCount, n)) : 0.0;
    // Time lost to stutter: for every frame over twice the median, the part beyond the median.
    double stutterMs = 0.0;
    for (float f : sorted)
        if (double(f) > 2.0 * medianMs)
            stutterMs += double(f) - medianMs;
    const double stutterShare = sum > 0.0 ? stutterMs / sum : 0.0;
    std::snprintf(line, sizeof line,
                  "Stutter: %zu frames over 33 ms, %zu over 50 ms, %zu over 100 ms; 0.1%% low %.1f FPS; p99/median %.2f; "
                  "%.2f%% of the run lost to hitches\n",
                  over(33.4f), over(50.0f), over(100.0f), lowestMs > 0 ? 1000.0 / lowestMs : 0.0,
                  medianMs > 0 ? p99 / medianMs : 0.0, stutterShare * 100.0);
    out += line;
    std::snprintf(line, sizeof line, "First-use work while measuring: %llu meshes uploaded (%.1f MB)\n",
                  static_cast<unsigned long long>(m_uploadedMeshes), double(m_uploadedBytes) / (1024.0 * 1024.0));
    out += line;
    std::snprintf(line, sizeof line, "Streaming: %zu frames with holes near the camera (at most %zu chunks), worst chunk upload %.2f ms%s\n",
                  m_holeFrames, m_holesMax, double(m_uploadWorstMs), m_copyWaits ? ", GPU waited on a copy" : "");
    out += line;
    if (!m_hitches.empty()) {
        std::vector<Hitch> worst = m_hitches;
        std::sort(worst.begin(), worst.end(), [](const Hitch& a, const Hitch& b) { return a.ms > b.ms; });
        if (worst.size() > 10)
            worst.resize(10);
        out += "Worst hitches (time into the run, frame time, what it was spent on):\n";
        for (const Hitch& h : worst) {
            std::snprintf(line, sizeof line, "  %6.1f s  %6.1f ms  ", double(h.atSeconds), double(h.ms));
            out += line + h.cause + "\n";
        }
    }
    redline::log::info(out);
    if (std::FILE* f = std::fopen(m_path.c_str(), "w")) {
        std::fputs(out.c_str(), f);
        std::fclose(f);
    } else {
        redline::log::error("Could not write the benchmark report " + m_path);
    }

    // The same numbers for scripts (the CI frame-time check): <report>.json.
    if (std::FILE* f = std::fopen((m_path + ".json").c_str(), "w")) {
        auto esc = [](const std::string& t) {
            std::string r;
            for (char c : t) {
                if (c == '"' || c == '\\')
                    r += '\\';
                if (static_cast<unsigned char>(c) >= 0x20)
                    r += c;
            }
            return r;
        };
        std::fprintf(f, "{\n  \"label\": \"%s\",\n  \"renderer\": \"%s\",\n  \"gpu\": \"%s\",\n  \"upscaler\": \"%s\",\n",
                     esc(m_label).c_str(), esc(apiName).c_str(), esc(gpuName).c_str(), esc(m_upscaler).c_str());
        std::fprintf(f, "  \"frames_shown\": %llu,\n", static_cast<unsigned long long>(m_framesShown));
        std::fprintf(f, "  \"frames\": %zu,\n  \"frame_ms_avg\": %.3f,\n  \"frame_ms_median\": %.3f,\n  \"frame_ms_p99\": %.3f,\n",
                     n, avgMs, medianMs, p99);
        std::fprintf(f, "  \"frame_ms_max\": %.3f,\n  \"fps_1pct_low\": %.2f,\n  \"fps_0p1pct_low\": %.2f,\n",
                     n ? double(sorted.back()) : 0.0, lowMs > 0 ? 1000.0 / lowMs : 0.0, lowestMs > 0 ? 1000.0 / lowestMs : 0.0);
        std::fprintf(f, "  \"hitches_33ms\": %zu,\n  \"hitches_50ms\": %zu,\n  \"hitches_100ms\": %zu,\n  \"stutter_share\": %.5f,\n",
                     over(33.4f), over(50.0f), over(100.0f), stutterShare);
        std::fprintf(f, "  \"meshes_uploaded\": %llu,\n  \"upload_mb\": %.2f,\n",
                     static_cast<unsigned long long>(m_uploadedMeshes), double(m_uploadedBytes) / (1024.0 * 1024.0));
        std::fprintf(f, "  \"stream_hole_frames\": %zu,\n  \"stream_holes_max\": %zu,\n  \"stream_upload_worst_ms\": %.3f,\n  \"copy_waits\": %llu,\n",
                     m_holeFrames, m_holesMax, double(m_uploadWorstMs), static_cast<unsigned long long>(m_copyWaits));
        std::fprintf(f, "  \"submitted\": %.1f,\n  \"drawn\": %.1f,\n  \"culled\": %.1f,\n  \"draw_calls\": %.1f,\n  \"batches\": %.1f,\n",
                     m_submitted / s, m_drawn / s, m_culled / s, m_draws / s, m_batches / s);
        std::fprintf(f, "  \"triangles\": %.0f,\n  \"shadow_triangles\": %.0f,\n  \"occluded\": %.1f,\n  \"probe_triangles\": %.0f,\n",
                     m_triangles / s, m_shadowTriangles / s, m_occluded / s, m_probeTriangles / s);
        // Memory peaks (tools/perf/check_perf.py holds them to tools/perf/memory_budget.json): meshes counted by
        // the engine on any renderer; the card's own numbers on Direct3D 12 (on the card, and what Windows moved
        // out to system RAM when the card was full).
        std::fprintf(f, "  \"mesh_mb\": %.1f,\n  \"vram_system_mb\": %.1f,\n  \"vram_total_mb\": %.1f,\n",
                     double(m_meshMB), double(m_vramSystem), double(m_vramTotal));
        std::fprintf(f, "  \"vram_mb\": %.1f,\n  \"gpu_ms_avg\": %.3f,\n  \"cpu_ms\": {",
                     double(m_vram), m_gpuSamples ? m_gpuFrame / double(m_gpuSamples) : 0.0);
        bool first = true;
        for (const redline::profile::Section& sec : redline::profile::totals().sections) {
            std::fprintf(f, "%s\n    \"%s\": %.4f", first ? "" : ",", esc(sec.name).c_str(), double(sec.ms));
            first = false;
        }
        std::fprintf(f, "\n  }\n}\n");
        std::fclose(f);
    }

    // Every run on this PC, one line each, never cleared: bin/logs/bench-history.csv.
    // Shows how each update changed the game's speed on the same machine
    // (tools/perf/check_perf.py does the same comparison in CI).
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        const fs::path dir = liveStatsFolder();
        fs::create_directories(dir, ec);
        const fs::path file = dir / "bench-history.csv";
        const bool fresh = !fs::exists(file, ec);
        if (std::FILE* f = std::fopen(file.string().c_str(), "a")) {
            if (fresh)
                std::fputs("when,label,renderer,gpu,upscaler,frames,frame_ms_avg,frame_ms_median,frame_ms_p99,fps_1pct_low,"
                           "hitches_50ms,hitches_100ms,draw_calls,triangles,shadow_triangles,gpu_ms_avg,vram_mb,build\n",
                           f);
            const std::time_t now = std::time(nullptr);
            char when[32] = "";
            if (const std::tm* tm = std::localtime(&now))
                std::strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", tm);
            auto csv = [](const std::string& t) {
                std::string r = "\"";
                for (char c : t)
                    r += c == '"' ? std::string("\"\"") : std::string(1, c);
                return r + "\"";
            };
            std::fprintf(f, "%s,%s,%s,%s,%s,%zu,%.3f,%.3f,%.3f,%.2f,%zu,%zu,%.1f,%.0f,%.0f,%.3f,%.0f,%s\n", when,
                         csv(m_label).c_str(), csv(apiName).c_str(), csv(gpuName).c_str(), csv(m_upscaler).c_str(), n, avgMs,
                         medianMs, p99, lowMs > 0 ? 1000.0 / lowMs : 0.0, over(50.0f), over(100.0f), m_draws / s,
                         m_triangles / s, m_shadowTriangles / s, m_gpuSamples ? m_gpuFrame / double(m_gpuSamples) : 0.0,
                         double(m_vram), csv(__DATE__ " " __TIME__).c_str());
            std::fclose(f);
        }
    }
}

} // namespace sandbox
