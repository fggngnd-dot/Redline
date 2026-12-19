#pragma once
// The fine detail of people, made by the game itself (no extra downloads):
//
//  - Skin textures baked onto the MakeHuman body's own UV layout: eyebrows,
//    lips, eyelids and lash lines, rosy cheeks, nose and ears, stubble,
//    creases and folds darkened (from the mesh's curvature), pores and skin
//    grain in the normal map, a shinier T-zone. Real eyes too (sclera, iris
//    fibres, a dark limbal ring, the pupil) and cut-out eyelashes. Three
//    versions: men, men with stubble, women (a little eye make-up).
//  - Hair: hundreds of strand cards grown over the scalp, combed and hung
//    with gravity around the head and shoulders, from a strand atlas drawn
//    at startup (Material::Strands: cut-out, sheen along the strands).

#include <redline/Mesh.h>

#include <glm/vec3.hpp>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <array>
#include <unordered_map>
#include <string>
#include <vector>

namespace redline {
class TextureLibrary;
}

namespace sandbox {

struct CharacterLook;

struct HumanTextures {
    int skinMale = -1, skinMaleStubble = -1, skinFemale = -1;
    int hair = -1; // the strand atlas
};

// Bakes the skin layers and draws the hair atlas into `lib` (before it is
// built). Leaves the layers at -1 if assets/human/base.obj is missing.
// Also registers the character packs found in assets/characters/.
void registerHumanTextures(redline::TextureLibrary& lib);
const HumanTextures& humanTextures();

// A character built offline in Blender (tools/characters/build_character.py):
// its shape as one MakeHuman target, and skin maps baked from a sculpted,
// painted high-resolution copy (assets/characters/<name>/). The body uses the
// base mesh's own UVs; the face (forehead to under the chin, ear to ear) has
// a layer of its own in MakeHuman's unwrapped-face layout, about four times
// the detail; the rest of the head's UV island is split into `tiles` layers
// along v (each overlapping its neighbours by `margin`).
struct CharacterPack {
    std::string name;
    std::string target;           // path under assets/, for the body's shape
    float headMinY = 5.0f;        // UV islands whose centre (base mesh, decimetres) is above this are the head;
    glm::vec4 headUV{0, 0, 1, 1}; // the head island's UV box (u0, v0, u1, v1)
    int tiles = 2;
    float margin = 0.02f;
    int bodyLayer = -1;
    std::vector<int> headLayers;  // one per tile
    int faceLayer = -1;
    // The face layer's UVs: base.obj face index (every group counted) -> u, v per corner.
    std::unordered_map<int, std::array<glm::vec2, 4>> faceUV;
    bool valid() const { return bodyLayer >= 0 && int(headLayers.size()) == tiles && (faceUV.empty() || faceLayer >= 0); }
};
// The pack called `name` if it was found and registered, else null.
const CharacterPack* characterPack(const std::string& name);
// The packs the game looks for in assets/characters/.
const std::vector<const char*>& characterPackNames();

// What the hair grows on, in metres, model space (feet at y = 0, facing +Z).
struct Scalp {
    std::vector<glm::vec3> corners; // three per triangle of hair-covered scalp
    glm::vec3 headCentre{0.0f};     // an ellipsoid around the skull
    glm::vec3 headRadii{0.1f};
    float crownY = 1.75f;           // top of the head
    float neckY = 1.5f;             // where the neck meets the skull at the back
    float shoulderY = 1.45f;
    float bodyScale = 1.0f;         // the person's height / 1.78 m
};

// Grows a hairstyle for `look` (its hairLength picks the cut) as strand
// cards. `detail` 1 = full (close up), lower = fewer, wider cards.
// Vertices are in metres in the same space as the scalp.
redline::MeshData growHair(const Scalp& scalp, const CharacterLook& look, float detail, uint64_t seed);

} // namespace sandbox
