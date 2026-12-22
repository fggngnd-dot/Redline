#include "Script.h"

#include <redline/Log.h>

#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace deck {

namespace {
int code(const std::string& name)
{
    using redline::Key;
    if (name.size() == 1 && ((name[0] >= 'A' && name[0] <= 'Z') || (name[0] >= '0' && name[0] <= '9')))
        return name[0];
    const std::pair<const char*, Key> named[] = {{"Space", Key::Space}, {"Shift", Key::LeftShift}, {"Left", Key::Left}, {"Right", Key::Right},
                                                 {"Up", Key::Up},       {"Down", Key::Down},       {"Esc", Key::Escape}};
    for (const auto& [n, k] : named)
        if (name == n)
            return int(k);
    return redline::input::kNone;
}
} // namespace

Script::Script(const std::string& text)
{
    std::istringstream all(text);
    for (std::string part; std::getline(all, part, ';');) {
        part.erase(0, part.find_first_not_of(' '));
        part.erase(part.find_last_not_of(' ') + 1);
        if (part.empty())
            continue;
        const size_t eq = part.find('=');
        const std::string what = part.substr(0, eq), value = eq == std::string::npos ? "" : part.substr(eq + 1);
        char* end = nullptr;
        const float number = std::strtof(value.c_str(), &end);
        const bool words = what == "snap" || what == "click" || what == "rclick" || what == "point";
        if (eq != std::string::npos && !words && (value.empty() || *end))
            m_problem = part;
        Step s;
        s.text = part;
        if (what == "wait")
            s.lasts = number;
        else if (what == "turn")
            s.turn.x = number;
        else if (what == "tilt")
            s.turn.y = number;
        else if (what == "snap")
            s.snap = value;
        else if (what == "click" || what == "rclick" || what == "point") {
            if (std::sscanf(value.c_str(), "%f,%f", &s.cursor.x, &s.cursor.y) != 2)
                m_problem = part;
            if (what != "point")
                s.down.push_back(redline::input::mouse(what == "click" ? redline::MouseButton::Left : redline::MouseButton::Right));
        } else {
            std::istringstream keys(what);
            for (std::string k; std::getline(keys, k, '+');) {
                s.down.push_back(code(k));
                if (s.down.back() == redline::input::kNone)
                    m_problem = part;
            }
            s.lasts = number;
        }
        m_steps.push_back(std::move(s));
    }
}

std::string Script::step(redline::Window& window, float dt)
{
    redline::PretendInput in;
    std::string snap;
    if (!done()) {
        const Step& s = m_steps[m_at];
        if (m_frame == 0) {
            redline::log::info("Script: " + s.text);
            if (s.cursor.x >= 0.0f)
                m_cursor = s.cursor;
            snap = s.snap;
            // Mouse-look is 0.0022 radians a pixel, and up is towards the top of the screen.
            in.move = glm::vec2(s.turn.x, -s.turn.y) * 0.0174533f / 0.0022f;
        }
        // Tap: the pointer arrives, the button goes down for two frames, then a moment's rest.
        const bool tap = s.lasts <= 0.0f;
        if (!tap || (m_frame >= 2 && m_frame < 4))
            in.down = s.down;
        ++m_frame;
        m_for += dt;
        if (tap ? m_frame >= 12 : m_for >= s.lasts) {
            ++m_at;
            m_frame = 0;
            m_for = 0.0f;
        }
    }
    in.cursor = m_cursor * glm::vec2(window.framebufferSize());
    window.pretend(in);
    return snap;
}

} // namespace deck
