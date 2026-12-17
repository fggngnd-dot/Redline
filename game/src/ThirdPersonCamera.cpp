#include "ThirdPersonCamera.h"

#include <redline/Window.h>
#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace sandbox {

glm::vec3 ThirdPersonCamera::forward() const
{
    const float y = glm::radians(yaw), p = glm::radians(pitch);
    return glm::normalize(glm::vec3(std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p)));
}

float ThirdPersonCamera::yawRadians() const { return glm::radians(yaw); }

void ThirdPersonCamera::update(const redline::Window& window, float dt, const glm::vec3& focus,
                               const redline::physics::PhysicsWorld& physics)
{
    if (window.isCursorCaptured() && mouseLook) {
        const glm::vec2 md = window.mouseDelta();
        const float slow = 1.0f - 0.4f * aimZoom; // finer control when aiming
        yaw += md.x * mouseSensitivity * slow;
        pitch = std::clamp(pitch - md.y * mouseSensitivity * slow, -75.0f, 60.0f);
    }
    distance = std::clamp(distance - window.scrollDelta() * 0.4f, 1.2f, 12.0f);
    pitch = std::clamp(pitch, -75.0f, 60.0f);
    const float zoom = std::clamp(aimZoom, 0.0f, 1.0f);
    m_fov = fovY + (47.0f - fovY) * zoom;
    yaw = std::fmod(yaw, 360.0f);

    // Follow: quick sideways, gentler up and down (so steps and bobbing don't shake the view).
    if (!m_hasTarget) {
        m_target = focus;
        m_hasTarget = true;
    }
    const float side = 1.0f - std::exp(-18.0f * dt), up = 1.0f - std::exp(-9.0f * dt);
    m_target.x += (focus.x - m_target.x) * side;
    m_target.z += (focus.z - m_target.z) * side;
    m_target.y += (focus.y - m_target.y) * up;

    const glm::vec3 f = forward();
    const glm::vec3 right = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0)));
    const float shoulderNow = shoulder + (0.62f - shoulder) * zoom;
    const glm::vec3 pivot = m_target + right * shoulderNow;
    // Pull in if a wall is in the way; ease back out when it's clear.
    const float wanted = distance + (std::min(distance, 1.55f) - distance) * zoom;
    const float fraction = physics.sphereCast(m_target, pivot - f * wanted, 0.22f);
    const float allowed = std::max(fraction * (wanted + shoulderNow) - 0.05f, 0.3f);
    const float target = std::min(wanted, allowed);
    if (target < m_currentDistance)
        m_currentDistance = target; // snap in at once
    else
        m_currentDistance += (target - m_currentDistance) * (1.0f - std::exp(-4.0f * dt));
    const float pull = std::clamp(m_currentDistance / std::max(wanted, 0.01f), 0.0f, 1.0f);
    m_position = m_target + right * shoulderNow * pull - f * m_currentDistance;
}

glm::mat4 ThirdPersonCamera::view() const
{
    return glm::lookAt(m_position, m_position + forward(), glm::vec3(0, 1, 0));
}

glm::mat4 ThirdPersonCamera::projection(float aspect) const
{
    return glm::perspective(glm::radians(m_fov), aspect, nearPlane, farPlane);
}

} // namespace sandbox
