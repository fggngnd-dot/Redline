#pragma once
// The yard of a farmstead (prop kit PK9): the stave silo by the barn, a row of
// corrugated grain bins, net-wrapped round bales lined up along the barn,
// square bales stacked by its door, a feeder ring and a stock tank for the
// cattle, the diesel tank up on its stand, and the propane tank by the house.
// Where WorldMeshes' farmsteadFor() puts a farm; the same farm, the same yard.

#include "World.h"
#include "props/PropKit.h"

#include <vector>

namespace sandbox::props {

void farmPropsForBlock(const World& world, int bx, int bz, std::vector<PlacedProp>& out);

} // namespace sandbox::props
