#pragma once
// Hair that moves: each head of hair has a few guide bones (HumanBody.h,
// HairRig) and each guide's tip is a little mass on a spring, simulated in
// the world. When the head moves the tips lag and swing back (bounce), the
// wind blows them about with its gusts, rain makes the hair heavy and
// flat, and running, fighting or a tumble leave it messy for a while.
// The guides then turn about their pivots on the skull, and skinning
// (CPU or GPU) bends every strand card with them.

#include <redline/anim/Skeleton.h>
#include "HumanBody.h"

#include <array>
#include <cstdint>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <redline/Skinning.h>
#include <vector>

namespace sandbox {

struct HairWeather {
    glm::vec3 wind{0.0f}; // metres per second where the head is
    float wetness = 0.0f; // 0 dry .. 1 soaked (rain)
    glm::vec3 airMoving{0.0f}; // m/s: the air round him travels too (a car's cabin): its speed. `wind` is then on top of it
};

struct HairState {
    std::array<glm::vec3, kHairGuides> tip{}, previous{}; // world positions of the guides' tips
    glm::vec3 headPos{0.0f}, headVel{0.0f};
    float mess = 0.0f;  // 0 neat .. 1 a mess (eases off over a few minutes)
    float wet = 0.0f;   // follows the weather, dries slowly
    float time = 0.0f;  // seconds simulated: the gusts' clock
    bool started = false;
};

// Steps the hair by dt seconds and writes the guide bones into
// boneMatrices (resized to the skin's bone count). boneMatrices[Head] must
// already hold the head for this frame, relative to `anchor` (as for
// skinVertices). `seed` makes each person's mess their own.
// `hands`: the hands', fingers' and toes' pose (null: at rest), see restHair.
void updateHair(HairState& state, const HairRig& rig, const redline::SkinnedMeshData& skin, std::vector<glm::mat4>& boneMatrices,
                const glm::vec3& anchor, float dt, const HairWeather& weather, uint64_t seed,
                const redline::anim::DetailPose* hands = nullptr);

// No simulation: the guides just follow the head (people far away, or
// skins without moving hair). Also resizes boneMatrices to the skin's bone
// count and fills in the bones past the 14 physics bones: the hands, fingers,
// toes and helpers (anim/Skeleton.h) from the physics bones and `hands`
// (null: hands at rest), then the hair guides.
void restHair(const redline::SkinnedMeshData& skin, std::vector<glm::mat4>& boneMatrices,
              const redline::anim::DetailPose* hands = nullptr);
// The first hair guide bone on a skin (after the detail bones if it has them).
int firstHairBone(const redline::SkinnedMeshData& skin);

} // namespace sandbox
