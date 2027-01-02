#pragma once

#include <functional>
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
    float closeIn = 0.0f;
    // Walls the physics casts can't see (an aircraft's cabin from inside it: the sweep starts within the hull's
    // body, so it's skipped): how far along from..to a ray gets, 0..1. Unset: none.
    std::function<float(const glm::vec3&, const glm::vec3&)> walls;   // > 0: no further back than this (in a cabin: close behind him), whatever the wheel says
    // Things without collision that the camera still mustn't end up inside (the kerbside dressing:
    // streetDressingSweep), as a sphere of `radius` swept from..to: how far along it gets, 0..1. Unset: none.
    std::function<float(const glm::vec3&, const glm::vec3&, float)> dressing;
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
    // 0..1: looking from his own eyes (a seat with no room behind him: a tandem cockpit, a jump seat), at `eye`.
    float eyeView = 0.0f;
    glm::vec3 eye{0.0f};
    // 0..1: first person on foot (the camera view setting), from `eye` exactly: his head isn't drawn in
    // this view, so nothing of it needs leaving behind. `firstPersonFov`: its own field of view.
    float firstPerson = 0.0f;
    float firstPersonFov = 72.0f;
    // On foot (and knocked flying): a point deep in his body that is always out in the open (his pelvis). The
    // walls are swept for from the focus, and the focus (a ragdoll's pelvis + 40 cm, straight up) can end up in a
    // stair's underside or the wall he was thrown against: it's kept on this side of them, as seen from here.
    bool hasAnchor = false;
    glm::vec3 anchor{0.0f};
    // On foot: his eyes. Where there's no room to stand back (a stairwell, a wall right behind him), the camera
    // would sit inside his head and shoulders: it goes to his eyes instead (tightView() > 0.5: draw him headless,
    // as in first person), and back out behind him once there's room.
    bool hasOwnEye = false;
    glm::vec3 ownEye{0.0f};
    float tightView() const { return m_tight; }

    // Turns with the mouse, follows `focus`, and stays out of walls.
    void update(const redline::Window& window, float dt, const glm::vec3& focus,
                const redline::physics::PhysicsWorld& physics);
    // Jumps straight to the focus (after a teleport).
    void snapTo(const glm::vec3& focus) { m_target = focus; m_hasTarget = true; }
    // Carried along with what he stands in (an aircraft's cabin): the camera moves with it, so its smoothing
    // follows him in the cabin's frame, not the world's (it would trail metres behind a plane at speed).
    // `turn`: the heading change, radians, + as atan2(x, z) grows.
    void carry(const glm::mat4& move, float turn);

    glm::vec3 position() const { return m_position; }
    float boom() const { return m_currentDistance; } // how far behind the focus it got (walls pull it in)
    glm::vec3 forward() const;
    float yawRadians() const;
    glm::mat4 view() const;
    glm::mat4 projection(float aspect) const;
    float currentNear() const; // the near plane in use (closer in first person)
    float currentFov() const { return m_fov; } // degrees, vertical

private:
    glm::vec3 m_target{0.0f};
    glm::vec3 m_position{0.0f};
    float m_currentDistance = 3.3f;
    float m_fov = 62.0f;
    float m_tight = 0.0f;       // 0..1: on foot with no room behind him, the view from his eyes (eased)
    float m_firstPerson = 0.0f; // 0..1: in a cabin with no room behind him, the view from his eyes (eased)
    bool m_hasTarget = false;
};

} // namespace sandbox
