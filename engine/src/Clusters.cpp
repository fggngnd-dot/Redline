#include "redline/Clusters.h"

#include "meshoptimizer.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace redline {

bool buildClusters(MeshData& data, size_t minTriangles)
{
    data.clusters = {};
    const size_t indexCount = data.indices.size();
    if (!data.skin.empty() || indexCount < 3 || indexCount / 3 < std::max<size_t>(minTriangles, 1) || data.vertices.empty())
        return false;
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
        // Bounding sphere: the middle of the box round the vertices, out to the farthest one.
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (unsigned v = 0; v < m.vertex_count; ++v) {
            const glm::vec3& p = data.vertices[meshletVertices[m.vertex_offset + v]].position;
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        c.center = (lo + hi) * 0.5f;
        float r2 = 0.0f;
        for (unsigned v = 0; v < m.vertex_count; ++v) {
            const glm::vec3 d = data.vertices[meshletVertices[m.vertex_offset + v]].position - c.center;
            r2 = std::max(r2, glm::dot(d, d));
        }
        c.radius = std::sqrt(r2) * 1.0001f + 1e-5f;
        // Normal cone (as meshoptimizer works it out): the triangles' facing
        // directions round their average; cutoff = sin of the widest angle off it,
        // or 1 (never skipped as facing away) if they spread past ~84 degrees.
        normals.clear();
        glm::vec3 sum(0.0f);
        for (size_t t = c.firstIndex; t < c.firstIndex + c.indexCount; t += 3) {
            const glm::vec3& a = data.vertices[reordered[t]].position;
            const glm::vec3 n = glm::cross(data.vertices[reordered[t + 1]].position - a, data.vertices[reordered[t + 2]].position - a);
            const float len = glm::length(n);
            if (len <= 0.0f)
                continue; // degenerate: invisible anyway
            normals.push_back(n / len);
            sum += n / len;
        }
        const float sumLen = glm::length(sum);
        if (!normals.empty() && sumLen > 1e-6f) {
            c.coneAxis = sum / sumLen;
            float mindp = 1.0f;
            for (const glm::vec3& n : normals)
                mindp = std::min(mindp, glm::dot(n, c.coneAxis));
            c.coneCutoff = mindp <= 0.1f ? 1.0f : std::sqrt(1.0f - mindp * mindp);
        }
        set.clusters.push_back(c);
    }
    if (reordered.size() != indexCount)
        return false; // never expected: keep the mesh as it was (drawn whole)

    // Groups of kClustersPerGroup neighbours: one test skips (or keeps) all of them.
    for (size_t first = 0; first < set.clusters.size(); first += kClustersPerGroup) {
        const size_t n = std::min(kClustersPerGroup, set.clusters.size() - first);
        const meshopt_Bounds s = meshopt_computeSphereBounds(&set.clusters[first].center.x, n, sizeof(Cluster),
                                                             &set.clusters[first].radius, sizeof(Cluster));
        ClusterGroup g;
        g.center = {s.center[0], s.center[1], s.center[2]};
        g.radius = s.radius;
        g.firstCluster = uint32_t(first);
        g.clusterCount = uint32_t(n);
        set.groups.push_back(g);
    }
    data.indices = std::move(reordered);
    data.clusters = std::move(set);
    return true;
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

size_t cullClusters(const ClusterSet& set, const glm::mat3& rotation, const glm::vec3& origin, const ClusterView& view,
                    std::vector<IndexRange>& out, ClusterCounters& counters, size_t maxRanges)
{
    const size_t before = out.size();
    if (set.clusters.empty())
        return 0;
    const bool occlusion = view.occlusion && view.occlusion->ready();
    uint32_t totalIndices = 0;
    // Visible runs of clusters, in index order (clusters are stored back to back).
    size_t runStart = out.size();
    auto keep = [&](const Cluster& c) {
        if (out.size() > runStart && out.back().first + out.back().count == c.firstIndex)
            out.back().count += c.indexCount;
        else
            out.push_back({c.firstIndex, c.indexCount});
    };
    for (const ClusterGroup& g : set.groups) {
        const glm::vec3 gc = rotation * g.center + origin;
        const int gs = classify(view, gc, g.radius);
        counters.tested += g.clusterCount;
        if (gs < 0) {
            counters.culledFrustum += g.clusterCount;
            continue;
        }
        if (occlusion && view.occlusion->occludedSphere(gc, g.radius)) {
            counters.culledOccluded += g.clusterCount;
            continue;
        }
        for (uint32_t k = 0; k < g.clusterCount; ++k) {
            const Cluster& c = set.clusters[g.firstCluster + k];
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
    for (const Cluster& c : set.clusters)
        totalIndices += c.indexCount;

    // Merge runs separated by small gaps (a cluster or two hidden between two
    // visible ones): another draw call costs more than a few hidden triangles.
    auto mergeGapsUpTo = [&](uint32_t gap) {
        size_t w = before;
        for (size_t r = before; r < out.size(); ++r) {
            if (r > before && out[r].first - (out[w - 1].first + out[w - 1].count) <= gap)
                out[w - 1].count = out[r].first + out[r].count - out[w - 1].first;
            else
                out[w++] = out[r];
        }
        out.resize(w);
    };
    mergeGapsUpTo(uint32_t(2 * kClusterTriangles * 3));
    if (out.size() - before > maxRanges) {
        std::vector<uint32_t> gaps;
        for (size_t r = before + 1; r < out.size(); ++r)
            gaps.push_back(out[r].first - (out[r - 1].first + out[r - 1].count));
        const size_t merges = (out.size() - before) - maxRanges;
        std::nth_element(gaps.begin(), gaps.begin() + std::ptrdiff_t(merges - 1), gaps.end());
        mergeGapsUpTo(gaps[merges - 1]);
    }
    uint32_t drawnIndices = 0;
    for (size_t r = before; r < out.size(); ++r)
        drawnIndices += out[r].count;
    counters.trianglesCulled += (totalIndices - std::min(drawnIndices, totalIndices)) / 3;
    return out.size() - before;
}

} // namespace redline
