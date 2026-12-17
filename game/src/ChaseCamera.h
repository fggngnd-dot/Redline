#pragma once
// The driving camera: sits behind and above the car, swings round when you
// look about with the mouse and drifts back behind after a moment, leans
// into the car's slides, widens its view at speed, and never goes through
// walls.

#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace redline {
class Window;
namespace physics { class PhysicsWorld; }
} // namespace redline

namespace sandbox {

class ChaseCamera {
public:
    float yaw = 0.0f;     // degrees, 0 looks toward -Z (same as the other cameras)
    float pitch = -9.0f;  // degrees
    float distance = 6.5f;
    float baseFov = 60.0f;
    float nearPlane = 0.15f;
    float farPlane = 16000.0f; // the whole island
    float mouseSensitivity = 0.12f;

    // carSize: length, height. velocity: the car's (m/s, world).
    void update(const redline::Window& window, float dt, const glm::vec3& carPosition, const glm::quat& carRotation,
                const glm::vec3& velocity, glm::vec2 carSize, const redline::physics::PhysicsWorld& physics);
    // Jumps straight behind the car (on getting in).
    void snapBehind(const glm::vec3& carPosition, const glm::quat& carRotation, glm::vec2 carSize);

    glm::vec3 position() const { return m_position; }
    glm::vec3 forward() const;
    float yawRadians() const;
    glm::mat4 view() const;
    glm::mat4 projection(float aspect) const;

private:
    glm::vec3 m_position{0.0f};
    glm::vec3 m_focus{0.0f};
    float m_fov = 60.0f;
    float m_lookTimer = 10.0f; // seconds since the mouse last moved the camera
    float m_userPitch = 0.0f;
    float m_currentDistance = 6.5f;
};

} // namespace sandbox
