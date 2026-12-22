#pragma once
// Pool on a table that won't keep still.
//
// The physics is Redline's bar table (game/src/activities/PoolPhysics.h: Marlow,
// Alciatore, Mathavan) with gravity let loose: it may point any way, and turns
// as she rolls. A ball on the slope is pulled by the part of gravity that lies
// in the cloth. The cloth grips, so a rolling ball takes 5/7 of that pull and
// the rest goes into its spin. A ball at rest stays put until the pull beats the
// nap: on the heavy wool cloth of the day, a little over one degree.
//
// Table frame: metres, x across, y up, z along; the cloth at y = 0. You break
// from the +z end. Positions on the cloth are (x, z).
#include "../Core.h"

#include <array>
#include <utility>
#include <vector>

namespace deck {

struct SeaBall {
    glm::vec2 pos{0.0f}, vel{0.0f};
    glm::vec3 spin{0.0f}; // rad/s, table frame
    bool on = true;
};

struct SeaShot {
    glm::vec2 dir{0.0f, -1.0f}; // where the cue points
    float speed = 3.0f;         // m/s off the tip: 1 soft, 3 firm, 7 a break
    float side = 0.0f, height = 0.0f; // where the tip lands, -1..1: right english, follow
};

struct SeaEvent {
    enum class Kind { Click, Cushion, Pocket } kind;
    int ball, other; // the other ball, or the pocket
    float speed;
    glm::vec2 at;
};

class SeaPool {
public:
    static constexpr int kBalls = 16, kPockets = 6;
    static constexpr float kWidth = 0.9906f, kLength = 1.9812f; // 39 x 78 in, nose to nose
    static constexpr float kR = 0.028575f;                      // 2 1/4 in balls
    static constexpr float kRoll = 0.014f; // rolling resistance: napped wool (a modern worsted cloth is 0.010)
    static constexpr float kSlide = 0.2f;
    static constexpr float kCornerMouth = 0.1207f, kSideMouth = 0.1334f;

    SeaPool();
    std::array<SeaBall, kBalls>& balls() { return m_balls; }
    const std::array<SeaBall, kBalls>& balls() const { return m_balls; }

    void rack(uint32_t seed); // fifteen on the foot spot, the cue ball behind the string
    void strike(const SeaShot& shot);
    void step(float dt, const glm::vec3& gravity); // table frame, m/s^2
    bool still() const;
    int left() const; // object balls on the cloth

    bool clear(glm::vec2 p, int except = 0) const; // room for a ball there
    static glm::vec2 pocket(int i);
    static glm::vec2 footSpot() { return {0.0f, -kLength * 0.25f}; }
    static glm::vec2 headSpot() { return {0.0f, kLength * 0.25f}; }
    static float restingLean(); // at which a ball lying still starts to roll, radians

    std::vector<SeaEvent> takeEvents() { return std::exchange(m_events, {}); }
    bool quiet = false; // no events: for trying shots out

    // Where the cue ball would run until it touched something: the sighting line.
    struct Sight {
        std::vector<glm::vec2> path;
        int hits = -1;
        glm::vec2 end{0.0f};
    };
    Sight sight(const SeaShot& shot, const glm::vec3& gravity) const;

private:
    void substep(float h, const glm::vec3& g);
    void roll(SeaBall& b, float h, const glm::vec3& g) const;
    bool cushions(SeaBall& b, int index);
    void collide(int i, int j);
    bool drops(const SeaBall& b, int& pocket) const;
    void event(SeaEvent::Kind k, int a, int b, float speed, glm::vec2 at);

    std::array<SeaBall, kBalls> m_balls{};
    std::vector<SeaEvent> m_events;
    float m_owed = 0.0f;
};

// What he means to do: the ball, the pocket, and how to hit it.
struct SeaPlan {
    SeaShot shot;
    int ball = -1, pocket = -1;
    float lead = 0.0f;     // radians off the plain line, for the slope
    glm::vec2 cueAt{0.0f}; // ball in hand: where he puts it
    float worth = 0.0f;
};
// Tries shots out on a copy of the table. inHand: may place the cue ball first.
SeaPlan planShot(const SeaPool& table, const glm::vec3& gravity, bool inHand, uint32_t seed);
// The line for a ball and pocket from where they lie now (the ghost ball), turned by lead.
glm::vec2 lineFor(const SeaPool& table, int ball, int pocket, float lead);

} // namespace deck
