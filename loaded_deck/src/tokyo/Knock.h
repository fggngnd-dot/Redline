#pragma once
// Being hit by what the wind brings. A roof tile staggers you; a sign puts you on the ground, and you
// come to half an hour later with a doctor to pay. Nobody dies of it: the night goes on without you.
#include "../Night.h"
#include "../ship/Games.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <string>

namespace deck::tokyo {

class Knock {
public:
    static constexpr float kStagger = 12.0f, kFloor = 70.0f; // newton seconds: a fast tile; more than anybody stands up to
    static constexpr float kOut = 3.0f, kUp = 4.6f;          // seconds: when you come to, and when you're on your feet

    // A blow, newton seconds, with you on foot. True if it put you down.
    bool hit(const glm::vec3& blow, Night& night)
    {
        const float hard = glm::length(blow);
        if (m_down > 0.0f || hard < kStagger)
            return false;
        const glm::vec2 way = glm::vec2(blow.x, blow.z) / std::max(hard, 1.0f);
        m_shove = way * std::min(hard / 75.0f, 1.0f) * 2.6f; // your 75 kg takes up what it was carrying
        m_reel = std::min(m_reel + hard / 60.0f, 1.0f);
        if (hard < kFloor) {
            night.say("Something off a roof catches you on the shoulder.", 4.0f);
            return false;
        }
        m_down = 0.001f;
        return true;
    }
    // Each moment. True once, when you come to: half an hour has gone, and the doctor has been paid.
    bool step(float dt, float& hour, Night& night)
    {
        m_shove *= std::exp(-3.5f * dt);
        m_reel = std::max(m_reel - dt * 0.7f, 0.0f);
        m_time += dt;
        if (m_down <= 0.0f)
            return false;
        const float was = m_down;
        m_down = m_down + dt > kUp ? 0.0f : m_down + dt;
        if (was >= kOut || (m_down > 0.0f && m_down < kOut))
            return false;
        hour = std::min(hour + 0.5f, kNightTo - 0.01f);
        const int bill = std::min(night.cash, 40);
        night.cash -= bill;
        night.say(bill > 0 ? "You come to in a doorway. A doctor has put two stitches in you and taken $" + std::to_string(bill) + " for it. Half an hour gone."
                           : std::string("You come to in a doorway with somebody's coat under your head. Half an hour gone."),
                  7.0f);
        return true;
    }
    bool down() const { return m_down > 0.0f; }
    void again() { *this = Knock(); }
    glm::vec3 shove() const { return {m_shove.x, 0, m_shove.y}; } // added to where you walk
    float dark() const { return m_down <= 0.0f ? 0.0f : glm::smoothstep(0.35f, 0.9f, m_down) * (1.0f - glm::smoothstep(kOut, kUp, m_down)); }
    // Down on one shoulder, and unsteady for a moment after a knock.
    void see(glm::vec3& eye, glm::vec3& up, const glm::vec3& ahead) const
    {
        const float low = m_down <= 0.0f ? 0.0f : m_down < kOut ? glm::smoothstep(0.0f, 0.55f, m_down) : 1.0f - glm::smoothstep(kOut, kUp, m_down);
        const glm::vec3 right = glm::normalize(glm::cross(ahead, glm::vec3(0, 1, 0)) + glm::vec3(1e-4f));
        eye.y -= 1.32f * low;
        up = glm::normalize(up + right * (1.3f * low + 0.16f * m_reel * std::sin(m_time * 9.0f)));
    }

private:
    float m_down = 0.0f, m_reel = 0.0f, m_time = 0.0f;
    glm::vec2 m_shove{0.0f};
};

} // namespace deck::tokyo
