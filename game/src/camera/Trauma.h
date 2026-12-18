#pragma once
// Camera shake from big moments, for every camera (on foot, driving,
// cutscenes): blasts, a building coming down, the propane tank going up,
// hard crashes. Squirrel Eiserloh's "trauma" model (GDC 2016): events add
// trauma (0..1), it drains at ~0.9 a second, and the shake is trauma squared,
// so small knocks barely show and big ones hit hard. The shake is smooth
// noise (~14 Hz) turning the view, up to 3 degrees pitch and yaw and 2 of
// roll, never moving it (so it can't push the camera into a wall).
// A blast far away is seen before it's felt: the shockwave arrives at the
// speed of sound.

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <vector>

namespace sandbox {

class CameraTrauma {
public:
    float scale = 1.0f; // settings: camera shake (0 = none)

    void add(float amount);
    // Keeps at least this much (a car at speed: road buzz; sprinting: the run).
    void sustain(float level);
    // Something at `at` that shakes the camera by `amount` up close and not at
    // all from `reach` metres; felt when its shockwave reaches `listener`.
    void felt(const glm::vec3& at, const glm::vec3& listener, float amount, float reach);
    void step(float dt);
    void clear();

    float trauma() const { return m_trauma; }
    // The shake this frame, degrees: pitch, yaw, roll.
    glm::vec3 angles() const { return m_angles; }
    // `view` with the shake turned in (camera space).
    glm::mat4 apply(const glm::mat4& view) const;

private:
    struct Pending {
        float delay, amount;
    };
    std::vector<Pending> m_pending;
    float m_trauma = 0.0f, m_time = 0.0f;
    glm::vec3 m_angles{0.0f};
};

} // namespace sandbox
