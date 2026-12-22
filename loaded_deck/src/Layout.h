#pragma once
// Where everything is printed on the table felts, in metres from the middle of
// the table (x along it, z toward the players). The art is painted from these
// and a click on the felt is read back with them.
#include "Roulette.h"
#include "Tables.h"

#include <optional>

namespace deck::layout {

struct Rect {
    glm::vec2 lo{0.0f}, hi{0.0f}; // x, z
    bool has(glm::vec2 p) const { return p.x >= lo.x && p.x <= hi.x && p.y >= lo.y && p.y <= hi.y; }
    glm::vec2 mid() const { return (lo + hi) * 0.5f; }
};

// Roulette: 2.70 x 1.35, the wheel to the left, numbers running away from it.
constexpr glm::vec2 kRouletteSize{2.70f, 1.35f};
constexpr glm::vec2 kWheelAt{-0.80f, -0.05f};
constexpr float kRouletteFelt = 0.78f;
constexpr float kCellW = 0.105f, kCellH = 0.115f, kGridX = -0.17f, kGridZ = -0.01f, kZeroW = 0.115f, kOutH = 0.085f;
constexpr float kGridRight = kGridX + 12 * kCellW, kGridBottom = kGridZ + 3 * kCellH;
Rect numberRect(int number); // 37 = 00
Rect outsideRect(const RouletteBet& bet);
glm::vec2 chipSpot(const RouletteBet& bet);         // where its chips stand
std::optional<RouletteBet> rouletteAt(glm::vec2 p); // the bet under a point (amount 0)
std::string betName(const RouletteBet& bet);
bool sameBet(const RouletteBet& a, const RouletteBet& b);

// Craps: the bed, 3.50 x 1.24, players along +z.
constexpr glm::vec2 kCrapsSize{3.50f, 1.24f};
constexpr float kCrapsBed = 0.71f;
Rect crapsRect(CrapsBet bet);
const char* crapsName(CrapsBet bet);

// Blackjack: 1.95 x 1.15, the dealer behind the flat side (-z).
constexpr glm::vec2 kBlackjackSize{1.95f, 1.15f};
constexpr float kBlackjackFelt = 0.78f;
constexpr float kArcZ = -0.52f;                // the spots lie on an arc round here
glm::vec2 blackjackSpot(int i);                // 0..6, 3 in the middle
constexpr glm::vec2 kDealerCards{-0.06f, -0.30f};

// Cards: an atlas of 10 x 6. Suit x 13 + rank - 1; 52 is the back.
constexpr int kCardCols = 10, kCardRows = 6, kCardBack = 52;
constexpr float kCardW = 0.0635f, kCardH = 0.0889f; // poker size, 2.5 x 3.5 in
// Chips: an atlas of 4 x 2.
constexpr int kDenoms = 6;
constexpr int kDenom[kDenoms] = {1, 5, 25, 100, 500, 1000};
constexpr float kChipR = 0.0198f, kChipThick = 0.0033f; // 1 9/16 in across

} // namespace deck::layout
