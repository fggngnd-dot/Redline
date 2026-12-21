#pragma once
// Pool in the bars of Shy Town (gigs J7): the table in a place's game room
// (PlaceDesign's SpotKind::PoolTable), a regular hanging round it who'll play
// for money, and Teo at the cue.
//
//   * Walk up to the table: E to play. Up/Down picks the stake ($20 .. $250,
//     what's in the wallet); E racks them. The regular breaks or Teo does,
//     by a coin flip.
//   * Teo's shot: A/D aims (hold Shift for a fine aim), I/J/K/L puts english
//     on the cue ball (I follow, K draw, J/L side), hold Space for power (it
//     swings up and back) and let go to shoot. With ball in hand I/J/K/L
//     moves the cue ball and E sets it down. W/S picks the stake.
//   * The regular's shot: they walk round, line it up and shoot what
//     EightBall::plan picks, at their skill. The stake's skill goes up with it,
//     and a hustler plays a game down before showing what they've got.
//   * F walks away from the table (a game abandoned is a game lost).
//
// Pure game state stepped by the sandbox (main.cpp); PoolView draws it.

#include "activities/EightBall.h"

#include <glm/mat3x3.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox {
class PlaceSystem;
class Simulation;
} // namespace sandbox

namespace sandbox::activities {

struct PoolInput {
    bool act = false;       // E pressed
    bool leave = false;     // F pressed
    bool shootHeld = false; // Space held
    float aim = 0.0f;       // -1 .. 1: A/D
    bool fine = false;      // Shift: slow aim
    glm::vec2 english{0.0f}; // I/J/K/L: x side, y height
    int pick = 0;           // W/S: +1 / -1 (the stake)
};

struct PoolSound {
    enum class Kind : uint8_t { Cue, Balls, Cushion, Pocket, Rack } kind = Kind::Balls;
    glm::vec3 position{0.0f};
    float strength = 1.0f; // 0..1
};

class BarPool {
public:
    enum class Phase { Away, Offer, Aim, Rolling, Opponent, Result };

    // Finds the tables in the hand-built places; steps the game near Teo. `cash` is the wallet;
    // what's won and lost comes back through takeCash().
    void update(Simulation& sim, const PlaceSystem& places, const PoolInput& in, int cash, float dt);

    Phase phase() const { return m_phase; }
    bool playing() const { return m_phase != Phase::Away && m_phase != Phase::Offer; }
    bool atTable() const { return m_phase != Phase::Away; }
    const EightBall& game() const { return m_game; }
    int stake() const { return m_stakes[size_t(m_stakePick)]; }
    const std::string& opponent() const { return m_opponentName; }
    float power() const { return m_power; }        // 0..1 while Space is held
    bool charging() const { return m_charging; }
    float aimAngle() const { return m_aim; }       // PoolShot angle, table space
    glm::vec2 english() const { return m_english; } // side, height (-1..1)
    float opponentAim() const { return m_oppShot.angle; }
    bool opponentLining() const { return m_phase == Phase::Opponent; }
    const std::string& prompt() const { return m_prompt; }
    const std::string& line() const { return m_line; }  // what was last said or called
    float lineTime() const { return m_lineTime; }
    int wins() const { return m_wins; }
    int losses() const { return m_losses; }

    // The table's frame in the world: its centre at cloth height, and the axes
    // (x across the table, y along it, z up) as world directions.
    glm::vec3 centre() const { return m_centre; }
    glm::mat3 frame() const { return m_frame; }
    glm::vec3 toWorld(glm::vec2 t, float above = 0.0f) const;
    glm::vec3 dirToWorld(glm::vec2 d) const;
    bool hasTable() const { return m_hasTable; }

    // Money (+ won, - lost) since the last call, and the sounds this step.
    int takeCash();
    // Screenshots and checks (--pool-demo): a game with the nearest table's regular, Teo to break.
    void demo(Simulation& sim, const PlaceSystem& places);
    std::vector<PoolSound> takeSounds();

private:
    void say(const std::string& who, const std::string& text, float time);
    void begin(Simulation& sim);
    void finishShot(Simulation& sim);
    void endGame(Simulation& sim, int winner, bool walked);
    void placeTeo(Simulation& sim) const;
    void moveOpponent(Simulation& sim, float angle) const;

    EightBall m_game;
    Phase m_phase = Phase::Away;
    bool m_hasTable = false;
    glm::vec3 m_centre{0.0f};
    glm::mat3 m_frame{1.0f};
    uint32_t m_opponentPed = 0;
    std::string m_opponentName;
    float m_skill = 0.6f;
    bool m_hustler = false;
    bool m_demo = false, m_demoGame = false;
    int m_gamesWithThem = 0;
    std::vector<int> m_stakes{20, 50, 100, 250};
    int m_stakePick = 0;
    int m_cashOut = 0;
    float m_aim = 0.0f;
    glm::vec2 m_english{0.0f};
    float m_power = 0.0f, m_powerTime = 0.0f;
    bool m_charging = false;
    float m_wait = 0.0f;
    PoolShot m_oppShot;
    bool m_oppPlanned = false;
    std::string m_prompt, m_line;
    float m_lineTime = -100.0f;
    int m_wins = 0, m_losses = 0;
    uint32_t m_seed = 1;
    int m_lastEvent = 0;
    std::vector<PoolSound> m_sounds;
};

} // namespace sandbox::activities
