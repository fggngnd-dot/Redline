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

#include <glm/gtc/matrix_transform.hpp>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/euler_angles.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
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

std::multiset<Tri> triangles(const MeshData& m)
{
    std::multiset<Tri> out;
    for (size_t i = 0; i + 2 < m.indices.size(); i += 3)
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
    check(triangles(m) == before, "same triangles, same winding after reordering");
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
            std::vector<char> drawn(m.indices.size() / 3, 0);
            for (const IndexRange& r : ranges)
                for (uint32_t t = r.first / 3; t < (r.first + r.count) / 3; ++t)
                    drawn[t] = 1;
            for (size_t t = 0; t < drawn.size(); ++t) {
                const glm::vec3 a = rot * m.vertices[m.indices[t * 3]].position + origin;
                const glm::vec3 b = rot * m.vertices[m.indices[t * 3 + 1]].position + origin;
                const glm::vec3 c = rot * m.vertices[m.indices[t * 3 + 2]].position + origin;
                const glm::vec3 n3 = glm::cross(b - a, c - a);
                const bool front = glm::dot(n3, cam.position - a) > 0.0f;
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
    std::vector<char> drawn(m.indices.size() / 3, 0);
    for (const IndexRange& r : ranges)
        for (uint32_t t = r.first / 3; t < (r.first + r.count) / 3; ++t)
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
    check(buildMs < 4000.0, "building them takes (ms, one background thread)", buildMs);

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
        std::vector<IndexRange> ranges;
        ClusterCounters counters;
        const auto c0 = std::chrono::steady_clock::now();
        cullClusters(chunk.clusters, glm::mat3(1.0f), chunk.origin, view, ranges, counters);
        cullMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - c0).count();
        share += 1.0 - double(counters.trianglesCulled) / double(tris);
        std::printf("    looking %s: %zu ranges, clusters kept %zu, off screen %zu, facing away %zu\n",
                    dir == 0 ? "north" : dir == 1 ? "east" : dir == 2 ? "south" : "west", ranges.size(), counters.drawn,
                    counters.culledFrustum, counters.culledBackface);
    }
    share /= 4.0;
    check(share < 0.6, "street camera draws only part of the chunk (share of triangles kept, mean of 4 directions)", share);
    check(cullMs / 4.0 < 5.0, "culling one chunk takes (ms, mean)", cullMs / 4.0);
}

} // namespace

int main()
{
    checkBuild();
    checkCulling();
    checkOcclusion();
    checkRealChunk();
    if (g_failures)
        std::printf("%d check(s) FAILED\n", g_failures);
    else
        std::printf("All cluster checks passed\n");
    return g_failures ? 1 : 0;
}
