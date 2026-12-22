#pragma once
// Oicho-kabu against the lender's men. Forty cards, one to ten, four of each; only
// the last figure of a total counts, and nine (kabu) is best. Four cards go face up
// on the cushion, you back any of them, and each grows to two or three cards against
// the dealer's one hand.
#include "Core.h"

#include <array>
#include <string>
#include <vector>

namespace deck {

struct Kabufuda { uint8_t number = 1, copy = 0; }; // 1..10, and which of the four

class OichoKabu {
public:
    // Bet -> dealSecond() -> Draw: choose() for each field in turn -> Dealer: dealerStep()
    // until it's true -> settle() -> Done -> deal() again.
    enum class Phase { Bet, Draw, Dealer, Done };
    enum class Yaku : uint8_t { None, Kuppin, Shippin, Storm, GreatStorm };
    enum class Choice : uint8_t { MustDraw, May, MustStand };
    static constexpr int kFields = 4;

    struct Hand {
        std::vector<Kabufuda> cards;
        bool done = false;
        int total() const;                 // 0..9
        Yaku yaku(bool dealer) const;
        bool yakuza() const;               // eight, nine, three: worth nothing
    };
    struct Seat {
        std::string name;
        std::array<int, kFields> bet{};
        int net = 0; // last hand: won or lost. A dealer's storm costs more than was down.
    };
    struct Rules {
        int limit = 1000;              // domae: the most the dealer covers on one hand, all bets together
        bool dealerStormPays = true;   // the dealer's three of a kind collects three (or five) times too
        // Level totals go to the dealer. Without this, backing only ones and fours beats the house by 6%.
        bool dealerTakesTies = true;
        int dealerDrawsTo = 4;         // the lender's man draws on 4 or less and stands on 5
    };

    explicit OichoKabu(uint64_t seed);
    OichoKabu(uint64_t seed, const Rules& rules);
    const Rules& rules() const { return m_rules; }
    void setLimit(int limit) { m_rules.limit = limit; }

    // Seat 0 is the player.
    size_t join(const std::string& name);
    std::vector<Seat>& seats() { return m_seats; }
    const std::vector<Seat>& seats() const { return m_seats; }

    void deal(); // shuffles all forty; four field cards face up, the dealer's one face down
    int room() const;
    bool put(size_t seat, int field, int amount);
    bool takeBack(size_t seat, int field);
    // The most this seat can lose on what it has down, so it can be refused or lent the money.
    int exposure(size_t seat) const;

    bool dealSecond(); // false with no bets down
    int active() const { return m_active; }           // the field being decided, or -1
    size_t chooser(int field) const;                  // whose decision it is: the first seat with money on it
    bool sees(size_t seat, int field) const;          // may this seat look at the field's face-down card?
    Choice choice() const { return choiceFor(m_fields[size_t(m_active < 0 ? 0 : m_active)]); }
    static Choice choiceFor(const Hand& h);
    // Three or less must draw ("santa ni tome nashi"), seven or more may not
    // ("shichiken hiki nashi"), except a pair of nines, which may try for a storm.
    bool choose(bool draw);                           // false if the rules forbid it
    // What a sound regular does with the choice: draw on five, but never break a four-one.
    static bool advises(const Hand& h) { return choiceFor(h) == Choice::MustDraw || (choiceFor(h) == Choice::May && h.total() <= 5 && h.yaku(false) == Yaku::None); }

    bool dealerStep(); // turns the dealer's card over, then draws; true when there's no more to do
    void settle();

    Phase phase() const { return m_phase; }
    const std::array<Hand, kFields>& fields() const { return m_fields; }
    const Hand& dealer() const { return m_dealer; }
    bool dealerShown() const { return m_shown; }
    // How a field came out for whoever backed it: -5 .. +5 times the bet.
    static int outcome(const Hand& field, const Hand& dealer, const Rules& rules);
    struct Word { const char *japanese, *reading; };
    static Word nameOf(int total); // 0 buta, 1 pin ... 8 oicho, 9 kabu
    static Word nameOf(Yaku y);

private:
    Kabufuda draw() { return m_deck[m_next++]; }
    void advance();
    Rng m_rng;
    Rules m_rules;
    std::array<Kabufuda, 40> m_deck;
    size_t m_next = 0;
    std::array<Hand, kFields> m_fields;
    Hand m_dealer;
    std::vector<Seat> m_seats;
    Phase m_phase = Phase::Done;
    int m_active = -1;
    bool m_shown = false;
};

} // namespace deck
