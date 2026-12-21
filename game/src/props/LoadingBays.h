#pragma once
// What stands either side of a warehouse's loading bay (prop kit PK7): a
// stack of empty pallets, a wrapped load waiting for the truck, an IBC tote,
// a wire stillage of offcuts, the forklift's propane rack against the wall,
// a spill pallet with two drums, an empty cable drum, and the hand pallet
// jack parked by the door. Against the wall, the bay itself left clear; the
// same warehouse, the same things outside it.

#include "World.h"
#include "props/PropKit.h"

#include <vector>

namespace sandbox::props {

void loadingBayPropsForBlock(const World& world, int bx, int bz, std::vector<PlacedProp>& out);

} // namespace sandbox::props
