#pragma once
// The five rivals as gamblers: what each has in their pocket, the game they can't leave alone,
// how they bet at it, and what they're hiding. No drawing. They play by the same rules, on the
// same wheel and dice as you, and the money is really won and lost.
#include "Roulette.h"
#include "Tables.h"

#include <array>
#include <vector>

namespace deck {

enum class Rival : uint8_t { Heir, Sharp, Star, Cook, Widow, Count };
constexpr size_t kGamblers = size_t(Rival::Count);

struct Persona {
    const char* name;
    const char* is;       // "the shipping heir"
    int bankroll;
    const char* line[3];  // what a drink gets you: who they are, a word about somebody else, and the secret
    const char* hint;     // what the secret is worth to you across a card table
};
const Persona& persona(Rival r);

// The Labouchère: cross off both ends of a row of figures when you win, write the stake on the
// end when you lose. It always wins, until the limit or the purse stops it.
class Cancellation {
public:
    int units() const; // the next stake
    void result(bool won);
    void fresh() { m_row = {1, 2, 3, 4}; }
    const std::vector<int>& row() const { return m_row; }

private:
    std::vector<int> m_row{1, 2, 3, 4};
};

// Basic strategy for this house's blackjack: six decks, stands on soft 17, double after a split.
enum class Play { Hit, Stand, Double, Split };
Play basicPlay(const std::vector<Card>& hand, Card dealer, bool canDouble, bool canSplit);
// Who gets the Captain's chronometer: the seat furthest ahead, you being seat 0 and only after
// eight hands. -1 if nobody is ahead. Level with a rival, it's yours.
int furthestAhead(int yourNet, int yourHands, const std::vector<int>& theirNets);
int hiLo(Card c); // the count: +1 for twos to sixes, -1 for tens and aces

class Habits {
public:
    explicit Habits(uint64_t seed);
    struct Gambler {
        int money = 0;
        int heard = 0;           // how much they've told you, 0..3
        float drank = -100.0f;   // the hour of the last glass you stood them
        bool gone = false;       // broke, and off home on the launch
        std::vector<RouletteBet> bets;
        Craps craps;
        int losses = 0;          // in a row
        int last = 0;            // up or down on the last result
    };
    Gambler& of(Rival r) { return m_all[size_t(r)]; }
    const Gambler& of(Rival r) const { return m_all[size_t(r)]; }
    bool knows(Rival r) const { return of(r).heard >= 3; } // their secret's out

    // Roulette: the heir and the widow. Chips down, then the number.
    void backWheel(Rival r, int tableMax);
    int number(Rival r, int n); // what they're up or down
    // Craps: the star and the cook. Everyone's told every roll, bet or not.
    void backDice(Rival r, int tableMax);
    int dice(Rival r, int a, int b);
    // The sharp has a stool at blackjack.
    const Blackjack& cards() const { return m_cards; }
    bool dealCards(int tableMax);
    bool playCard(); // he, or the dealer, does one thing. True when the hand's over and paid
    int count() const { return m_count; }
    int refills() const { return m_refills; } // times a broke man has been handed a rack of chips

    // Time went by where you couldn't see it.
    void pass(float hours, float hour);
    // Sits down at a craps table standing at `point`, or takes their bets back and goes.
    void join(Rival r, int point);
    void leave(Rival r);
    void rack(); // the sharp's, from the pit
    // Who's broke goes home; the sharp doesn't. True if somebody has just left.
    bool broke(Rival r);

    static constexpr int kLoan = 500, kRepay = 600; // the heir's terms
    int owed = 0; // to him

private:
    bool put(Gambler& g, RouletteBet b);
    std::array<Gambler, kGamblers> m_all;
    Cancellation m_system;
    Blackjack m_cards;
    Rng m_rng;
    int m_count = 0, m_seen = 0, m_refills = 0;
};

} // namespace deck
