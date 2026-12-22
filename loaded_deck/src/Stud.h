#pragma once
// Five-card stud at the Captain's table: one card down, four up, a round of betting
// on each, no limit but what's in front of you. The rivals play from what they can
// see: their own hole card, everyone's cards on the table, and the faces round it.
// Nothing here ever looks at a card a player at the table couldn't.
#include "Tables.h"

#include <array>
#include <string>
#include <vector>

namespace deck {

// The best poker hand in five cards. Higher is better; equal values split.
uint32_t pokerValue(const std::array<Card, 5>& cards);
int pokerClass(uint32_t value); // 0 nothing, 1 a pair .. 8 a straight flush
std::string pokerName(uint32_t value);
// What's showing (one to four cards), for who bets first: pairs count, part-made straights and
// flushes don't. Level boards go to the better suit of their highest card.
uint32_t boardValue(const std::vector<Card>& up);

class Stud {
public:
    // How somebody plays, and what they give away.
    struct Style {
        float loose = 0.5f; // 0 folds everything but the best .. 1 can't let go
        float bold = 0.5f;  // how big, and how readily, they bet
        float bluff = 0.1f; // how often they bet with nothing
        float read = 0.5f;  // how much they go by the player's face and betting
        // What leaks: 1 shows it all, 0 stone, below 0 acts the opposite of the truth.
        float face = 0.5f, hands = 0.5f;
    };
    // What there is to read in somebody, for the face and the hands to act out.
    struct Look {
        float face = 0.5f;  // 0 at ease .. 1 strained
        float hands = 0.5f; // 0 chips held still .. 1 chips worried and fidgeted with
    };
    struct Seat {
        std::string name;
        int chips = 0;
        Style style;
        Card hole;
        std::vector<Card> up;
        int round = 0, pot = 0; // put in this round, and this hand
        bool in = false;        // dealt in and not folded
        bool acted = false, mayRaise = true;
        int bets = 0;           // bets and raises this hand
        int won = 0;            // last hand: up or down
        uint32_t value = 0;     // at the showdown
        bool allIn() const { return in && chips == 0; }
    };
    enum class Phase { Idle, Betting, Deal, Showdown };
    enum class Act : uint8_t { Fold, Call, Raise }; // Call is a check when there's nothing to call
    struct Move { Act act = Act::Fold; int to = 0; }; // Raise: what this seat's round total becomes

    Stud(uint64_t seed, int ante, int minBet);
    // Seat 0 is the player. Chips are only what's on the table (table stakes).
    size_t sit(const std::string& name, int chips, const Style& style);
    std::vector<Seat>& seats() { return m_seats; } // chips and styles may change between hands
    const std::vector<Seat>& seats() const { return m_seats; }
    void setStakes(int ante, int minBet) { m_ante = ante; m_minBet = minBet; } // between hands

    // Antes, a card down and a card up. False if fewer than two can pay. A broke seat sits out.
    bool deal();
    Phase phase() const { return m_phase; }
    int street() const { return m_street; } // cards each has so far, 2..5
    int toAct() const { return m_phase == Phase::Betting ? m_turn : -1; }
    bool mustOpen() const { return m_mustOpen; } // the high card has to start it off: no folding, no checking
    int dealer() const { return m_dealer; }

    int toCall(size_t seat) const; // never more than the chips they have
    int raiseFrom(size_t seat) const; // the least a raise may take their round total to; 0 if they can't raise
    int raiseMost(size_t seat) const { return m_seats[seat].round + m_seats[seat].chips; }
    bool act(const Move& move); // by whoever's turn it is
    bool dealStreet();          // Phase::Deal: the next card to everyone still in
    int potTotal() const;

    // Phase::Showdown: pays out (side pots and all) and goes Idle. Every seat's `won` is set.
    void settle();
    bool contested() const; // more than one left, so hole cards are turned over
    // May the player see this seat's hole card?
    bool shown(size_t seat) const { return m_shown[seat]; }

    // --- The rivals ---
    // What one seat knows. This is all think() ever gets.
    struct View {
        size_t seat = 0;
        Card hole;
        struct Other { std::vector<Card> up; int bets = 0; bool person = false; };
        std::vector<Card> up;
        std::vector<Other> others; // those still in
        std::vector<Card> dead;    // cards folded face up
        int pot = 0, toCall = 0, raiseFrom = 0, raiseMost = 0, minBet = 1;
        bool mustOpen = false, highBoard = false;
        Look player;
    };
    View viewFor(size_t seat) const;
    struct Thought { Move move; float chance = 0.0f; float truth = 0.0f; }; // truth: -1 strong and calm .. 1 bluffing
    static Thought decide(const View& view, const Style& style, Rng& rng);
    // The rival whose turn it is makes up their mind: play it with act(). Their look() changes
    // as they do, so let it show for a moment before the chips go in.
    Move think();
    const Look& look(size_t seat) const { return m_looks[seat]; }
    // What the rivals can see of the player: how hard they're gripping the table, how drunk, how
    // long they took. Feed it before think(); it's wiped every hand.
    void showPlayer(const Look& l) { m_looks[0] = l; }

private:
    size_t next(size_t from) const;
    void startRound();
    void after();
    int live() const;
    Rng m_deckRng, m_minds, m_nerves; // separate, so nobody's thinking changes the cards
    std::array<Card, 52> m_deck;
    size_t m_next = 0;
    std::vector<Seat> m_seats;
    std::vector<Look> m_looks;
    std::vector<uint8_t> m_shown;
    std::vector<Card> m_dead;
    Phase m_phase = Phase::Idle;
    int m_ante, m_minBet, m_street = 0, m_turn = -1, m_dealer = -1;
    int m_bet = 0, m_lastRaise = 0; // this round's bet to match, and the last full raise
    bool m_mustOpen = false;
};

// The five regulars, as the plan has them. Names and looks are the characters' business.
struct Regular { const char* who; Stud::Style style; };
const std::array<Regular, 5>& captainsRegulars();

} // namespace deck
