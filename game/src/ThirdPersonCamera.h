#pragma once
// The on-foot camera: orbits behind the player's shoulder, follows them
// smoothly, and slides in rather than going through walls.

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace redline {
class Window;
namespace physics { class PhysicsWorld; }
} // namespace redline

namespace sandbox {

class ThirdPersonCamera {
public:
    float yaw = 0.0f;       // degrees, 0 looks toward -Z (same as FlyCamera)
    float pitch = -10.0f;   // degrees, negative looks down
    float distance = 3.3f;  // metres behind the focus point (mouse wheel)
    float shoulder = 0.42f; // metres to the right, over the shoulder
    float fovY = 62.0f;
    float nearPlane = 0.12f;
    float farPlane = 16000.0f; // the whole island
    float mouseSensitivity = 0.12f;
    bool mouseLook = true; // false: the mouse is busy (the weapon wheel)
    // 0..1: aiming down the sights over the shoulder (closer, further right, narrower view).
    float aimZoom = 0.0f;
    // 0..1: looking through a rifle scope (a narrow view from the shooter's eye).
    float scope = 0.0f;
    float scopeFov = 8.0f;

    // Turns with the mouse, follows `focus`, and stays out of walls.
    void update(const redline::Window& window, float dt, const glm::vec3& focus,
                const redline::physics::PhysicsWorld& physics);
    // The same without the mouse: follow `focus` and keep out of things (headless checks).
    void place(float dt, const glm::vec3& focus, const redline::physics::PhysicsWorld& physics);
    // Jumps straight to the focus (after a teleport).
    void snapTo(const glm::vec3& focus) { m_target = focus; m_hasTarget = true; }

    glm::vec3 position() const { return m_position; }
    glm::vec3 forward() const;
    float yawRadians() const;
    glm::mat4 view() const;
    glm::mat4 projection(float aspect) const;
    float currentFov() const { return m_fov; } // degrees, vertical

private:
    glm::vec3 m_target{0.0f};
    glm::vec3 m_position{0.0f};
    float m_currentDistance = 3.3f;
    float m_lift = 0.0f; // metres the camera has risen over a hemmed-in Teo
    static constexpr float kHemmedIn = 1.1f; // a boom shorter than this lifts the camera
    static constexpr float kMaxLift = 0.9f;
    float m_fov = 62.0f;
    bool m_hasTarget = false;
};

} // namespace sandbox
