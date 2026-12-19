#pragma once
// Skinned meshes: one smooth mesh (a whole person) whose vertices follow
// several bones at once, blended by weight, so elbows and knees bend
// without cracks. The skinning runs on the CPU into a dynamic Mesh.

#include "redline/Mesh.h"

#include <array>
#include <cstdint>
#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>
#include <memory>
#include <vector>

namespace redline {

namespace anim { struct DetailRig; }

struct SkinWeights {
    std::array<uint8_t, 4> bone{};  // up to four bones per vertex
    std::array<float, 4> weight{}; // adding up to 1
};

struct SkinnedMeshData {
    MeshData bindPose;                 // the mesh as modelled (positions in model space)
    std::vector<SkinWeights> weights;  // one per vertex
    std::vector<glm::mat4> inverseBind; // per bone: model space -> that bone's space, at bind time
    // People (anim/Skeleton.h): the hands, fingers, toes and helper bones come
    // after the 14 physics bones, from firstDetailBone on (-1: this skin has
    // none), placed by detailRig's offsets. Anything past them (hair guides) follows.
    int firstDetailBone = -1;
    std::shared_ptr<const anim::DetailRig> detailRig;
};

// GPU skinning: the bind pose with each vertex's bones and weights (8-bit),
// to upload once as a Mesh shared by everyone who uses this skin.
MeshData skinnedMeshData(const SkinnedMeshData& skin);

// GPU skinning: appends this pose's bones to a renderer's bone palette (three
// rows per bone, Renderer::bonePalette) and returns the index of its first
// bone, for MeshInstance::bones. boneMatrices as for skinVertices.
int32_t appendBonePalette(const SkinnedMeshData& skin, const std::vector<glm::mat4>& boneMatrices,
                          std::vector<glm::vec4>& palette);

// A box around a posed skeleton: the bones' positions (boneMatrices' translations,
// offset by `origin`), grown by `pad` metres for the flesh around them.
Bounds poseBounds(const std::vector<glm::mat4>& boneMatrices, const glm::vec3& origin, float pad);

// Moves the vertices to follow the bones. boneMatrices[b] places bone b
// (its space -> the space the result should be in, e.g. relative to a
// character's position). Writes every vertex and the new bounds.
void skinVertices(const SkinnedMeshData& skin, const std::vector<glm::mat4>& boneMatrices, std::vector<Vertex>& out,
                  Bounds& bounds);

} // namespace redline
