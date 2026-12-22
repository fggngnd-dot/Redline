#pragma once

#include <redline/Window.h>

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
class Script {
public:
    explicit Script(const std::string& text);
    // Each frame, before the window reads its input. Gives the picture to take, or "".
    std::string step(redline::Window& window, float dt);
    bool done() const { return m_at >= m_steps.size(); }
    const std::string& problem() const { return m_problem; }

private:
    struct Step {
        std::string text;
        std::vector<int> down;
        glm::vec2 turn{0.0f}, cursor{-1.0f};
        std::string snap;
        float lasts = 0.0f; // 0: a tap
    };
    std::vector<Step> m_steps;
    std::string m_problem;
    size_t m_at = 0;
    float m_for = 0.0f;
    int m_frame = 0;
    glm::vec2 m_cursor{0.5f};
};

} // namespace deck
