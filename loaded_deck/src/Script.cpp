#include "Script.h"

#include <redline/Log.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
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
        const bool words = what == "snap" || what == "click" || what == "rclick" || what == "point" || what == "go" || what == "drive";
        if (eq != std::string::npos && !words && (value.empty() || *end))
            m_problem = part;
        Step s;
        s.text = part;
        if (what == "wait")
            s.lasts = number;
        else if (what == "go" || what == "drive") {
            s.kind = what == "go" ? Kind::Go : Kind::Drive;
            s.where = value;
        } else if (what == "hour") {
            s.kind = Kind::Hour;
            s.lasts = number;
        }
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

// Holds the keys a person would to get to the next point of the way.
bool Script::travel(const Step& s, float dt, const Sense& you, redline::PretendInput& in)
{
    using redline::Key;
    const bool wheels = s.kind == Kind::Drive;
    if (m_frame == 0) {
        glm::vec2 to;
        m_next = 0;
        m_still = m_dodge = 0.0f;
        m_stuck = 0;
        m_was = you.at;
        if (wheels != you.driving || (std::sscanf(s.where.c_str(), "%f,%f", &to.x, &to.y) != 2 && !(you.find && you.find(s.where, to)))) {
            m_problem = s.text + (wheels == you.driving ? " (no such place here)" : wheels ? " (not at the wheel)" : " (still at the wheel)");
            return true;
        }
        m_way = you.street && you.route && (wheels || glm::distance(you.at, to) > 30.0f) ? you.route(you.at, to, wheels) : std::vector<glm::vec2>{};
        if (!wheels)
            m_way.push_back(to);
    }
    if (m_way.empty())
        return true;
    // On to the next point once this one is reached, or passed.
    const float reach = wheels ? std::clamp(std::abs(you.speed) * 0.9f, 4.5f, 11.0f) : m_next + 1 < m_way.size() ? 2.0f : 0.35f;
    while (m_next + 1 < m_way.size()) {
        const glm::vec2 here = m_way[m_next], on = m_way[m_next + 1] - here;
        const float off = glm::distance(you.at, here);
        if (off > reach && !(off < 14.0f && glm::dot(you.at - here, on) > 0.0f))
            break;
        ++m_next;
        m_stuck = 0;
    }
    const bool last = m_next + 1 >= m_way.size();
    const glm::vec2 off = m_way[m_next] - you.at;
    const float far = glm::length(off);
    if (last && far < (wheels ? 5.0f : you.offered ? 2.6f : reach)) {
        if (!wheels || std::abs(you.speed) < 0.6f)
            return true;
        in.down = {int(Key::Space)};
        return false;
    }
    if (m_for > (wheels ? 900.0f : 240.0f) || m_stuck > 14) {
        m_problem = s.text + " (stuck at " + std::to_string(int(you.at.x)) + ", " + std::to_string(int(you.at.y)) + ")";
        return true;
    }
    glm::vec2 want = off / std::max(far, 1e-3f);
    float turn = std::atan2(-you.ahead.y * want.x + you.ahead.x * want.y, glm::dot(you.ahead, want)); // to the right
    // Not getting anywhere: step aside, or back off and try again.
    if (m_dodge <= 0.0f) // waiting behind somebody is no fault of yours
        m_still += wheels && you.gap < 9.0f ? dt * 0.25f : dt;
    if (glm::distance(m_was, you.at) > (wheels ? 1.0f : 0.5f)) {
        m_was = you.at;
        m_still = 0.0f;
    }
    if (m_still > (wheels ? 4.0f : 0.8f)) {
        char line[200];
        std::snprintf(line, sizeof line, "Script: held up at %.1f,%.1f going for %.1f,%.1f (%zu of %zu), %.2f to the right, %.1f m/s, %.1f m to the next car: %s", double(you.at.x), double(you.at.y),
                      double(m_way[m_next].x), double(m_way[m_next].y), m_next, m_way.size(), double(turn), double(you.speed), double(std::min(you.gap, 999.0f)), you.whom.c_str());
        redline::log::info(line);
        m_still = 0.0f;
        m_dodge = wheels ? 2.2f : 0.7f + 0.25f * float(m_stuck);
        m_side = m_stuck++ % 2 ? -1.0f : 1.0f;
    }
    m_dodge -= dt;
    if (!wheels) {
        if (m_dodge > 0.0f)
            turn += m_side * 1.35f;
        in.move.x = std::clamp(turn, -9.0f * dt, 9.0f * dt) / 0.0022f;
        if (std::abs(turn) < 0.6f)
            in.down = {int(Key::W)};
        if (far > 9.0f || !last)
            in.down.push_back(int(Key::LeftShift));
        return false;
    }
    if (m_dodge > 0.0f) {
        in.down = {int(Key::S), int(turn > 0.0f ? Key::A : Key::D)};
        return false;
    }
    // Slow for the bends in the next few seconds, the end of the way, and whoever is ahead.
    float bend = std::abs(turn), ahead = far;
    glm::vec2 heading = want;
    for (size_t i = m_next; i + 1 < m_way.size() && ahead < 34.0f; ++i) {
        const glm::vec2 leg = m_way[i + 1] - m_way[i];
        const float l = glm::length(leg);
        if (l < 0.2f)
            continue;
        bend = std::max(bend, std::acos(std::clamp(glm::dot(heading, leg / l), -1.0f, 1.0f)));
        ahead += l;
    }
    float most = glm::mix(17.0f, 4.5f, std::clamp(bend / 0.9f, 0.0f, 1.0f));
    if (m_next + 1 >= m_way.size())
        most = std::min(most, 2.0f + far * 0.4f);
    most = std::min(most, std::max(0.0f, (you.gap - 5.0f) * 0.7f));
    if (you.speed < most - 0.4f)
        in.down.push_back(int(Key::W));
    else if (you.speed > most + 1.2f)
        in.down.push_back(int(Key::S));
    // Keys are all or nothing: tap them for a slight turn.
    if (const float need = std::clamp(std::abs(turn) * 2.4f, 0.0f, 1.0f); need > 0.05f && std::fmod(m_for * 9.0f, 1.0f) < need)
        in.down.push_back(int(turn > 0.0f ? Key::D : Key::A));
    return false;
}

std::string Script::step(redline::Window& window, float dt, const Sense& you, float& hour)
{
    redline::PretendInput in;
    std::string snap;
    if (!done()) {
        const Step& s = m_steps[m_at];
        if (m_frame == 0 && !(you.busy && (s.kind == Kind::Go || s.kind == Kind::Drive))) {
            redline::log::info("Script: " + s.text);
            if (s.cursor.x >= 0.0f)
                m_cursor = s.cursor;
            snap = s.snap;
            // Mouse-look is 0.0022 radians a pixel, and up is towards the top of the screen.
            in.move = glm::vec2(s.turn.x, -s.turn.y) * 0.0174533f / 0.0022f;
        }
        if (you.busy && (s.kind == Kind::Go || s.kind == Kind::Drive)) {
            window.pretend(in);
            return snap;
        }
        if (s.kind != Kind::Keys) {
            bool there = true;
            if (s.kind == Kind::Hour)
                hour = std::max(hour, s.lasts);
            else
                there = travel(s, dt, you, in);
            ++m_frame;
            m_for += dt;
            if (there) {
                if (!m_problem.empty()) {
                    redline::log::error("Script: " + m_problem);
                    m_at = m_steps.size();
                } else
                    ++m_at;
                m_frame = 0;
                m_for = 0.0f;
            }
            in.cursor = m_cursor * glm::vec2(window.framebufferSize());
            window.pretend(in);
            return snap;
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
