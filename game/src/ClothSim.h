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

} // namespace sandbox
