#pragma once
// Tattoos on a character's skin (C6): the designs a Shy Town tattoo parlour
// offers (body::tattooDesigns(), drawn by tools/characters/build_tattoos.py
// into assets/characters/tattoos/), laid on the body where body::Tattoo says.
//
// Each tattoo is a patch of the body's own skin triangles, copied and mapped
// onto its design: flat spots (chest, back, neck, face) are projected straight
// on, arms and legs are unrolled round the limb (so a design wraps the way
// real ink does, and the barbed wire band goes right round). The patch follows
// the skinned body every frame (expressions and all), sits a hair above the
// skin, under the clothes, and is drawn as a Material::Decal lit like the skin
// (the ink is in the skin), cut out by the design's ink coverage. Changing
// tattoos is instant: only this small mesh is rebuilt.

#include "body/Body.h"

#include <redline/Mesh.h>
#include <redline/Skinning.h>

#include <cstdint>
#include <vector>

namespace redline {
class TextureLibrary;
}

namespace sandbox {

// The tattoo atlas's texture layer (added once).
int tattooLayer(redline::TextureLibrary& lib);

// Where a design sits in the atlas: (lu, lv) across the design, 0..1 from its
// bottom-left as worn. The barbed wire band (design 6) tiles along lu.
glm::vec2 tattooAtlasUV(int design, float lu, float lv);

struct TattooMesh {
    redline::MeshData mesh;        // vertices in the bind pose (rebuilt each frame by pose())
    std::vector<uint32_t> source;  // per vertex: the body vertex it rides on
    std::vector<body::Tattoo> worn; // what it was built from
    int tattoos = 0;               // how many found a place on the skin
    bool empty() const { return mesh.vertices.empty(); }
};

// Lays `tattoos` on the skin of `skin` (a person's bind pose, as loadHumanBody
// builds it; only its Material::Skin triangles take ink). `layer` = tattooLayer().
TattooMesh buildTattoos(const redline::SkinnedMeshData& skin, const std::vector<body::Tattoo>& tattoos, int layer);

// Moves the patches onto this frame's skinned body (same order as skin.bindPose,
// after the face and cloth have moved it and CharacterGrime has painted it: the
// ink takes the skin's wetness). Returns the bounds.
redline::Bounds poseTattoos(TattooMesh& t, const std::vector<redline::Vertex>& skinned);

} // namespace sandbox
