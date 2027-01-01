#pragma once
// Eight-ball as the bars of Shy Town play it (gigs J7), on the pool physics
// (PoolPhysics.h): WPA rules with the bar's habits.
//
//   * The break: legal if a ball drops or four reach a cushion; an illegal break
//     is re-racked for the other player. The 8 on the break is spotted.
//   * Open table until someone pockets a ball (not on the break): that's their
//     group, solids (1-7) or stripes (9-15).
//   * Fouls: the cue ball down, nothing hit, the wrong ball hit first, or
//     nothing reaching a cushion after the hit with nothing pocketed. The other
//     player gets ball in hand, anywhere.
//   * The 8: sink it after your seven and you win; sink it early, or scratch
//     doing it, and you lose.
//
// The opponent picks its shots by playing them out on a copy of the table
// (the ghost-ball line to each pocket, a few speeds and spins), then shoots
// the best one with a skill-sized wobble on the aim and the speed.

#include "activities/PoolPhysics.h"

#include <string>
#include <vector>

namespace sandbox::activities {

enum class PoolGroup : uint8_t { Open, Solids, Stripes };

struct PoolOutcome {
    bool foul = false, scratch = false, legalBreak = true;
    int firstHit = -1;               // the ball the cue ball touched first (-1: none)
    std::vector<int> pocketed;       // balls down this shot (not the cue ball)
    bool keepsTable = false;         // the shooter goes again
    int winner = -1;                 // the game's over: 0 or 1
    std::string call;                // what the table would say ("Foul: scratch", "Solids")
};

class EightBall {
public:
    EightBall();

    void start(uint32_t seed, int breaker);
    PoolTable& table() { return m_table; }
    const PoolTable& table() const { return m_table; }

    int turn() const { return m_turn; }
    PoolGroup group(int player) const { return m_group[size_t(player)]; }
    bool ballInHand() const { return m_inHand; }
    bool breaking() const { return m_break; }
    int winner() const { return m_winner; }
    bool over() const { return m_winner >= 0; }
    int ballsLeft(int player) const; // of the player's group still on the table (7 while open)
    // A ball the player at the table may hit first right now.
    bool legalTarget(int player, int ball) const;

    // Ball in hand: puts the cue ball there (false if it doesn't fit).
    bool placeCueBall(glm::vec2 p);
    // Takes the shot; the table then runs (step it, or `settle()` to run it to rest).
    void shoot(const PoolShot& shot);
    bool step(float dt) { return m_table.step(dt); }
    void settle(float maxSeconds = 30.0f);
    // Once the balls stop: applies the rules, hands the table over or not. The result says what happened.
    PoolOutcome finishShot();

    // ---- The opponent ----
    // `skill` 0 (a drunk) .. 1 (a hustler). Picks the shot (and, with ball in hand, places the cue ball first).
    PoolShot plan(float skill, uint32_t seed);

private:
    PoolOutcome judge(const PoolTable& after, int shooter, bool breakShot, const std::array<bool, PoolTable::kBalls>& onBefore) const;
    float score(const PoolTable& before, const PoolShot& shot, int shooter) const;

    PoolTable m_table;
    int m_turn = 0;
    std::array<PoolGroup, 2> m_group{PoolGroup::Open, PoolGroup::Open};
    bool m_inHand = false, m_break = true;
    int m_winner = -1;
    int m_breaker = 0;
    uint32_t m_seed = 1;
    std::array<bool, PoolTable::kBalls> m_onBefore{};
};

} // namespace sandbox::activities
