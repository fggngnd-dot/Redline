#pragma once
// Wall lights on the city's buildings (prop kit PK3): goosenecks over shop
// fronts, coach lanterns beside the doors of flats and houses, LED wall packs
// down the back and side walls, caged bulkheads and jelly jars over back
// doors, twin floods over warehouse loading doors. Each is a real light at
// night (props/PropKit kitPropGlow). Kept off walls that touch a neighbour
// and clear of the neon signs. The same block always gets the same lights.

#include "World.h"
#include "props/PropKit.h"

#include <vector>

namespace sandbox::props {

void wallLightsForBlock(const World& world, int bx, int bz, std::vector<PlacedProp>& out);

} // namespace sandbox::props
