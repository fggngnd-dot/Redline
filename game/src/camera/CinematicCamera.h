#pragma once
// The camera director for cutscenes and scripted shots: a virtual camera
// operator on a real rig with a real lens.
//
// Rockstar's cutscene cameras are moved by a person on the motion-capture
// stage, so they carry a person's weight, lag and small mistakes. Redline has
// no stage, so this fakes the operator (research doc: "Redline cinematic
// camera: research and build plan"):
//   - the shot says where the camera wants to be and what it looks at,
//     worked out from where the people and cars are this frame (Shot.h);
//   - the operator follows that with springs: quick and a little loose
//     handheld, floating on a Steadicam, smooth on a dolly or crane, rigid on
//     a car mount. Springs work on the offset from the subject, so a camera
//     on a car at 100 km/h doesn't fall behind;
//   - the rig's own shake goes on top (breathing, sway, hand jitter, road
//     buzz) as smooth noise turning the camera about the operator's head;
//   - the lens is a focal length (FOV from a Super 35 sensor), with focus
//     pulled by a focus puller who now and then overshoots, and depth of
//     field from the thin-lens circle of confusion;
//   - the 180-degree line: both people's close shots stay on one side of
//     the line between them for the whole scene.
// The camera never ends up inside a wall (a ray from what it looks at).

#include "camera/Shot.h"

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cstdint>

namespace redline::physics { class PhysicsWorld; }

namespace sandbox {

class CinematicCamera {
public:
    // How strong the rig's shake is (settings: camera shake, 0..1).
    float shakeScale = 1.0f;

    // frame: the shot this frame, or null when there is none (or the shot
    // is `shot play`): the camera then glides back to the playable camera.
    // game*: the playable camera this frame, to blend from and back to.
    // physics may be null (no wall checks).
    void update(const cam::ShotFrame* frame, float dt, const redline::physics::PhysicsWorld* physics,
                const glm::vec3& gamePosition, const glm::vec3& gameForward, float gameFovY);
    // Forget everything (a new mission, a load).
    void reset();

    // 0: the playable camera; 1: all cinematic; between: blending.
    float weight() const { return m_weight; }
    bool active() const { return m_weight > 0.0f; }
    // 0..1, how much of a cutscene this is (bars, grain); eases in and out.
    float cutscene() const { return m_cutscene; }

    glm::vec3 position() const { return m_position; }
    glm::vec3 forward() const { return m_forward; }
    glm::vec3 up() const { return m_up; }
    float fovY() const { return m_fovY; } // degrees
    glm::mat4 view() const;
    glm::mat4 projection(float aspect) const;
    // Depth of field: metres to what's sharp, and the blur (pixels at 1080p)
    // of something infinitely far; 0 when there's no depth of field.
    float focusDistance() const { return m_focus; }
    float blurPixels() const { return m_blur; }

    // For the checks: where the operator is heading (before shake), the
    // side of the 180-degree line (+1/-1) and the focal length now.
    glm::vec3 wantedPosition() const { return m_wantEye; }
    glm::vec3 wantedAim() const { return m_wantAim; }
    float lineSide() const { return m_side; }
    float focalLength() const { return m_mm; }

    // Focal length (mm, Super 35 at 16:9) to vertical field of view (degrees), and back.
    static float fovForLens(float mm);
    static float lensForFov(float fovDegrees);

private:
    struct Spring {
        glm::vec3 x{0.0f}, v{0.0f};
        void step(const glm::vec3& target, float omega, float zeta, float dt);
    };
    // Where the shot wants the camera (eye) and what it looks at (aim), and
    // the point both are measured from (the subject, so springs ride along).
    bool compose(const cam::ShotFrame& f, glm::vec3& eye, glm::vec3& aim, glm::vec3& anchor) const;
    void pickSide(const cam::ShotFrame& f, const redline::physics::PhysicsWorld* physics);

    // The operator (offsets from the anchor).
    Spring m_eye, m_aim;
    float m_focusPos = 10.0f, m_focusVel = 0.0f;
    glm::vec3 m_wantEye{0.0f}, m_wantAim{0.0f};
    uint32_t m_serial = 0, m_scene = 0;
    bool m_have = false;  // a shot is running
    float m_lateTimer = 0.0f;
    float m_time = 0.0f;  // for the shake
    float m_side = 1.0f;  // the 180-degree line
    float m_mm = 35.0f;
    float m_focusOvershoot = 0.0f;

    // Blends: from a snapshot to the live shot, or from the shot back to the game.
    struct Pose {
        glm::vec3 position{0.0f}, forward{0.0f, 0.0f, -1.0f};
        float fov = 60.0f;
    };
    Pose m_from;          // what we're blending from
    float m_blend = 0.0f, m_blendTime = 0.0f; // seconds into the blend, its length (0: none)
    bool m_returning = false;
    Pose m_shotPose;      // the cinematic pose (before blending), kept for the way back

    float m_weight = 0.0f, m_cutscene = 0.0f;
    glm::vec3 m_position{0.0f}, m_forward{0.0f, 0.0f, -1.0f}, m_up{0.0f, 1.0f, 0.0f};
    float m_fovY = 60.0f;
    float m_focus = 10.0f, m_blur = 0.0f;
};

} // namespace sandbox
