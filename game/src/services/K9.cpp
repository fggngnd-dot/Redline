#include "K9.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox {

void ScentTrail::record(const glm::vec3& feet, bool onFoot, bool inWater, bool enteredVehicle, float time)
{
    if (enteredVehicle && !m_points.empty()) {
        m_points.back().vehicle = true;
        m_last = glm::vec3(1e9f);
    }
    if (inWater) {
        m_wasInWater = true;
        m_last = glm::vec3(1e9f);
        return;
    }
    if (!onFoot)
        return;
    if (glm::length(feet - m_last) < spacing)
        return;
    ScentPoint p;
    p.position = {feet.x, feet.z};
    p.height = feet.y;
    p.time = time;
    p.waterBefore = m_wasInWater;
    m_wasInWater = false;
    m_points.push_back(p);
    m_last = feet;
    // Keep about half an hour of trail (and never more than 6000 points).
    while (!m_points.empty() && (time - m_points.front().time > 1800.0f || m_points.size() > 6000)) {
        m_points.pop_front();
        ++m_first;
    }
}

float ScentTrail::strength(const ScentPoint& p, float time) const
{
    const float windSpeed = glm::length(wind);
    const float halfLife = (wet ? 240.0f : 600.0f) / (1.0f + 0.12f * windSpeed);
    const float age = std::max(0.0f, time - p.time);
    return std::exp(-age * 0.6931f / halfLife);
}

glm::vec2 ScentTrail::smellAt(const ScentPoint& p, float time) const
{
    const float age = std::max(0.0f, time - p.time);
    return p.position + wind * std::min(age, 120.0f) * 0.02f; // up to ~5 m downwind in a stiff breeze
}

const char* k9StateName(K9Dog::State s)
{
    switch (s) {
    case K9Dog::State::InCar: return "in the car";
    case K9Dog::State::Casting: return "casting";
    case K9Dog::State::Tracking: return "tracking";
    case K9Dog::State::Checking: return "checking";
    case K9Dog::State::Indicating: return "indicating";
    case K9Dog::State::Holding: return "holding";
    case K9Dog::State::Lost: return "lost the track";
    case K9Dog::State::Heel: return "at heel";
    }
    return "?";
}

} // namespace sandbox
