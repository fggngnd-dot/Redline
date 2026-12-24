#pragma once
// Clothes that move: the loose parts of a character's real garments (an
// open jacket's fronts and back hem, a tee's hem, jeans at the ankle) swing
// with the body's motion, settle back, sag with gravity when he leans, blow
// about in the weather engine's wind and hang heavy when soaked.
//
// Each cloth guide (HumanBody.h, ClothRig) is a mass on a spring riding on a
// core bone: its rest point follows the bone, the mass lags behind and is
// pulled back (stiff leather quick and short, a cotton hem slower and
// further), the wind pushes it and its own speed through the air drags it.
// It can't stretch, can't swing more than ~55 degrees, and can't sink into
// the body. After skinning, each loose vertex turns about its guide's pivot
// by as much as it is loose (ClothRig::Loose::amount), normals with it.
//
// Cost: a handful of guides per character plus one rotation per loose
// vertex; characters far away skip it (their garments ride the bones).
//
// The crowd (C10) is skinned on the GPU, so there the guides become skin
// bones instead: bakeClothBones() adds, for each guide and each body bone its
// loose vertices hang from, a bone that is that body bone turned about the
// guide's pivot, and moves each loose vertex's weight onto those by as much
// as it is loose. Each frame poseClothBones() steps the guides and writes
// those bones (or, out of range, leaves them on their body bones).

#include "HumanBody.h"

#include <array>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <redline/Skinning.h>
#include <vector>

namespace sandbox {

struct ClothWeather {
    glm::vec3 wind{0.0f}; // metres per second where the character stands
    float wetness = 0.0f; // 0 dry .. 1 soaked
};

struct ClothState {
    std::array<glm::vec3, kClothGuides> tip{}, previous{}; // world positions of the guides' masses
    float wet = 0.0f;
    bool started = false;
};

// Steps the guides by dt seconds and bends the skinned vertices (as
// skinVertices wrote them, relative to `anchor`). boneMatrices as for
// skinVertices. Returns false if there was nothing to do.
bool updateCloth(ClothState& state, const ClothRig& rig, const redline::SkinnedMeshData& skin,
                 const std::vector<glm::mat4>& boneMatrices, const glm::vec3& anchor, float dt, const ClothWeather& weather,
                 std::vector<redline::Vertex>& skinned);

// Finds the patches of a garment (vertices first..first + count of the bind pose) that updateFolds measures.
void findFolds(const std::vector<redline::Vertex>& bindPose, uint32_t first, uint32_t count, ClothRig& rig);
// Pairs the jacket with the trousers and the shirt under it, and its zip with its edge (vertex ranges {first, count} of the
// bind pose), for keepHem.
void findHem(const redline::SkinnedMeshData& skin, const std::vector<std::pair<uint32_t, uint32_t>>& jacket,
             const std::vector<std::pair<uint32_t, uint32_t>>& zip, const std::vector<std::pair<uint32_t, uint32_t>>& inner, ClothRig& rig);
// The same for the ends of the trousers' legs over the shoes, whose heels rise into them with every step.
void findLegHems(const redline::SkinnedMeshData& skin, const std::vector<std::pair<uint32_t, uint32_t>>& trousers,
                 const std::vector<std::pair<uint32_t, uint32_t>>& shoes, ClothRig& rig);
// After updateCloth: cloth that sank into what is under it comes back out to where it lies on them. Nothing without pairs.
void keepHem(const ClothRig& rig, std::vector<redline::Vertex>& skinned);
// How bunched up the cloth is in this pose (after updateCloth): the shader raises folds across it there.
void updateFolds(const ClothRig& rig, std::vector<redline::Vertex>& skinned);

// The guides as skin bones (people drawn with GPU skinning).
struct ClothBones {
    struct Bone {
        uint16_t guide = 0;
        uint16_t base = 0;  // the body bone it is a turned copy of
        uint16_t index = 0; // its own index in the skin
    };
    std::vector<Bone> bones;
    bool valid() const { return !bones.empty(); }
};

// Appends the cloth bones to `skin` (after every bone it has, hair guides
// included) and reweights the loose vertices. Call before making lighter
// copies of the skin (they copy the weights). False (skin untouched) if the
// rig has nothing loose or the bones would pass 255.
bool bakeClothBones(const ClothRig& rig, redline::SkinnedMeshData& skin, ClothBones& out);

// Steps the guides by dt (simulate false: no motion, the cloth rides the body)
// and writes the cloth bones into boneMatrices, whose body bones (and detail
// and hair bones) must already be posed, relative to `anchor`.
void poseClothBones(ClothState& state, const ClothRig& rig, const ClothBones& bones, const redline::SkinnedMeshData& skin,
                    std::vector<glm::mat4>& boneMatrices, const glm::vec3& anchor, float dt, const ClothWeather& weather,
                    bool simulate);

} // namespace sandbox
