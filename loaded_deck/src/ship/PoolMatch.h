#pragma once
// Sea rules: the Bellwether's own way of settling a game of pool.
//
// Fifteen balls, no order. What falls after your stroke is yours. What falls
// while nobody has struck belongs to the sea, and so does anything you sink
// along with the cue ball. A stroke is over when the balls lie still or eight
// seconds are up, whichever is first: late at night they never lie still. Sink
// one and you shoot again. Most balls when the cloth is bare takes the stakes;
// level, and everyone keeps his money.
#include "PoolSea.h"

#include <string>

namespace deck {

class PoolMatch {
public:
    static constexpr float kStroke = 8.0f; // seconds a stroke may run
    static constexpr float kClock = 25.0f; // seconds to take one
    enum class Phase { None, Aim, Run, Over };

    void start(uint32_t seed, int breaker);
    void stop() { m_phase = Phase::None; }
    void concede(int who); // the other one takes it
    void step(float dt, const glm::vec3& gravity);

    Phase phase() const { return m_phase; }
    bool on() const { return m_phase == Phase::Aim || m_phase == Phase::Run; }
    int turn() const { return m_turn; }      // 0 you, 1 him
    bool racked() const { return m_racked; } // the triangle's still round them
    bool inHand() const { return m_inHand; } // the cue ball is in the shooter's hand
    bool place(glm::vec2 p);                 // behind the string; false if it won't go there
    static glm::vec2 behindString(glm::vec2 p);
    void shoot(const SeaShot& s);
    float clock() const { return m_time; }  // seconds since the phase began
    float waited() const { return m_wait; } // of the shot clock

    int score(int who) const { return int(m_down[size_t(who)].size()); } // 0 you, 1 him, 2 the sea
    const std::vector<int>& down(int who) const { return m_down[size_t(who)]; }
    int winner() const; // 0, 1, or -1 for a draw; once it's over

    const SeaPool& table() const { return m_table; }
    // What has happened since last asked, for the sounds and the talk.
    std::vector<SeaEvent> takeEvents() { return std::exchange(m_events, {}); }
    std::string takeCall() { return std::exchange(m_call, {}); }

private:
    void pass(bool inHand);
    bool settled() const;

    SeaPool m_table;
    Phase m_phase = Phase::None;
    int m_turn = 0;
    bool m_racked = false, m_inHand = false, m_scratch = false;
    float m_time = 0.0f, m_wait = 0.0f;
    std::array<std::vector<int>, 3> m_down;
    std::vector<int> m_stroke; // sunk by this one
    std::vector<SeaEvent> m_events;
    std::string m_call;
    int m_gaveUp = -1;
};

} // namespace deck
