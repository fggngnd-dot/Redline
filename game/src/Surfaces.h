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
    int bark = -1, pineBark = -1, leaves = -1; // trees (leaves: the atlas drawn in Foliage.cpp)
    int blossoms = -1; // spring S9: flowering street trees (Foliage.cpp)
    int grassCards = -1; // wild grass and wildflowers (the atlas drawn in Grass.cpp)
    int decals = -1;     // street decals (the atlas drawn in Decals.cpp)
    int snowTracks = -1; // tyre tracks and footprints in the snow (weather/SnowTracks.cpp)
    int blastMarks = -1; // soot, spalling, fragment pocks, cracks (destruction/BlastMarks.cpp)
    int grime = -1;      // weathering masks baked in Blender (tools/blender/bake_grime.py), read by the lit shaders
    // Sentinel Tower's Skydeck museum: frames the game drew of Shy Town, printed on its walls,
    // its panorama and its letters (tools/sentinel/make_museum_prints.py). UVs 0..1 over the sheet.
    int polished = -1; // polished grey concrete, soft clouds and a low sheen (made in code, Surfaces.cpp)
    int oak = -1; // pale white oak planks (wood_floor, shared with the places' floors): the Sentinel's timber
    int sentinelPrints = -1, sentinelPanorama = -1, sentinelLetters = -1, sentinelSky = -1, sentinelDown = -1;
    int speakeasy = -1; // the speakeasy's mirrors and paintings (one sheet)
};

// Adds every surface texture set to the library (call once, at startup).
void registerSurfaces(redline::TextureLibrary& library);
const Surfaces& surfaces();

} // namespace sandbox
