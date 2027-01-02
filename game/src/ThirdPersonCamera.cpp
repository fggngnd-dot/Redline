#include "ThirdPersonCamera.h"

#include <redline/Window.h>
#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <glm/gtc/matrix_transform.hpp>

namespace sandbox {

glm::vec3 ThirdPersonCamera::forward() const
{
    const float y = glm::radians(yaw), p = glm::radians(pitch);
    return glm::normalize(glm::vec3(std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p)));
}

float ThirdPersonCamera::yawRadians() const { return glm::radians(yaw); }

void ThirdPersonCamera::carry(const glm::mat4& move, float turn)
{
    m_target = glm::vec3(move * glm::vec4(m_target, 1.0f));
    m_position = glm::vec3(move * glm::vec4(m_position, 1.0f));
    yaw -= glm::degrees(turn); // (yaw 0 looks toward -Z: its heading is pi - yaw)
}

void ThirdPersonCamera::update(const redline::Window& window, float dt, const glm::vec3& focus,
                               const redline::physics::PhysicsWorld& physics)
{
    if (window.isCursorCaptured() && mouseLook) {
        const glm::vec2 md = window.mouseDelta();
        const float slow = (1.0f - 0.4f * aimZoom) * (1.0f - 0.82f * std::clamp(scope, 0.0f, 1.0f)); // finer control when aiming
        yaw += md.x * mouseSensitivity * slow;
        pitch -= md.y * mouseSensitivity * slow;
    }
    const float fp = std::clamp(firstPerson, 0.0f, 1.0f);
    if (fp < 0.5f) // (the wheel zooms the camera behind him; from his eyes there's nothing to zoom)
        distance = std::clamp(distance - window.scrollDelta() * 0.4f, 1.2f, 12.0f);
    // From his eyes he can look further down (at his own feet) and up.
    pitch = std::clamp(pitch, -75.0f - 10.0f * fp, 60.0f + 20.0f * fp);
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

    static const bool oldTight = std::getenv("REDLINE_OLD_TIGHT_CAMERA") != nullptr;
    // Where the sweeps start: the focus, kept on the open side of any wall between it and his pelvis.
    glm::vec3 from = m_target;
    if (hasAnchor && !oldTight) {
        const float clear = physics.sphereCast(anchor, m_target, 0.12f);
        if (clear < 1.0f)
            from = anchor + (m_target - anchor) * std::max(clear - 0.02f, 0.0f);
    }
    const glm::vec3 f = forward();
    const glm::vec3 right = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0)));
    // (In a cabin, further over the shoulder: he stands to one side of the view, not in front of the aisle.)
    const float shoulderBase = closeIn > 0.0f ? std::max(shoulder, 0.62f) : shoulder;
    const float shoulderNow = shoulderBase + (0.62f - shoulderBase) * zoom;
    const glm::vec3 pivot = from + right * shoulderNow;
    // Pull in if a wall is in the way; ease back out when it's clear.
    const float back = closeIn > 0.0f ? std::min(distance, closeIn) : distance;
    const float wanted = back + (std::min(back, 1.55f) - back) * zoom;
    float fraction = physics.sphereCast(from, pivot - f * wanted, 0.22f);
    // Cars and wrecks too (a heap of crashed cars is not static), unless the
    // sweep starts inside one (Teo leaning on a car): then it would pin the
    // camera to his head.
    const float solid = physics.sphereCast(from, pivot - f * wanted, 0.22f, false);
    if (solid > 0.02f)
        fraction = std::min(fraction, solid);
    if (dressing)
        fraction = std::min(fraction, dressing(from, pivot - f * wanted, 0.22f));
    if (walls) {
        // A bundle of rays (a ray alone slips past a seat back the camera's sphere wouldn't), the sphere's
        // radius kept off what they meet.
        const glm::vec3 end = pivot - f * wanted;
        const glm::vec3 upV = glm::normalize(glm::cross(right, f));
        const float span = glm::length(end - from);
        float w = walls(from, end);
        for (const glm::vec3& o : {right, -right, upV, -upV})
            w = std::min(w, walls(from, end + o * 0.22f));
        if (span > 0.01f)
            fraction = std::min(fraction, std::max(w - 0.25f / span, 0.0f));
    }
    const float allowed = std::max(fraction * (wanted + shoulderNow) - 0.05f, 0.3f);
    const float target = std::min(wanted, allowed);
    if (target < m_currentDistance)
        m_currentDistance = target; // snap in at once
    else
        m_currentDistance += (target - m_currentDistance) * (1.0f - std::exp(-4.0f * dt));
    // (In a cabin the whole way over his shoulder even when pulled in, so he stands beside the aisle, not in it:
    // the walls were tested out to that side.)
    const float pull = closeIn > 0.0f && walls ? 1.0f : std::clamp(m_currentDistance / std::max(wanted, 0.01f), 0.0f, 1.0f);
    m_position = from + right * shoulderNow * pull - f * m_currentDistance;
    // In a cabin too tight to stand back in (a double-decker's top deck, a van's aisle): his own eyes, so he never
    // fills the view. Back out over his shoulder as soon as there's room.
    {
        bool tight = closeIn > 0.0f && walls && target < 1.6f;
        // ...or where anything (a luggage rack, a pole, a locker) comes within 40 cm of where the camera would be.
        if (closeIn > 0.0f && walls && !tight) {
            const glm::vec3 upV = glm::normalize(glm::cross(right, f));
            for (const glm::vec3& d : {right, -right, upV, -upV, f, -f})
                if (walls(m_position, m_position + d * 0.4f) < 1.0f) {
                    tight = true;
                    break;
                }
        }
        m_firstPerson += (float(tight) - m_firstPerson) * (1.0f - std::exp(-10.0f * dt));
        if (closeIn <= 0.0f)
            m_firstPerson = 0.0f;
        if (m_firstPerson > 0.001f) {
            const glm::vec3 eye = m_target + glm::vec3(0.0f, 0.14f, 0.0f) + f * 0.24f;
            m_position = glm::mix(m_position, eye, m_firstPerson);
        }
    }
    // On foot with no room behind him (thrown into a stairwell, backed against a wall): not inside his head and
    // shoulders (the camera can't come nearer than 30 cm to the focus, and there it's in him) but at his eyes.
    {
        const bool tight = closeIn <= 0.0f && hasOwnEye && !oldTight && target < (m_tight > 0.5f ? 1.0f : 0.7f);
        m_tight += (float(tight) - m_tight) * (1.0f - std::exp(-12.0f * dt));
        if (!hasOwnEye || closeIn > 0.0f || oldTight)
            m_tight = 0.0f;
        else if (tight && m_tight > 0.98f)
            m_tight = 1.0f;
        else if (!tight && m_tight < 0.01f)
            m_tight = 0.0f;
        if (m_tight > 0.0f)
            m_position = glm::mix(m_position, ownEye, m_tight);
    }
    // Through the scope: the view from just past the muzzle along the line
    // of sight (so neither the rifle nor the shooter's head is in the way).
    const float sc = std::clamp(scope, 0.0f, 1.0f);
    if (sc > 0.0f) {
        const glm::vec3 eye = m_target + glm::vec3(0.0f, 0.12f, 0.0f) + right * 0.08f + f * 1.25f;
        m_position = glm::mix(m_position, eye, sc);
        m_fov = glm::mix(m_fov, scopeFov, sc * sc);
    }
    // From his eyes: just ahead of his face along the look (so the near plane leaves his head behind it).
    const float ev = std::clamp(eyeView, 0.0f, 1.0f);
    if (ev > 0.0f)
        m_position = glm::mix(m_position, eye + f * 0.16f, ev);
    // First person: right at his eyes (aiming narrows it a little, like leaning into the sights).
    if (fp > 0.0f) {
        m_position = glm::mix(m_position, eye, fp);
        m_fov = glm::mix(m_fov, firstPersonFov + (firstPersonFov * 0.8f - firstPersonFov) * zoom, fp);
    }
}

float ThirdPersonCamera::currentNear() const
{
    // (His chest and arms come within a hand's width of the eye when he looks down.)
    return glm::mix(nearPlane, std::min(nearPlane, 0.05f), std::clamp(std::max(firstPerson, m_tight), 0.0f, 1.0f));
}

glm::mat4 ThirdPersonCamera::view() const
{
    return glm::lookAt(m_position, m_position + forward(), glm::vec3(0, 1, 0));
}

glm::mat4 ThirdPersonCamera::projection(float aspect) const
{
    return glm::perspective(glm::radians(m_fov), aspect, currentNear(), farPlane);
}

} // namespace sandbox
