#include "LiveStats.h"

#include <redline/Log.h>
#include <redline/Mesh.h>
#include <redline/Profiler.h>
#include <redline/Textures.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>

namespace fs = std::filesystem;

#include <redline/Mesh.h>

namespace sandbox {

namespace {
constexpr const char* kHeader =
    "time_s,clock,event,fps,frame_ms_avg,frame_ms_p50,frame_ms_p95,frame_ms_p99,frame_ms_max,frames,"
    "cpu_simulation_ms,cpu_streaming_ms,cpu_draw_list_ms,cpu_render_ms,cpu_present_ms,cpu_gpu_wait_ms,cpu_sections,"
    "gpu_ms,gpu_passes,draw_calls,instanced_batches,triangles,shadow_triangles,meshes_drawn,meshes_culled,"
    "meshes_occluded,probe_triangles,vram_mb,vram_budget_mb,chunks,chunk_mb,people,cars,cars_physics,"
    "physics_bodies,physics_active,player_x,player_y,player_z,camera_x,camera_y,camera_z,heading_deg,in_car,"
    "stress_test,stress_s,hitches_33ms,hitches_50ms,hitches_100ms,meshes_uploaded,upload_mb,"
    "stream_holes,stream_hole_frames,stream_upload_worst_ms,stream_waiting_copies,stream_cache_mb,stream_detail_scale,"
    "speed_kmh,geometry_heap_mb,geometry_used_mb,staging_mb,copies_in_flight,copy_waits,record_ms,command_lists,async_compute,"
    "vram_in_system_ram_mb,geometry_dedicated_mb,meshes_drawn_after_free,"
    "effect_puffs,effect_dropped,effect_screens,effect_detail,"
    "vram_meshes_mb,vram_textures_mb,vram_targets_mb,vram_raytracing_mb,vram_mesh_kinds";

// Text in a CSV cell: quoted, inner quotes doubled.
std::string csvText(const std::string& s)
{
    std::string out = "\"";
    for (char c : s) {
        if (c == '"')
            out += '"';
        out += c;
    }
    return out + "\"";
}

std::string wallClock()
{
    const std::time_t t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tm);
    return buf;
}

float percentile(const std::vector<float>& sorted, float p)
{
    if (sorted.empty())
        return 0.0f;
    return sorted[std::min(sorted.size() - 1, size_t(p * float(sorted.size())))];
}
} // namespace

std::string liveStatsFolder()
{
    return (fs::path(redline::assetRoot()).parent_path() / "logs").string();
}

LiveStats::~LiveStats() { close(); }

void LiveStats::close()
{
    if (m_file) {
        std::fclose(m_file);
        m_file = nullptr;
    }
}

bool LiveStats::open(const std::string& dir, const std::string& apiName, const std::string& gpuName)
{
    close();
    std::error_code ec;
    fs::create_directories(dir, ec);
    const fs::path file = fs::path(dir) / "live-stats.csv";
    if (fs::exists(file, ec)) {
        const fs::path previous = fs::path(dir) / "live-stats-previous.csv";
        fs::remove(previous, ec);
        fs::rename(file, previous, ec);
    }
    m_path = file.string();
    m_file = std::fopen(m_path.c_str(), "w"); // other programs may read it while it's open
    if (!m_file) {
        redline::log::warn("Live stats: can't write " + m_path);
        return false;
    }
    std::fprintf(m_file, "%s\n", kHeader);
    std::fflush(m_file);
    redline::log::info("Live stats: one line a second to " + m_path);
    m_start = -1.0;
    m_last = -1.0;
    m_frameMs.clear();
    mark(0.0, "session start: " + apiName + " on " + gpuName);
    return true;
}

bool LiveStats::due(double now)
{
    if (!m_file)
        return false;
    if (m_start < 0.0) {
        m_start = now;
        m_last = now;
        return false;
    }
    return now - m_last >= 1.0;
}

void LiveStats::mark(double now, const std::string& event)
{
    if (!m_file)
        return;
    const double t = m_start < 0.0 ? 0.0 : now - m_start;
    std::fprintf(m_file, "%.2f,%s,%s\n", t, wallClock().c_str(), csvText(event).c_str());
    std::fflush(m_file);
}

void LiveStats::write(double now, const redline::RenderStats& rs, const LiveWorldStats& w)
{
    if (!m_file)
        return;
    const double t = now - m_start;
    const double span = now - m_last;
    m_last = now;
    std::vector<float> f = m_frameMs;
    m_frameMs.clear();
    std::sort(f.begin(), f.end());
    double sum = 0.0;
    for (float v : f)
        sum += v;
    const float avg = f.empty() ? 0.0f : float(sum / double(f.size()));
    const float fps = span > 0.0 ? float(double(f.size()) / span) : 0.0f;
    // Hitches: frames this second over 33, 50 and 100 ms (a 30, 20 and 10 FPS frame).
    auto over = [&](float ms) { return int(f.end() - std::upper_bound(f.begin(), f.end(), ms)); };

    // CPU: the usual sections in their own columns, every section in one cell too.
    float sim = 0.0f, stream = 0.0f, drawList = 0.0f, render = 0.0f, present = 0.0f, gpuWait = 0.0f;
    std::string sections;
    for (const redline::profile::Section& s : redline::profile::averages()) {
        const std::string n = s.name;
        if (n == "simulation") sim = s.ms;
        else if (n == "streaming") stream = s.ms;
        else if (n == "draw list") drawList = s.ms;
        else if (n == "render") render = s.ms;
        else if (n == "present") present = s.ms;
        else if (n == "gpu wait") gpuWait = s.ms;
        char v[64];
        std::snprintf(v, sizeof v, "%s%s=%.2f", sections.empty() ? "" : ";", s.name, double(s.ms));
        sections += v;
    }
    std::string gpu;
    for (const redline::RenderStats::GpuPass& p : rs.gpuPasses) {
        char v[64];
        std::snprintf(v, sizeof v, "%s%s=%.2f", gpu.empty() ? "" : ";", p.name, double(p.ms));
        gpu += v;
    }

    std::fprintf(m_file,
                 "%.2f,%s,,%.1f,%.2f,%.2f,%.2f,%.2f,%.2f,%zu,"
                 "%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%s,"
                 "%.2f,%s,%zu,%zu,%zu,%zu,%zu,%zu,"
                 "%zu,%zu,%.0f,%.0f,%zu,%.0f,%d,%d,%d,"
                 "%zu,%zu,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.0f,%d,"
                 "%s,%.1f,%d,%d,%d,%u,%.1f,"
                 "%zu,%zu,%.2f,%zu,%.0f,%.2f,%.0f,%.0f,%.0f,%.0f,%u,%llu,%.2f,%u,%d,%.0f,%.0f,%llu,%zu,%zu,%.2f,%.2f,"
                 "%.0f,%.0f,%.0f,%.0f,%s\n",
                 t, wallClock().c_str(), double(fps), double(avg), double(percentile(f, 0.5f)),
                 double(percentile(f, 0.95f)), double(percentile(f, 0.99f)), double(f.empty() ? 0.0f : f.back()), f.size(),
                 double(sim), double(stream), double(drawList), double(render), double(present), double(gpuWait), csvText(sections).c_str(),
                 double(rs.gpuFrameMs), csvText(gpu).c_str(), rs.drawCalls, rs.batches, rs.triangles, rs.shadowTriangles,
                 rs.meshesDrawn, rs.meshesCulled, rs.meshesOccluded, rs.probeTriangles, double(rs.gpuMemoryMB),
                 double(rs.gpuBudgetMB), w.chunks, double(w.chunkMegabytes), w.people, w.cars, w.carsPhysics, w.bodies,
                 w.activeBodies, double(w.player.x), double(w.player.y), double(w.player.z), double(w.camera.x),
                 double(w.camera.y), double(w.camera.z), double(w.headingDeg), w.inCar ? 1 : 0,
                 csvText(w.stressTest).c_str(), double(w.stressSeconds), over(33.4f), over(50.0f), over(100.0f),
                 w.meshesUploaded, double(w.uploadMegabytes), w.streamHoles, w.streamHoleFrames,
                 double(w.streamUploadWorstMs), w.streamWaitingCopies, double(w.streamCacheMB), double(w.streamDetailScale),
                 double(w.speedKmh), double(rs.streamHeapMB), double(rs.streamUsedMB), double(rs.stagingMB), rs.copiesInFlight,
                 static_cast<unsigned long long>(rs.copyWaits), double(rs.recordMs), rs.commandLists, rs.asyncCompute ? 1 : 0,
                 double(rs.gpuSystemMemoryMB), double(rs.streamDedicatedMB),
                 static_cast<unsigned long long>(redline::meshesDrawnAfterFree()), w.effectPuffs, w.effectDropped,
                 double(w.effectScreens), double(w.effectDetail), double(redline::liveMeshBytes()) / (1024.0 * 1024.0),
                 double(rs.textureMB), double(rs.targetMB), double(rs.rayTracingMB), csvText(meshKindsShort()).c_str());
    std::fflush(m_file);
}

namespace {
double mb(size_t bytes) { return double(bytes) / (1024.0 * 1024.0); }
} // namespace

std::string videoMemoryBreakdown(const redline::RenderStats& rs, size_t topKinds)
{
    const std::vector<redline::MeshKindBytes> kinds = redline::meshBytesByKind();
    size_t meshBytes = 0;
    for (const auto& k : kinds)
        meshBytes += k.bytes;
    char head[600];
    const double counted = mb(meshBytes) + double(rs.textureMB) + double(rs.targetMB) + double(rs.rayTracingMB);
    const double total = double(rs.gpuMemoryMB) + double(rs.gpuSystemMemoryMB);
    std::snprintf(head, sizeof head,
                  "Video memory: %.0f MB on the card + %.0f MB moved out to system RAM (budget %.0f MB). Meshes %.0f MB, "
                  "textures %.0f, render targets %.0f, ray tracing %.0f, the rest %.0f (DLSS, driver, geometry heaps' "
                  "free space, buffers). Geometry heaps %.0f MB reserved, %.0f used; upload staging %.0f. Meshes by kind:",
                  double(rs.gpuMemoryMB), double(rs.gpuSystemMemoryMB), double(rs.gpuBudgetMB), mb(meshBytes),
                  double(rs.textureMB), double(rs.targetMB), double(rs.rayTracingMB), std::max(0.0, total - counted),
                  double(rs.streamHeapMB), double(rs.streamUsedMB), double(rs.stagingMB));
    std::string out = head;
    size_t rest = 0, restMeshes = 0;
    for (size_t i = 0; i < kinds.size(); ++i) {
        if (i >= topKinds) {
            rest += kinds[i].bytes;
            restMeshes += kinds[i].meshes;
            continue;
        }
        char part[200];
        std::snprintf(part, sizeof part, "%s %s %.0f MB (%zu)", i ? ";" : "", kinds[i].kind, mb(kinds[i].bytes), kinds[i].meshes);
        out += part;
    }
    if (rest > 0) {
        char part[96];
        std::snprintf(part, sizeof part, "; the rest %.0f MB (%zu)", mb(rest), restMeshes);
        out += part;
    }
    return out;
}

std::string meshKindsShort(size_t topKinds)
{
    const std::vector<redline::MeshKindBytes> kinds = redline::meshBytesByKind();
    std::string out;
    for (size_t i = 0; i < kinds.size() && i < topKinds; ++i) {
        char part[160];
        std::snprintf(part, sizeof part, "%s%s=%.0f", i ? ";" : "", kinds[i].kind, mb(kinds[i].bytes));
        out += part;
    }
    return out;
}

} // namespace sandbox
