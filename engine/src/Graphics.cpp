#include "redline/Graphics.h"
#include "redline/Crash.h"
#include "redline/Log.h"
#include "redline/Frustum.h"
#include "redline/Profiler.h"

#include "gl/GLRenderer.h"
#if defined(REDLINE_HAS_D3D12)
#include "d3d12/D3D12Renderer.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <exception>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <string>
#include <unordered_map>

namespace redline {

const char* graphicsApiName(GraphicsApi api)
{
    switch (api) {
    case GraphicsApi::Direct3D12: return "Direct3D 12";
    case GraphicsApi::OpenGL: return "OpenGL";
    default: return "Auto";
    }
}

Bounds MeshInstance::worldBounds() const
{
    if (bounds.valid())
        return bounds;
    Bounds out;
    if (!mesh || !mesh->bounds().valid())
        return out;
    const Bounds& b = mesh->bounds();
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 corner((i & 1) ? b.max.x : b.min.x, (i & 2) ? b.max.y : b.min.y, (i & 4) ? b.max.z : b.min.z);
        out.include(rotation * corner + position);
    }
    return out;
}

void Renderer::gatherDraws(const std::vector<const Mesh*>& meshes, const std::vector<MeshInstance>& instances)
{
    m_draws.clear();
    m_ranges.clear();
    m_draws.reserve(meshes.size() + instances.size());
    // A pointer to a mesh destroyed since it was put in the list (vvslov 12-23: a torn-off supercar
    // wheel drawn with the wheel mesh freed when its pack was read in) reads freed memory and can
    // hang the GPU: those draws are dropped here, and counted (meshesDrawnAfterFree).
    auto alive = [](const Mesh* m) {
        if (!m)
            return false;
        if (meshAlive(m))
            return true;
        noteMeshDrawnAfterFree(m);
        return false;
    };
    for (const Mesh* m : meshes)
        if (alive(m) && m->gpu())
            m_draws.push_back({m, glm::mat3(1.0f), m->origin(), m->bounds(), glm::vec4(0.0f, 0.0f, 0.0f, 64.0f)});
    const size_t firstInstance = m_draws.size();
    for (const MeshInstance& i : instances)
        if (alive(i.mesh) && i.mesh->gpu())
            m_draws.push_back({i.mesh, i.rotation, i.rotation * i.mesh->origin() + i.position, i.worldBounds(), i.params,
                               i.mesh->skinned() ? i.bones : -1, i.fade});
    size_t at = firstInstance;
    for (const MeshInstance& i : instances)
        if (i.mesh && meshAlive(i.mesh) && i.mesh->gpu())
            m_draws[at++].previousBones = i.mesh->skinned() ? i.previousBones : -1;
    matchMotion(firstInstance);
    at = firstInstance;
    for (const MeshInstance& i : instances) {
        if (!i.mesh || !meshAlive(i.mesh) || !i.mesh->gpu())
            continue;
        DrawEntry& original = m_draws[at++];
        if (!alive(i.shadowMesh) || !i.shadowMesh->gpu())
            continue;
        original.hasProxy = true;
        original.proxyEverywhere = i.shadowMeshEverywhere;
        DrawEntry proxy = original;
        proxy.mesh = i.shadowMesh;
        proxy.origin = i.rotation * i.shadowMesh->origin() + i.position;
        proxy.hasProxy = false;
        proxy.shadowProxy = true;
        m_draws.push_back(proxy);
    }
    for (const Mesh* m : coarseMeshes)
        if (alive(m) && m->gpu())
            m_draws.push_back({m, glm::mat3(1.0f), m->origin(), m->bounds(), glm::vec4(0.0f, 0.0f, 0.0f, 64.0f), -1, 0.0f, true});
    m_coarseHidden.clear();
    m_coarseHidden.insert(coarseReplaced.begin(), coarseReplaced.end());
    coarseMeshes.clear();
    coarseReplaced.clear();
}

void Renderer::setLocalExposureLevel(int level)
{
    // Unreal suggests 0.6-1 for the contrasts and 0.4-0.6 for the blurred blend.
    struct Level { float highlight, shadow, blend; };
    static const Level kLevels[4] = {{1.0f, 1.0f, 0.4f}, {0.88f, 0.94f, 0.45f}, {0.8f, 0.88f, 0.4f}, {0.66f, 0.78f, 0.5f}};
    const Level& l = kLevels[std::clamp(level, 0, 3)];
    localExposure = level > 0;
    localHighlightContrast = l.highlight;
    localShadowContrast = l.shadow;
    localBlurredBlend = l.blend;
}

void Renderer::matchMotion(size_t firstInstance)
{
    constexpr float kReach = 4.0f; // 240 m/s at 60 fps: anything farther is a different copy (or a jump)
    std::unordered_map<const Mesh*, std::vector<PrevCopy>> now;
    for (size_t d = firstInstance; d < m_draws.size(); ++d)
        now[m_draws[d].mesh].push_back({m_draws[d].origin, m_draws[d].rotation});
    for (size_t d = firstInstance; d < m_draws.size(); ++d) {
        DrawEntry& e = m_draws[d];
        e.spin = 0.0f;
        const auto it = m_prevOrigins.find(e.mesh);
        if (it == m_prevOrigins.end())
            continue;
        const std::vector<PrevCopy>& prev = it->second;
        auto lo = std::lower_bound(prev.begin(), prev.end(), e.origin.x - kReach,
                                   [](const PrevCopy& p, float x) { return p.origin.x < x; });
        float best = kReach * kReach;
        const PrevCopy* bestAt = nullptr;
        for (; lo != prev.end() && lo->origin.x <= e.origin.x + kReach; ++lo) {
            const glm::vec3 v = e.origin - lo->origin;
            const float d2 = glm::dot(v, v);
            if (d2 < best) {
                best = d2;
                bestAt = &*lo;
            }
        }
        const glm::vec3 m = bestAt ? e.origin - bestAt->origin : glm::vec3(0.0f);
        const bool fine = e.mesh->tracksMotion() || e.previousBones >= 0; // its own points' motion is exact: so must this be
        e.motion = fine || glm::dot(m, m) > 1e-6f ? m : glm::vec3(0.0f);
        // Turning about its own X axis (a wheel, spun that way by the game: Teo's cars, the traffic): motion vectors
        // know only how far a copy moved, so a spinning wheel's spokes smeared and stood still under temporal AA and
        // DLSS (vvslov 01-02: the Watchfire Imperial's spoke glitch). Last frame's turn, as far as it was one about X.
        if (bestAt && !fine && bestAt->rotation != e.rotation) {
            const glm::mat3 delta = glm::inverse(e.rotation) * bestAt->rotation; // local now -> local last frame
            if (delta[0][0] > 0.999f && std::abs(delta[1][0]) < 0.02f && std::abs(delta[2][0]) < 0.02f)
                e.spin = std::atan2(delta[1][2], delta[1][1]);
        }
    }
    for (auto& [mesh, list] : now)
        std::sort(list.begin(), list.end(), [](const PrevCopy& a, const PrevCopy& b) { return a.origin.x < b.origin.x; });
    m_prevOrigins = std::move(now);
}

float Renderer::stepClock(float time)
{
    const float dt = time - m_lastClock;
    m_frameDt = (m_lastClock >= 0.0f && dt > 0.0f && dt < 0.5f) ? dt : 0.0f;
    m_lastClock = time;
    return m_frameDt;
}

Renderer::InstanceRecord Renderer::instanceRecord(const DrawEntry& d, const glm::vec3& relativeTo)
{
    InstanceRecord r;
    const glm::vec3 o = d.origin - relativeTo;
    for (int row = 0; row < 3; ++row) // glm is column-major: row r = (m[0][r], m[1][r], m[2][r])
        r.rows[row] = {d.rotation[0][row], d.rotation[1][row], d.rotation[2][row], o[row]};
    r.params = d.params;
    r.extra = glm::vec4(float(std::max(d.bones, 0)), d.fade, float(d.previousBones + 1), 0.0f); // z: 1 + the first of last frame's bones, 0 = none
    r.motion = glm::vec4(d.motion, d.spin);
    return r;
}

void Renderer::batchDraws(std::vector<uint32_t>& picked, const glm::vec3& camera, const glm::vec3& relativeTo,
                          std::vector<InstanceRecord>& records, std::vector<DrawBatch>& batches)
{
    auto distance2 = [&](uint32_t i) {
        const Bounds& b = m_draws[i].bounds;
        const glm::vec3 d = glm::clamp(camera, b.min, b.max) - camera; // to the nearest point of the box
        return glm::dot(d, d);
    };
    // Group by mesh (any order inside a group), remembering each group's nearest copy.
    auto skinned = [&](uint32_t i) { return m_draws[i].bones >= 0; };
    if (instancing)
        std::sort(picked.begin(), picked.end(), [&](uint32_t a, uint32_t b) {
            if (m_draws[a].mesh != m_draws[b].mesh)
                return std::less<const Mesh*>()(m_draws[a].mesh, m_draws[b].mesh);
            if (skinned(a) != skinned(b))
                return skinned(b);
            return a < b;
        });
    struct Group {
        float nearest;
        size_t begin, end; // into picked
    };
    std::vector<Group> groups;
    for (size_t k = 0; k < picked.size();) {
        const Mesh* mesh = m_draws[picked[k]].mesh;
        Group g{1e30f, k, k};
        do {
            g.nearest = std::min(g.nearest, distance2(picked[k]));
            ++k;
        } while (instancing && k < picked.size() && m_draws[picked[k]].mesh == mesh &&
                 skinned(picked[k]) == skinned(picked[g.begin]));
        g.end = k;
        groups.push_back(g);
    }
    // Nearest group first: whatever is in front fills the depth buffer early.
    // Unskinned first, then skinned; nearest first within each.
    std::stable_sort(groups.begin(), groups.end(), [&](const Group& a, const Group& b) {
        const bool sa = skinned(picked[a.begin]), sb = skinned(picked[b.begin]);
        return sa != sb ? sb : a.nearest < b.nearest;
    });
    for (const Group& g : groups) {
        DrawBatch batch{m_draws[picked[g.begin]].mesh, uint32_t(records.size()), uint32_t(g.end - g.begin),
                        skinned(picked[g.begin])};
        // One copy of a clustered mesh: only the pieces this pass can see.
        if (m_clusterPass && m_clusterPass->gpu && batch.count == 1 && !batch.skinned && !batch.mesh->clusters().empty()) {
            // The graphics card culls its clusters (virtual geometry G2): it
            // counts the triangles it keeps (RenderStats::gpuClusterTriangles).
            batch.gpuClusters = true;
            ++m_stats.gpuClusterMeshes;
            if (m_clusterPass->main)
                m_stats.triangles -= std::min(m_stats.triangles, batch.mesh->triangleCount());
        } else if (m_clusterPass && clusterCulling && batch.count == 1 && !batch.skinned && !batch.mesh->clusters().empty()) {
            const DrawEntry& d = m_draws[picked[g.begin]];
            ClusterCounters cc;
            batch.firstRange = uint32_t(m_ranges.size());
            batch.rangeCount = uint32_t(cullClusters(batch.mesh->clusters(), d.rotation, d.origin, m_clusterPass->view, m_ranges, cc));
            m_stats.clustersTested += cc.tested;
            m_stats.clustersDrawn += cc.drawn;
            m_stats.clustersOffScreen += cc.culledFrustum;
            m_stats.clustersBackface += cc.culledBackface;
            m_stats.clustersOccluded += cc.culledOccluded;
            m_stats.clusterRanges += batch.rangeCount;
            if (m_clusterPass->main) {
                m_stats.clusterTrianglesCulled += cc.trianglesCulled;
                m_stats.triangles -= std::min(m_stats.triangles, cc.trianglesCulled);
            } else if (m_clusterPass->probe) {
                m_stats.probeTriangles -= std::min(m_stats.probeTriangles, cc.trianglesCulled);
            } else {
                m_stats.clusterShadowTrianglesCulled += cc.trianglesCulled;
            }
            if (batch.rangeCount == 0)
                continue; // nothing of it shows
        }
        for (size_t k = g.begin; k < g.end; ++k)
            records.push_back(instanceRecord(m_draws[picked[k]], relativeTo));
        batches.push_back(batch);
        ++m_stats.drawCalls;
        if (batch.count > 1)
            ++m_stats.batches;
    }
}

size_t Renderer::batchTriangles(const DrawBatch& b) const
{
    if (b.gpuClusters)
        return 0; // counted by the graphics card
    if (b.rangeCount == 0)
        return b.mesh->triangleCount() * b.count;
    size_t indices = 0;
    for (uint32_t r = 0; r < b.rangeCount; ++r)
        indices += m_ranges[b.firstRange + r].count;
    return indices / 3;
}

namespace {
float halton(uint32_t i, uint32_t base)
{
    float f = 1.0f, r = 0.0f;
    while (i > 0) {
        f /= float(base);
        r += f * float(i % base);
        i /= base;
    }
    return r;
}
} // namespace

CameraView Renderer::jitterCamera(const CameraView& camera, glm::ivec2 size)
{
    m_taa.active = (temporalAA || m_jitterForUpscaler) && size.x > 0 && size.y > 0;
    m_taa.viewProj = camera.projection * camera.view;
    m_taa.camera = camera.position;
    {
        const glm::vec3 moved = camera.position - m_taa.prevCamera;
        m_taa.motionValid = m_taa.havePrev && glm::dot(moved, moved) < 15.0f * 15.0f;
    }
    if (!m_taa.active) {
        m_taa.jitter = glm::vec2(0.0f);
        return camera;
    }
    // A cut (teleport, new camera) or a new size: start the history again.
    const glm::vec3 moved = camera.position - m_taa.prevCamera;
    m_taa.historyValid = m_taa.prevActive && m_taa.prevSize == size && glm::dot(moved, moved) < 15.0f * 15.0f;
    // Halton (2, 3): 8 sub-pixel positions spread evenly over the pixel (more
    // for DLSS, which spreads them over several output pixels).
    const uint32_t i = (m_taa.frame % std::max(m_jitterPhases, 1u)) + 1u;
    m_taa.jitter = glm::vec2(halton(i, 2) - 0.5f, halton(i, 3) - 0.5f);
    CameraView out = camera;
    out.projection[2][0] += m_taa.jitter.x * 2.0f / float(size.x);
    out.projection[2][1] += m_taa.jitter.y * 2.0f / float(size.y);
    m_taa.prevSize = size;
    return out;
}

void Renderer::setCloudMap(clouds::CloudMap map)
{
    if (!map.valid()) { // no map: the camera's weather everywhere again
        if (m_cloudMap.valid()) {
            m_cloudMap = {};
            ++m_cloudMapVersion;
        }
        return;
    }
    m_cloudMap = std::move(map);
    m_cloudRange = m_cloudMap.heightRange();
    m_cloudRaining = m_cloudMap.raining();
    ++m_cloudMapVersion;
}

const clouds::CloudMap& Renderer::frameCloudMap(const Environment& env, glm::vec3& range)
{
    if (m_cloudMap.valid()) {
        range = glm::vec3(m_cloudRange, m_cloudRaining ? 0.0f : m_cloudRange.x);
        return m_cloudMap;
    }
    m_envCloudMap = clouds::uniformMap(env.cloudCover, env.storm.x, env.storm.y, env.storm.z, env.rainFx.y);
    const glm::vec2 r = m_envCloudMap.heightRange();
    range = glm::vec3(r, m_envCloudMap.raining() ? 0.0f : r.x);
    return m_envCloudMap;
}

void Renderer::finishTaaFrame()
{
    m_taa.prevActive = m_taa.active;
    // Kept even without TAA: motion blur reprojects with it.
    m_taa.prevViewProj = m_taa.viewProj;
    m_taa.prevCamera = m_taa.camera;
    m_taa.havePrev = true;
    if (!m_taa.active)
        return;
    m_taa.history ^= 1;
    ++m_taa.frame;
}

// Scene probe faces. Must match probeLookup() in both renderers' shaders.
const Renderer::ProbeFace Renderer::kProbeFaces[6] = {
    {{1, 0, 0}, {0, 1, 0}},  {{-1, 0, 0}, {0, 1, 0}}, {{0, 1, 0}, {0, 0, 1}},
    {{0, -1, 0}, {0, 0, -1}}, {{0, 0, 1}, {0, 1, 0}},  {{0, 0, -1}, {0, 1, 0}},
};

glm::mat4 Renderer::probeView(int face)
{
    return glm::lookAt(glm::vec3(0.0f), kProbeFaces[face].forward, kProbeFaces[face].up);
}

glm::mat4 Renderer::probeProjection()
{
    return glm::perspective(glm::radians(90.0f), 1.0f, 0.3f, 16000.0f);
}

bool Renderer::probeReadyFor(const glm::vec3& camera) const
{
    if (!sceneProbe || !reflectionsEnabled)
        return true;
    const glm::vec3 moved = camera - m_probe.center;
    const int n = std::clamp(probeFacesAfterCut, 1, 6);
    if ((!m_probe.valid && m_probe.filling == 0) || glm::dot(moved, moved) > 40.0f * 40.0f)
        return n >= 6;
    return m_probe.filling <= n;
}

void Renderer::planProbeFaces(const glm::vec3& camera, std::vector<int>& faces)
{
    faces.clear();
    if (!sceneProbe || !reflectionsEnabled) {
        m_probe.valid = false;
        m_probe.filling = 0;
        return;
    }
    const glm::vec3 moved = camera - m_probe.center;
    if ((!m_probe.valid && m_probe.filling == 0) || glm::dot(moved, moved) > 40.0f * 40.0f) {
        // A cut: all six again, a few a frame, the probe off till they're in (its old faces show somewhere else).
        m_probe.valid = false;
        m_probe.filling = 6;
        m_probe.next = 0;
    }
    if (m_probe.filling > 0) {
        const int n = std::clamp(probeFacesAfterCut, 1, 6);
        for (int k = 0; k < n && m_probe.filling > 0; ++k) {
            faces.push_back(m_probe.next);
            m_probe.next = (m_probe.next + 1) % 6;
            --m_probe.filling;
        }
        m_probe.valid = m_probe.filling == 0;
    } else {
        const int n = std::clamp(probeFacesPerFrame, 1, 6);
        for (int k = 0; k < n; ++k) {
            faces.push_back(m_probe.next);
            m_probe.next = (m_probe.next + 1) % 6;
        }
    }
    m_probe.center = camera;
    m_stats.probeFaces = faces.size();
}

void Renderer::pickProbeDraws(int face, const glm::vec3& center, std::vector<uint32_t>& out)
{
    const Frustum frustum(probeProjection() * glm::translate(probeView(face), -center));
    // One probe pixel at distance d is about d * 2 / kProbeSize metres across.
    const float pixel = 2.0f / float(kProbeSize);
    static const bool dbg = std::getenv("REDLINE_PROBE_LOG") != nullptr;
    static const float minPixels = [] {
        const char* v = std::getenv("REDLINE_PROBE_MIN_PIXELS");
        return v ? float(std::atof(v)) : 8.0f; // 8 probe pixels (was 4): same reflections, PSNR 59 dB at noon by Sentinel Tower
    }();
    size_t tris[5] = {}, count[5] = {};
    for (uint32_t i = 0; i < uint32_t(m_draws.size()); ++i) {
        const DrawEntry& d = m_draws[i];
        // Horizon meshes (distant land, the skyline) are a thin band at this size: fog and sky stand in.
        if (d.bones >= 0 || isGlassDraw(d.params) || isFurShellDraw(d.params) || isFadingIn(d) || isHorizonDraw(d.params) || m_coarseHidden.count(d.mesh) ||
            d.hasProxy || d.shadowProxy)
            continue;
        const glm::vec3 size = d.bounds.max - d.bounds.min;
        const float extent = std::max({size.x, size.y, size.z});
        const glm::vec3 nearest = glm::clamp(center, d.bounds.min, d.bounds.max);
        const float dist = glm::length(nearest - center);
        if (!d.coarseOnly && extent < dist * pixel * minPixels)
            continue; // props, trees and cars under a few probe pixels
        if (extent < 9.0f && dist < 4.0f)
            continue; // the player's car, the player, things brushing the camera
        if (!frustum.intersects(d.bounds))
            continue;
        out.push_back(i);
        m_stats.probeTriangles += d.mesh->triangleCount();
        if (dbg) {
            const int bucket = isHorizonDraw(d.params) ? 4 : d.coarseOnly ? 3 : dist < 200.0f ? 0 : dist < 1000.0f ? 1 : 2;
            tris[bucket] += d.mesh->triangleCount();
            ++count[bucket];
        }
    }
    if (dbg)
        std::fprintf(stderr, "probe face %d: near %zu/%zuk, mid %zu/%zuk, far %zu/%zuk, coarse %zu/%zuk, horizon %zu/%zuk\n", face,
                     count[0], tris[0] / 1000, count[1], tris[1] / 1000, count[2], tris[2] / 1000, count[3], tris[3] / 1000,
                     count[4], tris[4] / 1000);
}

bool Renderer::prepareOcclusion(const CameraView& camera)
{
    m_stats.occluders = 0;
    if (!occlusionCulling || occluders.empty()) {
        occluders.clear();
        return false;
    }
    profile::Scope scope("occlusion");
    m_occlusion.begin(camera.projection * camera.view, camera.position);
    for (const OccluderBox& b : occluders)
        m_occlusion.addBox(b);
    m_stats.occluders = occluders.size();
    occluders.clear();
    m_occlusion.finish();
    if (!screenshotPath.empty() && std::getenv("REDLINE_OCCLUSION_DUMP")) {
        // Debugging: the occlusion buffer as a greyscale picture next to the screenshot.
        const std::vector<uint8_t> img = m_occlusion.debugImage();
        if (std::FILE* f = std::fopen((screenshotPath + ".occlusion.pgm").c_str(), "wb")) {
            std::fprintf(f, "P5 %d %d 255\n", OcclusionBuffer::kWidth, OcclusionBuffer::kHeight);
            std::fwrite(img.data(), 1, img.size(), f);
            std::fclose(f);
        }
    }
    return true;
}

bool Renderer::hiddenByOccluders(const DrawEntry& d)
{
    if (!m_occlusion.occluded(d.bounds))
        return false;
    ++m_stats.meshesOccluded;
    m_stats.trianglesOccluded += d.mesh->triangleCount();
    return true;
}

void Renderer::logHeaviestDraws(const std::vector<uint32_t>& visible, const glm::vec3& camera) const
{
    std::vector<uint32_t> v = visible;
    std::sort(v.begin(), v.end(), [&](uint32_t a, uint32_t b) {
        return m_draws[a].mesh->triangleCount() > m_draws[b].mesh->triangleCount();
    });
    size_t total = 0;
    for (uint32_t i : visible)
        total += m_draws[i].mesh->triangleCount();
    log::info("Heaviest draws in view (" + std::to_string(total / 1000) + "k triangles in " + std::to_string(visible.size()) + " draws):");
    for (size_t k = 0; k < v.size() && k < 25; ++k) {
        const DrawEntry& d = m_draws[v[k]];
        const glm::vec3 c = (d.bounds.min + d.bounds.max) * 0.5f;
        const glm::vec3 size = d.bounds.max - d.bounds.min;
        char line[200];
        std::snprintf(line, sizeof line, "  %6zuk tris  %5.0f m away  box %.0f x %.0f x %.0f m  at (%.0f, %.0f)  flags %.0f",
                      d.mesh->triangleCount() / 1000, double(glm::length(c - camera)), double(size.x), double(size.y),
                      double(size.z), double(c.x), double(c.z), double(d.params.w));
        log::info(line);
    }
}

void Renderer::storeCapture(const uint8_t* pixels, uint32_t width, uint32_t height, size_t rowPitch, bool bottomUp, bool bgra)
{
    captureFrame = false;
    if (!pixels || width == 0 || height == 0)
        return;
    capture.width = width;
    capture.height = height;
    capture.rgba.resize(size_t(width) * height * 4);
    for (uint32_t y = 0; y < height; ++y) {
        const uint8_t* src = pixels + size_t(bottomUp ? height - 1 - y : y) * rowPitch;
        uint8_t* dst = capture.rgba.data() + size_t(y) * width * 4;
        for (uint32_t x = 0; x < width; ++x) {
            dst[x * 4 + 0] = src[x * 4 + (bgra ? 2 : 0)];
            dst[x * 4 + 1] = src[x * 4 + 1];
            dst[x * 4 + 2] = src[x * 4 + (bgra ? 0 : 2)];
            dst[x * 4 + 3] = 255;
        }
    }
    ++capture.serial;
}

void Renderer::saveScreenshot(const uint8_t* rgba, uint32_t width, uint32_t height, size_t rowPitch, bool bottomUp)
{
    const std::string path = screenshotPath;
    screenshotPath.clear();
    if (!rgba || width == 0 || height == 0)
        return;
    // 24-bit BMP: rows of BGR padded to 4 bytes, bottom row first.
    const uint32_t row = (width * 3u + 3u) & ~3u;
    const uint32_t imageBytes = row * height;
    uint8_t header[54] = {};
    auto put32 = [&](int at, uint32_t v) {
        for (int i = 0; i < 4; ++i)
            header[at + i] = uint8_t(v >> (8 * i));
    };
    header[0] = 'B';
    header[1] = 'M';
    put32(2, 54u + imageBytes);
    put32(10, 54u);
    put32(14, 40u);
    put32(18, width);
    put32(22, height);
    header[26] = 1;  // planes
    header[28] = 24; // bits per pixel
    put32(34, imageBytes);
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        log::error("Could not write the screenshot " + path);
        return;
    }
    std::fwrite(header, 1, sizeof header, f);
    std::vector<uint8_t> line(row, 0);
    for (uint32_t y = 0; y < height; ++y) {
        // BMP wants the bottom row first.
        const uint32_t src = bottomUp ? y : height - 1 - y;
        const uint8_t* p = rgba + size_t(src) * rowPitch;
        for (uint32_t x = 0; x < width; ++x) {
            line[x * 3 + 0] = p[x * 4 + 2];
            line[x * 3 + 1] = p[x * 4 + 1];
            line[x * 3 + 2] = p[x * 4 + 0];
        }
        std::fwrite(line.data(), 1, row, f);
    }
    const bool ok = std::fclose(f) == 0;
    if (ok)
        log::info("Screenshot saved: " + path + " (" + std::to_string(width) + "x" + std::to_string(height) + ")");
    else
        log::error("Could not finish the screenshot " + path);
}

glm::vec4 ColorGrade::curve() const
{
    // y = x^a / (x^(a*d) * b + c), with b and c chosen so that 0.18 -> midGrey
    // and whitePoint -> 1 (Lottes 2016).
    const double a = std::max(contrast, 0.2f), d = std::clamp(shoulder, 0.5f, 1.2f);
    const double mi = 0.18, mo = std::clamp(midGrey, 0.02f, 0.9f), hdr = std::max(whitePoint, 1.0f);
    const double hAD = std::pow(hdr, a * d), mAD = std::pow(mi, a * d), hA = std::pow(hdr, a), mA = std::pow(mi, a);
    const double den = (hAD - mAD) * mo;
    if (std::abs(den) < 1e-9)
        return {1.0f, 1.0f, 1.0f, 0.0f}; // degenerate: x / (x + 0)
    const double b = (-mA + hA * mo) / den;
    const double c = (hAD * mA - hA * mAD * mo) / den;
    return {float(a), float(d), float(b), float(c)};
}

ColorGrade ColorGrade::mixedWith(const ColorGrade& o, float t) const
{
    auto m = [t](auto x, auto y) { return x + (y - x) * t; };
    ColorGrade g;
    g.contrast = m(contrast, o.contrast);
    g.shoulder = m(shoulder, o.shoulder);
    g.whitePoint = m(whitePoint, o.whitePoint);
    g.midGrey = m(midGrey, o.midGrey);
    g.saturation = m(saturation, o.saturation);
    g.sCurve = m(sCurve, o.sCurve);
    g.whiteBalance = m(whiteBalance, o.whiteBalance);
    g.shadows = m(shadows, o.shadows);
    g.highlights = m(highlights, o.highlights);
    return g;
}

Environment Environment::preset(TimeOfDay time)
{
    Environment e; // Noon is the default
    // The grades, after the reference study (sun-bleached Florida-style days:
    // warm whites, rich but not neon colour, cool clean shadows; long orange
    // evenings with teal shade; violet dusks; nights of warm sodium light over
    // blue-green shadow, punchy contrast and soft highlight roll-off so neon
    // and headlights glow instead of clipping).
    ColorGrade& g = e.grade;
    g.contrast = 1.68f;
    g.saturation = 1.16f;
    g.whiteBalance = {1.02f, 1.0f, 0.97f};
    g.shadows = {0.975f, 0.995f, 1.03f};
    g.highlights = {1.025f, 1.008f, 0.975f};
    switch (time) {
    case TimeOfDay::GoldenHour:
        e.sunDirection = glm::normalize(glm::vec3(-0.70f, 0.20f, 0.55f));
        e.sunColor = {1.0f, 0.64f, 0.36f};
        e.sunIntensity = 2.3f;
        e.skyZenith = {0.11f, 0.20f, 0.46f};
        e.skyHorizon = {0.86f, 0.62f, 0.44f};
        e.groundBounce = {0.30f, 0.22f, 0.16f};
        e.ambientIntensity = 0.5f;
        e.exposure = 1.15f;
        e.exposureKey = 0.45f;
        e.nightLights = 0.15f;
        g.contrast = 1.66f;
        g.shoulder = 0.955f;
        g.whitePoint = 7.0f;
        g.saturation = 1.2f;
        g.whiteBalance = {1.05f, 0.995f, 0.92f};
        g.shadows = {0.94f, 0.985f, 1.06f};
        g.highlights = {1.05f, 1.0f, 0.92f};
        break;
    case TimeOfDay::Dusk:
        e.sunDirection = glm::normalize(glm::vec3(-0.75f, 0.035f, 0.60f));
        e.sunColor = {1.0f, 0.42f, 0.22f};
        e.sunIntensity = 1.1f;
        e.skyZenith = {0.045f, 0.07f, 0.20f};
        e.skyHorizon = {0.55f, 0.32f, 0.30f};
        e.groundBounce = {0.12f, 0.09f, 0.08f};
        e.ambientIntensity = 0.45f;
        e.exposure = 1.7f;
        e.nightLights = 0.65f;
        g.contrast = 1.64f;
        g.shoulder = 0.95f;
        g.whitePoint = 8.0f;
        g.saturation = 1.18f;
        g.whiteBalance = {1.02f, 0.97f, 1.0f};
        g.shadows = {0.95f, 0.955f, 1.08f};
        g.highlights = {1.06f, 0.985f, 0.94f};
        break;
    case TimeOfDay::Night:
        // The "sun" is the moon: dim and blue.
        e.sunDirection = glm::normalize(glm::vec3(0.30f, 0.60f, -0.40f));
        e.sunColor = {0.55f, 0.65f, 1.0f};
        e.sunIntensity = 0.10f;
        e.skyZenith = {0.0028f, 0.0055f, 0.0180f}; // near black, a hint of blue
        e.skyHorizon = {0.024f, 0.019f, 0.016f};    // warm glow of city lights on the haze (low, faint)
        e.groundBounce = {0.035f, 0.028f, 0.022f};
        e.ambientIntensity = 0.55f;
        e.exposure = 3.2f;
        e.exposureKey = 0.12f;
        e.nightLights = 1.0f;
        g.contrast = 1.74f;
        g.shoulder = 0.93f;
        g.whitePoint = 10.0f;
        g.saturation = 1.14f;
        g.whiteBalance = {1.0f, 0.99f, 1.0f};
        g.shadows = {0.92f, 0.985f, 1.1f};
        g.highlights = {1.08f, 1.0f, 0.88f};
        break;
    default:
        break;
    }
    return e;
}

Environment Environment::blendLight(const Environment& a, const Environment& b, float t)
{
    Environment e = a;
    auto m = [t](auto x, auto y) { return x + (y - x) * t; };
    e.sunDirection = glm::normalize(m(a.sunDirection, b.sunDirection));
    e.sunColor = m(a.sunColor, b.sunColor);
    e.sunIntensity = m(a.sunIntensity, b.sunIntensity);
    e.skyZenith = m(a.skyZenith, b.skyZenith);
    e.skyHorizon = m(a.skyHorizon, b.skyHorizon);
    e.groundBounce = m(a.groundBounce, b.groundBounce);
    e.ambientIntensity = m(a.ambientIntensity, b.ambientIntensity);
    e.exposure = m(a.exposure, b.exposure);
    e.exposureKey = m(a.exposureKey, b.exposureKey);
    e.nightLights = m(a.nightLights, b.nightLights);
    e.twilight = m(a.twilight, b.twilight);
    e.grade = a.grade.mixedWith(b.grade, t);
    return e;
}

Environment Environment::forSun(const glm::vec3& sunDir, const glm::vec3& moonDir)
{
    const float h = sunDir.y; // sine of the sun's height
    auto smooth = [](float a, float b, float x) {
        const float k = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
        return k * k * (3.0f - 2.0f * k);
    };
    static const Environment noon = preset(TimeOfDay::Noon), golden = preset(TimeOfDay::GoldenHour),
                             dusk = preset(TimeOfDay::Dusk), night = preset(TimeOfDay::Night);
    Environment e;
    if (h >= 0.21f)
        e = blendLight(golden, noon, smooth(0.21f, 0.5f, h)); // ~12 to 30 degrees
    else if (h >= 0.035f)
        e = blendLight(dusk, golden, smooth(0.035f, 0.21f, h));
    else
        e = blendLight(night, dusk, smooth(-0.2f, 0.035f, h)); // twilight to nautical dusk (-12 degrees)
    // The blue hour (sun ~2 to 9 degrees down): the sky overhead turns a deep, saturated blue.
    // Most of that blue is ozone, not Rayleigh scattering: with the sun below the horizon its
    // light reaches the zenith along a long, high path through the ozone layer, whose Chappuis
    // band soaks up the orange and red (Hulburt 1953). A plain blend of the dusk and night
    // colours misses it and goes brown or lilac. Only a thin warm band stays low over where the
    // sun set (Environment::twilight); clouds lose the sun and turn dark blue.
    static const Environment blueHour = [] {
        Environment b = preset(TimeOfDay::Dusk);
        b.sunColor = {0.55f, 0.62f, 1.0f};   // what light there is comes from the blue sky
        b.sunIntensity = 0.22f;
        b.skyZenith = {0.010f, 0.032f, 0.16f};
        b.skyHorizon = {0.07f, 0.10f, 0.25f};
        b.groundBounce = {0.03f, 0.036f, 0.06f};
        b.ambientIntensity = 0.5f;
        b.exposure = 2.4f;
        b.exposureKey = 0.12f;
        b.nightLights = 0.95f;
        b.grade.saturation = 1.22f;
        b.grade.whiteBalance = {0.96f, 0.99f, 1.06f};
        b.grade.shadows = {0.92f, 0.97f, 1.1f};
        b.grade.highlights = {1.04f, 1.0f, 0.95f}; // city lights stay warm against the blue
        return b;
    }();
    const float blue = smooth(0.01f, -0.08f, h) * (1.0f - smooth(-0.10f, -0.26f, h)); // in from sunset to ~-5 degrees, out by ~-15: no steps
    if (blue > 0.0f)
        e = blendLight(e, blueHour, blue);
    {
        const glm::vec2 set = glm::vec2(sunDir.x, sunDir.z);
        const float len = glm::length(set);
        const float band = smooth(0.06f, 0.0f, h) * (1.0f - smooth(-0.07f, -0.17f, h)); // sunset to ~-10 degrees
        e.twilight = len > 1e-4f ? glm::vec4(set.x / len, 0.0f, set.y / len, band) : glm::vec4(0.0f);
    }
    // Brightness falls steadily from sunset into night: the auto exposure's target (exposureKey)
    // follows the sun down on its own log-linear curve rather than the presets' blends,
    // which stepped (a drop at the blue hour, then a plateau). Night is darker than the
    // presets alone gave: the sky near black overhead, the streets kept as bright (lower key,
    // darker sky: the exposure the lights get stays about the same).
    if (h < 0.035f) {
        static const float hs[] = {0.035f, -0.05f, -0.12f, -0.21f, -0.30f};
        static const float keys[] = {0.40f, 0.20f, 0.11f, 0.055f, 0.036f};
        float key = keys[4];
        for (int i = 0; i < 4; ++i)
            if (h <= hs[i] && h > hs[i + 1]) {
                const float t = (hs[i] - h) / (hs[i] - hs[i + 1]);
                key = keys[i] * std::pow(keys[i + 1] / keys[i], t);
            }
        e.exposureKey = key;
    }
    // The light comes from the sun while it's up or just under the horizon
    // (twilight is the sky's light: soft, from where it set); then the moon.
    const glm::vec3 low = glm::normalize(glm::vec3(sunDir.x, std::max(sunDir.y, 0.03f), sunDir.z));
    const float byMoon = smooth(-0.02f, -0.12f, h);
    e.sunDirection = glm::normalize(glm::mix(low, glm::normalize(moonDir), byMoon));
    // Through the swap the direct light is at its dimmest, so shadows don't jump.
    e.sunIntensity *= 1.0f - 0.85f * smooth(-0.01f, -0.06f, h) * (1.0f - smooth(-0.08f, -0.13f, h));
    return e;
}

const char* Environment::timeOfDayName(TimeOfDay time)
{
    switch (time) {
    case TimeOfDay::GoldenHour: return "golden hour";
    case TimeOfDay::Dusk: return "dusk";
    case TimeOfDay::Night: return "night";
    default: return "noon";
    }
}

namespace {
Graphics openGLGraphics(WindowSettings settings)
{
    settings.openGL = true;
    Graphics g;
    g.window = std::make_unique<Window>(settings);
    g.renderer = std::make_unique<GLRenderer>(*g.window);
    return g;
}
} // namespace

Graphics createGraphics(const WindowSettings& settings, GraphicsApi api)
{
#if defined(REDLINE_HAS_D3D12)
    if (api != GraphicsApi::OpenGL) {
        try {
            WindowSettings s = settings;
            s.openGL = false;
            Graphics g;
            g.window = std::make_unique<Window>(s);
            g.renderer = std::make_unique<D3D12Renderer>(*g.window);
            log::info(std::string("Renderer: Direct3D 12 on ") + g.renderer->deviceName());
            return g;
        } catch (const std::exception& e) {
            log::error(std::string("Direct3D 12 could not start: ") + e.what());
            log::info("Falling back to OpenGL.");
        }
    }
#else
    if (api == GraphicsApi::Direct3D12)
        log::info("Direct3D 12 is only available on Windows. Using OpenGL.");
#endif
    Graphics g = openGLGraphics(settings);
    log::info(std::string("Renderer: OpenGL on ") + g.renderer->deviceName());
    crash::note("Renderer", "OpenGL");
    crash::note("Graphics card", g.renderer->deviceName());
    return g;
}


Renderer::CascadeFit Renderer::fitCascades(const glm::vec3& camPos, const glm::vec3& forward, const glm::mat4& projection,
                                           float nearPlane, float shadowDistance, uint32_t shadowSize,
                                           const glm::vec3& sunDirection)
{
    CascadeFit fit;
    const float shadowFar = std::max(shadowDistance, nearPlane + 10.0f);
    // Cascades 1-4: the view to the shadow distance in four slices (mostly even, a fifth logarithmic).
    constexpr uint32_t kFar = kShadowCascades - 1;
    for (uint32_t i = 0; i < kFar; ++i) {
        const float f = float(i + 1) / float(kFar);
        const float logSplit = nearPlane * std::pow(shadowFar / nearPlane, f);
        const float uniSplit = nearPlane + (shadowFar - nearPlane) * f;
        fit.splits[i + 1] = glm::mix(uniSplit, logSplit, 0.8f);
    }
    // Cascade 0, the close one: the first few metres round the camera (Teo, faces, the inside of a car or a
    // room) at about a centimetre a pixel instead of the first slice's five. Its slice is cut out of cascade 1's.
    fit.splits[0] = std::min(kCloseShadowReach, fit.splits[1] * 0.5f);
    const float tanX = 1.0f / projection[0][0], tanY = 1.0f / projection[1][1];
    const float k2 = tanX * tanX + tanY * tanY;
    const glm::vec3 toSun = glm::normalize(sunDirection);
    const glm::vec3 lightUp = std::abs(toSun.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    const glm::mat4 lightRot = glm::lookAt(glm::vec3(0.0f), -toSun, lightUp);
    for (uint32_t c = 0; c < kShadowCascades; ++c) {
        const float n = c == 0 ? nearPlane : fit.splits[c - 1];
        const float f = fit.splits[c];
        const float centerDist = std::min((f + n) * 0.5f * (1.0f + k2), f);
        float r = std::sqrt(f * f * k2 + (f - centerDist) * (f - centerDist));
        r = std::ceil(r); // a steady size, so shadow edges don't crawl
        const glm::vec3 center = camPos + forward * centerDist;
        glm::vec3 lc = glm::vec3(lightRot * glm::vec4(center, 1.0f));
        const float texel = 2.0f * r / float(shadowSize);
        lc.x = std::floor(lc.x / texel) * texel; // move in whole shadow-map pixels
        lc.y = std::floor(lc.y / texel) * texel;
        const glm::mat4 proj = glm::orthoRH_ZO(lc.x - r, lc.x + r, lc.y - r, lc.y + r, -lc.z - r - 600.0f, -lc.z + r);
        fit.lightViewProj[c] = proj * lightRot;
        fit.texel[c] = texel;
    }
    return fit;
}

void Renderer::pickCascadeCasters(const CascadeFit& fit, uint32_t c, std::vector<uint32_t>& picked) const
{
    picked.clear();
    const Frustum lightFrustum(fit.lightViewProj[c]);
    // Past the detailed LOD's reach, receivers are simple shapes: so may the casters be.
    const bool coarse = coarseCastersFrom > 0.0f && c > 0 && fit.splits[c - 1] >= coarseCastersFrom && !m_coarseHidden.empty();
    for (uint32_t i = 0; i < uint32_t(m_draws.size()); ++i) {
        const DrawEntry& d = m_draws[i];
        if (d.coarseOnly != coarse && (d.coarseOnly || m_coarseHidden.count(d.mesh)))
            continue;
        if (d.proxyEverywhere ? d.hasProxy : c <= 1 ? d.shadowProxy : d.hasProxy)
            continue; // the close cascade and the first slice get the real mesh, the rest its stand-in (or the stand-in everywhere)
        if (isHorizonDraw(d.params) || isGlassDraw(d.params) || isFurShellDraw(d.params) || isFadingIn(d) || !shadowCasterAllowed(d.bounds) || !lightFrustum.intersects(d.bounds, true))
            continue;
        // Too small to show up in this cascade (under ~3 of its pixels): no shadow to draw.
        const glm::vec3 size = d.bounds.max - d.bounds.min;
        if (c > 0 && std::max({size.x, size.y, size.z}) < fit.texel[c] * 3.0f)
            continue;
        picked.push_back(i);
    }
}

void Renderer::logCascadeCasters(const CascadeFit& fit) const
{
    static const bool enabled = std::getenv("REDLINE_CASCADE_LOG") != nullptr;
    static int frame = 0;
    if (!enabled || (frame++ % 30) != 0)
        return;
    std::vector<uint32_t> picked;
    for (uint32_t c = 0; c < kShadowCascades; ++c) {
        pickCascadeCasters(fit, c, picked);
        size_t world = 0, coarse = 0, moving = 0, skinned = 0, nWorld = 0, nMoving = 0;
        std::unordered_map<const Mesh*, std::pair<size_t, size_t>> perMesh; // copies, triangles
        std::unordered_map<const Mesh*, const DrawEntry*> example;
        for (uint32_t i : picked) {
            const DrawEntry& d = m_draws[i];
            const size_t t = d.mesh->triangleCount();
            example[d.mesh] = &d;
            auto& pm = perMesh[d.mesh];
            ++pm.first;
            pm.second += t;
            if (d.coarseOnly)
                coarse += t;
            else if (d.bones >= 0)
                skinned += t;
            else if (int(d.params.w + 0.5f) & 64) {
                world += t; // on the city grid: chunk meshes and street props
                ++nWorld;
            } else {
                moving += t;
                ++nMoving;
            }
        }
        std::vector<std::pair<size_t, std::pair<const Mesh*, size_t>>> top;
        for (const auto& [m, v] : perMesh)
            top.push_back({v.second, {m, v.first}});
        std::sort(top.begin(), top.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        std::printf("[cascade %u] to %.0f m, texel %.2f m: %zu draws; world %zuk (%zu), coarse %zuk, other %zuk (%zu), skinned %zuk; top:",
                    c, fit.splits[c], fit.texel[c], picked.size(), world / 1000, nWorld, coarse / 1000, moving / 1000, nMoving,
                    skinned / 1000);
        for (size_t k = 0; k < std::min<size_t>(top.size(), 6); ++k)
        {
            const Bounds& b = top[k].second.first->bounds();
            const glm::vec3 e = b.max - b.min;
            const DrawEntry& ex = *example[top[k].second.first];
            std::printf(" %zuk tris x%zu (%zuk, %.1fx%.1fx%.1f m, flags %d, at %.0f %.0f %.0f)",
                        top[k].second.first->triangleCount() / 1000, top[k].second.second, top[k].first / 1000, e.x, e.y,
                        e.z, int(ex.params.w + 0.5f), ex.origin.x, ex.origin.y, ex.origin.z);
        }
        std::printf("\n");
    }
    std::fflush(stdout);
}

} // namespace redline
