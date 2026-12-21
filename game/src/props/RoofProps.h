#pragma once
// The rooftop kit's placement (prop kit PK2): what stands on each city roof,
// by what the building is. Offices, hotels and shops carry packaged AC units
// (bigger and more of them the bigger the roof) with their gas lines; flats
// carry rows of little condensers, plumbing vents, dishes and the odd old
// aerial; diners and bars an upblast kitchen fan; lofts and warehouses rows
// of skylights and whirlybirds. Every roof gets its hatch and vents. Kept
// clear of the stair housing, the water tower, the mast and rooftop neon.
// The same block always gets the same roofs.

#include "World.h"
#include "props/PropKit.h"

#include <vector>

namespace sandbox::props {

void roofPropsForBlock(const World& world, int bx, int bz, std::vector<PlacedProp>& out);

} // namespace sandbox::props
