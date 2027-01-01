#pragma once
#include <redline/Textures.h>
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
#include <map>
#include <optional>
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
    int tattoos = -1; // the tattoo designs (Tattoos.h)
};

// Bakes the skin layers and draws the hair atlas into `lib` (before it is
// built). Leaves the layers at -1 if assets/human/base.obj is missing.
// Also registers the character packs found in assets/characters/.
void registerHumanTextures(redline::TextureLibrary& lib);
// The size the texture sets will be built at first (before registerHumanTextures): at 2048 px the street people's maps go
// nine to a layer (each cell still finer than four to a layer at 1024), below that four.
void setStreetTextureSize(int pixels);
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

struct CharacterPack {
    std::string name;
    std::string target;           // path under assets/, for the body's shape
    std::string bodyFile;         // or a mesh of his own (OwnBody.h), path under assets/, and
    std::map<std::string, int> ownLayers; // the texture layer of each of its parts ("skin:face", "cloth:tee", "eye")
    std::map<std::string, redline::AtlasPlace> ownAtlas; // those in a quarter of an atlas layer (street people)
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
    bool hairShell = false;
    float age = 25.0f; // years ("age" in the .char; skin detail scales fold depth by it)
    std::optional<glm::vec3> hairColour; // the groom's own colour ("haircolour" in the .char), when it has one       // the hair is one mesh (imported, e.g. from MakeHuman), not cards in root pairs
    int hairLayer = -1;                      // its strand atlas
    const Garment* garment(const std::string& n) const
    {
        for (const Garment& g : garments)
            if (g.name == n)
                return &g;
        return nullptr;
    }
    bool valid() const { return !bodyFile.empty() || (bodyLayer >= 0 && int(headLayers.size()) == tiles && (faceUV.empty() || faceLayer >= 0)); }
};
// The pack called `name` if it was found and registered, else null.
const CharacterPack* characterPack(const std::string& name);
// The packs the game looks for in assets/characters/.
const std::vector<const char*>& characterPackNames();

// The people of the street sculpted one by one (tools/characters/sculpt/people.py):
// assets/characters/crowd.txt says which of pedLooks() each of them is.
struct StreetPerson {
    int look = 0; // index into pedLooks()
    std::string pack;
    bool female = false, older = false;
    char style = 'c'; // how they dress, for who lives and works where (Population.h LookStyle): c casual, o office, s sporty
    // What they look like in words (crowd-looks.txt, tools/characters/street_looks.py), for a skip's photo or a witness:
    // their hair, and each garment's name ("crew", "coat", "chinos"... or empty) and colour (sRGB).
    bool described = false;
    glm::vec3 hair{0.12f, 0.09f, 0.07f};
    float hairLength = 0.0f; // 0 short .. 1 to the neck
    std::string top, over, legs;
    glm::vec3 topColour{0.8f}, overColour{0.1f}, legsColour{0.2f, 0.2f, 0.3f};
};
const std::vector<StreetPerson>& streetPeople();
// The emergency services sculpted like the street's people (characters/responders.txt: "pack female older look
// [winter]"): each dresses the uniform named by look (ResponderLook in Pedestrians.h, e.g. OfficerMale) whenever they
// are on duty, and never walks the streets as a passer-by. A line ending "winter" is that look's cold-weather outfit.
struct ResponderPerson {
    std::string pack, look;
    bool female = false, older = false, winter = false;
};
const std::vector<ResponderPerson>& responderPeople();
// A sculpted pack that the crowd draws (a street person's or a responder's): it gets their level of detail and atlas.
bool isStreetPack(const std::string& name);
// How big the person in a pack is ("build" in the .char: height in metres, weight in kg, shoulder width against the
// reference rig's). Reads the file itself, so it works before the packs are registered.
struct CharacterBuild {
    float height = 1.78f, mass = 75.0f, shoulders = 1.0f;
    bool ladyWalk = false; // "walk lady": strolls with the captured "graceful lady" walk
    float lids = 0.0f; // "lids 0.16": how far the upper lids rest down, 0 open as sculpted .. 1 shut
    float content = 0.0f; // "content 0.16": how far the corners of the mouth are up at rest, 0 .. 0.5
    float looseHands = 0.0f; // "loose_hands 0.4": how much further than the plain relaxed hand the fingers curl when they hold nothing
    bool clearHem = false; // "clear_hem on": the jacket's hem is kept outside the trousers as the hips move (ClothSim.h, findHem)
    bool heldHair = false; // cropped, coiled or pinned up: it goes with the head and never swings
    float skinLines = 1.0f; // "skin_lines 0": how strongly fold lines show round the mouth, nose and neck as the face moves
    bool skinContact = true; // "contact_shadow off": no screen-space contact shadows on this person's skin up close
};
CharacterBuild characterBuild(const std::string& name);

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
