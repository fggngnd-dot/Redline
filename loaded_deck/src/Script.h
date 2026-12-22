#pragma once

#include <redline/Window.h>

#include <functional>
#include <string>
#include <vector>

namespace deck {

// Plays the game by itself in a hidden test run, through the same keys and mouse a
// person uses. A script is steps with ';' between them:
//   E            tap a key (A-Z, 0-9, Space, Shift, Left, Right, Up, Down, Esc)
//   W+Shift=2.5  hold keys for that many seconds
//   turn=90      look that many degrees to the right    tilt=-10  up or down
//   click=x,y    click there (0..1 across and down the window); rclick, point: likewise
//   wait=1       let the game run
//   snap=a.bmp   take a picture
//   go=bar       walk there, with the same keys: a name (Script::Sense::find) or x,z where you are
//   drive=pier   the same at the wheel: along the streets, on the left, braking for what's ahead
//   hour=23.5    put the clock on to then
// go and drive give up, and the test fails, if they can't get there.
class Script {
public:
    // What go and drive steer by.
    struct Sense {
        glm::vec2 at{0.0f}, ahead{0.0f, -1.0f}; // you and where you look; at the wheel, the car and its nose
        float speed = 0.0f, gap = 1e9f;         // metres a second forward, and metres to whatever is in front
        std::string whom;                       // and what it is doing
        bool driving = false, street = true, offered = false, busy = false; // busy: on the launch, wait; offered: E would do something here
        std::function<bool(const std::string&, glm::vec2&)> find; // a place by name, in the frame `at` is in
        std::function<std::vector<glm::vec2>(glm::vec2, glm::vec2, bool)> route; // by street: from, to, at the wheel
    };
    explicit Script(const std::string& text);
    // Each frame, before the window reads its input. Gives the picture to take, or "".
    std::string step(redline::Window& window, float dt, const Sense& you, float& hour);
    bool done() const { return m_at >= m_steps.size(); }
    const std::string& problem() const { return m_problem; }
    std::string doing() const { return done() ? "" : m_steps[m_at].text; }

private:
    enum class Kind { Keys, Go, Drive, Hour };
    struct Step {
        Kind kind = Kind::Keys;
        std::string text;
        std::vector<int> down;
        glm::vec2 turn{0.0f}, cursor{-1.0f};
        std::string snap;
        float lasts = 0.0f; // 0: a tap
        std::string where;
    };
    bool travel(const Step& s, float dt, const Sense& you, redline::PretendInput& in); // true: there, or given up
    std::vector<Step> m_steps;
    std::string m_problem;
    size_t m_at = 0;
    float m_for = 0.0f;
    int m_frame = 0;
    glm::vec2 m_cursor{0.5f};
    std::vector<glm::vec2> m_way; // the journey, and how far along it
    size_t m_next = 0;
    float m_still = 0.0f, m_dodge = 0.0f, m_side = 1.0f;
    glm::vec2 m_was{0.0f};
    int m_stuck = 0;
};

} // namespace deck
