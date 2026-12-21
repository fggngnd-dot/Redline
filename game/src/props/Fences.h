#pragma once
// Yard fences round the city's houses (prop kit PK5). Chain-link on the
// plainer blocks, tall cedar privacy fences further up the scale, a low
// wrought-iron fence along the front on the well-off streets, and a gate in
// the run from the house to the side fence. Built into the chunk meshes
// (long runs, a few hundred of them a chunk, would swamp the instanced
// props): posts and rails as geometry, the chain-link as a cut-out sheet
// (Material::Wire) over the procedural wire texture below.

#include "World.h"

#include <redline/MeshBuilder.h>
#include <redline/Textures.h>

#include <glm/vec2.hpp>
#include <vector>

namespace sandbox::props {

enum class FenceKind : uint8_t { ChainLink, Wood, Iron };

struct FenceRun {
    glm::vec2 a{0.0f}, b{0.0f}; // along the ground (world X/Z)
    FenceKind kind = FenceKind::ChainLink;
    float height = 1.2f;
    bool gate = false;          // a gate fills this run (short runs only)
};

// The fences of one block, in the order they're built (the same every time).
void yardFenceRuns(const World& world, int bx, int bz, std::vector<FenceRun>& out);

// Adds them to a chunk mesh (forCollision: a thin box per run, nothing else).
void yardFences(redline::MeshBuilder& mb, const World& world, int bx, int bz, bool forCollision);

// The chain-link sheet: 0.4 m of 50 mm diamond mesh, galvanised; ARM red is the wire.
redline::TextureLayerDesc chainLinkSheet();

} // namespace sandbox::props
