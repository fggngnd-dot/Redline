#include "camera/CameraHandoff.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::cam {

float CameraHandoff::ease(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

void CameraHandoff::begin(const CameraPose& from, const glm::vec3& subject, float seconds)
{
    // A blend already running: start from where it is now, not from where it began.
    m_from = from;
    m_subject = subject;
    m_seconds = std::max(seconds, 0.01f);
    m_left = m_seconds;
}

CameraPose CameraHandoff::apply(const CameraPose& to, const glm::vec3& subject, float dt)
{
    if (m_left <= 0.0f)
        return to;
    m_left = std::max(0.0f, m_left - std::max(dt, 0.0f));
    const float k = ease(1.0f - m_left / m_seconds);
    CameraPose out;
    // The old pose rides with the subject: as if it were still following it.
    const glm::vec3 from = m_from.position + (subject - m_subject);
    out.position = from + (to.position - from) * k;
    // Turn the shortest way between the two directions; through the middle of
    // them when they are opposite (rare: a camera spun right round).
    glm::vec3 f = m_from.forward * (1.0f - k) + to.forward * k;
    if (glm::dot(f, f) < 1e-6f)
        f = k < 0.5f ? m_from.forward : to.forward;
    out.forward = glm::normalize(f);
    out.fov = m_from.fov + (to.fov - m_from.fov) * k;
    return out;
}

} // namespace sandbox::cam
