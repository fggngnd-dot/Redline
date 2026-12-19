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

#include <cstdint>
#include <vector>

#include <glm/vec3.hpp>

namespace sandbox::trees {

enum class TreeKind : uint8_t {
    Conifer,   // pine / spruce: the hills, the mountains, and a quarter of the lowland woods
    Broadleaf, // a broad-leaved woodland tree (oak, maple...)
    Count
};
constexpr int kTreeKinds = int(TreeKind::Count);

// Each kind has this many prepared trees; spots pick one by their seed.
constexpr int kVariants = 6;
// The library's conifers are built this tall; a spot scales its copy to its own height.
constexpr float kConiferBuildHeight = 14.0f;

struct TreeSpot {
    glm::vec3 base{0.0f};      // where the trunk meets the ground (world metres)
    TreeKind kind = TreeKind::Conifer;
    uint8_t variant = 0;       // 0 .. kVariants - 1
    float scale = 1.0f;        // uniform, applied to the library's tree
    float yaw = 0.0f;          // radians about the vertical
    float height = 10.0f;      // metres, top of the crown above base
    float trunkRadius = 0.2f;  // metres at chest height (for collision)
};

// The trees of one countryside block, close-up density (the far chunk layer
// keeps its own, thinner set of distant shapes). Same result every call.
// Rural blocks only (other kinds get an empty list).
void wildTreeSpots(const World& world, const BlockPlan& block, std::vector<TreeSpot>& out);

} // namespace sandbox::trees
