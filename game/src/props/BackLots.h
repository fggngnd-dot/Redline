#pragma once
// What stands behind and beside the city's buildings (prop kit PK4): black
// garbage and blue recycling carts by the back doors of flats and houses,
// bags and tied cardboard behind the shops, tyres behind the garages and
// workshops, a roll-off where a building's being gutted, and now and then a
// sofa or mattress left out for bulk pickup or a shopping cart that wandered
// off. Only on walls nothing's built against. The same block, the same mess.

#include "World.h"
#include "props/PropKit.h"

#include <vector>

namespace sandbox::props {

void backLotPropsForBlock(const World& world, int bx, int bz, std::vector<PlacedProp>& out);

} // namespace sandbox::props
