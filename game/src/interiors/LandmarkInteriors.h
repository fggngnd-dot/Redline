#pragma once
// I8: the landmarks' rooms dressed like the generated buildings' (the fixture
// kit's lights, the clutter kit's desk and table things, more furniture), on
// top of what the buildings thread built (buildings/WheeliesTower.cpp,
// MarinaPity.cpp: their walls, floors, lifts and the big pieces stay theirs).
//
// Wheelie's Tower: the lobby's security desk, the tenant floors (Brinkley &
// Vane's law offices on 40, Triple Witching's trading floor on 70), the Sky
// Room restaurant on 99, the Skydeck's gift shop; light fittings throughout.
// Marina Pity: the penthouse at the top, "The Husk".
//
// InteriorSystem adds these to the block that holds the landmark's first block
// (LandmarkPlacement::bx0/bz0), so they stream, draw, light and can be pocketed
// like any home's.

#include "interiors/Clutter.h"
#include "interiors/FixtureKit.h"
#include "places/PlaceDesign.h"

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::interiors {

struct LandmarkKit {
    Kit kit;
    glm::mat3 basis;
    glm::vec3 position;
};
struct LandmarkProp {
    Prop prop;
    glm::mat3 basis;
    glm::vec3 position;
    uint64_t key = 0;
    int value = 0;
    int count = 1;
};
struct LandmarkDressing {
    std::vector<Fitting> furniture;
    std::vector<LandmarkKit> kit;
    std::vector<LandmarkProp> props;
};

// What the landmarks whose first block is (bx, bz) add (empty for most blocks).
// Safe from any thread; the same every time.
LandmarkDressing landmarkDressing(const World& world, int bx, int bz);

} // namespace sandbox::interiors
