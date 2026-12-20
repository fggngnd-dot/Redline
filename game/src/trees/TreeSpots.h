#pragma once
// Where the wild trees of the countryside stand.
//
// The woods are not stored anywhere: each block's trees come from its seed,
// the same every time, so they can be worked out again whenever the camera
// comes near (TreeField), when a chunk's collision is built (trunks), or in a
// test. A spot says where a tree stands, which kind of tree it is, which of
// the library's prepared trees (variant) it uses, and how it is turned and
// scaled. TreeLibrary holds the trees themselves.

#include "World.h"
#include "trees/Species.h"

#include <cstdint>
#include <vector>

#include <glm/vec3.hpp>

namespace sandbox::trees {

// Each species has this many prepared trees; spots pick one by their seed.
constexpr int kVariants = 4;

struct TreeSpot {
    glm::vec3 base{0.0f};      // where the trunk meets the ground (world metres)
    Species species = Species::Spruce;
    uint8_t variant = 0;       // 0 .. kVariants - 1
    float scale = 1.0f;        // uniform, applied to the library's tree (built speciesLook().height tall)
    float yaw = 0.0f;          // radians about the vertical
    float height = 10.0f;      // metres, top of the crown above base
    float trunkRadius = 0.2f;  // metres at chest height (for collision)
    int index = 0;             // which of its block's trees (stable: see markFelled)
};

// The trees of one countryside block, close-up density (the far chunk layer
// keeps its own, thinner set of distant shapes). Same result every call.
// Rural blocks only (other kinds get an empty list). The species come from
// chooseSpecies (where the tree stands); conifers stand where conifers
// always stood.
void wildTreeSpots(const World& world, const BlockPlan& block, std::vector<TreeSpot>& out);
// The coast's own trees in a block (part of wildTreeSpots; `lo` is the low
// corner of the ground it covers, wildGroundMin): mangroves, buttonwood,
// pitch pine and salt-pruned cedar (trees/Coast.h).
void coastTrees(const World& world, const BlockPlan& block, glm::vec2 lo, std::vector<TreeSpot>& out);

// The wild ground a countryside block looks after: the block itself, plus the
// lane on its low-X and low-Z sides wherever no road runs there and the
// neighbour is countryside too, so the woods don't
// show a grid of empty strips from the air. Returns the low corner; the high
// corner is the block's own.
glm::vec2 wildGroundMin(const World& world, const BlockPlan& block);

// Trees brought down (a storm, a crash, an explosion): from then on
// wildTreeSpots leaves them out, so the chunk's collision (built again) and
// every other user of the woods forget them too. Thread-safe.
void markFelled(int bx, int bz, int index);
bool isFelled(int bx, int bz, int index);
size_t felledCount();
void clearFelled(); // a new world

} // namespace sandbox::trees
