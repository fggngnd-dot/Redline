#pragma once
// Bags (cornhole), as played in every Shy Town backyard, beer garden and
// beach (gigs J8): two boards 27 ft apart, four bags a side, to 21.
//
//   * A board (ACL regulation): 24" x 48" (0.61 x 1.22 m) of smooth plywood,
//     the front edge 3-4" off the ground, the back 12", so the deck slopes
//     about 10 degrees; a 6" hole centred 9" from the top. The front edges are
//     27 ft (8.23 m) apart.
//   * A bag: 6" x 6", about 16 oz (0.45 kg) of resin pellets. One side "slick",
//     one "sticky": thrown slick side down it slides further on the deck.
//   * A throw: from beside the board, released at about hip height; the bag
//     flies (a little air drag), and where it first touches decides a lot:
//     straight into the hole (an "airmail") scores 3; onto the deck it gives up
//     most of its fall (the pellets soak it up) and slides on up the slope,
//     slowing with friction and gravity, perhaps over the hole's lip and in; a
//     bag that touches the ground first is dead (it's taken off even if it
//     bounces up onto the board). Bags on the deck push each other along
//     (soft, nearly dead hits), so a bag in front of the hole is a blocker, and
//     a well-thrown push shot knocks the one in front into the hole.
//   * Scoring: 3 in the hole, 1 on the board; cancellation scoring (only the
//     difference counts each inning); first to 21 at the end of an inning.
//
// Pure: physics, rules and the computer player, checked by RedlinePoolChecks.

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::activities {

struct CornholeSpec {
    float boardWidth = 0.6096f, boardLength = 1.2192f;
    float frontHeight = 0.0889f, backHeight = 0.3048f;
    float holeRadius = 0.0762f, holeFromTop = 0.2286f;
    float distance = 8.2296f;     // front edge to front edge
    float bagSize = 0.1524f, bagMass = 0.45f;
    float slickFriction = 0.32f;  // sliding friction on the deck, slick side down
    float stickyFriction = 0.55f;
    float landKeep = 0.33f;       // of the along-deck speed a bag keeps when it lands (the pellets soak the rest):
                                  // a flat slide lands ~1 ft short and slides about that far
    float releaseHeight = 0.95f;  // hip height
    float drag = 0.012f;          // 1/m: quadratic drag (0.5 rho Cd A / m)
};

// The target board in its own frame: x across (-w/2..w/2), s up the deck from the front edge (0..L),
// and the world for the flight: x across, y up from the ground, z toward the board's front edge, which
// is at z = spec.distance (the throw starts beside the other board, at z = 0).
struct Bag {
    glm::vec2 deck{0.0f};  // on the deck (x, s)
    glm::vec2 vel{0.0f};   // along the deck (m/s)
    glm::vec3 pos{0.0f}, v{0.0f}; // in flight (world)
    int player = 0;
    enum class State { Flying, Sliding, Resting, InHole, Dead } state = State::Flying;
    bool slick = true;
};

struct CornholeThrow {
    float x = 0.0f;        // where it's aimed to land, across the deck
    float s = 0.55f;       // and up it (from the front edge); a point past the end aims beyond
    float arc = 0.6f;      // launch angle (radians): ~0.6 a normal slide, 0.9+ an airmail lob
    bool slick = true;
    float release = 0.35f; // the hand's offset across from the board's centre line
};

struct CornholeEvent {
    enum Kind { Land, Thud, Hole, Ground } kind;
    glm::vec3 at;
    float strength;
};

class CornholeBoard {
public:
    explicit CornholeBoard(CornholeSpec spec = {}) : m_spec(spec) {}
    const CornholeSpec& spec() const { return m_spec; }
    std::vector<Bag>& bags() { return m_bags; }
    const std::vector<Bag>& bags() const { return m_bags; }
    void clear() { m_bags.clear(); }
    // Throw a bag: the launch speed is solved so the bag would land on (x, s) in still air (the drag is
    // then made up for), so a throw "at" a spot lands there when nothing gets in the way.
    void toss(int player, const CornholeThrow& t);
    void step(float dt, std::vector<CornholeEvent>* events = nullptr);
    bool moving() const;
    void settle(float maxTime = 10.0f);
    // The deck: world point of (x, s), its height, the slope.
    glm::vec3 deckToWorld(glm::vec2 d) const;
    float deckHeight(float s) const;
    float slope() const;
    glm::vec2 hole() const { return {0.0f, m_spec.boardLength - m_spec.holeFromTop}; }
    int pointsOf(const Bag& b) const; // 3, 1 or 0
    // The inning's score: the difference, to the player ahead (player -1: a wash).
    void inningScore(int& player, int& points) const;
    // The speed that lands a bag on (x, s) at `arc` (the toss uses it; the checks too).
    glm::vec3 launchFor(const CornholeThrow& t) const;

private:
    void land(Bag& b, std::vector<CornholeEvent>* ev);
    CornholeSpec m_spec;
    std::vector<Bag> m_bags;
};

class CornholeGame {
public:
    static constexpr int kTarget = 21, kPerSide = 4;
    void start(int first);
    CornholeBoard& board() { return m_board; }
    const CornholeBoard& board() const { return m_board; }
    int turn() const { return m_turn; }
    int score(int p) const { return m_score[size_t(p)]; }
    int left(int p) const { return m_left[size_t(p)]; }
    int inning() const { return m_inning; }
    bool over() const { return m_winner >= 0; }
    int winner() const { return m_winner; }
    bool inningDone() const { return m_left[0] == 0 && m_left[1] == 0; }
    std::string afterThrow();
    void nextInning();
    CornholeThrow plan(float skill, uint32_t seed) const;
    static CornholeThrow wobble(CornholeThrow t, float skill, uint32_t seed);

private:
    CornholeBoard m_board;
    std::array<int, 2> m_score{0, 0}, m_left{kPerSide, kPerSide};
    int m_turn = 0, m_first = 0, m_inning = 0, m_winner = -1;
};

} // namespace sandbox::activities
