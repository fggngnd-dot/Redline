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
    bool valid() const { return guides > 0 && !vertices.empty(); }
};

// The face's blendshapes (FaceSim.h): each expression unit of the pack as
// offsets of this skin's own vertices (bind pose, model units).
struct FaceRig {
    struct Unit {
        std::string name;
        std::vector<std::pair<uint32_t, glm::vec3>> offsets;
    };
    std::vector<Unit> units;
    int find(const char* name) const
    {
        for (size_t i = 0; i < units.size(); ++i)
            if (units[i].name == name)
                return int(i);
        return -1;
    }
    bool valid() const { return !units.empty(); }
};

// The haircut at run time (looks LB2, looks/GroomCut.h): which of the body's
// vertices are hair cards and scalp, so a barber can shorten the groom region
// by region (the six of body/Style.h) without rebuilding the body.
constexpr int kGroomRegions = 6; // Top, Front, Crown, SideTop, SideLow, Nape (body::HairRegion)
using GroomRegions = std::array<float, kGroomRegions>;
struct GroomCut {
    struct Card {
        uint32_t first = 0;  // its first vertex in the body's bind pose (root pair first)
        uint32_t count = 0;  // vertices: rows of `across`, root to tip
        uint32_t full = 0;   // where its built positions start in `full`
        float length = 0.0f; // metres, root to tip, as built
        GroomRegions region{}; // how much it belongs to each region (sums to 1)
        int across = 2;      // vertices per row (2 a flat card, more round a braid or loc)
        int beard = -1;      // a beard card: its beard region (chops, chin, mustache, neck); -1 hair
    };
    std::vector<Card> cards;
    std::vector<glm::vec3> full;       // the cards' bind positions as built (model units)
    std::vector<float> fullArc;        // metres from the root along its side of the card, per entry of `full`
    std::vector<glm::vec3> fullColour; // the cards' colours as built (his own hair colour)
    struct Scalp {
        uint32_t vertex = 0;   // a skin vertex under the hair
        float field = 0.0f;    // how far inside the hairline (0..1)
        GroomRegions region{};
        glm::vec3 bare{1.0f};  // its colour with no hair over it
    };
    std::vector<Scalp> scalp;
    glm::vec3 scalpHair{0.0f}; // the scalp's colour under a full head of hair
    GroomRegions built{};      // the groom's lengths as built (metres per region): its longest cards
    GroomRegions declared{};   // what a family groom says it was built as (0: use the style's)
    std::array<float, 4> beardBuilt{}; // the beard groom's lengths as built (metres: chops, chin, mustache, neck)
    std::string family;        // which base groom (empty: the pack's own)
    std::string beardFamily;
    float unit = 1.0f;         // model units per metre
    bool valid() const { return !cards.empty(); }
};

bool loadHumanBody(const redline::physics::HumanoidRig& rig, const CharacterLook& look, redline::SkinnedMeshData& out,
                   std::string* error, redline::SkinnedMeshData* lightHair = nullptr, HairRig* hairRig = nullptr,
                   ClothRig* clothRig = nullptr, FaceRig* faceRig = nullptr, GroomCut* groomCut = nullptr);

// Adds `extra` (same skeleton) to `body`.
void appendSkinned(redline::SkinnedMeshData& body, const redline::SkinnedMeshData& extra);

// A lighter copy of a body for people further away: nearby vertices of the
// same cloth and bone (within `cellMetres`) are merged into one ("vertex
// clustering"). About a fifth of the triangles at 4 cm.
redline::SkinnedMeshData simplifyBody(const redline::SkinnedMeshData& body, float heightMetres, float cellMetres);

} // namespace sandbox
