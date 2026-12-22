#pragma once
// The skins of Springfield's houses, painted in code at startup (no photos):
// clapboard, painted trim, asbestos-cement siding shingles, asphalt roof tabs, the Ozarks'
// sandstone-slab "giraffe rock" with its raised joints, and rock-faced
// concrete block. Each has its own relief, so the courses catch the light
// without a triangle for every board.
//
// Sizes are the trade's own: clapboard 4 1/2 in. to the weather, asbestos
// shingles 24 in. wide showing 10 7/8 in., three-tab roofing 12 in. tabs
// showing 5 in., block 8 x 16 in. The slabs follow the state's Ozark rock
// masonry survey: thin buff, brown and pink sandstone, often more than
// 18 in. across, with raised joints tinted dark or painted white.

#include <redline/Textures.h>

namespace sandbox::springfield {

struct HouseSurfaces {
    int clapboard = -1, sidingShingle = -1, roofTabs = -1, paint = -1;
    int slabRockDark = -1, slabRockWhite = -1; // by the colour of the joints
    int rockBlock = -1;
    int terraCotta = -1; // the glazed fronts round the square
};

// Adds them to the library (after registerSurfaces, only for this town's game).
void registerHouseSurfaces(redline::TextureLibrary& library);
const HouseSurfaces& houseSurfaces();

} // namespace sandbox::springfield
