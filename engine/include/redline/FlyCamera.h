#pragma once
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace redline {

class Window;

// A free-flying "spectator" camera.
//   Mouse: look around (click in the window to grab the mouse, Esc to let go)
//   W A S D: move    Q / E (or Ctrl / Space): down / up
//   Shift: go fast    Mouse wheel: change base speed
class FlyCamera {
public:
    glm::vec3 position{0.0f, 2.0f, 0.0f};
    float yaw = 0.0f;   // degrees, 0 looks down -Z
    float pitch = 0.0f; // degrees, positive looks up
    float fovY = 70.0f; // degrees
    float nearPlane = 0.25f;
    float farPlane = 3000.0f;
    float speed = 12.0f;           // metres per second
    float fastMultiplier = 5.0f;
    float mouseSensitivity = 0.12f; // degrees per pixel

    void update(const Window& window, float dt);
    void lookAt(const glm::vec3& target);

    glm::vec3 forward() const;
    glm::vec3 right() const;
    glm::mat4 view() const;
    glm::mat4 projection(float aspect) const;
};

} // namespace redline
