#include "camera/Trauma.h"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox {
namespace {

constexpr float kSpeedOfSound = 343.0f;
constexpr float kDrain = 0.9f;                       // trauma per second
constexpr float kMaxPitch = 3.0f, kMaxYaw = 3.0f, kMaxRoll = 2.0f; // degrees at full trauma
constexpr float kHz = 14.0f;

// Smooth noise in -1..1: three sines at non-repeating ratios.
float noise(float t, float phase)
{
    return 0.5f * std::sin(t * 6.2831853f + phase) + 0.3f * std::sin(t * 6.2831853f * 1.93f + phase * 2.3f + 1.1f) +
           0.2f * std::sin(t * 6.2831853f * 3.17f + phase * 0.7f + 2.9f);
}

} // namespace

void CameraTrauma::add(float amount) { m_trauma = std::clamp(m_trauma + std::max(amount, 0.0f), 0.0f, 1.0f); }

void CameraTrauma::sustain(float level) { m_trauma = std::max(m_trauma, std::clamp(level, 0.0f, 1.0f)); }

void CameraTrauma::felt(const glm::vec3& at, const glm::vec3& listener, float amount, float reach)
{
    const float d = glm::length(at - listener);
    if (reach <= 0.0f || d >= reach)
        return;
    const float k = 1.0f - d / reach;
    const float a = amount * k * k;
    if (a < 0.01f)
        return;
    const float delay = d / kSpeedOfSound;
    if (delay < 0.02f)
        add(a);
    else
        m_pending.push_back({delay, a});
}

void CameraTrauma::step(float dt)
{
    m_time += dt;
    m_trauma = std::max(0.0f, m_trauma - kDrain * dt); // (drained before what arrives this step)
    for (Pending& p : m_pending) {
        p.delay -= dt;
        if (p.delay <= 0.0f)
            add(p.amount);
    }
    m_pending.erase(std::remove_if(m_pending.begin(), m_pending.end(), [](const Pending& p) { return p.delay <= 0.0f; }),
                    m_pending.end());
    const float shake = m_trauma * m_trauma * std::clamp(scale, 0.0f, 1.0f);
    const float t = m_time * kHz;
    m_angles = {kMaxPitch * shake * noise(t, 0.3f), kMaxYaw * shake * noise(t * 0.97f, 4.1f), kMaxRoll * shake * noise(t * 0.89f, 8.7f)};
}

void CameraTrauma::clear()
{
    m_pending.clear();
    m_trauma = 0.0f;
    m_angles = glm::vec3(0.0f);
}

glm::mat4 CameraTrauma::apply(const glm::mat4& view) const
{
    if (m_angles == glm::vec3(0.0f))
        return view;
    // Turn in camera space: roll about the view axis (z), pitch about x, yaw about y.
    glm::mat4 r(1.0f);
    r = glm::rotate(r, glm::radians(m_angles.z), glm::vec3(0, 0, 1));
    r = glm::rotate(r, glm::radians(m_angles.x), glm::vec3(1, 0, 0));
    r = glm::rotate(r, glm::radians(m_angles.y), glm::vec3(0, 1, 0));
    return r * view;
}

} // namespace sandbox
