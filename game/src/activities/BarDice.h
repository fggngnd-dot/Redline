#pragma once
// Bar dice at the counter (gigs J7): the Midwest tavern game with five dice in
// a leather cup, and the Shake of the Day.
//
//   * Bar dice ("horses"), against the bartender: each hand, the first shooter
//     gets up to three shakes; after each, dice can be set aside (and stay set
//     aside) and the rest shaken again. Aces are wild for any number; a hand is
//     how many of a kind (with the aces) and of what: "four sixes" beats "four
//     fives" beats "three sixes"; natural aces rank above sixes (five aces is
//     the best hand there is). The first shooter's shakes set the limit for the
//     second. A tie goes to whoever took fewer shakes, else the hand is shot
//     again. Best two hands of three take the stake.
//   * Shake of the Day: $1 a shake, once a day, one shake of the cup: five of a
//     kind (no wilds) takes the pot, which grows with every bar regular's
//     losing shake until somebody hits it (1 in 1,296).
//
// Keys: E at the counter to play, W/S picks the stake, Q for the Shake of the
// Day; 1-5 sets a die aside, Space shakes, Enter stands, F walks away.

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace sandbox {
class PlaceSystem;
class Simulation;
} // namespace sandbox

namespace sandbox::activities {

using DiceHand = std::array<int, 5>;

struct DiceRank {
    int count = 0; // how many of a kind (aces counted in, unless it's aces)
    int face = 0;  // 2..6, or 7 for natural aces
    bool operator<(const DiceRank& o) const { return count != o.count ? count < o.count : face < o.face; }
    bool operator==(const DiceRank& o) const { return count == o.count && face == o.face; }
    std::string name() const; // "four 6s", "five aces"
};

DiceRank rankHand(const DiceHand& d);

// The house's (and the checks') way to play a hand: which dice to keep, and whether to stand.
// `beat` is the hand to beat (count 0 if shooting first), `beatShakes` the shakes it took.
uint8_t diceKeep(const DiceHand& d);
bool diceStand(const DiceHand& d, int shakes, int limit, const DiceRank& beat, int beatShakes);

struct BarDiceInput {
    bool act = false, leave = false, shake = false, stand = false, shakeOfDay = false;
    int pick = 0;      // W/S: the stake
    int toggle = -1;   // 1-5 pressed: that die (0..4)
};

struct DiceSound {
    enum class Kind { Shake, Slam } kind;
    glm::vec3 at;
};

class BarDice {
public:
    enum class Phase { Away, Offer, Teo, House, HandOver, Result, ShakeOfDay };

    void update(Simulation& sim, const PlaceSystem& places, const BarDiceInput& in, int cash, float dt);
    void demo(Simulation& sim, const PlaceSystem& places);

    Phase phase() const { return m_phase; }
    bool playing() const { return m_phase != Phase::Away && m_phase != Phase::Offer; }
    bool atCounter() const { return m_phase != Phase::Away; }
    bool hasCounter() const { return m_hasCounter; }
    const DiceHand& dice() const { return m_dice; }
    uint8_t held() const { return m_held; }
    uint8_t locked() const { return m_locked; }
    int shakes() const { return m_shakes; }
    int limit() const { return m_limit; }
    bool cupDown() const { return m_cupTime > 0.0f; } // the cup is over the dice (just slammed)
    float cupTime() const { return m_cupTime; }
    int hands(int p) const { return m_hands[size_t(p)]; }
    int shooter() const { return m_shooter; }
    const DiceRank& target() const { return m_target; }
    int stake() const { return m_stakes[size_t(m_pick)]; }
    int pot() const { return m_pot; }
    const std::string& prompt() const { return m_prompt; }
    const std::string& line() const { return m_line; }
    float lineTime() const { return m_lineTime; }
    int takeCash();
    std::vector<DiceSound> takeSounds();

    // Where the dice lie on the bar top: a little row in front of Teo's stool.
    glm::vec3 diePosition(int k) const;
    glm::vec3 counterAt() const { return m_counter; }
    glm::vec3 counterAcross() const { return m_across; } // along the bar
    glm::vec3 counterOut() const { return m_out; }       // from the bartender toward Teo

private:
    void say(const std::string& who, const std::string& text, float now);
    void shakeCup(Simulation& sim);
    void startHand(Simulation& sim);
    void endTurn(Simulation& sim);
    void endMatch(Simulation& sim, int winner, bool walked);
    int dayOf(const Simulation& sim) const;

    Phase m_phase = Phase::Away;
    bool m_hasCounter = false;
    glm::vec3 m_counter{0.0f}, m_across{1.0f, 0.0f, 0.0f}, m_out{0.0f, 0.0f, 1.0f};
    DiceHand m_dice{1, 2, 3, 4, 5};
    uint8_t m_held = 0, m_locked = 0;
    int m_shakes = 0, m_limit = 3, m_shooter = 0, m_firstShooter = 0;
    DiceRank m_target;
    int m_targetShakes = 0;
    std::array<int, 2> m_hands{0, 0};
    std::vector<int> m_stakes{5, 10, 20, 50};
    int m_pick = 0, m_cashOut = 0;
    int m_pot = 0, m_potDay = -1, m_lastShakeDay = -1;
    float m_cupTime = 0.0f, m_wait = 0.0f;
    bool m_demoGame = false;
    std::vector<DiceSound> m_sounds;
    std::string m_prompt, m_line;
    float m_lineTime = -100.0f;
    uint32_t m_seed = 1234;
};

} // namespace sandbox::activities
