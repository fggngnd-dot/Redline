#include "redline/FlyCamera.h"
#include "redline/Window.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace redline {

glm::vec3 FlyCamera::forward() const
{
    const float y = glm::radians(yaw), p = glm::radians(pitch);
    return glm::normalize(glm::vec3(std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p)));
}

glm::vec3 FlyCamera::right() const
{
    return glm::normalize(glm::cross(forward(), glm::vec3(0, 1, 0)));
}

void FlyCamera::lookAt(const glm::vec3& target)
{
    const glm::vec3 d = glm::normalize(target - position);
    pitch = glm::degrees(std::asin(std::clamp(d.y, -1.0f, 1.0f)));
    yaw = glm::degrees(std::atan2(d.x, -d.z));
}

void FlyCamera::update(const Window& window, float dt)
{
    if (window.isCursorCaptured()) {
        const glm::vec2 md = window.mouseDelta();
        yaw += md.x * mouseSensitivity;
        pitch = std::clamp(pitch - md.y * mouseSensitivity, -89.0f, 89.0f);
    }

    const float wheel = window.scrollDelta();
    if (wheel != 0.0f)
        speed = std::clamp(speed * std::pow(1.2f, wheel), 1.0f, 500.0f);

    glm::vec3 move(0.0f);
    if (window.isKeyDown(Key::W)) move += forward();
    if (window.isKeyDown(Key::S)) move -= forward();
    if (window.isKeyDown(Key::D)) move += right();
    if (window.isKeyDown(Key::A)) move -= right();
    if (window.isKeyDown(Key::E) || window.isKeyDown(Key::Space)) move.y += 1.0f;
    if (window.isKeyDown(Key::Q) || window.isKeyDown(Key::LeftControl)) move.y -= 1.0f;

    if (glm::dot(move, move) > 0.0f) {
        const float s = speed * (window.isKeyDown(Key::LeftShift) ? fastMultiplier : 1.0f);
        position += glm::normalize(move) * s * dt;
    }
}

glm::mat4 FlyCamera::view() const
{
    return glm::lookAt(position, position + forward(), glm::vec3(0, 1, 0));
}

glm::mat4 FlyCamera::projection(float aspect) const
{
    return glm::perspective(glm::radians(fovY), aspect, nearPlane, farPlane);
}

} // namespace redline
