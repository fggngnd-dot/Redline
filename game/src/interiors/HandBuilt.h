#pragma once
// Which hand-built piece (vvslov's Blender seating and bedroom sets, furniture/FurnitureStock.h)
// stands in a generated room in place of a built-in one: by the room, the building, its trade,
// the household and how well the place is kept. The layout code still thinks in built-in kinds
// (a Bed, a Sofa, a BarStool) and asks here for each one it puts down. With no hand-built
// pieces installed (a build without the private furniture packs) nothing changes: every room
// keeps the built-in pieces it always had.

#include "buildings/Catalog.h"
#include "interiors/Business.h"
#include "interiors/FloorPlan.h"
#include "places/Furniture.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <vector>

namespace sandbox::interiors {

// Where a piece is going.
struct RoomContext {
    RoomKind room = RoomKind::Living;
    buildings::Use use = buildings::Use::TwoFlat;
    Upkeep upkeep = Upkeep::Kept;
    bool shop = false;       // a shop floor: `trade` says which
    Business trade = Business::CornerStore;
    bool kids = false;       // a child's bedroom
    bool squat = false;      // someone sleeping rough in a derelict building
};

// The hand-built piece (a stock FurnitureId, one colour of it) to put down instead of `builtIn`,
// the same for the same seed; FurnitureId::Count to keep the built-in one. A piece much bigger than
// the built-in one is passed over, so rooms that fit today still fit.
FurnitureId handBuiltFor(FurnitureId builtIn, const RoomContext& where, uint64_t seed);

// The height things can stand on a piece's top (a nightstand's, a desk's): the hand-built piece's
// flat top if it has one, 0 if it has none (a curved chest, a shelf-less vanity); a built-in
// piece's own height.
float topOf(FurnitureId model, FurnitureId look);

// A hand-built piece's own seats, from its parts file: where each is across the piece (right of its
// front, metres), forward (towards its front) and up (the seat's surface), from the middle of its
// footprint, and the way someone sitting faces (radians; 0 = the piece's front). Empty: not one.
struct HandBuiltSeat {
    float across = 0.0f, forward = 0.0f, height = 0.45f, yaw = 0.0f;
};
std::vector<HandBuiltSeat> handBuiltSeats(FurnitureId look);
// The height someone lies at on a hand-built bed (its mattress top); 0: not known.
float handBuiltLie(FurnitureId look);
// Has it doors or drawers someone at home goes to (a wardrobe, a dresser, a cabinet; not a lamp or a cushion)?
bool handBuiltOpens(FurnitureId look);
// A hand-built bed's mattress (its widest solid box): its middle from the footprint's middle (across, forward,
// as HandBuiltSeat) and its size across and long. False: not known.
bool handBuiltMattress(FurnitureId look, float& across, float& forward, glm::vec2& size);

// A hand-built piece's open shelves (a bookcase's, an etagere's; not the top, not behind solid doors), found
// from its model's flat upward faces: each one's height, its middle from the footprint's middle (across,
// forward, as HandBuiltSeat), its size across and deep, and the headroom over it. Read from the model the
// first time a piece is asked for (a few milliseconds), then kept. Empty: none, or not installed.
struct HandBuiltShelf {
    float height = 0.0f, across = 0.0f, forward = 0.0f, width = 0.0f, depth = 0.0f, headroom = 0.0f;
};
std::vector<HandBuiltShelf> handBuiltShelves(FurnitureId look);

// The rule list, for checks: how many rules name a piece that isn't installed (0 when all are).
int handBuiltRulesMissing();
int handBuiltRuleCount();

} // namespace sandbox::interiors
