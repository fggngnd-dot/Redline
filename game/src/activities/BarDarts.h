#pragma once
// Darts in the bars (gigs J7): 301 double out against the regular at the oche
// (PlaceDesign's SpotKind::Dartboard), for money, the same way as the pool
// table (Pool.h).
//
//   * Walk up to the oche: E to play. W/S picks the stake, E to start.
//   * Teo's dart: a reticle on the board drifts with his hand (more as the
//     stakes and the nerves go up); A/D/W/S moves the aim, hold Shift to steady
//     it for a moment (breath held), Space throws. Three darts a visit.
//   * The regular throws at what DartsGame::plan says, with their scatter.
//   * F walks away (a game abandoned is a game lost).

#include "activities/Darts.h"

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

#include <string>
#include <vector>

namespace sandbox {
class PlaceSystem;
class Simulation;
} // namespace sandbox

namespace sandbox::activities {

struct DartsInput {
    bool act = false, leave = false, throwDart = false, steady = false;
    glm::vec2 move{0.0f}; // A/D/W/S
    int pick = 0;         // W/S: the stake (before the game)
};

struct StuckDart {
    glm::vec2 at{0.0f};   // on the board face (m)
    int player = 0;
    float flight = 0.0f;  // seconds since it left the hand (it flies for kFlight)
};

class BarDarts {
public:
    static constexpr float kFlight = 0.32f; // ~7 m/s over 2.37 m, a little arc
    enum class Phase { Away, Offer, Throw, Opponent, Result };

    void update(Simulation& sim, const PlaceSystem& places, const DartsInput& in, int cash, float dt);
    void demo(Simulation& sim, const PlaceSystem& places); // screenshots: a game, Teo to throw

    Phase phase() const { return m_phase; }
    bool playing() const { return m_phase == Phase::Throw || m_phase == Phase::Opponent || m_phase == Phase::Result; }
    bool atBoard() const { return m_phase != Phase::Away; }
    bool hasBoard() const { return m_hasBoard; }
    const DartsGame& game() const { return m_game; }
    int stake() const { return m_stakes[size_t(m_pick)]; }
    const std::string& opponent() const { return m_opponentName; }
    glm::vec2 reticle() const { return m_aim + m_sway; }
    const std::vector<StuckDart>& darts() const { return m_darts; }
    const std::string& prompt() const { return m_prompt; }
    const std::string& line() const { return m_line; }
    float lineTime() const { return m_lineTime; }
    int takeCash();
    // Sounds: a dart thudding into the board (+ where), since the last call.
    std::vector<glm::vec3> takeThuds();

    // The board's frame: its centre, and right/up/out of the face as world directions.
    glm::vec3 boardCentre() const { return m_board; }
    glm::mat3 boardFrame() const { return m_frame; }
    glm::vec3 oche() const { return m_oche; }
    glm::vec3 onBoard(glm::vec2 p, float out = 0.0f) const { return m_board + m_frame[0] * p.x + m_frame[1] * p.y + m_frame[2] * out; }

private:
    void say(const std::string& who, const std::string& text, float now);
    void land(Simulation& sim, glm::vec2 at);
    void endGame(Simulation& sim, int winner, bool walked);

    DartsGame m_game;
    Phase m_phase = Phase::Away;
    bool m_hasBoard = false;
    glm::vec3 m_board{0.0f}, m_oche{0.0f};
    glm::mat3 m_frame{1.0f};
    uint32_t m_opponentPed = 0;
    std::string m_opponentName;
    float m_oppScatter = 0.025f;
    std::vector<int> m_stakes{10, 20, 50, 100};
    int m_pick = 0, m_cashOut = 0;
    glm::vec2 m_aim{0.0f}, m_sway{0.0f};
    float m_swayTime = 0.0f, m_steady = 0.0f, m_wait = 0.0f;
    std::vector<StuckDart> m_darts;
    std::vector<glm::vec3> m_thuds;
    bool m_demoGame = false;
    std::string m_prompt, m_line;
    float m_lineTime = -100.0f;
    uint32_t m_seed = 77;
};

} // namespace sandbox::activities
