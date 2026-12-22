#pragma once
// The public square (Park Central), where Boonville, South, St. Louis and
// College meet, and the buildings round it as the years found them. Sources in
// docs/springfield/SOURCES.md.
//
// The square is 80 by 70 m and takes a corner out of each of the four blocks
// that meet there. What those corners hold is a car park from the 1920s to the
// 1960s and Lawrence Halprin's plaza since 1970. Addresses run clockwise:
//
//   north  Landers Building, Nathan's, State Savings, Queen City Bank, the Electric
//   east   Reps (north of St. Louis), then the Holland Building, three narrow
//          shops and Levi-Wolfe
//   west   Woolworth's and the shirt shop (south of College), then Heer's, with
//          the Baker Block and the store's own 1951 addition behind it
//
// Local names are the real ones, long closed; the national chains are parodies,
// as every brand in the game is.

#include "../World.h"
#include "../buildings/Catalog.h"

#include <redline/MeshBuilder.h>

namespace sandbox::springfield {

constexpr float kSquareHalfX = 40.0f, kSquareHalfZ = 35.0f; // to the building fronts

// One of the square's buildings, as it looks in the lot's year.
struct FrontLook {
    int floors = 2;
    buildings::Facade facade = buildings::Facade::RedBrick;
    glm::vec3 tint{1.0f}, trim{0.9f, 0.86f, 0.78f}, frame{0.9f}, band{0.1f};
    float bay = 3.0f, windowW = 1.5f, windowH = 2.0f;
    bool cornice = true, blind = false; // blind: no windows over the ground floor
    const char* sign = nullptr;         // over its shop windows (nullptr: whoever rents it now)
    bool glazed = false, stucco = false; // terra cotta or painted stucco instead of the facade's own surface
};
FrontLook frontLook(const Lot& lot);

// Whether a block has a corner of the square in it, and that corner's lots, car park or plaza.
bool onSquare(int bx, int bz);
// What people call it ("Heer's"), and the short name it goes by in saves ("heers"). "" for Front::None.
const char* frontTitle(Front f);
const char* frontId(Front f);
// `changed`: what was knocked down in an earlier year is a car park from then on; its lot stays in the list, empty
// (Lot::utility), so the others keep their numbers (a saved ruin names its building by number).
void squareLots(BlockPlan& b, float roadHalf, int year, const Changes& changed = {});

// What a building has besides walls and windows: Heer's tower, the Electric's front, neon, awnings. roofY: the roof's height.
void drawFront(redline::MeshBuilder& mb, const Lot& lot, float baseY, float roofY, bool far, bool solid);
// The boot shop's hanging sign (Front::WalkOver): the middle of it, where its wires come out of the wall, its switch by
// the door, the way the shop faces, and along its front. And its neon, lit or dead glass, which isn't part of drawFront.
struct BootSignSpot {
    glm::vec3 middle{0.0f}, wires{0.0f}, lever{0.0f}, out{0.0f}, along{0.0f};
};
BootSignSpot bootSignSpot(const Lot& lot, float baseY);
void bootNeon(redline::MeshBuilder& mb, const Lot& lot, float baseY, bool lit);
// The lot where one of them was knocked down (an empty Lot::utility): the attendant's booth and a sign on a pole.
void drawParkingBooth(redline::MeshBuilder& mb, const Lot& lot, float baseY);
// The plaza of 1970 (the car park is drawn like any other).
void drawPlaza(redline::MeshBuilder& mb, const BlockPlan& b, float baseY, bool far);

} // namespace sandbox::springfield
