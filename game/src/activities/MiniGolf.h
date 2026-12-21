#pragma once
// Mini golf (gigs J8): nine holes of adventure golf on outdoor carpet, with a
// real rolling ball.
//
//   * The ball: a regulation golf ball (42.67 mm), rolling (not sliding) on
//     outdoor turf carpet: a rolling resistance of about 0.055 g (a ball
//     putted at 1.83 m/s rolls about 3 m, a fast green), and 5/7 g sin(slope)
//     down any slope (a rolling ball's share of gravity).
//   * Rails: pressure-treated timber edging, the ball comes off with ~70% of
//     the speed across it and loses a little along it; bumper posts are springier.
//   * The cup: 108 mm (4.25 in). A ball dropping in over the middle has to be
//     doing under 1.31 m/s (B. W. Holmes, "Putting: How a golf ball and hole
//     interact", Am. J. Phys. 59, 1991); off-centre the window shrinks, and
//     faster than that it lips out, bent off line.
//   * Hazards: water (back to where it was struck, a stroke added), a lift
//     bridge over a moat that goes up and down, bumpers.
//
// Scoring: strokes per hole, six at most (then it's picked up and the hole
// scores 6); the card against par. A hole-in-one on the last hole plays the
// next round free.

#include <glm/vec2.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::activities {

struct GolfSpec {
    float ballR = 0.021335f;
    float cupR = 0.054f;
    float rolling = 0.055f * 9.81f;   // m/s^2 on the flat
    float captureSpeed = 1.31f;       // centred, m/s
    float wallE = 0.70f, wallSlide = 0.92f, bumperE = 0.85f;
    float maxPutt = 4.2f;             // m/s at full power
    int maxStrokes = 6;
};

struct GolfRect { glm::vec2 min{0.0f}, max{0.0f}; bool inside(glm::vec2 p) const { return p.x >= min.x && p.x <= max.x && p.y >= min.y && p.y <= max.y; } };
struct GolfWall { glm::vec2 a{0.0f}, b{0.0f}; };
struct GolfSlope { GolfRect r; float base = 0.0f; glm::vec2 grad{0.0f}; }; // height = base + grad . (p - r.min)
struct GolfBumper { glm::vec2 c{0.0f}; float r = 0.09f; };
struct GolfBridge { GolfRect deck; float period = 6.0f; }; // the deck is down (rollable) for the first half of each period

struct GolfHole {
    std::string name;
    int par = 2;
    glm::vec2 offset{0.0f}; // where the hole's local frame sits in the course
    glm::vec2 tee{0.0f}, cup{0.0f};
    std::vector<glm::vec2> outline; // the rails, counter-clockwise (local)
    std::vector<GolfWall> walls;    // extra rails inside it (local)
    std::vector<GolfSlope> slopes;
    std::vector<GolfRect> water;
    std::vector<GolfBumper> bumpers;
    std::vector<GolfBridge> bridges;
};

// The course: nine holes, laid out three by three in a 21 x 27 m yard (local metres, hole k at its offset).
const std::vector<GolfHole>& golfCourse();

struct GolfEvent {
    enum Kind { Wall, Bumper, Cup, LipOut, Water, Stop } kind = Stop;
    glm::vec2 at{0.0f};
    float strength = 0.0f;
};

// One hole being played: the ball, rolling.
class GolfBall {
public:
    explicit GolfBall(const GolfHole& hole, GolfSpec spec = {}) : m_hole(&hole), m_spec(spec), m_pos(hole.tee), m_rest(hole.tee) {}
    const GolfHole& hole() const { return *m_hole; }
    const GolfSpec& spec() const { return m_spec; }
    glm::vec2 position() const { return m_pos; }
    glm::vec2 velocity() const { return m_vel; }
    float height() const { return heightAt(m_pos); }
    float heightAt(glm::vec2 p) const;
    bool moving() const { return m_moving; }
    bool holed() const { return m_holed; }
    float time() const { return m_time; }
    void setTime(float t) { m_time = t; }
    bool bridgeDown(const GolfBridge& b) const;

    void strike(float angle, float speed); // angle: 0 = +y (down the hole), counter-clockwise
    // Advances `dt` seconds (fixed 2 ms steps). Returns what it hit.
    std::vector<GolfEvent> step(float dt);
    // Rolls until it stops, drops or goes in the water (for planning and checks); returns the events.
    std::vector<GolfEvent> settle(float maxSeconds = 30.0f);

private:
    void substep(float h, std::vector<GolfEvent>& ev);
    const GolfHole* m_hole;
    GolfSpec m_spec;
    glm::vec2 m_pos, m_vel{0.0f}, m_rest;
    bool m_moving = false, m_holed = false;
    float m_time = 0.0f;
};

// The best putt from where the ball lies (tries a fan of lines and paces, rolls each out): for the
// course pro's demo and the checks. `leave`: how far from the cup it ends (0 = holed).
struct GolfPlan {
    float angle = 0.0f, speed = 0.0f, leave = 1e9f;
};
GolfPlan planPutt(const GolfBall& ball);
// A human stroke of a planned putt: off line and off pace, less so the better they are (skill 0..1).
GolfPlan wobble(const GolfPlan& p, float skill, uint32_t seed);

} // namespace sandbox::activities
