#include "gigs/GigRide.h"

#include <glm/geometric.hpp>
#include <glm/vec2.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::gigs {

namespace {
constexpr float kG = 9.81f;
constexpr float kHarsh = 0.45f, kSpill = 0.70f, kCrash = 2.5f;
} // namespace

void GigRide::reset()
{
    *this = GigRide();
}

void GigRide::sample(const glm::vec3& position, const glm::vec3& velocity, float dt, bool carrying)
{
    if (m_haveP) {
        const float moved = glm::length(position - m_lastP);
        const float could = (glm::length(velocity) + glm::length(m_lastV)) * 0.5f * (dt + m_pending) * 2.0f + 1.5f;
        if (moved > could) {
            rebase();
            m_justSpilled = m_justHarsh = false;
            m_lastP = position;
            m_haveP = true;
            return;
        }
    }
    m_lastP = position;
    m_haveP = true;
    sample(velocity, dt, carrying);
}

void GigRide::sample(const glm::vec3& velocity, float dt, bool carrying)
{
    m_justSpilled = m_justHarsh = false;
    if (dt <= 0.0f)
        return;
    if (!m_have) {
        m_lastV = velocity;
        m_have = true;
        return;
    }
    // The velocity only changes when the physics steps (a frame can have none
    // or two): measure over the time since it last changed.
    if (velocity == m_lastV) {
        m_pending += dt;
        if (m_pending < 0.25f)
            return;
    }
    dt += m_pending;
    m_pending = 0.0f;
    // Horizontal acceleration only: hills and suspension bob aren't felt as much.
    // A jump no crash makes (the car put somewhere else): start afresh.
    if (glm::length(velocity - m_lastV) > 45.0f) {
        m_lastV = velocity;
        return;
    }
    glm::vec3 a = (velocity - m_lastV) / dt;
    m_lastV = velocity;
    // (Up and down: a pothole or a kerb is felt, but a landing isn't a crash.)
    const float flat = glm::length(glm::vec2(a.x, a.z)) / kG;
    a.y = std::clamp(a.y * 0.15f, -kG, kG);
    const float raw = glm::length(a) / kG;
    // A crash is one huge step, before any smoothing: sideways or head on.
    m_crashCooldown = std::max(0.0f, m_crashCooldown - dt);
    if (flat > kCrash && m_crashCooldown <= 0.0f) {
        ++m_crashes;
        m_crashCooldown = 2.0f;
        if (carrying) {
            m_comfort = std::max(0.0f, m_comfort - 0.35f);
            ++m_spills;
            m_justSpilled = true;
        }
    }
    // What a body feels: smoothed over ~0.15 s (the physics steps are noisy).
    const float k = 1.0f - std::exp(-dt / 0.15f);
    m_g += (std::min(raw, 3.0f) - m_g) * k;
    m_worst = std::max(m_worst, m_g);
    m_sinceHarsh += dt;
    m_harshCooldown = std::max(0.0f, m_harshCooldown - dt);
    m_spillCooldown = std::max(0.0f, m_spillCooldown - dt);
    if (!carrying)
        return;
    if (m_g > kHarsh) {
        // Comfort drains faster the harder it is; a moment of it counts once.
        m_comfort = std::max(0.0f, m_comfort - (m_g - kHarsh) * 0.2f * dt);
        m_sinceHarsh = 0.0f;
        if (m_harshCooldown <= 0.0f) {
            ++m_harsh;
            m_justHarsh = true;
            m_harshCooldown = 1.5f;
            m_comfort = std::max(0.0f, m_comfort - 0.04f);
        }
    } else if (m_g < 0.25f) {
        m_comfort = std::min(1.0f, m_comfort + 0.004f * dt); // a calm stretch settles people a little
    }
    if (m_g > kSpill && m_spillCooldown <= 0.0f) {
        ++m_spills;
        m_justSpilled = true;
        m_spillCooldown = 4.0f;
    }
}

} // namespace sandbox::gigs
