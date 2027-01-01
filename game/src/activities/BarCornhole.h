#pragma once
// Bags at the beer garden (gigs J8): Teo against a regular on one of the lanes
// (PlaceDesign's SpotKind::Cornhole), singles, to 21, for money.
//
//   * Walk up to the near board: E to play, W/S the stake, E to start.
//   * Teo's toss: A/D/W/S moves where he means to land it on the far board,
//     Q flips between a flat slide and a high airmail lob, R turns the bag
//     sticky side down or slick; hold Space and let go at the top of the swing
//     (the meter): early or late and it lands short or long.
//   * The regular tosses what CornholeGame::plan finds, steadier as the stakes
//     go up. After four bags each the inning is scored (cancellation), and the
//     two of them walk down and throw back the other way.
//   * F walks away (a game abandoned is a game lost).

#include "activities/Cornhole.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <string>
#include <vector>

namespace sandbox {
class PlaceSystem;
class Simulation;
} // namespace sandbox

namespace sandbox::activities {

struct CornholeInput {
    bool act = false, leave = false, toss = false; // toss: Space held
    bool lob = false, flip = false;                 // Q, R pressed
    glm::vec2 move{0.0f};                           // A/D across, W/S along
    int pick = 0;
};

struct CornholeSound {
    enum class Kind { Board, Hole, Ground } kind;
    glm::vec3 at;
    float strength;
};

class BarCornhole {
public:
    enum class Phase { Away, Offer, Aim, Flying, Opponent, Tally, Result };

    void update(Simulation& sim, const PlaceSystem& places, const CornholeInput& in, int cash, float dt);
    void demo(Simulation& sim, const PlaceSystem& places);

    Phase phase() const { return m_phase; }
    bool playing() const { return m_phase != Phase::Away && m_phase != Phase::Offer; }
    bool atLane() const { return m_phase != Phase::Away; }
    bool hasLane() const { return m_hasLane; }
    const CornholeGame& game() const { return m_game; }
    int stake() const { return m_stakes[size_t(m_pick)]; }
    const std::string& opponent() const { return m_opponentName; }
    const std::string& prompt() const { return m_prompt; }
    const std::string& line() const { return m_line; }
    float lineTime() const { return m_lineTime; }
    float power() const { return m_power; }
    bool charging() const { return m_charging; }
    const CornholeThrow& aim() const { return m_aim; }
    float flightTime() const { return m_flight; }
    int takeCash();
    std::vector<CornholeSound> takeSounds();

    // Lane space (the physics' world: x across, y up, z from the thrower's foul line toward the target
    // board) to the world, for this inning's direction; and each board's frame.
    glm::vec3 toWorld(const glm::vec3& p) const;
    glm::vec3 axis() const { return m_axis * end(); }
    glm::vec3 across() const { return m_right * end(); }
    glm::vec3 centre() const { return m_centre; }
    float end() const { return m_game.inning() % 2 == 0 ? 1.0f : -1.0f; }

private:
    void say(const std::string& who, const std::string& text, float now);
    void fire(int player, const CornholeThrow& t);
    void settled(Simulation& sim);
    void endGame(Simulation& sim, int winner, bool walked);

    CornholeGame m_game;
    Phase m_phase = Phase::Away;
    bool m_hasLane = false;
    glm::vec3 m_centre{0.0f}, m_axis{0.0f, 0.0f, 1.0f}, m_right{1.0f, 0.0f, 0.0f};
    uint32_t m_opponentPed = 0;
    std::string m_opponentName;
    float m_skill = 0.5f;
    std::vector<int> m_stakes{10, 20, 50, 100};
    int m_pick = 0, m_cashOut = 0;
    CornholeThrow m_aim;
    float m_power = 0.0f, m_powerTime = 0.0f, m_wait = 0.0f, m_flight = 0.0f;
    bool m_charging = false;
    std::vector<CornholeSound> m_sounds;
    std::vector<CornholeEvent> m_events;
    bool m_demoGame = false;
    std::string m_prompt, m_line;
    float m_lineTime = -100.0f;
    uint32_t m_seed = 4321;
};

} // namespace sandbox::activities
