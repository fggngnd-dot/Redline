#pragma once
// A round of mini golf at Bogey Bay (gigs J8, the rules and ball in
// activities/MiniGolf.h): pay at the booth, nine holes, the card at the end.
//
// Keys: E at the booth to play ($8 a round), A/D aim, hold Space to draw the
// putter back (the meter swings up and back down: let go at the pace you
// want), F to walk off the course.

#include "activities/MiniGolf.h"

#include <glm/vec3.hpp>

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace sandbox {
class PlaceSystem;
class Simulation;
} // namespace sandbox

namespace sandbox::activities {

struct GolfInput {
    bool act = false, leave = false, swing = false; // swing: Space held
    float aim = 0.0f;                               // A/D: -1..1
};

struct GolfSound {
    enum class Kind { Putt, Rail, Cup, Splash } kind;
    glm::vec3 at;
    float strength = 1.0f;
};

class GolfRound {
public:
    enum class Phase { Away, Offer, Aim, Rolling, Holed, Card };
    static constexpr int kPrice = 8;

    void update(Simulation& sim, const PlaceSystem& places, const GolfInput& in, int cash, float dt);
    // --golf-demo H: on the tee of hole H (1-9), lined up.
    void demo(Simulation& sim, const PlaceSystem& places, int hole);

    Phase phase() const { return m_phase; }
    bool playing() const { return m_phase != Phase::Away && m_phase != Phase::Offer; }
    bool hasCourse() const { return m_hasCourse; }
    int holeIndex() const { return m_hole; }
    const GolfHole& hole() const { return golfCourse()[size_t(m_hole)]; }
    const GolfBall* ball() const { return m_ball.get(); }
    float aim() const { return m_aim; }
    float power() const { return m_power; }
    bool drawing() const { return m_drawing; }
    int strokes() const { return m_strokes[size_t(m_hole)]; }
    int strokesOn(int hole) const { return m_strokes[size_t(hole)]; }
    int total() const;
    int parSoFar() const;
    bool freeRound() const { return m_free; }
    float bridgeTime() const { return m_time; }
    const std::string& prompt() const { return m_prompt; }
    const std::string& line() const { return m_line; }
    float lineTime() const { return m_lineTime; }
    int takeCash();
    std::vector<GolfSound> takeSounds();

    // The course in the world.
    glm::vec3 toWorld(glm::vec2 holeLocal, float height = 0.0f) const;
    glm::vec3 courseX() const { return m_ux; }
    glm::vec3 courseY() const { return m_uy; }
    glm::vec3 boothAt() const { return m_booth; }

private:
    bool m_anywhere = false;
    void say(const std::string& text, float now);
    void startHole(Simulation& sim, int hole);
    void standAtBall(Simulation& sim);

    Phase m_phase = Phase::Away;
    bool m_hasCourse = false;
    glm::vec3 m_origin{0.0f}, m_ux{1.0f, 0.0f, 0.0f}, m_uy{0.0f, 0.0f, 1.0f}, m_booth{0.0f};
    int m_hole = 0;
    std::unique_ptr<GolfBall> m_ball;
    std::array<int, 9> m_strokes{};
    float m_aim = 0.0f, m_power = 0.0f, m_drawT = 0.0f, m_wait = 0.0f, m_time = 0.0f;
    bool m_drawing = false, m_free = false;
    int m_cashOut = 0;
    std::string m_prompt, m_line;
    float m_lineTime = -100.0f;
    std::vector<GolfSound> m_sounds;
};

} // namespace sandbox::activities
