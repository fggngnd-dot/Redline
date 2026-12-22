#pragma once
// The look of a person: one smooth mesh per body part, at real-world size,
// built around each bone's joint so it can be moved with the skeleton (and
// the ragdoll). Placeholder art until characters come from model files.

#include <redline/Mesh.h>
#include <redline/physics/Humanoid.h>

#include <array>
#include <glm/vec3.hpp>
#include <string>
#include <utility>
#include <vector>

namespace sandbox {

struct CharacterLook {
    glm::vec3 skin{0.80f, 0.60f, 0.47f};
    glm::vec3 hair{0.13f, 0.09f, 0.06f};
    glm::vec3 iris{0.36f, 0.22f, 0.12f}; // eye colour (sRGB; dark brown)
    glm::vec3 shirt{0.86f, 0.86f, 0.83f};  // white tee
    glm::vec3 jacket{0.12f, 0.13f, 0.15f}; // dark bomber jacket
    glm::vec3 pants{0.17f, 0.23f, 0.36f};  // jeans
    glm::vec3 shoes{0.92f, 0.92f, 0.90f};  // white trainers
    glm::vec3 soles{0.20f, 0.20f, 0.21f};

    // The realistic body (HumanBody.h): its shape, as MakeHuman "targets"
    // (files in assets/human/) and how much of each, and what they wear.
    std::vector<std::pair<std::string, float>> body{{"caucasian-male-young", 1.0f}};
    bool wearsJacket = true;   // an open jacket over the tee (false: just the top)
    bool shortSleeves = false; // without a jacket: a T-shirt (true) or long sleeves
    bool shorts = false;
    bool denim = true;         // jeans (true) or cotton trousers in the pants colour
    glm::vec3 denimTint{1.0f}; // the jeans' wash (white = the denim photo as it is)
    float hairLength = 0.0f;   // 0 short .. 1 down to the neck
    // Winter dress (winter S6; Pedestrians.cpp dressForWeather picks it by the
    // wind chill). Semantic, so real garments (characters C7) can map to them.
    float coatLength = 0.0f;   // a warm coat over everything: 0 none, 0.3 to the hips (a parka), 1 to the knee
    bool coatClosed = false;   // zipped or buttoned up (no shirt showing down the front)
    glm::vec3 coat{0.10f, 0.11f, 0.13f};
    int hat = 0;               // 0 bare head, 1 a knit beanie, 2 the coat's hood up
    glm::vec3 hatColor{0.12f, 0.12f, 0.13f};
    bool scarf = false;        // round the neck, up over the chin when it's bitter
    glm::vec3 scarfColor{0.45f, 0.10f, 0.10f};
    bool gloves = false;
    glm::vec3 gloveColor{0.06f, 0.06f, 0.06f};
    bool boots = false;        // winter boots: up over the ankle
    bool female = false;       // which skin texture (HumanDetail.h): a woman's, or a man's
    bool stubble = true;       // a man's: with stubble
    // A character built offline in Blender (assets/characters/<pack>/, see
    // HumanDetail.h): when found, its shape and skin maps replace `body`,
    // `skin`, `female` and `stubble`. Empty: built from the fields above.
    std::string pack;
    // Real garments from the pack's wardrobe (by name, e.g. "jeans", "tee",
    // "bomber", "trainers"), worn instead of the painted-on clothes above.
    // Empty, or no wardrobe in the pack: the painted clothes.
    std::vector<std::string> outfit;
    // Each garment's dye (sRGB, multiplies its fabric; parallel to outfit, white when missing).
    std::vector<glm::vec3> outfitTint;
    // Wear garments from this pack's wardrobe on a body that isn't that pack (the
    // people on the street dressed from Teo's): refitted to the body's own shape.
    std::string wardrobe;
    // The pack's own groom (hair cards and brows built in tools/characters/
    // build_groom.py) when it has one; false: hair grown at run time from
    // hairLength (a new cut at the barber).
    bool groom = true;
    // With the pack's groom: another of its base grooms in place of its own
    // ("sweptback", "curls", "locs"... see CharacterPack::grooms), empty for its own;
    // and its beard cards ("beard"), empty for none (the face bake's stubble only).
    std::string hairGroom;
    std::string beardGroom;
};

std::array<redline::MeshData, redline::physics::BoneCount> buildCharacterMeshes(const redline::physics::HumanoidRig& rig,
                                                                                const CharacterLook& look);

} // namespace sandbox
