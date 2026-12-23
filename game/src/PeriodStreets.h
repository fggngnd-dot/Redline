#pragma once
// Shy Town's streetcars in a past year (WorldSettings::year, 0 = today): the
// rails along the car lines, and from the 1890s the trolley wire over them on
// span wires from steel poles at the kerbs. Horse cars ran on rails from 1859,
// electric cars from the 1890s; the last streetcar ran in 1958.
// (Chicago Transit Authority history; Chicago Surface Lines, 1914-1947.)

#include "World.h"

#include <redline/MeshBuilder.h>

namespace sandbox {

constexpr int kFirstStreetcarRails = 1859; // horse cars
constexpr int kFirstTrolleyWire = 1893;    // electric cars take over the lines
constexpr int kLastStreetcar = 1958;

bool streetcarRailsIn(int year);
bool trolleyWireIn(int year);
// The river's banks are timber dock faces (piles and planking, no railing) before the
// stone and concrete walls of the 1880s on.
bool timberDocksIn(int year);

// Does the street on this grid line (along X: the line is the block row bz; along Z:
// the block column bx) carry a streetcar line in the world's year? Only Shy Town.
bool streetcarLine(const World& world, bool alongX, int line);

// The tracks (two, one each way) down a street's middle from a0 to a1 along it,
// centred `centre` across, the road at height y. Wire: the trolley wires and their
// span wires and kerbside poles too (none in a crossing: pass poles = false).
void streetcarStreet(redline::MeshBuilder& mb, const World& world, bool alongX, float centre, float a0, float a1, float y,
                     bool poles, uint64_t seed);

// The street of the horse years (before motor cars), our own designs after period
// photographs: a turned wooden hitching post with its iron ring, and a farm or
// delivery wagon left at the kerb with its shafts down (the horse unhitched).
// base: on the ground; `along`: the way the wagon faces (unit, level).
void hitchingPost(redline::MeshBuilder& mb, const glm::vec3& base);
void parkedWagon(redline::MeshBuilder& mb, const glm::vec3& base, const glm::vec3& along, uint64_t seed);
// Goods out on the sidewalk by a shop's wall in a past year: barrels, crates, sacks, a stack of baskets,
// in the 1920s now and then a newsstand with its papers. base: on the walk; along: the wall's way (unit).
void sidewalkGoods(redline::MeshBuilder& mb, const glm::vec3& base, const glm::vec3& along, uint64_t seed, int year);

} // namespace sandbox
