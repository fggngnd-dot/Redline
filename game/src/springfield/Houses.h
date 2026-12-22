#pragma once
// Springfield's houses, street by street the kinds the town really built
// (Mid-Town historic district nomination and Ozark rock masonry survey,
// Missouri State Parks; sources in docs/springfield/SOURCES.md):
//
//   TPlan       1880s-1915: frame, a gabled front bay beside a porch on turned
//               posts with brackets, tall narrow sashes, stone foundation
//   Foursquare  1900-1925: two square storeys under a hipped roof with a
//               dormer, a full-width porch on round columns
//   Bungalow    1915-1930s: low gables on knee braces, a deep porch on tapered
//               posts over brick piers, windows in pairs, three panes over one
//   SlabRock    1935-1962: a small cottage faced in sandstone slabs ("giraffe
//               rock") with raised joints and brick at the corners
//   Minimal     1936-1950: the plain FHA cottage, siding shingles, shutters
//   Ranch       1950-1977: long, low and brick, a picture window, iron porch
//               posts, a garage in the front
//   Suburban    1978 on: brick front, steep gables, a double garage
//
// Its kind and size are settled in World::townLots; everything else comes
// from the lot's own seed, so a house is the same house in every year.

#include "../World.h"
#include "../WorldMeshes.h"

#include <redline/MeshBuilder.h>

namespace sandbox::springfield {

struct Plot {
    Home kind = Home::None;
    int built = 0;
    float width = 10.0f, depth = 11.0f; // walls
    bool garageInside = false;          // in the front of the house (no drive down the side)
    float garageWidth = 2.75f;          // its door: 9 ft, or 16 for two cars
    bool garageBehind = false;          // its own building at the end of the drive
};

// What was built on a lot `frontage` wide, this many blocks from the square (as it stands in `year`; 0 = today).
Plot plotFor(uint64_t seed, float blocksFromSquare, float frontage, int year);

// Everything about how a house looks, from its lot.
struct HouseLook {
    HouseShape shape;
    int floors = 1;
    float footing = 0.45f; // the floor above the ground
    float door = 0.5f;     // the front door's middle, along the front wall from its left end (seen from the street), 0..1
    bool hip = false;
    int wallTex = -1, gableTex = -1, roofTex = -1, footTex = -1;
    glm::vec3 wall{1.0f}, gable{1.0f}, roof{0.5f}, foot{0.7f}, trim{0.95f}, doorColour{0.3f}, accent{0.2f};
    bool masonryWall = false; // brick or stone, for what's left when it comes down
};
HouseLook houseLook(const Lot& lot);
// Its chimney's footprint (x0, z0, x1, z1).
glm::vec4 chimneyOf(const Lot& lot, const HouseLook& look);

// Draws it, its porch and what stands round it. level: 0 close up, 1 a few blocks off, 2 far away.
// `solid`: for the walls you bump into (no small trim).
void drawHouse(redline::MeshBuilder& mb, const Lot& lot, float baseY, int level, bool solid);

// A detached garage at the end of a drive (footprint, facing as Lot::facing).
void drawGarage(redline::MeshBuilder& mb, const Shed& shed, float baseY, int level, bool solid);

} // namespace sandbox::springfield
