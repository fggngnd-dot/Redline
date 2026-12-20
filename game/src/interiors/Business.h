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
    CornerStore, Diner, Tavern, Barber, Laundromat, Boutique, Pharmacy, Pizzeria, Bakery, Hardware, Pawn, Count
};
constexpr int kBusinessCount = int(Business::Count);

const char* businessKind(Business b); // "corner store"
// The business in a shop unit (unit: the ShopFloor room's unit), the same every time.
Business businessFor(const FloorPlan& plan, int unit);
// Its name over the door ("Lucky Ace Liquors"), the same every time.
std::string businessName(const FloorPlan& plan, int unit);
// Is this shop floor a place you sit (diner, tavern, pizzeria, bakery)?
bool businessSeats(Business b);

} // namespace sandbox::interiors
