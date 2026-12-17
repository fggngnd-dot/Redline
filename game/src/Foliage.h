#pragma once
// Trees built for real: a bark-textured trunk that forks into limbs and
// branches, with the leaves on "cards": small quads carrying a picture of a
// cluster of leaves (or a spray of pine needles), cut out along the leaves'
// outlines so light and shadow come through the gaps. Hundreds of cards
// overlap into a full, ragged crown.
//
// The leaf pictures are drawn by the game itself when it starts (no files
// to download), in a 2 x 2 atlas: two kinds of broad leaves, pine needles,
// and small dense leaves for bushes.

#include <cstdint>
#include <glm/vec3.hpp>
#include <redline/MeshBuilder.h>
#include <redline/Textures.h>

namespace sandbox {

// Draws the leaf atlas (colour, normal and outline maps). registerSurfaces
// adds it to the texture library as Surfaces::leaves.
redline::TextureLayerDesc leafAtlas();

// A broad-leaved tree (street tree, park tree) standing at `base`.
// size: 1 = a typical 8-10 m street tree. sparse: fewer cards (rural woods).
// far: a light version for distant chunks.
void broadleafTree(redline::MeshBuilder& mb, glm::vec3 base, uint64_t seed, float size, bool far, bool sparse = false);

// A pine / spruce `height` metres tall.
void coniferTree(redline::MeshBuilder& mb, glm::vec3 base, float height, uint64_t seed, bool far);

// A round bush about `radius` metres across.
void bush(redline::MeshBuilder& mb, glm::vec3 base, float radius, uint64_t seed);

} // namespace sandbox
