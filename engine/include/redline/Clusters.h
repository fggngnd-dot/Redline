#pragma once
// Clusters (virtual geometry, milestone G1): big static meshes cut into small
// pieces of up to kClusterTriangles triangles, each with its own bounding
// sphere and normal cone, so the renderer can skip the pieces that are off
// screen, facing away or hidden behind buildings instead of drawing a whole
// chunk because a corner of it shows. The idea behind Unreal's Nanite and
// every mesh-shader engine since (research + plan: "Redline next-gen
// rendering", https://claude.ai/artifact/NgKhnYH6BzapdRKQ2Yv2ua); the
// clusters themselves come from meshoptimizer.
#include "redline/Frustum.h"
#include "redline/Mesh.h"
#include "redline/Occlusion.h"

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstdint>
#include <vector>

namespace redline {

// Sizes the mesh-shader path (milestone G2) will want too: 64 vertices and
// 124 triangles fit one mesh shader group on every vendor's hardware.
constexpr size_t kClusterVertices = 64;
constexpr size_t kClusterTriangles = 124;
// Meshes smaller than this are drawn whole: a few hundred triangles are
// cheaper to draw than to test piece by piece.
constexpr size_t kClusterMinTriangles = 2048;
// Clusters per group (the coarse level of the two-level test).
constexpr size_t kClustersPerGroup = 16;

// Cuts `data` into clusters: reorders its triangles so each cluster is one
// contiguous run of the index buffer (the same triangles, so it draws exactly
// as before when drawn whole) and fills data.clusters. Vertices are not
// touched. Does nothing (returns false) for skinned meshes and meshes under
// minTriangles. Safe on any thread; call it after the last change to the
// mesh's positions or indices (e.g. after MeshData::rebase).
bool buildClusters(MeshData& data, size_t minTriangles = kClusterMinTriangles);

// What one camera (or shadow map) can see, for testing clusters.
struct ClusterView {
    Frustum frustum;                       // world space
    bool ignoreNear = false;               // shadow maps: things in front of the near plane still cast
    bool cones = false;                    // skip clusters facing away (only where back faces are culled)
    glm::vec3 camera{0.0f};                // for the cone test
    const OcclusionBuffer* occlusion = nullptr; // skip clusters hidden behind buildings (null = no test)
};

// Counters for RenderStats.
struct ClusterCounters {
    size_t tested = 0;          // clusters looked at
    size_t drawn = 0;           // clusters kept
    size_t culledFrustum = 0;   // off screen (or outside the shadow map)
    size_t culledBackface = 0;  // every triangle facing away
    size_t culledOccluded = 0;  // hidden behind the occluders
    size_t trianglesCulled = 0; // triangles those clusters would have drawn
};

// Tests one copy of a clustered mesh, placed with `rotation` and `origin`
// (the world position of the mesh's (0,0,0): MeshInstance's rotation and
// rotation * mesh origin + position). Appends the index ranges to draw to
// `out` (neighbouring visible clusters merged, so there are seldom more than a
// few dozen) and returns how many it appended (0 = nothing to draw).
// maxRanges caps the draw calls per copy: past it, the smallest gaps are
// drawn through (a few hidden triangles cost less than another call).
size_t cullClusters(const ClusterSet& set, const glm::mat3& rotation, const glm::vec3& origin, const ClusterView& view,
                    std::vector<IndexRange>& out, ClusterCounters& counters, size_t maxRanges = 64);

} // namespace redline
