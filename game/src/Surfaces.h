#pragma once
// The game's surface textures: which photo-scanned texture set paints
// roads, sidewalks, each kind of brick and stone, floors, clothes...
// Registered once at startup (before the world starts streaming), then read
// from any thread while chunks are built.

#include <redline/Textures.h>
#include <glm/vec3.hpp>

namespace sandbox {

// The grass photo is leafy and autumn-brown: multiply by this for a green lawn.
inline constexpr float kLawnTint[3] = {0.3f, 0.5f, 0.38f};

struct Surfaces {
    int asphalt = -1, sidewalk = -1, concrete = -1;
    int brickRed = -1, brickDark = -1, brickFactory = -1, brickYellow = -1;
    int limestone = -1, plaster = -1, concreteWall = -1;
    int ashlar = -1; // squared, coursed stone blocks with joints: a past year's stone fronts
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
    int setts = -1; // granite blocks round the streetcar rails (PeriodStreets.h)
    int clapboard = -1, planks = -1, dirtRoad = -1; // Shy Town in 1871: wooden walls, plank sidewalks, dirt streets
    int blossoms = -1; // spring S9: flowering street trees (Foliage.cpp)
    int interiorWear = -1; // marks of use, damp and fire inside the generated buildings (interiors/Wear.cpp)
    int snowTracks = -1; // tyre tracks and footprints in the snow (weather/SnowTracks.cpp)
    int blastMarks = -1; // soot, spalling, fragment pocks, cracks (destruction/BlastMarks.cpp)
    int grime = -1;      // weathering masks baked in Blender (tools/blender/bake_grime.py), read by the lit shaders
    // Sentinel Tower's Skydeck museum: frames the game drew of Shy Town, printed on its walls,
    // its panorama and its letters (tools/sentinel/make_museum_prints.py). UVs 0..1 over the sheet.
    int polished = -1; // polished grey concrete, soft clouds and a low sheen (made in code, Surfaces.cpp)
    int travertine = -1, marbleWhite = -1, graniteBlack = -1; // made in code (Surfaces.cpp): polished stones
    int oak = -1; // pale white oak planks (wood_floor, shared with the places' floors): the Sentinel's timber
    int sentinelPrints = -1, sentinelPanorama = -1, sentinelLetters = -1, sentinelSky = -1, sentinelDown = -1, sentinelLounge = -1;
    // Car trim (the one-off cars' cabins): scanned leather, suede, carpet and cloth. A pack marks a cabin vertex
    // with a trim code in uv.x (CarTrim below, uv.y -1 = inside); the loader gives it the layer, and the lit
    // shaders lay the scan on in the car's own frame (no UVs needed) with the vertex colour as its tone.
    int carTrim[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
};

// Trim codes in a car pack's uv.x (tools/cars/oneoffs/trim.py): 0 = none. HardPlastic has no scan (the shaders
// draw its fine moulded grain themselves).
enum class CarTrim : int { None = 0, Leather = 1, WornLeather = 2, Suede = 3, Carpet = 4, Vinyl = 5, Cloth = 6, HardPlastic = 7 };

// Adds every surface texture set to the library (call once, at startup).
void registerSurfaces(redline::TextureLibrary& library);
const Surfaces& surfaces();
// What the streets and sidewalks of a year were made of (0 = today): before 1880 dirt
// streets and plank sidewalks, as in Shy Town's real model; asphalt and concrete after.
// Dirt streets and plank sidewalks (before 1880)?
bool unpavedIn(int year);
int roadSurface(int year);
// How dark a dirt street is drawn (times the mud photo): wet, trodden and full of dung, never sandy
// (Lake Street in the late 1860s).
inline constexpr glm::vec3 kMudStreetTone{0.21f, 0.17f, 0.135f};
int sidewalkSurface(int year);

} // namespace sandbox
