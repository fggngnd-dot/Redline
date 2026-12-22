#pragma once
// Cho-han, the way a proper den ran it: the cup goes down first, then the room
// bets even (cho) against odd (han). The two sides play each other, not the
// house, so the nakabon calls for money until they match. The house lives on its
// cut of what the winners win. The dice themselves are CupDice.
//
// Money is in yen, in 100-yen markers, so every cut is a whole number of yen.
#include "Core.h"

#include <array>
#include <string>
#include <vector>

namespace deck {

class Chohan {
public:
    enum class Side : uint8_t { Cho, Han }; // even, odd
    // Betting -> close() -> Matched: open the cup -> settle() -> Betting again.
    enum class Phase { Betting, Matched };
    static constexpr int kMarker = 100;
    static constexpr int kCut = 5, kCutSpecial = 10; // per cent of the winnings: see cut()

    struct Guest {
        std::string name;
        int purse = 0;
        float bold = 0.3f; // how much of the purse goes down, 0..1
        float cho = 0.5f;  // how often they fancy cho
        std::array<int, 2> bet{}; // by Side
        int won = 0;              // last throw: what it made them, less any loss
    };
    // What the nakabon and the room say, for the subtitles and the voices.
    struct Call { std::string japanese, reading, english; };

    // The player is guest 0. Their purse is what they've brought to the mat.
    explicit Chohan(uint64_t seed, int playerPurse = 0);
    size_t join(const std::string& name, int purse, float bold, float cho = 0.5f);
    std::vector<Guest>& guests() { return m_guests; } // purses may be topped up, or guests changed, between throws
    const std::vector<Guest>& guests() const { return m_guests; }

    Phase phase() const { return m_phase; }
    bool put(size_t guest, Side side, int amount); // markers down, any time before "shobu"
    bool takeBack(size_t guest);
    // The regulars bet, one each time it's called (pace it); false when nobody else will.
    // Some follow their fancy; the rest go where the nakabon is calling for money.
    bool guestBets();
    int down(Side s) const;
    int shortBy() const { return std::abs(down(Side::Cho) - down(Side::Han)); }
    Side shortSide() const { return down(Side::Cho) < down(Side::Han) ? Side::Cho : Side::Han; }
    // "Koma ga soroimashita." If the sides still don't match, the house stands the rest.
    void close();
    // The cup is off. The dice don't count (cocked): everyone's money comes back.
    void settle(int a, int b);
    void voidThrow();

    // 5% of the winnings to the boss; 10% on doubles and on a total of seven, which goes
    // to his men. Those are 6 throws in 36 on each side, so neither side is the better bet.
    static int cut(int a, int b) { return a == b || a + b == 7 ? kCutSpecial : kCut; }
    static Side winner(int a, int b) { return (a + b) % 2 ? Side::Han : Side::Cho; }
    static double houseEdge(); // of money bet, either side
    static Call nameOf(int a, int b); // "ピンゾロの丁"

    const Call& call() const { return m_call; }
    long long houseTook() const { return m_cutTaken; }
    long long houseStood() const { return m_stood; } // won (or lost) making up short sides
    const std::vector<std::array<int, 2>>& history() const { return m_history; } // the throws so far

private:
    void clear();
    Rng m_rng;
    std::vector<Guest> m_guests;
    std::vector<uint8_t> m_spoken; // how often each has bet this throw
    std::vector<std::array<int, 2>> m_history;
    Phase m_phase = Phase::Betting;
    Call m_call;
    int m_houseBet = 0;
    Side m_houseSide = Side::Cho;
    long long m_cutTaken = 0, m_stood = 0;
};

} // namespace deck
