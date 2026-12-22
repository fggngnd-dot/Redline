#pragma once
// Tokyo Bay under the typhoon: the waves the shaders draw, and the same ones
// for the boats to ride.
#include "../Night.h"

#include <redline/Mesh.h>

#include <memory>
#include <vector>

namespace deck {

class Bay {
public:
    Bay();
    void update(const Weather& w, float seconds);
    // Height of the sea over still water, metres, and its slope.
    float height(glm::vec2 at, glm::vec2* slope = nullptr) const;
    // Into the frame: the waves, and the moving water round the eye (only near the bay).
    void draw(const glm::vec3& eye, redline::Environment& env, std::vector<redline::MeshInstance>& out) const;
    static float open(glm::vec2 at); // 0.15 in the canals .. 1 out in the bay

private:
    static constexpr int kWaves = 14;
    struct Wave { float dir = 0.0f, k = 1.0f, amp = 0.0f, phase = 0.0f; };
    Wave m_waves[kWaves];
    float m_time = 0.0f, m_squeeze = 0.0f, m_severity = 0.0f, m_windDir = 0.0f;
    std::unique_ptr<redline::Mesh> m_patch;
};

} // namespace deck
