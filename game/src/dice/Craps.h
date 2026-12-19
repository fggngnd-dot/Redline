#pragma once
// Street craps, "shooting craps on the curb": the rules and the money, with
// no bank behind it. Everything anyone wins comes out of somebody else's
// pocket.
//
//   * The shooter puts money down; the others "fade" (cover) as much of it as
//     they like, at even money. What nobody covers goes back to the shooter.
//   * The come-out roll: 7 or 11 (a natural) wins, 2, 3 or 12 (craps) loses.
//     Anything else is the point.
//   * Then the shooter rolls until the point comes again (a win) or a 7 does
//     (sevened out). Only a seven-out passes the dice on.
//   * 12 is a plain loss: there's no casino edge to protect, so no push.
//     The shooter wins 244 times in 495 (49.29%).
//   * Between rolls on a point, side bets at true odds on which comes first,
//     the point or a 7: 2:1 on 4 and 10, 3:2 on 5 and 9, 6:5 on 6 and 8.

#include <string>
#include <vector>

namespace sandbox::dice {

enum class Call {
    NoRoll,    // cocked, off the kerb, never reached the wall: roll again
    Natural,   // 7 or 11 coming out
    Craps,     // 2, 3 or 12 coming out
    PointSet,  // 4, 5, 6, 8, 9 or 10 coming out
    Nothing,   // on a point, and neither the point nor a 7
    PointMade,
    SevenOut,
};
inline bool shooterWins(Call c) { return c == Call::Natural || c == Call::PointMade; }
inline bool shooterLoses(Call c) { return c == Call::Craps || c == Call::SevenOut; }
inline bool decided(Call c) { return shooterWins(c) || shooterLoses(c); }

// One shooter's turn with the point.
class Round {
public:
    // A roll that counted (2..12). Moves the round on.
    Call roll(int total);
    int point() const { return m_point; } // 0: coming out
    void reset() { m_point = 0; }

private:
    int m_point = 0;
};

// What the street calls a roll ("Snake eyes!", "Little Joe!").
std::string slang(int a, int b, Call call);

// True odds on the point before a 7: a bet of `bet` on the point wins `win`.
struct Odds {
    int win = 1, bet = 1;
};
Odds pointOdds(int point);

// The money on the ground. Whoever bets has already handed the cash over;
// payouts say who picks up how much. Nothing is made or lost: everything put
// down comes back out of settle() / refund().
class Pot {
public:
    struct Pay {
        int who = 0;
        int amount = 0;
    };
    struct Side {
        int hits = 0, misses = 0; // who has the point, who has the 7
        int unit = 0;             // what the point side puts up
        int against = 0;          // what the 7 side puts up (unit x the true odds)
    };

    void open(int shooter, int stake);
    int shooter() const { return m_shooter; }
    int stake() const { return m_stake; }
    int covered() const;
    int uncovered() const { return m_stake - covered(); }
    int coveredBy(int who) const;
    // Covers up to `amount` of what's still open; returns how much was taken.
    int fade(int who, int amount);
    // The dice are about to go out: the shooter takes back what nobody covered. Returns it.
    int closeFades();
    // A side bet on `point`: `hits` puts up `unit`, `misses` puts up unit x odds.
    // `unit` must divide evenly (tens always do). Returns what `misses` owes, 0 if refused.
    int side(int hits, int misses, int unit, int point);
    const std::vector<Side>& sides() const { return m_sides; }
    // Money on the ground now.
    int total() const;
    // What `who` has on the ground.
    int riding(int who) const;
    // After a deciding roll: who picks up what. Empties the pot. (Undecided: nothing.)
    std::vector<Pay> settle(Call call);
    // The game broke up with money down and everyone takes their own back. Empties the pot.
    std::vector<Pay> refund();
    void clear();

private:
    struct Fade {
        int who = 0, amount = 0;
    };
    int m_shooter = -1, m_stake = 0;
    std::vector<Fade> m_fades;
    std::vector<Side> m_sides;
};

} // namespace sandbox::dice
