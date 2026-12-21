#pragma once
// What stands outside the city's shops (prop kit PK6): an ice chest and a
// propane cage by the corner store's door, a cold-drink machine humming in
// the dark, a chalk board, a diner's bistro tables, planters either side of
// a boutique, and the odd clothing donation bin on an industrial street.
// Against the shop front, either side of its door; the same shop, the same
// things outside it.

#include "World.h"
#include "props/PropKit.h"

#include <vector>

namespace sandbox::props {

void shopfrontPropsForBlock(const World& world, int bx, int bz, std::vector<PlacedProp>& out);

} // namespace sandbox::props
