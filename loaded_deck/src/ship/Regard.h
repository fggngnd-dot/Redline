#pragma once
// What the room makes of you: a run of luck draws people, a bad one clears
// the rail. It outlasts the table you made it at, so the next has heard.
// No outcome depends on it: it only says how people behave.

namespace deck {

class Regard {
public:
    enum class Moment { Nothing, Win, GoodWin, BigWin, Loss, BadLoss };
    // A bet settled: what you won (+) or lost (-), and the table's limit then.
    Moment result(int gain, int limit);
    void step(float dt, bool playing);
    float buzz() const { return m_buzz; }   // -1 the plague .. 1 the talk of the ship
    int streak() const { return m_streak; } // wins running, or losses (-)
    int onlookers(int most) const;          // how many want to watch
    bool shunned() const { return m_buzz < -0.45f; }
    void set(float buzz, int streak) { m_buzz = buzz; m_streak = streak; } // for pictures and tests

private:
    float m_buzz = 0.0f;
    int m_streak = 0;
};

} // namespace deck
