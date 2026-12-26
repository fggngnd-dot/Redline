#pragma once
// The island towns' own houses (island shape milestone 7). Each town has a
// look of its own, built board by board up close:
//
//   Deadbolt (Master Key): painted cottages raised on piers against storm
//     surge, lap siding in sea-washed pastels, a deep front porch with turned
//     posts and balusters, louvred shutters, standing-seam tin roofs, picket
//     fences. Kaskaw's winters rule out palms: the yards get the coast's own
//     plants (the trees thread's key species).
//   Kitty Squawk (Okay-Coke Island): beach houses up on tall pilings with
//     parking underneath, cedar-shake walls weathered grey or stained, decks
//     on both floors, outside stairs, hip roofs, a crow's-nest lookout on some.
//   Dam Fine (Eager Beaver Island): a fishing village of low grey-shingled
//     cottages with white trim and bright doors, and board-and-batten fish
//     shanties hung with buoys, traps stacked outside.

#include "World.h"

#include <redline/MeshBuilder.h>

namespace sandbox::coast {

// Draws the house standing on `lot` in an island town (block.coastTown !=
// None). The street side faces the block's nearest edge.
void coastHouse(redline::MeshBuilder& mb, const BlockPlan& block, const Lot& lot, float baseY, bool far);

// The main body of that same house (same random draws), for the parts of the
// game that need its shape without drawing it: destruction breaks the shell
// that was standing, and collision boxes it.
struct CoastShell {
    glm::vec2 lo{0.0f}, hi{0.0f}; // the walls' footprint
    float floorY = 0.0f;           // first floor level (raised off the ground on piers or pilings)
    float storey = 2.9f;
    int floors = 1;
    glm::vec3 wall{1.0f}, roof{1.0f};
    int wallTex = -1;
    bool wood = true; // timber-framed (all of them, today)
};
CoastShell coastShell(const BlockPlan& block, const Lot& lot, float baseY);

} // namespace sandbox::coast
