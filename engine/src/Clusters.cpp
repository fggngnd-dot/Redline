#include "redline/Clusters.h"

#include "redline/DiskCache.h"

#include "meshoptimizer.h"
#define CLUSTERLOD_IMPLEMENTATION
#include "clusterlod.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>

namespace redline {

namespace {
// The facing cone of the triangles indices[first, first + count) (as
// meshoptimizer works it out): the triangles' facing directions round their
// average; cutoff = sin of the widest angle off it, or 1 (never skipped as
// facing away) if they spread past ~84 degrees.
void computeCone(Cluster& c, const std::vector<Vertex>& vertices, const uint32_t* indices, size_t count,
                 std::vector<glm::vec3>& normals)
{
    normals.clear();
    glm::vec3 sum(0.0f);
    for (size_t t = 0; t + 2 < count; t += 3) {
        const glm::vec3& a = vertices[indices[t]].position;
        const glm::vec3 n = glm::cross(vertices[indices[t + 1]].position - a, vertices[indices[t + 2]].position - a);
        const float len = glm::length(n);
        if (len <= 0.0f)
            continue; // degenerate: invisible anyway
        normals.push_back(n / len);
        sum += n / len;
    }
    c.coneAxis = {0.0f, 1.0f, 0.0f};
    c.coneCutoff = 1.0f;
    const float sumLen = glm::length(sum);
    if (!normals.empty() && sumLen > 1e-6f) {
        c.coneAxis = sum / sumLen;
        float mindp = 1.0f;
        for (const glm::vec3& n : normals)
            mindp = std::min(mindp, glm::dot(n, c.coneAxis));
        c.coneCutoff = mindp <= 0.1f ? 1.0f : std::sqrt(1.0f - mindp * mindp);
    }
}

// Bounding sphere of some vertices: the middle of their box, out to the farthest one.
void sphereRound(Cluster& c, const std::vector<Vertex>& vertices, const uint32_t* indices, size_t count)
{
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (size_t i = 0; i < count; ++i) {
        lo = glm::min(lo, vertices[indices[i]].position);
        hi = glm::max(hi, vertices[indices[i]].position);
    }
    c.center = (lo + hi) * 0.5f;
    float r2 = 0.0f;
    for (size_t i = 0; i < count; ++i) {
        const glm::vec3 d = vertices[indices[i]].position - c.center;
        r2 = std::max(r2, glm::dot(d, d));
    }
    c.radius = std::sqrt(r2) * 1.0001f + 1e-5f;
}

void groupSphere(ClusterGroup& g, const std::vector<Cluster>& clusters)
{
    const meshopt_Bounds s = meshopt_computeSphereBounds(&clusters[g.firstCluster].center.x, g.clusterCount, sizeof(Cluster),
                                                         &clusters[g.firstCluster].radius, sizeof(Cluster));
    g.center = {s.center[0], s.center[1], s.center[2]};
    g.radius = s.radius;
}

// The simplest level's "coarse" error: nothing replaces it.
constexpr float kNoCoarser = 3.0e38f;

// G1: one level of clusters (the original triangles), reordered in place.
bool buildFlat(MeshData& data)
{
    const size_t indexCount = data.indices.size();
    const float* positions = &data.vertices[0].position.x;
    const size_t vertexCount = data.vertices.size();
    constexpr size_t stride = sizeof(Vertex);

    // Neighbouring triangles next to each other first: the clusters come out
    // in a spatial order, so clusters next to each other in the index buffer
    // are next to each other in the world (they merge into fewer draw ranges,
    // and groups of them make tight spheres).
    std::vector<uint32_t> sorted(indexCount);
    meshopt_spatialSortTriangles(sorted.data(), data.indices.data(), indexCount, positions, vertexCount, stride);

    // Clusters in that order (meshoptimizer's scan builder: a few milliseconds
    // for a 260k-triangle chunk, where the slower position-aware builder took
    // ~200 ms for clusters that culled no better on city geometry).
    const size_t maxMeshlets = meshopt_buildMeshletsBound(indexCount, kClusterVertices, kClusterTriangles);
    std::vector<meshopt_Meshlet> meshlets(maxMeshlets);
    std::vector<unsigned int> meshletVertices(maxMeshlets * kClusterVertices);
    std::vector<unsigned char> meshletTriangles(maxMeshlets * kClusterTriangles * 3);
    const size_t count = meshopt_buildMeshletsScan(meshlets.data(), meshletVertices.data(), meshletTriangles.data(), sorted.data(),
                                                   indexCount, vertexCount, kClusterVertices, kClusterTriangles);
    meshlets.resize(count);

    ClusterSet set;
    set.clusters.reserve(count);
    std::vector<uint32_t> reordered;
    reordered.reserve(indexCount);
    std::vector<glm::vec3> normals;
    for (const meshopt_Meshlet& m : meshlets) {
        Cluster c;
        c.firstIndex = uint32_t(reordered.size());
        c.indexCount = m.triangle_count * 3;
        for (unsigned t = 0; t < m.triangle_count * 3; ++t)
            reordered.push_back(meshletVertices[m.vertex_offset + meshletTriangles[m.triangle_offset + t]]);
        sphereRound(c, data.vertices, &meshletVertices[m.vertex_offset], m.vertex_count);
        computeCone(c, data.vertices, &reordered[c.firstIndex], c.indexCount, normals);
        set.clusters.push_back(c);
    }
    if (reordered.size() != indexCount)
        return false; // never expected: keep the mesh as it was (drawn whole)

    // Groups of kClustersPerGroup neighbours: one test skips (or keeps) all of them.
    for (size_t first = 0; first < set.clusters.size(); first += kClustersPerGroup) {
        ClusterGroup g;
        g.firstCluster = uint32_t(first);
        g.clusterCount = uint32_t(std::min(kClustersPerGroup, set.clusters.size() - first));
        groupSphere(g, set.clusters);
        set.groups.push_back(g);
    }
    set.baseGroups = uint32_t(set.groups.size());
    set.baseIndexCount = 0; // the whole index buffer
    data.indices = std::move(reordered);
    data.clusters = std::move(set);
    return true;
}

// G3: meshoptimizer's cluster LOD DAG (clusterlod.h). Every level's clusters
// go in the index buffer, the original triangles first.
bool buildLevels(MeshData& data)
{
    const size_t vertexCount = data.vertices.size();
    // What simplification must respect, besides position: the normal (weighed
    // like 0.5 m of position per unit of change), and where the material, the
    // colour or the texture coordinates jump (seams it must never cross: a brick wall
    // stays a brick wall up to its edge).
    constexpr size_t kAttributes = 9;
    std::vector<float> attributes(vertexCount * kAttributes);
    for (size_t v = 0; v < vertexCount; ++v) {
        const Vertex& x = data.vertices[v];
        float* a = &attributes[v * kAttributes];
        a[0] = x.normal.x;
        a[1] = x.normal.y;
        a[2] = x.normal.z;
        a[3] = float(x.material) + x.layer * 64.0f;
        a[4] = x.uv.x;
        a[5] = x.uv.y;
        a[6] = x.color.r;
        a[7] = x.color.g;
        a[8] = x.color.b;
    }
    const float weights[kAttributes] = {0.5f, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};

    clodConfig config = clodDefaultConfig(kClusterTriangles);
    config.max_vertices = kClusterVertices;
    config.optimize_bounds = true;
    // City meshes are full of thin two-sided parts (window frames, sills,
    // signs, railings): keep their folds, or the simplifier flattens them
    // into the wall at no counted error and leaves dark holes in facades.
    config.simplify_preserve_folds = true;
    // Most of a chunk is small separate boxes that only "sloppy" simplification
    // (which merges nearby pieces) can reduce. Its error estimate is rough, so
    // count it 6x (meshoptimizer's default 2x let blotches show from the air),
    // and never less than the size of the surface it dropped: merging pieces
    // can cut holes in a flat wall at no distance error (our addition to
    // clusterlod.h).
    config.simplify_error_factor_sloppy = 6.0f;
    config.simplify_error_area_sloppy = 1.0f;
    clodMesh mesh{};
    mesh.indices = data.indices.data();
    mesh.index_count = data.indices.size();
    mesh.vertex_count = vertexCount;
    mesh.vertex_positions = &data.vertices[0].position.x;
    mesh.vertex_positions_stride = sizeof(Vertex);
    mesh.vertex_attributes = attributes.data();
    mesh.vertex_attributes_stride = kAttributes * sizeof(float);
    mesh.attribute_weights = weights;
    mesh.attribute_count = kAttributes;
    mesh.attribute_protect_mask = 0x1F8u; // material+layer, uv, colour

    struct BuiltCluster {
        int refined;
        clodBounds bounds;
        std::vector<uint32_t> indices;
    };
    struct BuiltGroup {
        int depth;
        clodBounds simplified;
        std::vector<BuiltCluster> clusters;
    };
    std::vector<BuiltGroup> built;
    clodBuild(config, mesh, [&](clodGroup group, const clodCluster* clusters, size_t count) -> int {
        BuiltGroup g{group.depth, group.simplified, {}};
        g.clusters.reserve(count);
        for (size_t k = 0; k < count; ++k)
            g.clusters.push_back({clusters[k].refined, clusters[k].bounds,
                                  std::vector<uint32_t>(clusters[k].indices, clusters[k].indices + clusters[k].index_count)});
        built.push_back(std::move(g));
        return int(built.size() - 1);
    });
    if (built.empty())
        return false;

    // Lay the groups out level by level (the original triangles first), each
    // group's clusters back to back so visible neighbours merge into few draws.
    std::vector<uint32_t> order(built.size());
    for (uint32_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return built[a].depth < built[b].depth; });

    ClusterSet set;
    std::vector<uint32_t> indices;
    indices.reserve(data.indices.size() * 2);
    std::vector<glm::vec3> normals;
    size_t baseTriangles = 0;
    for (uint32_t gi : order) {
        const BuiltGroup& bg = built[gi];
        ClusterGroup g;
        g.firstCluster = uint32_t(set.clusters.size());
        g.clusterCount = uint32_t(bg.clusters.size());
        g.level = uint32_t(bg.depth);
        const bool terminal = !(bg.simplified.error < 1e30f);
        g.coarseError = terminal ? kNoCoarser : bg.simplified.error;
        g.coarseCenter = {bg.simplified.center[0], bg.simplified.center[1], bg.simplified.center[2]};
        g.coarseRadius = bg.simplified.radius;
        for (const BuiltCluster& bc : bg.clusters) {
            Cluster c;
            c.firstIndex = uint32_t(indices.size());
            c.indexCount = uint32_t(bc.indices.size());
            indices.insert(indices.end(), bc.indices.begin(), bc.indices.end());
            c.center = {bc.bounds.center[0], bc.bounds.center[1], bc.bounds.center[2]};
            c.radius = bc.bounds.radius * 1.0001f + 1e-5f;
            computeCone(c, data.vertices, bc.indices.data(), bc.indices.size(), normals);
            c.coarseError = g.coarseError;
            c.coarseCenter = g.coarseCenter;
            c.coarseRadius = g.coarseRadius;
            if (bc.refined >= 0) {
                const clodBounds& f = built[size_t(bc.refined)].simplified;
                c.finerError = f.error;
                c.finerCenter = {f.center[0], f.center[1], f.center[2]};
                c.finerRadius = f.radius;
            } else {
                c.finerError = -1.0f;
                baseTriangles += bc.indices.size() / 3;
            }
            set.clusters.push_back(c);
        }
        groupSphere(g, set.clusters);
        set.groups.push_back(g);
        if (g.level == 0)
            set.baseGroups = uint32_t(set.groups.size());
    }
    // The original triangles must all be there, in the first groups, once.
    if (baseTriangles * 3 != data.indices.size() || set.baseGroups == 0)
        return false;
    set.baseIndexCount = uint32_t(data.indices.size());
    if (set.baseGroups == set.groups.size())
        set.baseIndexCount = 0; // nothing simpler came out: a flat set
    data.indices = std::move(indices);
    data.clusters = std::move(set);
    return true;
}
} // namespace

// ---- The detail-level cache (cache/geometry) ---------------------------------
// Building the levels of a 260k-triangle chunk takes ~0.3-0.7 s of a
// background thread; the world is the same at every launch (and when driving
// back through a district), so the result is kept on disk, named by a hash of
// the mesh's vertices and triangles: a changed mesh simply misses. Indices
// are stored compressed (meshoptimizer's index codec, ~1.5 bytes a triangle).
namespace {
constexpr const char* kCacheKind = "geometry";
constexpr uint32_t kCacheMagic = 0x33474C52; // "RLG3"
constexpr uint64_t kCacheVersion = 3;        // bump when the build or the layout changes
constexpr uintmax_t kCacheKeepBytes = uintmax_t(1) << 30; // pruned back to 1 GB (oldest first)

struct CacheHeader {
    uint32_t magic, baseGroups, baseIndexCount, indexCount, clusterCount, groupCount, encodedBytes, reserved;
};

// A fast 128-bit hash of a big block of memory (8 bytes a step, two lanes).
void hashBlock(cache::Hasher& h, const void* data, size_t bytes)
{
    const auto* p = static_cast<const uint8_t*>(data);
    uint64_t a = 0x9e3779b97f4a7c15ull ^ bytes, b = 0xc2b2ae3d27d4eb4full;
    size_t i = 0;
    for (; i + 8 <= bytes; i += 8) {
        uint64_t v;
        std::memcpy(&v, p + i, 8);
        a = (a ^ v) * 0xff51afd7ed558ccdull;
        a ^= a >> 32;
        b = (b + v) * 0xc4ceb9fe1a85ec53ull;
        b ^= b >> 29;
    }
    for (; i < bytes; ++i) {
        a = (a ^ p[i]) * 0x100000001b3ull;
        b = (b + p[i]) * 0x9e3779b97f4a7c15ull;
    }
    h.addU64(a).addU64(b).addU64(bytes);
}

cache::Key levelsKey(const MeshData& data)
{
    cache::Hasher h;
    h.add("redline-cluster-levels").addU64(kCacheVersion).addU64(kClusterVertices).addU64(kClusterTriangles);
    hashBlock(h, data.vertices.data(), data.vertices.size() * sizeof(Vertex));
    hashBlock(h, data.indices.data(), data.indices.size() * sizeof(uint32_t));
    return h.key();
}

bool loadLevels(const cache::Key& key, MeshData& data)
{
    std::vector<uint8_t> blob;
    if (!cache::load(kCacheKind, key, blob) || blob.size() < sizeof(CacheHeader))
        return false;
    CacheHeader hd;
    std::memcpy(&hd, blob.data(), sizeof hd);
    const size_t need = sizeof hd + size_t(hd.clusterCount) * sizeof(Cluster) + size_t(hd.groupCount) * sizeof(ClusterGroup) + hd.encodedBytes;
    if (hd.magic != kCacheMagic || blob.size() != need || hd.indexCount % 3 != 0 || hd.baseIndexCount > hd.indexCount ||
        hd.baseGroups > hd.groupCount || hd.clusterCount == 0)
        return false;
    ClusterSet set;
    set.clusters.resize(hd.clusterCount);
    set.groups.resize(hd.groupCount);
    const uint8_t* p = blob.data() + sizeof hd;
    std::memcpy(set.clusters.data(), p, set.clusters.size() * sizeof(Cluster));
    p += set.clusters.size() * sizeof(Cluster);
    std::memcpy(set.groups.data(), p, set.groups.size() * sizeof(ClusterGroup));
    p += set.groups.size() * sizeof(ClusterGroup);
    std::vector<uint32_t> indices(hd.indexCount);
    if (meshopt_decodeIndexBuffer(indices.data(), indices.size(), sizeof(uint32_t), p, hd.encodedBytes) != 0)
        return false;
    for (uint32_t v : indices)
        if (v >= data.vertices.size())
            return false;
    for (const Cluster& c : set.clusters)
        if (uint64_t(c.firstIndex) + c.indexCount > indices.size())
            return false;
    set.baseGroups = hd.baseGroups;
    set.baseIndexCount = hd.baseIndexCount;
    data.indices = std::move(indices);
    data.clusters = std::move(set);
    return true;
}

// Deletes the oldest entries once the folder passes 1.5 GB (checked once a run).
void pruneCache()
{
    static std::once_flag once;
    std::call_once(once, [] {
        namespace fs = std::filesystem;
        std::error_code ec;
        const fs::path dir = cache::folder(kCacheKind);
        std::vector<std::pair<fs::file_time_type, std::pair<fs::path, uintmax_t>>> files;
        uintmax_t total = 0;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec))
                continue;
            const uintmax_t size = it->file_size(ec);
            files.push_back({it->last_write_time(ec), {it->path(), size}});
            total += size;
        }
        if (total <= kCacheKeepBytes + kCacheKeepBytes / 2)
            return;
        std::sort(files.begin(), files.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
        for (const auto& f : files) {
            if (total <= kCacheKeepBytes)
                break;
            if (fs::remove(f.second.first, ec))
                total -= f.second.second;
        }
    });
}

// Stores the levels just built, and swaps the mesh's indices for the stored
// (decoded) copy: the codec may rotate a triangle's corners (same winding),
// and a cached launch must draw exactly what this one does.
void storeLevels(const cache::Key& key, MeshData& data)
{
    const ClusterSet& set = data.clusters;
    std::vector<uint8_t> encoded(meshopt_encodeIndexBufferBound(data.indices.size(), data.vertices.size()));
    encoded.resize(meshopt_encodeIndexBuffer(encoded.data(), encoded.size(), data.indices.data(), data.indices.size()));
    if (encoded.empty())
        return;
    std::vector<uint32_t> decoded(data.indices.size());
    if (meshopt_decodeIndexBuffer(decoded.data(), decoded.size(), sizeof(uint32_t), encoded.data(), encoded.size()) != 0)
        return;
    data.indices = std::move(decoded);
    if (!cache::enabled())
        return;
    CacheHeader hd{kCacheMagic, set.baseGroups, set.baseIndexCount, uint32_t(data.indices.size()), uint32_t(set.clusters.size()),
                   uint32_t(set.groups.size()), uint32_t(encoded.size()), 0};
    std::vector<uint8_t> blob(sizeof hd + set.clusters.size() * sizeof(Cluster) + set.groups.size() * sizeof(ClusterGroup) + encoded.size());
    uint8_t* p = blob.data();
    std::memcpy(p, &hd, sizeof hd);
    p += sizeof hd;
    std::memcpy(p, set.clusters.data(), set.clusters.size() * sizeof(Cluster));
    p += set.clusters.size() * sizeof(Cluster);
    std::memcpy(p, set.groups.data(), set.groups.size() * sizeof(ClusterGroup));
    p += set.groups.size() * sizeof(ClusterGroup);
    std::memcpy(p, encoded.data(), encoded.size());
    pruneCache();
    cache::store(kCacheKind, key, blob.data(), blob.size());
}
} // namespace

bool buildClusters(MeshData& data, size_t minTriangles, bool levels)
{
    data.clusters = {};
    const size_t indexCount = data.indices.size();
    if (!data.skin.empty() || indexCount < 3 || indexCount / 3 < std::max<size_t>(minTriangles, 1) || data.vertices.empty())
        return false;
    // REDLINE_CLUSTER_LEVELS=0: no detail levels are built (to tell their data from anything else).
    static const bool levelsOff = [] {
        const char* e = std::getenv("REDLINE_CLUSTER_LEVELS");
        return e && std::strcmp(e, "0") == 0;
    }();
    if (levels && !levelsOff) {
        const cache::Key key = levelsKey(data);
        if (loadLevels(key, data)) // counts the hit or miss
            return true;
        if (buildLevels(data)) {
            storeLevels(key, data);
            return true;
        }
    }
    data.clusters = {};
    return buildFlat(data);
}

namespace {
// Off screen: -1; partly on screen: 0; entirely on screen: 1.
int classify(const ClusterView& view, const glm::vec3& c, float r)
{
    return view.frustum.classifySphere(c, r, view.ignoreNear);
}

// True if every triangle of the cluster faces away from the camera
// (meshoptimizer's sphere form of the cone test: no singularity at the centre).
bool facesAway(const Cluster& c, const glm::vec3& center, const glm::vec3& axis, const glm::vec3& camera)
{
    if (c.coneCutoff >= 1.0f)
        return false;
    const glm::vec3 d = center - camera;
    return glm::dot(d, axis) >= c.coneCutoff * glm::length(d) + c.radius;
}
} // namespace

// Detail levels: how many pixels a sphere's error covers seen from the LOD camera
// (the nearest point of the sphere; inside it, the near plane).
float projectedError(const ClusterView& view, const glm::vec3& center, float radius, float error)
{
    const float d = glm::length(center - view.lodCamera) - radius;
    return error * view.lodScale / std::max(d, view.lodNear);
}

size_t cullClusters(const ClusterSet& set, const glm::mat3& rotation, const glm::vec3& origin, const ClusterView& view,
                    std::vector<IndexRange>& out, ClusterCounters& counters, size_t maxRanges)
{
    const size_t before = out.size();
    if (set.clusters.empty())
        return 0;
    const bool occlusion = view.occlusion && view.occlusion->ready();
    // Detail levels on: every group (each level). Off: the original triangles only.
    const bool lod = view.lod && set.lod() && view.lodScale > 0.0f;
    const size_t groupCount = lod ? set.groups.size() : set.baseGroups ? set.baseGroups : set.groups.size();
    // Runs of visible clusters, in index order. Between two runs a gap of
    // hidden clusters may be drawn through later (cheaper than another draw),
    // but never one holding a cluster of the wrong level: noMerge marks those.
    static thread_local std::vector<uint8_t> noMerge;
    noMerge.clear();
    bool levelGap = false;
    auto keep = [&](const Cluster& c) {
        if (out.size() > before && out.back().first + out.back().count == c.firstIndex) {
            out.back().count += c.indexCount;
        } else {
            out.push_back({c.firstIndex, c.indexCount});
            noMerge.push_back(levelGap ? 1 : 0);
        }
        levelGap = false;
    };
    uint32_t drawnIndices = 0;
    for (size_t gi = 0; gi < groupCount; ++gi) {
        const ClusterGroup& g = set.groups[gi];
        counters.tested += g.clusterCount;
        // A simpler version of this whole group is sharp enough here: draw that instead.
        if (lod && g.coarseError < 1e30f &&
            projectedError(view, rotation * g.coarseCenter + origin, g.coarseRadius, g.coarseError) <= 1.0f) {
            counters.culledLod += g.clusterCount;
            levelGap = true;
            continue;
        }
        const glm::vec3 gc = rotation * g.center + origin;
        const int gs = classify(view, gc, g.radius);
        if (gs < 0) {
            counters.culledFrustum += g.clusterCount;
            continue;
        }
        const bool groupHidden = occlusion && view.occlusion->occludedSphere(gc, g.radius);
        for (uint32_t k = 0; k < g.clusterCount; ++k) {
            const Cluster& c = set.clusters[g.firstCluster + k];
            // Too coarse here: its more detailed clusters are drawn instead.
            if (lod && c.finerError >= 0.0f &&
                projectedError(view, rotation * c.finerCenter + origin, c.finerRadius, c.finerError) > 1.0f) {
                ++counters.culledLod;
                levelGap = true;
                continue;
            }
            if (groupHidden) {
                ++counters.culledOccluded;
                continue;
            }
            const glm::vec3 cc = rotation * c.center + origin;
            if (gs == 0 && classify(view, cc, c.radius) < 0) {
                ++counters.culledFrustum;
                continue;
            }
            if (view.cones && facesAway(c, cc, rotation * c.coneAxis, view.camera)) {
                ++counters.culledBackface;
                continue;
            }
            if (occlusion && view.occlusion->occludedSphere(cc, c.radius)) {
                ++counters.culledOccluded;
                continue;
            }
            ++counters.drawn;
            keep(c);
        }
    }
    const uint32_t totalIndices = set.baseIndexCount ? set.baseIndexCount
                                                     : (set.clusters.back().firstIndex + set.clusters.back().indexCount);

    // Merge runs separated by small gaps (a cluster or two hidden between two
    // visible ones): another draw call costs more than a few hidden triangles.
    auto gapBefore = [&](size_t r) { return out[r].first - (out[r - 1].first + out[r - 1].count); };
    auto mergeGapsUpTo = [&](uint32_t gap) {
        size_t w = before;
        for (size_t r = before; r < out.size(); ++r) {
            const size_t i = r - before;
            if (r > before && !noMerge[i] && out[r].first - (out[w - 1].first + out[w - 1].count) <= gap) {
                out[w - 1].count = out[r].first + out[r].count - out[w - 1].first;
            } else {
                noMerge[w - before] = noMerge[i];
                out[w++] = out[r];
            }
        }
        out.resize(w);
        noMerge.resize(w - before);
    };
    mergeGapsUpTo(uint32_t(2 * kClusterTriangles * 3));
    if (out.size() - before > maxRanges) {
        std::vector<uint32_t> gaps;
        for (size_t r = before + 1; r < out.size(); ++r)
            if (!noMerge[r - before])
                gaps.push_back(gapBefore(r));
        const size_t want = (out.size() - before) - maxRanges;
        const size_t merges = std::min(want, gaps.size());
        if (merges > 0) {
            std::nth_element(gaps.begin(), gaps.begin() + std::ptrdiff_t(merges - 1), gaps.end());
            mergeGapsUpTo(gaps[merges - 1]);
        }
    }
    for (size_t r = before; r < out.size(); ++r)
        drawnIndices += out[r].count;
    counters.trianglesCulled += (totalIndices - std::min(drawnIndices, totalIndices)) / 3;
    return out.size() - before;
}

} // namespace redline
