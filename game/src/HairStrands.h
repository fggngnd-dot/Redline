// Strand hair (hair/skin plan HF6): real hairs, thousands of them, grown at
// load time through a character's groom (an imported hair shell or hair
// cards, whose v runs root to tip) instead of a few textured sheets.
//
// How (after the guide-and-child scheme of film and game groom tools, e.g.
// Unreal's Groom and Houdini's hair: few traced guides, many interpolated
// children with clumping and frizz):
//   - guides: seeds spread evenly over the groom's root band, each traced
//     along the groom's own root-to-tip direction over its surface, starting
//     at the scalp skin under it;
//   - children: each guide carries a bundle of strands offset around it and
//     into the hair's depth, pulled back together toward the tips (clumps),
//     with a little frizz and each its own length (no cut-off sheet edge);
//   - inner strands darker (light gets less far into the hair).
// Each strand is a ribbon of Material::Strands with layer kStrandLayer: the
// vertex shaders turn it to face the camera at the hair's real width (never
// under ~1 pixel), normal = the strand's direction, uv = (side x width, root..tip).
#pragma once

#include "HumanDetail.h"

#include <redline/Mesh.h>

#include <cstdint>

namespace sandbox {

// The texture layer value that marks a strand ribbon (the shaders' sentinel).
constexpr float kStrandLayer = -2.0f;
constexpr float kCroppedLayer = -2.5f; // short hair that lies on the head: less of the sky's and the sun's white sheen

struct StrandOptions {
    int strands = 24000;      // hairs in all
    int perGuide = 24;        // children per traced guide
    int points = 14;          // points along each strand
    float clump = 0.6f;       // how much a bundle pulls together at the tips
    float depth = 0.007f;     // m: how far into the hair the strands spread
    float frizz = 0.0006f;    // m: stray waviness at the tips
    float width = 1.0f;       // x the drawn strand's width (0.22 mm at the root; lashes are finer)
    float maxLength = 1.0f;   // m: no guide traces further (lashes, brows)
    glm::vec3 colour{0.1f};   // sRGB
    uint32_t seed = 1;
};

struct StrandStats {
    int guides = 0, strands = 0;
    float meanLength = 0.0f; // m
};

// `hair`: the groom in metres (uv.y 0 root .. 1 tip), `scalp`: the skin under it.
redline::MeshData growStrands(const redline::MeshData& hair, const Scalp& scalp, const StrandOptions& options,
                              StrandStats* stats = nullptr);

} // namespace sandbox
