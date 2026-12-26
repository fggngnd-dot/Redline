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

// The look a place is furnished in, so a room reads as one person's (or one hotel's) choice: the
// carved and the antique, glamour (velvet, brass, deco), mid-century (teak, walnut, the sixties and
// seventies), modern, rustic (farmhouse, oak, rush and rattan), industrial (steel, pipe, crates).
// Any: plain pieces that go with anything (a task chair, a mattress, wire shelving).
enum class Style : uint8_t { Any, Classic, Glam, MidCentury, Modern, Rustic, Industrial, Count };
const char* styleName(Style s);
// Does a piece in style `piece` belong in a room furnished `room`? Exactly, or Any (`near`: a
// neighbouring style too: classic with glam and rustic, modern with mid-century and industrial).
bool compatible(Style room, Style piece, bool near = false);
// A built-in piece's style (the carved coffee table is Classic, the sectional Modern...).
Style builtInStyle(FurnitureId id);
// A hand-built piece's, from its name; any piece's (built-in or hand-built) for `look`.
Style pieceStyle(FurnitureId look);
// The style a unit is furnished in (a flat's household, a hotel's or an office's fit-out: one for the
// whole building), from its plan, which unit, and how well kept (money buys a matched set; the
// broke make do with whatever, so a run-down flat's style is only a leaning).
Style styleFor(const FloorPlan& plan, int unit, Upkeep upkeep);

// Where a piece is going.
struct RoomContext {
    RoomKind room = RoomKind::Living;
    buildings::Use use = buildings::Use::TwoFlat;
    Upkeep upkeep = Upkeep::Kept;
    bool shop = false;       // a shop floor: `trade` says which
    Business trade = Business::CornerStore;
    bool kids = false;       // a child's bedroom
    bool squat = false;      // someone sleeping rough in a derelict building
    Style style = Style::Any; // what the place is furnished in (Any: no preference)
};

// The hand-built piece (a stock FurnitureId, one colour of it) to put down instead of `builtIn`,
// the same for the same seed; FurnitureId::Count to keep the built-in one. A piece much bigger than
// the built-in one is passed over, so rooms that fit today still fit.
FurnitureId handBuiltFor(FurnitureId builtIn, const RoomContext& where, uint64_t seed);

// A hand-built piece by name, for pieces no built-in one stands for (the garage set): one of the
// installed pieces whose name starts with `prefix` ("floor_jack" picks a colour), the same for the
// same seed; FurnitureId::Count when none is installed.
FurnitureId handBuiltNamed(const char* prefix, uint64_t seed);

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
