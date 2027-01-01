#pragma once
// Smooth hand-offs between the playable cameras: getting into a car, the view
// rises and pulls back from over Teo's shoulder to the chase view over about
// 1.7 s (no cut); getting out, it eases back down to the shoulder over about
// 1.5 s while he climbs out. Measured from the reference footage (see the
// footage study doc): the blend overlaps the door animation, never waits for it.
//
// Pure maths: main.cpp hands it the pose the old camera had when the switch
// happened, then each frame the pose the new camera wants; it returns where
// to draw from. The old pose rides along with the subject (a car pulling
// away doesn't leave the camera behind), and the blend eases in and out
// (smootherstep), so it starts and lands without a jolt.

#include <glm/vec3.hpp>

namespace sandbox::cam {

struct CameraPose {
    glm::vec3 position{0.0f};
    glm::vec3 forward{0.0f, 0.0f, -1.0f}; // unit
    float fov = 60.0f;                    // degrees, vertical
};

class CameraHandoff {
public:
    // Measured: entering 1.5-2 s, exiting about 1.5 s.
    static constexpr float kEnterSeconds = 1.7f;
    static constexpr float kExitSeconds = 1.5f;

    // Starts a blend from `from` (the old camera's last pose). `subject` is
    // what both cameras follow (the car, Teo), so the old pose can ride with it.
    void begin(const CameraPose& from, const glm::vec3& subject, float seconds);
    void cancel() { m_left = 0.0f; }
    bool active() const { return m_left > 0.0f; }

    // Each frame, after the new camera has updated: where to look from now.
    // `to` is the new camera's own pose and `subject` where the subject is now.
    // Returns `to` unchanged when no blend is running.
    CameraPose apply(const CameraPose& to, const glm::vec3& subject, float dt);

    // 0 at the start of a blend, 1 when it lands (1 when idle).
    float progress() const { return m_seconds > 0.0f ? 1.0f - m_left / m_seconds : 1.0f; }

    // The easing curve (0..1 -> 0..1, flat at both ends).
    static float ease(float t);

private:
    CameraPose m_from;
    glm::vec3 m_subject{0.0f}; // where the subject was when the blend began
    float m_seconds = 0.0f, m_left = 0.0f;
};

} // namespace sandbox::cam
