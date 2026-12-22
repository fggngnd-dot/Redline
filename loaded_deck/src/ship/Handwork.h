#pragma once
// What a dealer's hands are doing. The tables call out what happens at them as
// sounds (Night::cues); the hands follow: a card out of the shoe, a losing bet
// drawn in, the ball sent round the track. In between they rest the way
// croupiers' do. Places are in the table's frame. docs/ROOM.md has the sources.
#include "../Core.h"

#include <redline/anim/Skeleton.h>

#include <array>
#include <deque>
#include <string>

namespace deck {

class Handwork {
public:
    enum class Post { None, Wheel, Cards, Stick, Base }; // Base: the craps dealer who pays one end
    Handwork() = default;
    Handwork(Post post, glm::vec2 stand, uint32_t seed); // stand: their feet, table frame

    using Grip = redline::anim::Grip;
    struct Side {
        glm::vec3 at{0.0f};  // where the working part of the hand is
        float palm = 0.0f;   // 0 down, 1 facing the other hand, 2 up
        float in = 0.0f;     // the fingers turned this far (radians) toward the other hand
        Grip grip = Grip::Relaxed;
        float down = -1.0f;  // the back of the hand slopes this much (radians); below 0: as suits the grip
    };
    struct Beat {
        float seconds = 1.0f;
        Side side[2];        // left, right
        float lift = 0.0f;   // up and over on the way
        glm::vec3 tip{0.0f}; // of the stick
    };

    void listen(const std::string& sound, const glm::vec3& at);
    void step(float dt, bool guest); // guest: you're sitting here
    void showEmpty();                // both hands out, palms, then backs: before leaving a table
    bool busy() const { return !m_beats.empty(); }

    Post post() const { return m_post; }
    glm::vec2 stand() const { return m_stand; }
    const redline::anim::HandGrips& grips() const { return m_grips; } // the fingers, easing from one hold to the next
    struct Reach { glm::vec3 pad{0.0f}; std::array<glm::vec3, 5> tips{}; }; // from the wrist, in a 1.78 m person's left hand
    const Reach& reach(int i) const { return m_reach[i]; }                  // the part that does the work, and the fingertips
    float felt() const; // nothing of the hand goes below this
    const Side& side(int i) const { return m_now.side[i]; }
    const glm::vec3& tip() const { return m_now.tip; }
    const glm::vec3& look() const { return m_look; }

private:
    Beat rest(int which) const;
    void then(Beat b);
    void both(float seconds, const Side& left, const Side& right, float lift = 0.0f);
    void interrupt();
    void cards(const std::string& sound, const glm::vec3& at);
    void wheel(const std::string& sound);
    void craps(const std::string& sound, const glm::vec3& at);

    Post m_post = Post::None;
    glm::vec2 m_stand{0.0f};
    Rng m_rng{1};
    Beat m_now, m_from;
    std::deque<Beat> m_beats;
    redline::anim::HandGrips m_grips;
    Reach m_reach[2];
    float m_t = 0.0f, m_idle = 3.0f;
    float m_wave = -1.0f, m_out = -1.0f; // until "no more bets"; since then
    bool m_guest = false, m_live = false; // live: a hand's been dealt, or the dice thrown, and not yet settled
    glm::vec3 m_look{0.0f};
};

} // namespace deck
