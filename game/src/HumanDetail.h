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
void registerHumanTextures(redline::TextureLibrary& lib);
const HumanTextures& humanTextures();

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
