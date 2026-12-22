#pragma once
// A showroom wall of every make's badges (--badge-wall, dev menu WORLD > "Badge wall here"): one
// row per make with its badge for each era it was on sale, its wheel cap and a model's lettering,
// on a dark board. Shows the badges (vehicles/Badges.h) in the game's own light.

#include <redline/Mesh.h>

namespace sandbox {

// The wall in its own frame: centred on x, its foot at y = 0, the badges facing +z.
// Empty if no badge packs are on disk.
redline::MeshData buildBadgeWall();

} // namespace sandbox
