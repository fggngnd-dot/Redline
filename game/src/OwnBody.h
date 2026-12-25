#pragma once
// A character built from nothing as his own mesh (tools/characters/sculpt):
// not MakeHuman's body reshaped, but a sculpt of his own with its own bones,
// smooth weights, skin charts, eyes and every strand of hair, read from the
// pack's one binary file (<name>.body, written by pack.py). loadHumanBody
// hands over to this for a pack that has one, so everything after it
// (animation, ragdoll, grips, hair and cloth motion, grime) works the same.

#include "HumanBody.h"

namespace sandbox {

struct CharacterPack;

bool loadOwnBody(const redline::physics::HumanoidRig& rig, const CharacterLook& look, const CharacterPack& pack,
                 redline::SkinnedMeshData& out, std::string* error, redline::SkinnedMeshData* lightHair, HairRig* hairRig,
                 ClothRig* clothRig, FaceRig* faceRig, redline::SkinnedMeshData* strands);

} // namespace sandbox
