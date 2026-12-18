#pragma once
// The player's body: a realistic human mesh (the MakeHuman base mesh, CC0)
// with its own skin weights, bound to the 14-bone physics rig so the same
// skeleton drives walking, running and ragdolls. Clothes are painted onto
// the body by region (a leather jacket over a tee, jeans, trainers) using
// the photo-scanned fabric textures, and stand off it by their thickness
// (with hems where one layer ends over another). Skin, eyes and lashes use
// the textures baked in HumanDetail.cpp.

#include "CharacterMeshes.h"

#include <redline/Skinning.h>
#include <redline/physics/Humanoid.h>
#include <array>
#include <string>

namespace sandbox {

// Loads and binds the body (assets/human/). Call before the texture library
// is built. Returns false (and the game falls back to the simple shapes in
// CharacterMeshes) if the files are missing.
// The body comes with real hair (strand cards, HumanDetail.h) when the hair
// atlas is registered; `lightHair`, if given, gets a much sparser head of
// hair for the simplified body (simplifyBody leaves the hair out).
// Hair that moves: the strands are bound to a few "guide" bones beyond the
// skeleton's (bone BoneCount onward), each swinging about a point on the
// skull, blended from the head bone at the roots to the guides at the tips.
// HairSim.h swings them.
constexpr int kHairGuides = 6;
struct HairRig {
    int guides = 0;                                  // 0: no hair (or no moving hair)
    std::array<glm::vec3, kHairGuides> pivot{}, tip{}; // model space (bind pose): where each guide swings from, its strands' tips
    glm::vec3 headCentre{0.0f};                      // model space
    float headRadius = 0.1f;                         // model units
    float length = 0.0f;                             // metres, root to tip
    bool valid() const { return guides > 0; }
};

bool loadHumanBody(const redline::physics::HumanoidRig& rig, const CharacterLook& look, redline::SkinnedMeshData& out,
                   std::string* error, redline::SkinnedMeshData* lightHair = nullptr, HairRig* hairRig = nullptr);

// Adds `extra` (same skeleton) to `body`.
void appendSkinned(redline::SkinnedMeshData& body, const redline::SkinnedMeshData& extra);

// A lighter copy of a body for people further away: nearby vertices of the
// same cloth and bone (within `cellMetres`) are merged into one ("vertex
// clustering"). About a fifth of the triangles at 4 cm.
redline::SkinnedMeshData simplifyBody(const redline::SkinnedMeshData& body, float heightMetres, float cellMetres);

} // namespace sandbox
