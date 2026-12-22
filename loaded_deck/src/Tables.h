#pragma once
// The rules and the money: craps, blackjack and the slot machine. No drawing.
#include "Core.h"

#include <array>
#include <string>
#include <vector>

namespace deck {

// --- Craps ---
enum class CrapsBet { Pass, DontPass, Odds, Field, Place4, Place5, Place6, Place8, Place9, Place10, Count };
class Craps {
public:
    int point() const { return m_point; } // 0: coming out
    int bet(CrapsBet b) const { return m_bets[size_t(b)]; }
    // How much more can go on this bet now (pass only coming out, odds 3-4-5x on a point).
    int room(CrapsBet b, int tableMax) const;
    bool put(CrapsBet b, int amount, int tableMax);
    int takeDown(CrapsBet b); // returns the money (a pass bet with a point on stays)
    int riding() const;
    // A roll: returns what comes back to the player (with the stakes of bets that are over).
    int roll(int a, int b);
    const std::string& call() const { return m_call; }

private:
    std::array<int, size_t(CrapsBet::Count)> m_bets{};
    int m_point = 0;
    std::string m_call = "Coming out";
};

// --- Blackjack: six decks, stands on soft 17, pays 3:2, double any two, double after split ---
struct Card { uint8_t rank = 1, suit = 0; }; // rank 1..13
int cardValue(Card c);                       // an ace is 1 here
struct HandTotal { int total = 0; bool soft = false; };
HandTotal handTotal(const std::vector<Card>& cards);

class Shoe {
public:
    explicit Shoe(uint64_t seed) : m_rng(seed) { shuffle(); }
    void shuffle();
    Card draw();
    bool cutCardOut() const { return m_next > m_cards.size() * 3 / 4; }
    size_t left() const { return m_cards.size() - m_next; }

private:
    Rng m_rng;
    std::vector<Card> m_cards;
    size_t m_next = 0;
};

class Blackjack {
public:
    enum class Phase { Bet, Player, Dealer, Done };
    struct Hand {
        std::vector<Card> cards;
        int bet = 0;
        bool doubled = false, done = false, split = false;
        std::string result;
    };
    explicit Blackjack(uint64_t seed) : m_shoe(seed) {}
    void deal(int bet);
    bool canDouble() const;
    bool canSplit() const;
    void hit();
    void stand();
    int doubleDown(); // the extra money owed
    int split();      // the extra money owed
    // The dealer's next card (whoever draws it paces it). True when there's no more to do.
    bool dealerStep();
    int settle(); // what comes back, stakes included; then Phase::Done
    Phase phase() const { return m_phase; }
    const std::vector<Hand>& hands() const { return m_hands; }
    size_t active() const { return m_active; }
    const std::vector<Card>& dealer() const { return m_dealer; }
    bool holeShown() const { return m_phase == Phase::Dealer || m_phase == Phase::Done; }
    bool shuffled() const { return m_shuffled; }

private:
    void next();
    Shoe m_shoe;
    std::vector<Hand> m_hands;
    std::vector<Card> m_dealer;
    size_t m_active = 0;
    Phase m_phase = Phase::Bet;
    bool m_shuffled = false;
};

// --- Slots: three mechanical reels of 22 stops, each stop weighted out of 64 ---
enum class Symbol : uint8_t { Blank, Anchor, Lemon, Gull, Bell, Cherry, Wheel, Count }; // Wheel: the ship's wheel, the jackpot
class Slot {
public:
    static constexpr int kStops = 22, kVirtual = 64;
    static const std::array<Symbol, kStops>& strip(int reel);
    static int weight(int reel, int stop);
    static std::array<int, 3> spin(Rng& rng);         // the stop each reel lands on
    static int pays(const std::array<int, 3>& stops); // coins for one coin, centre line
    static double expectedReturn();
    static double hitRate();
};

} // namespace deck
