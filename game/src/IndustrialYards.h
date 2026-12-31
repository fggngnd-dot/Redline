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

// The clear bay just inside a yard's gate (no clutter is put there): its middle on the ground plane, and the yaw
// of a car parked in it nose out through the gate (0 = +Z, as people's yaw). False for a yard with a rail spur
// (its gaps are the track's) or a side too short for a gate. gateSide: 0 -Z, 1 +Z, 2 -X, 3 +X, as Lot::facing.
bool yardGateBay(const Lot& lot, glm::vec2& centre, float& yaw, int& gateSide);

// One run of the yards' chain-link fence from a to b on the ground (2.1 m tall), with a gap
// (a gate opening) between gapFrom and gapTo metres along it; barbed wire on top if asked.
void chainLinkFence(redline::MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float gapFrom, float gapTo, bool barbed, uint64_t seed, bool far,
                    bool forCollision);

// Builds a yard on the lot. baseY: the top of the sidewalk. forCollision:
// only the solid parts, simply.
void industrialYard(redline::MeshBuilder& mb, const BlockPlan& block, const Lot& lot, float baseY, bool far, bool forCollision);

} // namespace sandbox
