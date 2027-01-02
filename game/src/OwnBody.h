#pragma once
// A character built from nothing as his own mesh (tools/characters/sculpt):
// not MakeHuman's body reshaped, but a sculpt of his own with its own bones,
// smooth weights, skin charts, eyes and every strand of hair, read from the
// pack's one binary file (<name>.body, written by pack.py). loadHumanBody
// hands over to this for a pack that has one, so everything after it
// (animation, ragdoll, grips, hair and cloth motion, grime) works the same.

#include "HumanBody.h"

#include <redline/Renderer.h>

namespace sandbox {

struct CharacterPack;

bool loadOwnBody(const redline::physics::HumanoidRig& rig, const CharacterLook& look, const CharacterPack& pack,
                 redline::SkinnedMeshData& out, std::string* error, redline::SkinnedMeshData* lightHair, HairRig* hairRig,
                 ClothRig* clothRig, FaceRig* faceRig, redline::SkinnedMeshData* strands);

// Whether every part of a body file that wears the texture `layerName` ("skin:face", "cloth:tee") keeps its texture
// coordinates inside 0-1 (so the texture can go in a quarter of an atlas), and not a tiling weave.
bool ownBodyFitsAtlas(const std::string& bodyFile, const std::string& layerName);

// The clear lenses of a character's glasses, in his head bone's own space, or null if he wears none (known once his body
// has been loaded). See-through, so they can't be part of his body's mesh.
const redline::MeshData* ownLenses(const std::string& pack);
// Draws them: `head` places the head bone relative to `anchor`.
redline::MeshInstance lensInstance(const redline::Mesh& lens, const glm::mat4& head, const glm::vec3& anchor);

} // namespace sandbox
