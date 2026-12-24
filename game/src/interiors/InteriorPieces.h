#pragma once
// I10a: the interiors read-only, for whatever breaks or burns them (the
// destruction thread's InteriorDamage and RoomFire, game/src/destruction).
//
//   * Every loose thing in the rooms round the player (catalogue furniture,
//     the fixture kit's fridges, tubs and lights, the clutter) as a piece: a
//     stable key, a world box, what it's made of and roughly what it weighs
//     (InteriorSystem::pieces()). InteriorSystem::markBroken(key) takes one
//     away (drawing and collider); setPieceTransform moves one. Both are saved.
//   * The walls of a plan as solid spans (door openings cut out), each with its
//     construction: plaster/drywall partitions, masonry shells and cores.
//   * The rooms as a graph: which rooms open into which, through which doors or
//     up which stairs, and whether the way is open air or a door leaf.
//
// The built-in fittings drawn with the rooms (kitchen counters, shop shelving,
// the mailbox bank) stay part of the static building and aren't pieces.

#include "interiors/Clutter.h"
#include "interiors/FixtureKit.h"
#include "interiors/Interiors.h"
#include "places/Furniture.h"

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace sandbox::interiors {

enum class PieceMaterial : uint8_t { Wood, Upholstery, Glass, Metal, Ceramic, Paper, Plastic, Stone, Plant };
const char* materialName(PieceMaterial m);

PieceMaterial furnitureMaterial(FurnitureId id);
float furnitureMass(FurnitureId id); // kg
PieceMaterial kitMaterial(Kit k);
float kitMass(Kit k);
PieceMaterial propMaterial(Prop p);
float propMass(Prop p);

struct InteriorPiece {
    enum class Source : uint8_t { Furniture, Fixture, Prop };
    uint64_t key = 0;
    Source source = Source::Prop;
    glm::mat3 basis{1.0f};   // its axes (x across, y up, z its front)
    glm::vec3 centre{0.0f};  // world, the middle of its box
    glm::vec3 half{0.1f};    // half extents along the basis axes
    std::string kind;        // "Steel office desk", "a mug", "fridge"
    PieceMaterial material = PieceMaterial::Wood;
    float mass = 1.0f;       // kg
    bool solid = false;      // stands in the way (has a collider)
};

enum class Construction : uint8_t {
    Drywall,  // partitions: stud and plaster (lath and plaster in the old flats); a kick holes it
    Masonry,  // the outside shell, party walls, the stair and lift cores: brick, block or concrete
};
const char* constructionName(Construction c);

// One solid span of wall: a box (world), on a floor, between two rooms (b = -1: the outside).
struct WallPiece {
    glm::mat3 basis{1.0f}; // x along the wall, y up, z through it
    glm::vec3 centre{0.0f};
    glm::vec3 half{0.0f};
    int floor = 0;
    int roomA = -1, roomB = -1;
    Construction construction = Construction::Drywall;
};
std::vector<WallPiece> planWalls(const PlacedPlan& placed);

// The ways out of each room: through a door (index into plan.doors) or a stair
// (door = -1; stair index into plan.stairs), up/down a lift shaft (door = -2).
struct RoomLink {
    int to = -1;          // -1: the outside
    int door = -1;
    int stair = -1;
    bool openAir = true;  // false: a door leaf (a flat's, the street door) that's shut unless someone's in it
};
std::vector<std::vector<RoomLink>> roomGraph(const FloorPlan& plan);

} // namespace sandbox::interiors
