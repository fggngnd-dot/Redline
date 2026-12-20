#pragma once
// What the shop on a street floor is (Interiors I6): a corner store, a
// diner, a tavern, a barber, a laundromat... each fitted out the way that
// trade is (a bar with stools and a back-bar of bottles, a diner's counter
// and booths, rows of machines in a laundromat, rails in a boutique) and
// dressed with its own things. Its name is a parody of the kind of name
// such a place has on a Shy Town street, never a real business.

#include "interiors/FloorPlan.h"

#include <cstdint>
#include <string>

namespace sandbox::interiors {

enum class Business : uint8_t {
    CornerStore, Diner, Tavern, Barber, Laundromat, Boutique, Pharmacy, Pizzeria, Bakery, Hardware, Pawn,
    Liquor, Tattoo, Takeout, Lounge, // liquor store, tattoo parlour, carry-out counter, cocktail lounge / club
    Count
};
constexpr int kBusinessCount = int(Business::Count);

const char* businessKind(Business b); // "corner store"
// The business in a shop unit (unit: the ShopFloor room's unit), the same every time.
Business businessFor(const FloorPlan& plan, int unit);
// Its name over the door ("Lucky Ace Liquors"), the same every time.
std::string businessName(const FloorPlan& plan, int unit);
// The same answers without building the plan, from the lot's plan seed (buildings::Catalog
// entry's) and the street unit: signs, neon and maps agree with the shop inside.
Business businessAt(uint64_t planSeed, int unit);
std::string businessNameAt(uint64_t planSeed, int unit);
// Is this shop floor a place you sit (diner, tavern, pizzeria, bakery)?
bool businessSeats(Business b);
// Its opening hours (24 h clock; `close` past midnight is less than `open`: a tavern 11-2).
void businessHours(Business b, float& open, float& close);
// Is the hour inside [open, close), wrapping past midnight? open == close: always.
bool withinHours(float hour, float open, float close);

} // namespace sandbox::interiors
