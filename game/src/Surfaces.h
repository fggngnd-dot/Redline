#pragma once
// The game's surface textures: which photo-scanned texture set paints
// roads, sidewalks, each kind of brick and stone, floors, clothes...
// Registered once at startup (before the world starts streaming), then read
// from any thread while chunks are built.

#include <redline/Textures.h>

namespace sandbox {

struct Surfaces {
    int asphalt = -1, sidewalk = -1, concrete = -1;
    int brickRed = -1, brickDark = -1, brickFactory = -1, brickYellow = -1;
    int limestone = -1, plaster = -1, concreteWall = -1;
    int roofGravel = -1, grass = -1;
    int floorTiles = -1, linoleum = -1, ceiling = -1, wood = -1, marble = -1;
    int shutter = -1, metal = -1;
    int denim = -1, cotton = -1, leather = -1;
};

// Adds every surface texture set to the library (call once, at startup).
void registerSurfaces(redline::TextureLibrary& library);
const Surfaces& surfaces();

} // namespace sandbox
