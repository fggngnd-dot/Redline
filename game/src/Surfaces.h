#pragma once
// The game's surface textures: which photo-scanned texture set paints
// roads, sidewalks, each kind of brick and stone, floors, clothes...
// Registered once at startup (before the world starts streaming), then read
// from any thread while chunks are built.

#include <redline/Textures.h>

namespace sandbox {

// The grass photo is leafy and autumn-brown: multiply by this for a green lawn.
inline constexpr float kLawnTint[3] = {0.55f, 0.95f, 0.42f};

struct Surfaces {
    int asphalt = -1, sidewalk = -1, concrete = -1;
    int brickRed = -1, brickDark = -1, brickFactory = -1, brickYellow = -1;
    int limestone = -1, plaster = -1, concreteWall = -1;
    int roofGravel = -1, grass = -1;
    int floorTiles = -1, linoleum = -1, ceiling = -1, wood = -1, marble = -1;
    int shutter = -1, metal = -1;
    int denim = -1, cotton = -1, leather = -1;
    int sand = -1, rock = -1;
    int soil = -1; // ploughed fields (trees/Fields.h)
    int riverbank = -1; // stony mud of the rivers' natural banks and bars (Poly Haven brown_mud_rocks_01; trees T12)
    int mud = -1;  // wet mud after rain off the fields (Poly Haven brown_mud_03; trees T12)
    int bark = -1, pineBark = -1, leaves = -1; // trees (leaves: the atlas drawn in Foliage.cpp)
    int meadowCards = -1; // prairie grasses and sedge (the atlas drawn in trees/Meadows.cpp)
    int cropCards = -1;  // wheat and alfalfa (the atlas drawn in trees/Crops.cpp)
    int grassCards = -1; // wild grass and wildflowers (the atlas drawn in Grass.cpp)
    int decals = -1;     // street decals (the atlas drawn in Decals.cpp)
    int mudTracks = -1;  // prints and ruts in mud (trees T13, GroundTrackStep.cpp)
    int sandTracks = -1; // prints and ruts in sand
    int snowTracks = -1; // tyre tracks and footprints in the snow (weather/SnowTracks.cpp)
    int blastMarks = -1; // soot, spalling, fragment pocks, cracks (destruction/BlastMarks.cpp)
    int grime = -1;      // weathering masks baked in Blender (tools/blender/bake_grime.py), read by the lit shaders
};

// Adds every surface texture set to the library (call once, at startup).
void registerSurfaces(redline::TextureLibrary& library);
const Surfaces& surfaces();

} // namespace sandbox
