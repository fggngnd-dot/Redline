#pragma once
// Table shuffleboard in the bars (gigs J7): Teo against the regular at the
// board (PlaceDesign's SpotKind::Shuffleboard), first to 15, for money.
//
//   * Walk up to the board's end: E to play, W/S picks the stake, E to start.
//   * Teo's shot: A/D slides his hand across the board for the lane, W/S angles
//     the line a touch, hold Space and let go: the swing of the arm (the power
//     meter) sets the speed. The weight slides on the beads, the crown pulls it
//     off line near the edges, and it can knock others off.
//   * The regular shoots what ShuffleGame::plan finds, with a hand as steady as
//     the stake is high. After eight weights the round is scored and play turns
//     round to the other end of the board.
//   * F walks away (a game abandoned is a game lost).

#include "activities/Shuffleboard.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <string>
#include <vector>

namespace sandbox {
class PlaceSystem;
class Simulation;
} // namespace sandbox

namespace sandbox::activities {

struct ShuffleInput {
    bool act = false, leave = false, shoot = false; // shoot: Space held
    glm::vec2 move{0.0f};                            // A/D lane, W/S line
    int pick = 0;                                    // W/S: the stake (before the game)
};

struct ShuffleSound {
    enum class Kind { Slide, Clack, Gutter } kind;
    glm::vec3 at;
    float strength;
};

class BarShuffle {
public:
    static constexpr float kSurface = 0.79f; // the playfield's height (31")
    enum class Phase { Away, Offer, Aim, Sliding, Opponent, Tally, Result };

    void update(Simulation& sim, const PlaceSystem& places, const ShuffleInput& in, int cash, float dt);
    void demo(Simulation& sim, const PlaceSystem& places); // screenshots: a game, Teo to shoot

    Phase phase() const { return m_phase; }
    bool playing() const { return m_phase != Phase::Away && m_phase != Phase::Offer; }
    bool atBoard() const { return m_phase != Phase::Away; }
    bool hasBoard() const { return m_hasBoard; }
    const ShuffleGame& game() const { return m_game; }
    int stake() const { return m_stakes[size_t(m_pick)]; }
    const std::string& opponent() const { return m_opponentName; }
    const std::string& prompt() const { return m_prompt; }
    const std::string& line() const { return m_line; }
    float lineTime() const { return m_lineTime; }
    float power() const { return m_power; }
    bool charging() const { return m_charging; }
    float powerFor3s() const; // where on the meter a weight stops in the 3s
    ShuffleShot aim() const { return m_aim; }
    int takeCash();
    std::vector<ShuffleSound> takeSounds();

    // Board space (x across, y down the board from this round's shooting end) to the world.
    glm::vec3 toWorld(glm::vec2 p, float above = 0.0f) const;
    glm::vec3 axis() const { return m_axis * end(); }  // down the board, this round
    glm::vec3 across() const { return m_right * end(); }
    glm::vec3 centre() const { return m_centre; }
    glm::vec3 shooterSpot() const;

private:
    float end() const { return m_game.round() % 2 == 0 ? 1.0f : -1.0f; }
    void say(const std::string& who, const std::string& text, float now);
    void fire(Simulation& sim, int player, const ShuffleShot& s);
    void settled(Simulation& sim);
    void endGame(Simulation& sim, int winner, bool walked);

    ShuffleGame m_game;
    Phase m_phase = Phase::Away;
    bool m_hasBoard = false;
    glm::vec3 m_centre{0.0f}, m_axis{0.0f, 0.0f, 1.0f}, m_right{1.0f, 0.0f, 0.0f};
    uint32_t m_opponentPed = 0;
    std::string m_opponentName;
    float m_skill = 0.5f;
    std::vector<int> m_stakes{10, 20, 50, 100};
    int m_pick = 0, m_cashOut = 0;
    ShuffleShot m_aim;
    float m_power = 0.0f, m_powerTime = 0.0f, m_wait = 0.0f;
    bool m_charging = false;
    std::vector<ShuffleSound> m_sounds;
    std::vector<ShuffleEvent> m_events;
    bool m_demoGame = false;
    std::string m_prompt, m_line;
    float m_lineTime = -100.0f;
    uint32_t m_seed = 91;
};

} // namespace sandbox::activities
