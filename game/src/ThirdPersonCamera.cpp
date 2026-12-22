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
        const float slow = (1.0f - 0.4f * aimZoom) * (1.0f - 0.82f * std::clamp(scope, 0.0f, 1.0f)); // finer control when aiming
        yaw += md.x * mouseSensitivity * slow;
        pitch = std::clamp(pitch - md.y * mouseSensitivity * slow, -75.0f, 60.0f);
    }
    distance = std::clamp(distance - window.scrollDelta() * 0.4f, 1.2f, 12.0f);
    place(dt, focus, physics);
}

void ThirdPersonCamera::place(float dt, const glm::vec3& focus, const redline::physics::PhysicsWorld& physics)
{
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
    // Pull in if something is in the way; ease back out when it's clear.
    const float wanted = distance + (std::min(distance, 1.55f) - distance) * zoom;
    // How far the boom from `from` can reach before it hits something.
    auto reach = [&](const glm::vec3& from) {
        const glm::vec3 end = from + right * shoulderNow - f * wanted;
        float fraction = physics.sphereCast(from, end, 0.22f);
        // Cars and wrecks too (a heap of crashed cars is not static), unless the
        // sweep starts inside one (Teo leaning on a car): then it would pin the
        // camera to his head.
        const float solid = physics.sphereCast(from, end, 0.22f, false);
        if (solid > 0.02f)
            fraction = std::min(fraction, solid);
        return std::min(wanted, std::max(fraction * (wanted + shoulderNow) - 0.05f, 0.3f));
    };
    float target = reach(m_target);
    // Hemmed in (rubble piled behind him, a wall at his back): a boom this short
    // puts the camera inside Teo's back (the 12-22 morning playtest sat there for
    // 40 s in a skyscraper's rubble). Lift it over his head instead, as far as the
    // space above allows, and keep whichever boom reaches further.
    float wantLift = 0.0f;
    if (target < kHemmedIn && wanted > kHemmedIn && scope <= 0.0f) {
        const float room = physics.sphereCast(m_target, m_target + glm::vec3(0.0f, kMaxLift, 0.0f), 0.22f, false);
        const float roomStatic = physics.sphereCast(m_target, m_target + glm::vec3(0.0f, kMaxLift, 0.0f), 0.22f);
        const float lift = std::max(0.0f, std::min(room > 0.02f ? room : 1.0f, roomStatic) * kMaxLift - 0.05f);
        if (lift > 0.2f) {
            const float lifted = reach(m_target + glm::vec3(0.0f, lift, 0.0f));
            if (lifted > target + 0.2f) {
                wantLift = lift;
                target = lifted;
            }
        }
    }
    // Rise quickly, settle back gently (so the view doesn't bob while he picks his way through).
    m_lift += (wantLift - m_lift) * (1.0f - std::exp((wantLift > m_lift ? -8.0f : -2.5f) * dt));
    const glm::vec3 base = m_target + glm::vec3(0.0f, m_lift, 0.0f);
    if (m_lift > 0.05f && wantLift < m_lift)
        target = std::min(target, reach(base)); // still clear on the way down
    if (target < m_currentDistance)
        m_currentDistance = target; // snap in at once
    else
        m_currentDistance += (target - m_currentDistance) * (1.0f - std::exp(-4.0f * dt));
    const float pull = std::clamp(m_currentDistance / std::max(wanted, 0.01f), 0.0f, 1.0f);
    m_position = base + right * shoulderNow * pull - f * m_currentDistance;
    // Through the scope: the view from just past the muzzle along the line
    // of sight (so neither the rifle nor the shooter's head is in the way).
    const float sc = std::clamp(scope, 0.0f, 1.0f);
    if (sc > 0.0f) {
        const glm::vec3 eye = m_target + glm::vec3(0.0f, 0.12f, 0.0f) + right * 0.08f + f * 1.25f;
        m_position = glm::mix(m_position, eye, sc);
        m_fov = glm::mix(m_fov, scopeFov, sc * sc);
    }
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
