#pragma once
// A haircut at run time (looks LB2): shortens the player's groom region by
// region (the six of body/Style.h) and shows the scalp through clippered hair,
// by moving the body's own hair-card vertices in its bind pose. Nothing is
// rebuilt, so a trim in the barber's chair is instant.
//
// Each card is cut to its built length times (the region's length now / the
// length the groom was built with), blended across region borders so a fade
// blends. Past the cut, a card's vertices gather at the cut point (the card's
// count never changes). Under about 7 mm a card is gone and the scalp shows,
// shaded by how much stubble is on it.

#include "HumanBody.h"

#include <cmath>

namespace sandbox {

// Hair colour from a bottle: the dye over the ends, his own colour grown in at the roots.
struct GroomColour {
    glm::vec3 natural{0.13f, 0.09f, 0.06f}; // linear, as CharacterLook::hair (what the groom was built with)
    glm::vec3 dye{0.13f, 0.09f, 0.06f};      // the dye's colour; the same as natural for none
    float grown = 0.0f;                      // metres of his own colour at the roots
    bool operator==(const GroomColour& o) const { return natural == o.natural && dye == o.dye && std::abs(grown - o.grown) < 5e-4f; }
};

// A beard's lengths, metres per body/Style.h BeardRegion (chops, chin, mustache, neck).
using BeardLengths = std::array<float, 4>;

struct GroomCutState {
    GroomRegions applied{}; // the lengths last cut to (metres)
    BeardLengths beard{};
    GroomColour colour;
    bool any = false;
};

// Cuts `body` (built with loadHumanBody(..., &gc)) to `now` (metres per region).
// `built`: the lengths the groom was built with (metres per region).
// Returns true when anything changed (re-upload the mesh).
// `beard`: the beard now (metres per region), for the beard cards (gc.beardBuilt is what they were built as).
bool cutGroom(redline::SkinnedMeshData& body, const GroomCut& gc, const GroomRegions& built, const GroomRegions& now,
              GroomCutState& state, const GroomColour& colour = {}, const BeardLengths& beard = {});

// How much of the scalp's hair colour shows at this length (metres): 0 shaved
// bare, about half for a 1 mm buzz, all of it from about 6 mm.
float scalpCover(float metres);

} // namespace sandbox
