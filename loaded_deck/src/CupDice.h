#pragma once
// Two dice under a bamboo cup, for cho-han: thrown into the cup, clapped down on
// the mat, pushed and pulled three times, and left there while the room bets.
// They are real rigid bodies the whole time, so a train overhead really moves them.
#include "TableDice.h"

namespace deck {

// Mat space: x along the mat, y up from the cloth, +z toward the thrower.
class CupDice {
public:
    static constexpr float kSize = 0.015f; // 5 bu
    // The cup (tsubo) is a wicker bowl about the size of a tea bowl. These are its
    // insides; it stands mouth down, and its origin is the middle of the mouth.
    static constexpr float kMouth = 0.052f, kCrown = 0.034f, kHeight = 0.062f;

    enum class Phase { Idle, Shake, Covered, Lifting, Open };
    // What there is to hear. Needle: see setNeedles().
    struct Knock { enum class On { Mat, Cup, Die, Needle } on; float speed; glm::vec3 position; };

    CupDice();
    ~CupDice();

    void shake(Rng& rng);  // into the cup, down on the mat, and the three pushes
    void open();           // lift the cup; only once it's Covered
    // gravity: which way things fall (m/s^2). tremor: the mat's own acceleration, from trainShake().
    void step(float dt, const glm::vec3& gravity, const glm::vec3& tremor = glm::vec3(0.0f));

    Phase phase() const { return m_phase; }
    const Placed& cup() const { return m_cup; }
    const std::array<Placed, 2>& dice() const { return m_dice; }
    bool diceInHand() const { return m_phase == Phase::Shake && m_time < kInAir; } // dice() means nothing yet

    // Once Open. Before that nobody at the table may know them: don't show them.
    std::array<int, 2> faces() const { return m_faces; }
    bool counts() const { return m_counts; } // both flat on the mat; if not, throw again
    // How often a die has gone over onto another face while it lay covered.
    int shifts() const { return m_shifts; }

    // The old swindle (nakibari-iri): needles in the 1, 3 and 5 catch the cloth when one
    // of those faces is down, so the cup's push sounds different. One die scratching
    // means han; none or both means cho. It changes nothing about how they fall, and a
    // train after the last push can make a liar of it.
    void setNeedles(bool on) { m_needles = on; }

    std::vector<Knock> takeKnocks();

private:
    static constexpr float kInAir = 0.9f;
    struct World;
    void read();
    std::unique_ptr<World> m;
    Placed m_cup;
    std::array<Placed, 2> m_dice;
    std::array<int, 2> m_faces{1, 1}, m_known{0, 0};
    Phase m_phase = Phase::Idle;
    float m_time = 0.0f, m_still = 0.0f, m_left = 0.0f;
    int m_shifts = 0;
    bool m_counts = false, m_needles = false;
};

// How an electric train on the viaduct shakes the mat under it, `seconds` after its
// first axle: eight 20 m cars at 45 km/h, a thump for every axle over the rail joint.
// Under 0.4 nothing stirs; 0.6 rattles the dice about; at 0.9 a die goes over in about
// one throw in twenty, at 1 in most. A real viaduct passes on far less: this is for play.
glm::vec3 trainShake(float seconds, float strength);
float trainLasts();

} // namespace deck
