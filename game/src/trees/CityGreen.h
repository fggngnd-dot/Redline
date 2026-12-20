#pragma once
// The green of the towns and Shy Town: street trees, parkways, planters,
// yards, parks and empty lots.
//
//   Street trees  in grass parkways between sidewalk and kerb on the
//                 neighbourhood streets (Chicago's way: a tree every ~8-10 m,
//                 often one species down a whole block face), in cast-iron
//                 grates downtown, with raised concrete planters on the busy
//                 shopping streets.
//   Yards         a tree in the front yard, a shade tree out back, a row of
//                 arborvitae along a lot line; foundation shrubs, hydrangeas,
//                 perennials and annual beds along the house; hedges on the lot
//                 lines. The island towns plant their own salt-tolerant mix.
//   Walls         Boston ivy up old brick, scarlet in October.
//   Cracks        weeds in the sidewalk joints, along the kerb and at the foot
//                 of walls: thick in the rail-side industry, rare downtown.
//   Parks         shade trees, a few evergreens and flowering trees, shrub and
//                 flower beds round the crossing.
//   Vacant lots   (BlockPlan::vacant) gone over to goldenrod, reed, sumac and
//                 tree of heaven, an old slab cracking under them.
//
// Everything comes from the block's seed: the chunks (tree pits, planters,
// parkway grass, the empty lots' ground and the trunks' collision), the tree
// field and the undergrowth field all work it out alike.

#include "World.h"
#include "trees/TreeSpots.h"
#include "trees/Undergrowth.h"

#include <vector>

#include <glm/vec2.hpp>

namespace sandbox::trees {

// A street tree's place in the sidewalk.
struct StreetPit {
    glm::vec2 at{0.0f};
    int edge = 0;        // the block side it's on (0 -Z, 1 +Z, 2 -X, 3 +X)
    bool grate = false;  // a cast-iron grate in the paving (else a parkway or an open soil pit)
    bool planted = true; // false: the pit is there but the tree is gone
    int index = 0;       // stable id (TreeSpot::index)
};
// A raised concrete planter on a busy sidewalk (solid: part of the chunk).
struct Planter {
    glm::vec2 lo{0.0f}, hi{0.0f};
};
constexpr float kPlanterHeight = 0.55f;

struct BlockGreen {
    std::vector<StreetPit> pits;
    std::vector<Planter> planters;
    std::vector<glm::vec4> parkways; // grass strips: x0, z0, x1, z1
};
// The street-side planting of a city block (Urban and Park blocks).
void blockGreen(const World& world, const BlockPlan& block, BlockGreen& out);

// The trees of a city block (Urban, Park and Shore): street trees, yard
// trees, park trees, the volunteers in empty lots. Part of wildTreeSpots.
void cityTreeSpots(const World& world, const BlockPlan& block, std::vector<TreeSpot>& out);
// Everything smaller (part of undergrowthSpots).
void cityPlantSpots(const World& world, const BlockPlan& block, const std::vector<TreeSpot>& trees, std::vector<PlantSpot>& out);

} // namespace sandbox::trees
