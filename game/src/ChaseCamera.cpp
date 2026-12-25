#include "ChaseCamera.h"

#include <redline/Window.h>
#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace sandbox {

namespace {

float wrapDegrees(float a)
{
    while (a > 180.0f) a -= 360.0f;
    while (a < -180.0f) a += 360.0f;
    return a;
}

// Camera yaw (0 = looking toward -Z) that looks along a horizontal direction.
float yawToward(const glm::vec3& dir) { return glm::degrees(std::atan2(dir.x, -dir.z)); }

} // namespace

glm::vec3 ChaseCamera::forward() const
{
    const float y = glm::radians(yaw), p = glm::radians(pitch);
    return glm::normalize(glm::vec3(std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p)));
}

float ChaseCamera::yawRadians() const { return glm::radians(yaw); }

void ChaseCamera::snapBehind(const glm::vec3& carPosition, const glm::quat& carRotation, glm::vec2 carSize)
{
    const glm::vec3 fwd = carRotation * glm::vec3(0, 0, 1);
    yaw = yawToward(fwd);
    m_userPitch = 0.0f;
    pitch = -9.0f;
    m_lookTimer = 10.0f;
    distance = carSize.x * 1.05f + 2.2f;
    m_currentDistance = distance;
    m_focus = carPosition + glm::vec3(0.0f, carSize.y * 0.85f + 0.35f, 0.0f);
    m_position = m_focus - forward() * distance;
}

void ChaseCamera::update(const redline::Window& window, float dt, const glm::vec3& carPosition,
                         const glm::quat& carRotation, const glm::vec3& velocity, glm::vec2 carSize,
                         const redline::physics::PhysicsWorld& physics)
{
    const glm::vec3 fwd = carRotation * glm::vec3(0, 0, 1);
    const float speed = glm::length(glm::vec2(velocity.x, velocity.z));

    // Mouse: look around freely for a while.
    if (window.isCursorCaptured() && mouseLook) {
        const glm::vec2 md = window.mouseDelta();
        if (std::abs(md.x) + std::abs(md.y) > 0.5f) {
            yaw += md.x * mouseSensitivity;
            m_userPitch = std::clamp(m_userPitch - md.y * mouseSensitivity, -50.0f, 35.0f);
            m_lookTimer = 0.0f;
        }
    }
    m_lookTimer = holdLook ? 0.0f : m_lookTimer + dt;
    // (Something bigger than any road vehicle, an airliner, gets room to see all of it.)
    const float farthest = carSize.x > 30.0f ? carSize.x * 1.5f : 22.0f;
    distance = std::clamp(distance - window.scrollDelta() * 0.6f, carSize.x * 0.6f + 1.5f, farthest);

    // Swing back behind the car: along where it points, leaning a little
    // toward where it's actually going when it slides.
    glm::vec3 behind{fwd.x, 0.0f, fwd.z};
    const float forwardSpeed = glm::dot(velocity, fwd);
    if (speed > 4.0f && forwardSpeed > 0.0f)
        behind = glm::normalize(behind) + glm::normalize(glm::vec3(velocity.x, 0.0f, velocity.z)) * 0.35f;
    if (glm::length(behind) > 1e-3f && (m_lookTimer > 1.6f && (speed > 1.5f || m_lookTimer > 4.0f))) {
        const float target = yawToward(behind);
        const float rate = 1.0f - std::exp(-(2.2f + speed * 0.06f) * dt);
        yaw += wrapDegrees(target - yaw) * rate;
        m_userPitch += (0.0f - m_userPitch) * rate;
    }
    yaw = wrapDegrees(yaw);
    pitch = std::clamp(-9.0f + m_userPitch, -60.0f, 30.0f);

    // Follow a point above the roof; quick sideways, softer up and down (bumps).
    const glm::vec3 focus = carPosition + glm::vec3(0.0f, carSize.y * 0.85f + 0.35f, 0.0f);
    const float side = 1.0f - std::exp(-20.0f * dt), up = 1.0f - std::exp(-8.0f * dt);
    m_focus.x += (focus.x - m_focus.x) * side;
    m_focus.z += (focus.z - m_focus.z) * side;
    m_focus.y += (focus.y - m_focus.y) * up;

    // Pull back a little and widen the view as speed builds.
    const float wanted = distance + std::min(speed * 0.035f, 1.6f);
    const glm::vec3 f = forward();
    const float fraction = physics.sphereCast(m_focus, m_focus - f * wanted, 0.25f);
    const float allowed = std::max(fraction * wanted - 0.1f, 1.0f);
    const float target = std::min(wanted, allowed);
    if (target < m_currentDistance)
        m_currentDistance = target;
    else
        m_currentDistance += (target - m_currentDistance) * (1.0f - std::exp(-3.0f * dt));
    m_position = m_focus - f * m_currentDistance;
    const float fovTarget = baseFov + std::min(speed * 0.22f, 14.0f);
    m_fov += (fovTarget - m_fov) * (1.0f - std::exp(-2.0f * dt));
}

glm::mat4 ChaseCamera::view() const { return glm::lookAt(m_position, m_position + forward(), glm::vec3(0, 1, 0)); }

glm::mat4 ChaseCamera::projection(float aspect) const
{
    return glm::perspective(glm::radians(m_fov), aspect, nearPlane, farPlane);
}

} // namespace sandbox
