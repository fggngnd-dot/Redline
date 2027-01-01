#pragma once
// Darts in the bars (gigs J7): a regulation steel-tip board and the bar's game
// of 301, double out.
//
//   * The board (WDF/BDO sizes): bull 12.7 mm across, outer bull 31.8 mm,
//     trebles 99-107 mm from the centre, doubles 162-170 mm, numbers round from
//     20 at the top: 20 1 18 4 13 6 10 15 2 17 3 19 7 16 8 11 14 9 12 5. The
//     centre is 1.73 m (5' 8") off the floor, the oche 2.37 m (7' 9.25") back.
//   * A throw: where the thrower aims, plus their scatter. Scatter is a round
//     normal spread: ~9 mm for a county player, ~25 mm for a decent pub thrower,
//     60+ mm three pints in (the real figures behind "where to aim" studies,
//     Tibshirani et al. 2011). Teo's own hand also shakes with his body's focus
//     and what he's had (body/Body.h): the HUD reticle shows the wobble.
//   * 301, double out: each player starts on 301; a visit is three darts; the
//     last dart must be a double (or the bull) that takes you to exactly 0.
//     Going under 2, to 1, or to 0 without a double is a bust: the visit's
//     score doesn't count.
//
// Pure: the bar game (Darts in Pool.h's manner) and the checks run it.

#include <glm/vec2.hpp>

#include <array>
#include <cstdint>
#include <string>

namespace sandbox::activities {

struct DartHit {
    int number = 0;     // 1-20, 25 for either bull, 0 off the board
    int multiplier = 0; // 1 single, 2 double (the outer bull counts single 25, the bull double 25), 3 treble
    int score() const { return number * multiplier; }
    bool isDouble() const { return multiplier == 2; }
    std::string name() const; // "T20", "D16", "Bull", "25", "Miss"
};

// The board face: metres from the centre, x to the right, y up.
DartHit scoreAt(glm::vec2 p);
// The middle of a bed, to aim at (multiplier 1: the fat inner single).
glm::vec2 aimPoint(int number, int multiplier);

class DartsGame {
public:
    static constexpr int kStart = 301;

    void start(int firstThrower);
    int turn() const { return m_turn; }
    int remaining(int player) const { return m_left[size_t(player)]; }
    int dartInVisit() const { return m_dart; }  // 0..2
    int visitScore() const { return m_visit; }  // so far this visit
    bool over() const { return m_winner >= 0; }
    int winner() const { return m_winner; }

    // One dart lands: returns what the caller says ("T20", "Bust", "Game shot").
    std::string throwDart(const DartHit& hit);

    // Where the computer player aims with `left` to go (and the dart of the visit):
    // trebles to score, then a set-up, then the double.
    static glm::vec2 plan(int left, int dartInVisit, DartHit& target);
    // The landing point of a throw at `aim` with a `scatter` (m, standard deviation), from `seed`.
    static glm::vec2 scatterThrow(glm::vec2 aim, float scatter, uint32_t seed);

private:
    void endVisit(bool bust);

    std::array<int, 2> m_left{kStart, kStart};
    int m_turn = 0, m_dart = 0, m_visit = 0, m_winner = -1;
    int m_startOfVisit = kStart;
};

} // namespace sandbox::activities
