#pragma once
// Open yards between the warehouses of the industrial districts: cracked
// concrete and dirt behind a chain-link fence, weeds along the fence line,
// and the clutter of working ground: pallets, oil drums, tyre piles,
// concrete barriers, rubble, shipping containers, scrap. Some have a rail
// spur running through them, weeds between the sleepers, and an old
// boxcar parked at the buffer stop.

#include "World.h"

#include <redline/MeshBuilder.h>

namespace sandbox {

// Is this lot left as an open yard (instead of a building)?
bool isYardLot(const BlockPlan& block, const Lot& lot);

// Builds a yard on the lot. baseY: the top of the sidewalk. forCollision:
// only the solid parts, simply.
void industrialYard(redline::MeshBuilder& mb, const BlockPlan& block, const Lot& lot, float baseY, bool far, bool forCollision);

} // namespace sandbox
