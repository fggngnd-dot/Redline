#pragma once
// Table shuffleboard in the bars (gigs J7): a 22 ft hardwood board sprinkled
// with silicone beads ("shuffleboard wax"), four weights a side, played to 15.
//
//   * The board: 6.706 m (22 ft) of playing field, 0.508 m (20") wide, with a
//     gutter (the alley) down each side and off each end. A slight crown (what
//     the climate adjusters under the board set) makes a weight sent down near
//     an edge drift an inch or so toward it over the length of the board.
//   * The weights: 2 5/16" (58.7 mm) across, ~350 g, a steel base under a
//     coloured cap: red for Teo, blue for the house.
//   * Sliding: the beads roll under the weight, so it slows nearly evenly
//     (effective friction ~0.035). Weights hit each other almost elastically
//     (equal masses: a full hit stops the shooter dead and sends the struck one on).
//   * Scoring, from the far end: past the foul line (6 ft from the end) = 1,
//     past the 2 line (12") = 2, past the 3 line (6") = 3, hanging over the end
//     = 4. A weight scores a zone only once it is wholly over the line. A weight
//     that doesn't reach the far foul line, or drops into the alley, is dead.
//   * A round: players alternate, eight weights; then only the player with the
//     weight furthest down scores, every one of their weights beyond the
//     opponent's best. The scorer shoots first next round (the other gets the
//     hammer, the last shot), and play turns round to the other end.
//
// Pure: physics, rules and the house player, checked by RedlinePoolChecks.

#include <glm/vec2.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::activities {

struct ShuffleSpec {
    float length = 6.706f;      // 22 ft playing field
    float width = 0.508f;       // 20"
    float radius = 0.02935f;    // 2 5/16" weight
    float friction = 0.035f;    // effective sliding friction on the beads
    float restitution = 0.9f;   // weight on weight
    float crown = 0.00004f;     // the crown's effective height (the beads soak up most of the real ~0.5 mm)
    float releaseY = 0.25f;     // where the weight leaves the hand (from the shooter's end)
    float foul = 1.8288f;       // the foul line, 6 ft from the far end
    float line2 = 0.3048f, line3 = 0.1524f;
};

struct Weight {
    glm::vec2 p{0.0f}, v{0.0f}; // x across (-w/2..w/2), y down the board from the shooter's end
    int player = 0;
    bool live = false, moving = false;
};

struct ShuffleEvent {
    enum Kind { Clack, Drop, Stop } kind;
    glm::vec2 at;
    float strength;
};

struct ShuffleShot {
    float x = 0.0f;     // release lane
    float angle = 0.0f; // radians off straight down the board (+ toward +x)
    float speed = 1.9f; // m/s
};

class ShuffleBoard {
public:
    explicit ShuffleBoard(ShuffleSpec spec = {}) : m_spec(spec) {}
    const ShuffleSpec& spec() const { return m_spec; }
    std::vector<Weight>& weights() { return m_weights; }
    const std::vector<Weight>& weights() const { return m_weights; }
    void clear() { m_weights.clear(); }
    void shoot(int player, const ShuffleShot& shot);
    void step(float dt, std::vector<ShuffleEvent>* events = nullptr);
    bool moving() const;
    // Settle everything (the AI's look ahead), at most `maxTime` s.
    void settle(float maxTime = 30.0f);
    // A weight short of the far foul line comes off the board.
    void sweepShort();
    int zoneOf(const Weight& w) const; // 0..4
    // The speed that slides a weight from the release to `y` (ignoring the crown).
    float speedFor(float y) const;
    // Who scores the round and how much (as the board stands).
    void roundScore(int& player, int& points) const;

private:
    ShuffleSpec m_spec;
    std::vector<Weight> m_weights;
};

class ShuffleGame {
public:
    static constexpr int kTarget = 15, kPerSide = 4;
    void start(int firstShooter);
    ShuffleBoard& board() { return m_board; }
    const ShuffleBoard& board() const { return m_board; }
    int turn() const { return m_turn; }
    int score(int p) const { return m_score[size_t(p)]; }
    int left(int p) const { return m_left[size_t(p)]; }
    int round() const { return m_round; } // even rounds shoot one way, odd the other
    bool over() const { return m_winner >= 0; }
    int winner() const { return m_winner; }
    bool hammer(int p) const; // shoots last this round
    // After the shot has settled: sweep, pass the turn, score a finished round. Returns a line to say.
    std::string afterShot();
    bool roundDone() const { return m_left[0] == 0 && m_left[1] == 0; }
    // After a scored round has been looked at: the weights come back, play turns round.
    void nextRound();
    // The house player's shot (skill 0..1), planned by sliding candidates on copies of the board.
    ShuffleShot plan(float skill, uint32_t seed) const;
    // A hand's error on a shot: speed, lane and line (sigma grow as skill falls).
    static ShuffleShot wobble(ShuffleShot s, float skill, uint32_t seed);

private:
    ShuffleBoard m_board;
    std::array<int, 2> m_score{0, 0}, m_left{kPerSide, kPerSide};
    int m_turn = 0, m_first = 0, m_round = 0, m_winner = -1;
};

} // namespace sandbox::activities
