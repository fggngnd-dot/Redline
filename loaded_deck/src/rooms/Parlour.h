#pragma once
#include "Room.h"

namespace deck::rooms {
void registerParlour(redline::TextureLibrary& lib); // before TextureLibrary::build
std::unique_ptr<Room> makeParlour(const Kit& kit, uint64_t seed);
} // namespace deck::rooms
