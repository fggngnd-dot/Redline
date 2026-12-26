#pragma once
// The hand-built pieces the game may furnish with by itself: each colour of
// each piece listed in assets/furniture/stock-*.txt (one a batch) becomes a FurnitureId of its
// own (places/Furniture.h), with its real size, weight and what it is for, so
// the code that lays out rooms, sells furniture or breaks it treats it like
// any other piece. It is drawn at full detail through FurnitureStream.
//
// tools/furniture/make_batch.py writes the file from the models themselves.

#include "furniture/FurnitureStream.h"
#include "places/Furniture.h"

#include <cstdint>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <redline/Renderer.h>
#include <string>
#include <vector>

namespace sandbox::furniture {

struct Stock {
    FurnitureId id = FurnitureId::Count;
    int piece = -1, variant = -1; // in FurnitureStream::pieces()
    std::string use;              // "bed", "hotel_bed", "desk_chair"...: what a room asks for
    int looks = 0;                // which conditions of home it suits: bit k = condition k (0 derelict .. 5 luxury)
    float middleX = 0.0f, middleZ = 0.0f; // the middle of its footprint, from the model's own origin
    float kilos = 10.0f;
    float sit = 0.0f;             // the height someone sits or lies at (0: nobody does)
    float top = 0.0f;             // the height of the flat top things stand on (0: it has none)
    std::string made;             // "wood", "upholstery", "metal"...
};

// Reads the list and adds its pieces to the furniture catalogue; returns how many (0: no list, nothing changes).
// Lines it can't use are named in `problems`. Call once, before the world is built.
// `fillGaps`: a list that only adds what the lists before it left out (a piece already listed is passed over, not a problem).
int addStock(const std::vector<Piece>& pieces, const std::string& folder, std::vector<std::string>& problems, bool fillGaps = false);
int addStockText(const std::vector<Piece>& pieces, const std::string& text, std::vector<std::string>& problems, bool fillGaps = false);
void clearStock(); // tests

const std::vector<Stock>& stock();
// The catalogue the stock was read against (what Stock::piece counts into); null before addStock or after clearStock.
const std::vector<Piece>* stockPieces();
const Stock* stockOf(FurnitureId id); // null for the built-in pieces

// A piece for `use` that suits a home in condition `look`, the same for the same seed; `otherwise` if there is none.
// Every piece is as likely as the next, however many colours it comes in.
FurnitureId chooseStock(const std::string& use, int look, uint64_t seed, FurnitureId otherwise);

// How to draw one standing with the middle of its footprint at `position`; false for the built-in pieces.
// `basis`: its axes (kept by the caller until it is drawn).
bool placeStock(const std::vector<Piece>& pieces, FurnitureId id, const glm::vec3& position, const glm::mat3& basis, Placed& out);

} // namespace sandbox::furniture
