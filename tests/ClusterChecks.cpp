// Headless checks of clusters (virtual geometry milestone G1), no window:
//
//   * building clusters keeps every triangle (same set, same winding), each
//     cluster is a contiguous run of at most kClusterTriangles triangles and
//     kClusterVertices vertices, and the bounding spheres hold their triangles;
//   * small and skinned meshes are left alone;
//   * culling never drops a triangle that shows: from hundreds of random
//     cameras, every front-facing triangle with a corner on screen is inside
//     a drawn range (frustum + facing-away test), also for a turned and moved
//     copy of the mesh;
//   * occlusion: a wall in front of half the mesh hides the clusters behind it
//     and none of the ones in front;
//   * the draw ranges stay few (capped per copy);
//   * a real downtown chunk of Shy Town: how many clusters, how long building
//     them takes, and how much a street-level camera skips.
//
// Run RedlineClusterChecks; non-zero exit if any check failed.

#include "World.h"
#include "WorldMeshes.h"
#include "redline/Clusters.h"
#include "redline/DiskCache.h"

#include <glm/gtc/matrix_transform.hpp>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/euler_angles.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <random>
#include <set>
#include <string>
#include <tuple>

using namespace redline;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("  [%s] %s (%.4g)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

// A bumpy closed surface (a lumpy sphere): every direction has front and back faces.
MeshData lumpySphere(int rings, int segments, float radius)
{
    MeshData m;
    for (int r = 0; r <= rings; ++r) {
        const float v = float(r) / float(rings), phi = v * 3.14159265f;
        for (int s = 0; s <= segments; ++s) {
            const float u = float(s) / float(segments), theta = u * 6.2831853f;
            glm::vec3 n{std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta)};
            const float bump = 1.0f + 0.08f * std::sin(7.0f * theta) * std::sin(5.0f * phi);
            Vertex vx{};
            vx.position = n * radius * bump;
            vx.normal = n;
            vx.color = glm::vec3(1.0f);
            m.vertices.push_back(vx);
            m.bounds.include(vx.position);
        }
    }
    const int stride = segments + 1;
    for (int r = 0; r < rings; ++r)
        for (int s = 0; s < segments; ++s) {
            const uint32_t a = uint32_t(r * stride + s), b = a + 1, c = a + uint32_t(stride), d = c + 1;
            // Counter-clockwise seen from outside.
            m.indices.insert(m.indices.end(), {a, b, c, b, d, c});
        }
    return m;
}

using Tri = std::array<uint32_t, 3>;
// A triangle with its corners rotated so the smallest index is first (keeps the winding).
Tri canonical(uint32_t a, uint32_t b, uint32_t c)
{
    if (b < a && b < c)
        return {b, c, a};
    if (c < a && c < b)
        return {c, a, b};
    return {a, b, c};
}

// The original triangles (with detail levels, the simpler levels follow them).
std::multiset<Tri> triangles(const MeshData& m)
{
    std::multiset<Tri> out;
    for (size_t i = 0; i + 2 < m.drawnIndexCount(); i += 3)
        out.insert(canonical(m.indices[i], m.indices[i + 1], m.indices[i + 2]));
    return out;
}

void checkBuild()
{
    std::printf("Building clusters\n");
    MeshData m = lumpySphere(96, 128, 20.0f);
    const auto before = triangles(m);
    const bool built = buildClusters(m);
    check(built, "a 24k-triangle mesh gets clusters", double(m.clusters.clusters.size()));
    check(triangles(m) == before, "same triangles, same winding after reordering (the original level)");
    check(m.clusters.lod() && m.clusters.baseIndexCount == before.size() * 3,
          "simpler levels built after the original triangles (levels: groups past the first level)",
          double(m.clusters.groups.size() - m.clusters.baseGroups));
    bool baseFirst = true;
    for (size_t g = 0; g < m.clusters.groups.size(); ++g)
        baseFirst = baseFirst && ((g < m.clusters.baseGroups) == (m.clusters.groups[g].level == 0));
    check(baseFirst, "the original level's groups come first");
    bool contiguous = true, small = true, spheres = true;
    uint32_t next = 0;
    for (const Cluster& c : m.clusters.clusters) {
        contiguous = contiguous && c.firstIndex == next;
        next = c.firstIndex + c.indexCount;
        std::set<uint32_t> verts(m.indices.begin() + c.firstIndex, m.indices.begin() + c.firstIndex + c.indexCount);
        small = small && c.indexCount / 3 <= kClusterTriangles && verts.size() <= kClusterVertices && c.indexCount > 0;
        for (uint32_t v : verts)
            spheres = spheres && glm::length(m.vertices[v].position - c.center) <= c.radius * 1.0001f + 1e-4f;
    }
    check(contiguous && next == m.indices.size(), "clusters cover the index buffer back to back");
    check(small, "every cluster within 124 triangles / 64 vertices");
    check(spheres, "every cluster's sphere holds its vertices");
    bool groupsOk = !m.clusters.groups.empty();
    for (const ClusterGroup& g : m.clusters.groups)
        for (uint32_t k = 0; k < g.clusterCount; ++k) {
            const Cluster& c = m.clusters.clusters[g.firstCluster + k];
            groupsOk = groupsOk && glm::length(c.center - g.center) + c.radius <= g.radius * 1.001f + 1e-3f;
        }
    check(groupsOk, "every group's sphere holds its clusters", double(m.clusters.groups.size()));

    MeshData tiny = lumpySphere(8, 8, 1.0f);
    check(!buildClusters(tiny) && tiny.clusters.empty(), "a 128-triangle mesh is drawn whole (no clusters)");
    MeshData skinned = lumpySphere(64, 64, 1.0f);
    skinned.skin.resize(skinned.vertices.size());
    check(!buildClusters(skinned), "skinned meshes keep the classic path");
}

struct Camera {
    glm::mat4 viewProj;
    glm::vec3 position;
};

Camera randomCamera(std::mt19937& rng, float distance)
{
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    glm::vec3 dir{u(rng), u(rng), u(rng)};
    if (glm::length(dir) < 1e-3f)
        dir = {1, 0, 0};
    const glm::vec3 pos = glm::normalize(dir) * distance * (0.6f + 0.4f * std::abs(u(rng)));
    const glm::vec3 target{u(rng) * 15.0f, u(rng) * 15.0f, u(rng) * 15.0f};
    const glm::mat4 view = glm::lookAt(pos, target, glm::vec3(0, 1, 0));
    const glm::mat4 proj = glm::perspective(glm::radians(50.0f + 30.0f * std::abs(u(rng))), 16.0f / 9.0f, 0.1f, 500.0f);
    return {proj * view, pos};
}

bool insideClip(const glm::mat4& vp, const glm::vec3& p)
{
    const glm::vec4 c = vp * glm::vec4(p, 1.0f);
    return c.w > 0.0f && std::abs(c.x) <= c.w && std::abs(c.y) <= c.w && c.z >= -c.w && c.z <= c.w;
}

void checkCulling()
{
    std::printf("Culling never drops a visible triangle\n");
    MeshData m = lumpySphere(96, 128, 20.0f);
    buildClusters(m);
    std::mt19937 rng(7);
    size_t missed = 0, visibleTris = 0, drawnTris = 0, totalTris = 0, maxRanges = 0, runs = 0;
    for (int placement = 0; placement < 2; ++placement) {
        // Second pass: the same mesh turned and moved (an instance).
        const glm::mat3 rot = placement ? glm::mat3(glm::eulerAngleYXZ(0.7f, -0.3f, 0.2f)) : glm::mat3(1.0f);
        const glm::vec3 origin = placement ? glm::vec3(100.0f, -5.0f, 40.0f) : glm::vec3(0.0f);
        for (int i = 0; i < 300; ++i) {
            Camera cam = randomCamera(rng, 30.0f + float(i % 5) * 20.0f);
            cam.position += origin;
            cam.viewProj = cam.viewProj * glm::translate(glm::mat4(1.0f), -origin);
            ClusterView view;
            view.frustum = Frustum(cam.viewProj);
            view.cones = true;
            view.camera = cam.position;
            std::vector<IndexRange> ranges;
            ClusterCounters counters;
            const size_t n = cullClusters(m.clusters, rot, origin, view, ranges, counters, 64);
            maxRanges = std::max(maxRanges, n);
            ++runs;
            std::vector<char> drawn(m.drawnIndexCount() / 3, 0);
            for (const IndexRange& r : ranges)
                for (uint32_t t = r.first / 3; t < (r.first + r.count) / 3; ++t)
                    if (t < drawn.size())
                        drawn[t] = 1;
            for (size_t t = 0; t < drawn.size(); ++t) {
                const glm::vec3 a = rot * m.vertices[m.indices[t * 3]].position + origin;
                const glm::vec3 b = rot * m.vertices[m.indices[t * 3 + 1]].position + origin;
                const glm::vec3 c = rot * m.vertices[m.indices[t * 3 + 2]].position + origin;
                const glm::vec3 n3 = glm::cross(b - a, c - a);
                // The poles' slivers (corners a hair apart) cover no pixels, and their
                // facing is rounding noise that depends on which corner comes first
                // (the index codec may rotate a triangle's corners): left out.
                const bool front = glm::dot(n3, cam.position - a) > 0.0f && glm::length(n3) > 1e-4f;
                const bool onScreen = insideClip(cam.viewProj, a) || insideClip(cam.viewProj, b) || insideClip(cam.viewProj, c);
                ++totalTris;
                drawnTris += drawn[t];
                if (front && onScreen) {
                    ++visibleTris;
                    missed += drawn[t] ? 0 : 1;
                }
            }
        }
    }
    check(missed == 0, "no visible triangle dropped (" + std::to_string(visibleTris) + " visible tested)", double(missed));
    check(drawnTris < totalTris * 85 / 100, "back faces and off-screen parts skipped: share drawn", double(drawnTris) / double(totalTris));
    check(maxRanges <= 64, "at most 64 draw ranges per copy", double(maxRanges));
}

double rangesArea(const MeshData& m, const std::vector<IndexRange>& ranges, size_t& tris)
{
    double area = 0.0;
    tris = 0;
    for (const IndexRange& r : ranges)
        for (uint32_t i = r.first; i + 2 < r.first + r.count; i += 3) {
            const glm::vec3& a = m.vertices[m.indices[i]].position;
            area += 0.5 * double(glm::length(glm::cross(m.vertices[m.indices[i + 1]].position - a, m.vertices[m.indices[i + 2]].position - a)));
            ++tris;
        }
    return area;
}

void checkLevels()
{
    std::printf("Detail levels (G3)\n");
    MeshData m = lumpySphere(192, 256, 20.0f);
    buildClusters(m);
    std::vector<IndexRange> whole{{0, uint32_t(m.drawnIndexCount())}};
    size_t baseTris = 0;
    const double baseArea = rangesArea(m, whole, baseTris);
    // From farther and farther away, nothing culled but the level: exactly one
    // version of each part (same surface area, never twice, never a hole) with
    // fewer and fewer triangles.
    size_t lastTris = baseTris + 1;
    bool areaOk = true, fewer = true, someSimpler = false;
    double worstArea = 0.0;
    for (float dist : {25.0f, 60.0f, 150.0f, 400.0f, 1200.0f, 4000.0f}) {
        ClusterView view;
        view.frustum = Frustum(glm::ortho(-1e4f, 1e4f, -1e4f, 1e4f, -1e4f, 1e4f)); // everything inside
        view.ignoreNear = true;
        view.lod = true;
        view.lodCamera = {0.0f, 0.0f, dist};
        view.lodScale = clusterLodScale(1.0f / std::tan(glm::radians(30.0f)), 1080.0f);
        std::vector<IndexRange> ranges;
        ClusterCounters counters;
        cullClusters(m.clusters, glm::mat3(1.0f), glm::vec3(0.0f), view, ranges, counters, 100000);
        size_t tris = 0;
        const double area = rangesArea(m, ranges, tris);
        const double err = std::abs(area / baseArea - 1.0);
        worstArea = std::max(worstArea, err);
        // Simpler levels lose a little area on curves (a far sphere is a coarse
        // polyhedron); a part drawn twice would add ~100%, a hole lose a lot.
        areaOk = areaOk && area < baseArea * 1.01 && area > baseArea * (tris > 1000 ? 0.97 : 0.85);
        fewer = fewer && tris <= lastTris;
        someSimpler = someSimpler || tris < baseTris / 4;
        lastTris = tris;
        std::printf("    %5.0f m away: %zu of %zu triangles, area %+.2f%%, %zu ranges\n", dist, tris, baseTris,
                    (area / baseArea - 1.0) * 100.0, ranges.size());
    }
    check(areaOk, "one version of every part at every distance (surface area: never more, little less; worst change)", worstArea);
    check(fewer, "fewer triangles the farther away");
    check(someSimpler, "far away it is a fraction of the original");

    // Right up close it is the original.
    ClusterView close;
    close.frustum = Frustum(glm::ortho(-1e4f, 1e4f, -1e4f, 1e4f, -1e4f, 1e4f));
    close.ignoreNear = true;
    close.lod = true;
    close.lodCamera = {0.0f, 0.0f, 25.0f};
    close.lodScale = 1e9f; // a pixel budget no simplification meets

    std::vector<IndexRange> ranges;
    ClusterCounters counters;
    cullClusters(m.clusters, glm::mat3(1.0f), glm::vec3(0.0f), close, ranges, counters, 100000);
    size_t tris = 0;
    rangesArea(m, ranges, tris);
    bool allBase = true;
    for (const IndexRange& r : ranges)
        allBase = allBase && r.first + r.count <= m.drawnIndexCount();
    check(allBase && tris == baseTris, "sharp enough: the original triangles", double(tris));
}

void checkOcclusion()
{
    std::printf("Occlusion\n");
    // A long low wall of quads along X at z = 0, facing +z and -z, 2 m high, 400 m long.
    MeshData m;
    for (int side = 0; side < 2; ++side)
        for (int i = 0; i < 2000; ++i) {
            const float x0 = -200.0f + float(i) * 0.2f, x1 = x0 + 0.2f, z = side ? -0.01f : 0.01f;
            const uint32_t base = uint32_t(m.vertices.size());
            for (glm::vec3 p : {glm::vec3(x0, 0, z), glm::vec3(x1, 0, z), glm::vec3(x0, 2, z), glm::vec3(x1, 2, z)}) {
                Vertex v{};
                v.position = p;
                v.normal = {0, 0, side ? -1.0f : 1.0f};
                m.vertices.push_back(v);
                m.bounds.include(p);
            }
            if (side == 0)
                m.indices.insert(m.indices.end(), {base, base + 1, base + 2, base + 1, base + 3, base + 2});
            else
                m.indices.insert(m.indices.end(), {base, base + 2, base + 1, base + 1, base + 2, base + 3});
        }
    buildClusters(m);
    // Camera 20 m in front, looking at the wall; a tall building box hides the wall's x > 0 half.
    const glm::vec3 eye{0.0f, 1.0f, 20.0f};
    const glm::mat4 vp = glm::perspective(glm::radians(120.0f), 16.0f / 9.0f, 0.1f, 1000.0f) *
                         glm::lookAt(eye, glm::vec3(0, 1, 0), glm::vec3(0, 1, 0));
    OcclusionBuffer occ;
    occ.begin(vp, eye);
    occ.addBox({glm::vec3(1.0f, -1.0f, 5.0f), glm::vec3(300.0f, 30.0f, 10.0f)});
    occ.finish();
    ClusterView view;
    view.frustum = Frustum(vp);
    view.cones = true;
    view.camera = eye;
    view.occlusion = &occ;
    std::vector<IndexRange> ranges;
    ClusterCounters counters;
    cullClusters(m.clusters, glm::mat3(1.0f), glm::vec3(0.0f), view, ranges, counters, 1000);
    bool leftDrawn = true, anyRightDrawn = false;
    std::vector<char> drawn(m.drawnIndexCount() / 3, 0);
    for (const IndexRange& r : ranges)
        for (uint32_t t = r.first / 3; t < (r.first + r.count) / 3; ++t)
            if (t < drawn.size())
                drawn[t] = 1;
    for (size_t t = 0; t < drawn.size(); ++t) {
        const glm::vec3 a = m.vertices[m.indices[t * 3]].position;
        const bool facing = m.vertices[m.indices[t * 3]].normal.z > 0.0f;
        if (!facing || !insideClip(vp, a))
            continue;
        if (a.x < -1.0f)
            leftDrawn = leftDrawn && drawn[t];
        if (a.x > 8.0f)
            anyRightDrawn = anyRightDrawn || drawn[t];
    }
    check(leftDrawn, "every front-facing triangle left of the building drawn");
    check(!anyRightDrawn, "the wall behind the building skipped", double(counters.culledOccluded));
}

void checkRealChunk()
{
    std::printf("A downtown chunk of Shy Town\n");
    sandbox::WorldSettings settings;
    const sandbox::World world(settings);
    // The chunk holding the downtown spawn (the densest blocks).
    glm::vec3 spawn, look;
    world.findSpawn(spawn, look);
    const int cx = int(std::floor((spawn.x - world.origin().x) / world.chunkSize()));
    const int cz = int(std::floor((spawn.z - world.origin().y) / world.chunkSize()));
    MeshData chunk = sandbox::buildChunk(world, cx, cz, 0);
    const glm::vec3 corner{world.origin().x + float(cx) * world.chunkSize(), 0.0f, world.origin().y + float(cz) * world.chunkSize()};
    chunk.rebase(corner);
    const size_t tris = chunk.indices.size() / 3;
    const auto t0 = std::chrono::steady_clock::now();
    buildClusters(chunk);
    const double buildMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    check(!chunk.clusters.empty(), "the chunk gets clusters: " + std::to_string(tris / 1000) + "k triangles in " +
                                       std::to_string(chunk.clusters.clusters.size()) + " clusters", double(chunk.clusters.clusters.size()));
    check(buildMs < 4000.0, "building them takes (ms, one background thread; a cache hit if it was built before)", buildMs);
    if (cache::enabled()) {
        // A second build of the same chunk comes from cache/geometry: identical, and quick.
        MeshData again = sandbox::buildChunk(world, cx, cz, 0);
        again.rebase(corner);
        const cache::Counters before = cache::counters("geometry");
        const auto h0 = std::chrono::steady_clock::now();
        buildClusters(again);
        const double hitMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - h0).count();
        const bool hit = cache::counters("geometry").hits == before.hits + 1;
        const bool same = again.indices == chunk.indices && again.clusters.clusters.size() == chunk.clusters.clusters.size() &&
                          std::memcmp(again.clusters.clusters.data(), chunk.clusters.clusters.data(),
                                      chunk.clusters.clusters.size() * sizeof(Cluster)) == 0 &&
                          again.clusters.baseIndexCount == chunk.clusters.baseIndexCount;
        check(hit && same, "built again: read back from the cache, identical (ms)", hitMs);
        check(hitMs < 150.0, "a cache hit is quick (ms)", hitMs);
    }
    std::printf("    %u original groups, %zu groups in all; index buffer %.2fx the original\n", chunk.clusters.baseGroups,
                chunk.clusters.groups.size(), double(chunk.indices.size()) / double(chunk.drawnIndexCount()));

    // Standing in the street at the chunk's middle, looking along it.
    const glm::vec3 eye = corner + glm::vec3(world.chunkSize() * 0.5f, 1.7f, world.chunkSize() * 0.5f);
    double share = 0.0, cullMs = 0.0;
    for (int dir = 0; dir < 4; ++dir) {
        const float yaw = float(dir) * 1.5707963f;
        const glm::mat4 vp = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 2000.0f) *
                             glm::lookAt(eye, eye + glm::vec3(std::sin(yaw), -0.05f, -std::cos(yaw)), glm::vec3(0, 1, 0));
        ClusterView view;
        view.frustum = Frustum(vp);
        view.cones = true;
        view.camera = eye;
        view.lod = true;
        view.lodCamera = eye;
        view.lodScale = clusterLodScale(1.0f / std::tan(glm::radians(30.0f)), 1080.0f);
        std::vector<IndexRange> ranges;
        ClusterCounters counters;
        const auto c0 = std::chrono::steady_clock::now();
        cullClusters(chunk.clusters, glm::mat3(1.0f), chunk.origin, view, ranges, counters);
        cullMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - c0).count();
        share += 1.0 - double(counters.trianglesCulled) / double(tris);
        std::printf("    looking %s: %zu ranges, clusters kept %zu, off screen %zu, facing away %zu, other level %zu\n",
                    dir == 0 ? "north" : dir == 1 ? "east" : dir == 2 ? "south" : "west", ranges.size(), counters.drawn,
                    counters.culledFrustum, counters.culledBackface, counters.culledLod);
    }
    share /= 4.0;
    // From the air (and from across the city), where detail levels pay off most.
    for (float up : {60.0f, 250.0f, 700.0f, 20000.0f}) {
        const glm::vec3 air = corner + glm::vec3(-up, up, world.chunkSize() * 0.5f);
        const glm::mat4 vp = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 40000.0f) *
                             glm::lookAt(air, corner + glm::vec3(world.chunkSize() * 0.5f, 0.0f, world.chunkSize() * 0.5f), glm::vec3(0, 1, 0));
        size_t drawnFlat = 0, drawnLod = 0;
        for (int lod = 0; lod < 2; ++lod) {
            ClusterView view;
            view.frustum = Frustum(vp);
            view.cones = true;
            view.camera = air;
            view.lod = lod == 1;
            view.lodCamera = air;
            view.lodScale = clusterLodScale(1.0f / std::tan(glm::radians(30.0f)), 1080.0f);
            std::vector<IndexRange> ranges;
            ClusterCounters counters;
            cullClusters(chunk.clusters, glm::mat3(1.0f), chunk.origin, view, ranges, counters);
            (lod ? drawnLod : drawnFlat) = tris - counters.trianglesCulled;
        }
        std::printf("    from %.0f m up and away: %zu triangles with detail levels, %zu without\n", up, drawnLod, drawnFlat);
        {
            ClusterView v;
            v.frustum = Frustum(glm::ortho(-1e4f, 1e4f, -1e4f, 1e4f, -1e4f, 1e4f));
            v.ignoreNear = true;
            v.lod = true;
            v.lodCamera = air;
            v.lodScale = clusterLodScale(1.0f / std::tan(glm::radians(30.0f)), 1080.0f);
            std::vector<IndexRange> rr;
            ClusterCounters cc;
            cullClusters(chunk.clusters, glm::mat3(1.0f), chunk.origin, v, rr, cc, 1000000);
            size_t t1 = 0, t0 = 0;
            const double a1 = rangesArea(chunk, rr, t1);
            std::vector<IndexRange> whole{{0, uint32_t(chunk.drawnIndexCount())}};
            const double a0 = rangesArea(chunk, whole, t0);
            std::printf("      area all levels picked %.4f of the original (%zu tris)\n", a1 / a0, t1);
        }
        if (up > 600.0f && up < 1000.0f)
            check(drawnLod <= drawnFlat, "from 700 m the levels never draw more (share)", double(drawnLod) / double(std::max<size_t>(drawnFlat, 1)));
        if (up > 10000.0f)
            check(drawnLod * 4 < drawnFlat, "from 20 km a fraction of the original (share)", double(drawnLod) / double(std::max<size_t>(drawnFlat, 1)));
    }
    check(share < 0.6, "street camera draws only part of the chunk (share of triangles kept, mean of 4 directions)", share);
    check(cullMs / 4.0 < 5.0, "culling one chunk takes (ms, mean)", cullMs / 4.0);
}

} // namespace

int main()
{
    checkBuild();
    checkCulling();
    checkLevels();
    checkOcclusion();
    checkRealChunk();
    if (g_failures)
        std::printf("%d check(s) FAILED\n", g_failures);
    else
        std::printf("All cluster checks passed\n");
    return g_failures ? 1 : 0;
}
