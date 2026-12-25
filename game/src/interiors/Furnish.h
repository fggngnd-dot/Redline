#pragma once
// Furnishing the generated interiors (I2): what stands in every room and
// where, worked out from the plan alone (the same every time, from any
// thread), the way a person would lay a room out:
//
//   * the big piece first, against the wall that suits it (a bed's head on a
//     blind wall, a sofa facing the TV across the room, a kitchen's run of
//     cabinets along its longest free wall), then the pieces that go with it
//     (nightstands either side, a coffee table 45 cm off the sofa, chairs
//     round the table), then what fills the gaps (bookcases, plants, rugs);
//   * clearances from the furniture-layout research (Merrell et al. 2011 and
//     the usual planning guides): a door's swing and the 90 cm in front of
//     it stay clear, nothing tall stands in front of a window, the radiator
//     under it keeps its space, 45 cm between sofa and coffee table, 75 cm
//     behind a dining chair, a bed reachable from at least one side;
//   * and a walk test: every door can still reach every other door and the
//     front of every piece, on a 20 cm grid, or the piece doesn't go in.
//
// Pieces are either catalogue models (photo-scanned, places/Furniture.h),
// drawn as instances, or fitted fixtures built into the room's own geometry
// (kitchen runs, baths, wardrobes, shop shelving, racking, mailboxes...).

#include "interiors/FloorPlan.h"
#include "places/Furniture.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace sandbox::interiors {

// A bar's counter: 1.05 m high, its top 0.22 m out over a recessed front with a foot rail along it, so
// the people on its stools have their knees under the top (real bars: 1.05-1.10 m, a 0.2-0.3 m overhang).
constexpr float kBarTop = 1.05f, kBarOverhang = 0.22f;
// How far its stools stand out from the top's edge (their middles): a seated person's knees reach about
// 0.45 m forward of their hips, to the recessed front, and stool rings clear the foot rail.
constexpr float kBarStoolOut = 0.28f;

enum class Fixture : uint8_t {
    None,        // a catalogue model (Piece::model)
    KitchenRun,  // base cabinets, counter, sink, stove, fridge, wall cabinets along a wall
    Tub,         // a cast-iron tub with a shower curtain rail
    Toilet,
    Vanity,      // basin on a cabinet, a mirror over it
    Wardrobe,    // a closet's rail of clothes, a shelf of boxes over it
    Washer,      // washing machine and dryer side by side
    TvStand,     // a low cabinet with a flat screen on it
    Rug,         // a rug on the floor (no collision)
    Mailboxes,   // the brass mailbox bank by a building's street door
    ShopShelf,   // free-standing gondola shelving, stocked both sides
    WallShelf,   // shop shelving against a wall, stocked
    Counter,     // a shop or reception counter, a till on it
    PalletRack,  // warehouse racking, pallets on it
    Boiler,      // the building's boiler, pipes up into the ceiling
    Count
};
const char* fixtureName(Fixture f);

struct Piece {
    FurnitureId model = FurnitureId::Count; // the catalogue model (fixture == None)
    Fixture fixture = Fixture::None;
    int room = -1;
    int floor = 0;
    glm::vec2 at{0.0f};    // footprint centre (plan u, v)
    glm::vec2 size{0.0f};  // its own width (across its front) and depth (front to back)
    float height = 0.0f;
    int facing = 0;        // which way its front faces in the plan: 0 +v, 1 -v, 2 +u, 3 -u
    uint64_t seed = 0;     // its own look (colours, what's on the shelves)
    // The hand-built piece standing here instead of `model` (interiors/HandBuilt.h), or Count: none
    // installed. Everything that asks what the piece is goes by `model`; what is drawn, its size and
    // where it is solid, by shown().
    FurnitureId look = FurnitureId::Count;
    FurnitureId shown() const { return look != FurnitureId::Count ? look : model; }
    bool solid() const { return fixture != Fixture::Rug; }
    Rect rect() const;     // its footprint in the plan
    glm::vec2 front() const; // unit vector out of its front (plan)
};

// Everything in one room / the whole building (real floors only).
std::vector<Piece> furnishRoom(const FloorPlan& plan, int room, uint64_t seed);
std::vector<Piece> furnishPlan(const FloorPlan& plan, uint64_t seed);
// Everything as it would be if every unit were lived in (furnishPlan strips empty and
// burnt units of all but what's built in; the soot keeps the outlines of what stood there).
std::vector<Piece> furnishLived(const FloorPlan& plan, uint64_t seed);
// Built in: stays when the people go (kitchens, baths, counters, shelving).
bool builtIn(Fixture f);

// Every layout rule the pieces break, in words (empty: they pass): inside
// their room, not on top of each other, doors and their swing clear, nothing
// tall across a window, every door and every piece's front reachable.
std::vector<std::string> checkFurnishing(const FloorPlan& plan, const std::vector<Piece>& pieces);

// What a room keeps clear, for what's placed after the furniture (I4): its
// inside, the doors' swing zones, the strips in front of windows (tall: 0.7 m,
// the radiator's: 0.3 m) and the window openings along each wall (side 0 v0,
// 1 v1, 2 u0, 3 u1).
struct WallSpan {
    int side = 0;
    float t0 = 0.0f, t1 = 0.0f;
};
struct RoomRules {
    Rect in;
    std::vector<Rect> doorZones, tallZones, lowZones;
    std::vector<WallSpan> windows, doors;
};
RoomRules roomRules(const FloorPlan& plan, int room);
// The walk test for one room's pieces plus extra solid footprints.
bool walkableWith(const FloorPlan& plan, int room, const std::vector<Piece>& pieces, const std::vector<Rect>& extra);
bool pieceTucks(const Piece& p); // chairs and stools that go under tables

} // namespace sandbox::interiors
