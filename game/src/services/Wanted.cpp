#include "Wanted.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox {

namespace {
constexpr float kHotSeconds = 6.0f;
float searchSeconds(int stars) { return 35.0f + 15.0f * float(stars); }
} // namespace

void WantedLevel::crime(int stars, const glm::vec3& where, float time, const SuspectDescription& description, bool seen)
{
    stars = std::clamp(stars, 1, 5);
    if (stars > m_stars || seen || time - m_lastCrime > 2.0f)
        m_lastKnown = where;
    // Several crimes in a row make it worse.
    if (m_stars > 0 && time - m_lastCrime < 60.0f && stars <= m_stars && stars >= 2)
        stars = std::min(5, m_stars + (seen ? 1 : 0));
    m_stars = std::max(m_stars, stars);
    m_lastCrime = time;
    m_lastSeen = std::max(m_lastSeen, seen ? time : time - kHotSeconds); // a call places you, but not "right now"
    if (!description.text.empty())
        m_description = description;
    m_coolStep = 0.0f;
}

void WantedLevel::sighting(const glm::vec3& where, float time, const SuspectDescription& description)
{
    if (!active())
        return;
    m_lastKnown = where;
    m_lastSeen = time;
    m_description = description;
    m_coolStep = 0.0f;
}

void WantedLevel::update(float time, float dt)
{
    if (!active())
        return;
    if (searchLeft(time) > 0.0f)
        return;
    // Search over: a star goes every few seconds while you stay out of sight.
    m_coolStep += dt;
    if (m_coolStep > 6.0f) {
        m_coolStep = 0.0f;
        --m_stars;
        if (m_stars == 0)
            m_description = {};
    }
}

void WantedLevel::clear()
{
    *this = WantedLevel{};
}

float WantedLevel::searchRadius(float time) const
{
    const float gone = std::max(0.0f, time - m_lastSeen - kHotSeconds);
    return std::min(30.0f + gone * 4.5f, 320.0f);
}

float WantedLevel::confidence(float time) const
{
    if (!active())
        return 0.0f;
    return std::exp(-std::max(0.0f, time - m_lastSeen) / 150.0f);
}

float WantedLevel::searchLeft(float time) const
{
    return std::max(0.0f, searchSeconds(m_stars) - (time - std::max(m_lastSeen, m_lastCrime)));
}

float WantedLevel::match(const SuspectDescription& now, float time) const
{
    if (!active())
        return 0.0f;
    float m = 1.0f;
    const SuspectDescription& d = m_description;
    if (d.inCar && now.inCar)
        m = now.carId == d.carId ? 1.0f : (now.carModel == d.carModel ? 0.45f : 0.12f);
    else if (d.inCar && !now.inCar)
        m = 0.45f; // they had a car to go on, not your face
    else if (!d.inCar && now.inCar)
        m = 0.35f; // harder to see who's at the wheel
    return m * std::max(0.25f, confidence(time));
}

const char* colourName(const glm::vec3& c)
{
    // Back to sRGB-ish for judging the colour.
    const glm::vec3 s = glm::pow(glm::clamp(c, glm::vec3(0.0f), glm::vec3(1.0f)), glm::vec3(1.0f / 2.2f));
    const float hi = std::max({s.r, s.g, s.b}), lo = std::min({s.r, s.g, s.b});
    const float sat = hi > 0.01f ? (hi - lo) / hi : 0.0f;
    if (sat < 0.18f) {
        if (hi > 0.85f) return "white";
        if (hi > 0.55f) return "silver";
        if (hi > 0.25f) return "grey";
        return "black";
    }
    const bool dark = hi < 0.45f;
    if (s.r >= s.g && s.r >= s.b) {
        if (s.g > s.r * 0.75f) return dark ? "olive" : "yellow";
        if (s.g > s.r * 0.42f) return dark ? "brown" : "orange";
        return dark ? "dark red" : "red";
    }
    if (s.g >= s.r && s.g >= s.b)
        return dark ? "dark green" : "green";
    return dark ? "dark blue" : "blue";
}

} // namespace sandbox
