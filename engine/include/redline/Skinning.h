#pragma once
// Skinned meshes: one smooth mesh (a whole person) whose vertices follow
// several bones at once, blended by weight, so elbows and knees bend
// without cracks. The skinning runs on the CPU into a dynamic Mesh.

#include "redline/Mesh.h"

#include <array>
#include <cstdint>
#include <glm/mat4x4.hpp>
#include <vector>

namespace redline {

struct SkinWeights {
    std::array<uint8_t, 4> bone{};  // up to four bones per vertex
    std::array<float, 4> weight{}; // adding up to 1
};

struct SkinnedMeshData {
    MeshData bindPose;                 // the mesh as modelled (positions in model space)
    std::vector<SkinWeights> weights;  // one per vertex
    std::vector<glm::mat4> inverseBind; // per bone: model space -> that bone's space, at bind time
};

// Moves the vertices to follow the bones. boneMatrices[b] places bone b
// (its space -> the space the result should be in, e.g. relative to a
// character's position). Writes every vertex and the new bounds.
void skinVertices(const SkinnedMeshData& skin, const std::vector<glm::mat4>& boneMatrices, std::vector<Vertex>& out,
                  Bounds& bounds);

} // namespace redline
