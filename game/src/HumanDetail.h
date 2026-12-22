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
    int tattoos = -1; // the tattoo designs (Tattoos.h): page 0
    std::array<int, 4> tattooPages{-1, -1, -1, -1}; // all four atlas pages (LB3 flash, scars, fresh ink)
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
// A real garment built in Blender (tools/characters/build_wardrobe.py): its
// own mesh in the bind pose, each vertex riding on a body triangle (the game
// blends those three vertices' bone weights), its triangles tagged with the
// garments that cover them (a tee under a jacket), and the body faces it
// hides (the skin under it is never drawn, so it can't poke through).
struct GarmentVertex {
    glm::vec3 position{0.0f}; // base-mesh units, the pack's shape
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};       // atlas UV, as Blender has it (v up)
    std::array<int, 3> body{0, 0, 0}; // the body triangle under it (base.obj vertices)
    glm::vec3 weight{1.0f, 0.0f, 0.0f}; // where on it
    float loose = 0.0f;       // 0 held by the body .. 1 free to swing (cloth motion)
};
struct Garment {
    std::string name, kind, atlas;
    int bit = 0;    // its bit in coveredBy masks (the order of the spec's wardrobe)
    int layer = -1; // the atlas texture layer
    std::vector<GarmentVertex> vertices;
    std::vector<std::array<uint32_t, 3>> triangles;
    std::vector<uint32_t> coveredBy; // per triangle: bits of the garments over it
    std::vector<int> hides;          // base.obj face indices (every group counted) it covers
};

// A facial expression unit (tools/characters/build_face.py): a FACS-like
// blendshape, as offsets of base.obj vertices in base-mesh units.
struct ExpressionUnit {
    std::string name;
    std::vector<std::pair<int, glm::vec3>> offsets;
};

// One corner of a hair card from the pack's groom (tools/characters/build_groom.py).
struct HairCardVertex {
    glm::vec3 position{0.0f}; // base-mesh units, like the body
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};       // v: 0 root .. 1 tip
    int kind = 0;             // 0 base layer, 1 mid, 2 top pieces, 3 flyaway, 4 brow
    int anchor = -1;          // brows: the base.obj vertex the hair rides on (moves with expressions)
};

// One card of a groom: `rows` rows of `across` vertices, root row first
// (across 2: a flat card; more: a tube round a braid or loc when `closed`).
struct HairCard {
    uint32_t first = 0;
    uint16_t rows = 0;
    uint8_t across = 2;
    uint8_t kind = 0;
    uint8_t region = 0; // build_groom.py's barber region (hair 0..5, beard 0..3)
    bool closed = false;
};

// A whole base groom for one hair family ("groom" lines: <name>_<family>.groom,
// tools/characters/build_groom.py --family): what the barber cuts down from.
struct PackGroom {
    std::string family;                  // "sweptback", "curls", "locs", "beard"...
    std::vector<HairCardVertex> hair;    // base-mesh units
    std::vector<std::array<uint32_t, 3>> triangles;
    std::vector<HairCard> cards;
    std::array<float, 6> built{};        // metres per region as built (beard: the first four)
};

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
    std::vector<Garment> garments; // the wardrobe, if built
    std::vector<ExpressionUnit> expressions; // the face's blendshapes, if built
    std::vector<HairCardVertex> hair;        // the groom (scalp and brows), if built
    std::vector<std::array<uint32_t, 3>> hairTriangles;
    std::vector<HairCard> hairCards;         // `hair` card by card (pairs, root to tip)
    int hairLayer = -1;                      // its strand atlas
    std::vector<PackGroom> grooms;           // the other hair families and the beard, if built
    const PackGroom* groomFamily(const std::string& f) const
    {
        for (const PackGroom& g : grooms)
            if (g.family == f)
                return &g;
        return nullptr;
    }
    const Garment* garment(const std::string& n) const
    {
        for (const Garment& g : garments)
            if (g.name == n)
                return &g;
        return nullptr;
    }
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
