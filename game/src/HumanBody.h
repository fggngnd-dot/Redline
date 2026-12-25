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
    float loose = 0.0f;                              // 0..1: short hair cut in locks that lift and settle one by one (sculpted heads, OwnBody.cpp)
    bool valid() const { return guides > 0; }
};

// Clothes that move (ClothSim.h): the loose parts of real garments (an
// open jacket's fronts and hem, a tee's hem, jeans at the ankle) swing about
// a few "cloth guides", each riding on a core bone. Unlike hair these are
// not skin bones: after skinning, each loose vertex turns about its guide's
// pivot by as much as it is loose.
constexpr int kClothGuides = 12;
struct ClothRig {
    int guides = 0;
    std::array<int, kClothGuides> parent{};               // the core (physics) bone each rides on
    std::array<glm::vec3, kClothGuides> pivot{}, tip{};   // model space (bind pose)
    std::array<float, kClothGuides> stiffness{};          // 0 limp .. 1 stiff (leather vs a cotton tee)
    struct Loose { uint32_t vertex; uint16_t guide; float amount; };
    std::vector<Loose> vertices; // skin vertices that swing, and how much
    // Where a jacket bunches up: patches of cloth, each with a second point a few centimetres along the
    // garment. The closer the pose brings the two, the deeper the folds between them (ClothSim.h, updateFolds).
    struct Patch { uint32_t a, b; float rest; };
    std::vector<Patch> patches;
    std::vector<std::pair<uint32_t, uint32_t>> creased; // skin vertex, its patch
    // The jacket over the trousers and the shirt: one of its vertices, one of theirs under it, and how far out along that one's normal it must stay.
    struct Hem { uint32_t vertex, under; float out; float reach = 0.0f; }; // reach > 0: only while within that far (m) of it along the surface
    std::vector<Hem> hem;
    std::vector<std::pair<uint32_t, uint32_t>> sewn; // a vertex of the zip, the jacket's it goes along with
    bool valid() const { return guides > 0 && !vertices.empty(); }
};

// The face's blendshapes (FaceSim.h): each expression unit of the pack as
// offsets of this skin's own vertices (bind pose, model units).
struct FaceRig {
    struct Unit {
        std::string name;
        std::vector<std::pair<uint32_t, glm::vec3>> offsets;
        // How much it bunches (+) or stretches (-) the skin round each vertex at
        // full weight (SkinDetail.h: drives wrinkles and blood flow).
        std::vector<std::pair<uint32_t, float>> strain;
    };
    std::vector<Unit> units;
    std::vector<uint32_t> detailVertices; // skin vertices that read a detail layer (SkinDetail.h)
    int find(const char* name) const
    {
        for (size_t i = 0; i < units.size(); ++i)
            if (units[i].name == name)
                return int(i);
        return -1;
    }
    bool valid() const { return !units.empty(); }
};

bool loadHumanBody(const redline::physics::HumanoidRig& rig, const CharacterLook& look, redline::SkinnedMeshData& out,
                   std::string* error, redline::SkinnedMeshData* lightHair = nullptr, HairRig* hairRig = nullptr,
                   ClothRig* clothRig = nullptr, FaceRig* faceRig = nullptr,
                   redline::SkinnedMeshData* strands = nullptr); // strand hair (look.strands), GPU skinned

// Adds `extra` (same skeleton) to `body`.
void appendSkinned(redline::SkinnedMeshData& body, const redline::SkinnedMeshData& extra);

// A lighter copy of a body for people further away: nearby vertices of the
// same cloth and bone (within `cellMetres`) are merged into one ("vertex
// clustering"). About a fifth of the triangles at 4 cm.
redline::SkinnedMeshData simplifyBody(const redline::SkinnedMeshData& body, float heightMetres, float cellMetres);

// A coarse copy of a body skinned on the CPU (the player), for his shadow in
// the far cascades and the scene probe: every vertex is one of the body's own
// (`source`), so each frame it is filled from the skinned vertices without
// skinning again. Hair cards and strands are left out. Shape only: one cell
// of `cellMetres` keeps one vertex, whatever cloth or bone it belongs to.
struct ShadowStandIn {
    redline::MeshData mesh;
    std::vector<uint32_t> source; // mesh.vertices[j] is the body's vertex source[j]
};
ShadowStandIn shadowStandIn(const redline::MeshData& body, float heightMetres, float cellMetres);
// Fills `out` (resized) with the stand-in's vertices taken from this frame's skinned body.
void poseShadowStandIn(const ShadowStandIn& standIn, const std::vector<redline::Vertex>& skinned, std::vector<redline::Vertex>& out);

} // namespace sandbox
