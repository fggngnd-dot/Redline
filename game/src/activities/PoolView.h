#pragma once
// Drawing the bar pool game (activities/Pool.h): the sixteen balls rolling
// (each turning by its own spin, so english and draw show), the cue over the
// ball with its stroke drawn back as the power builds, a short aim line to
// the first ball, the camera down the cue, and the HUD: whose shot, groups,
// the balls left, power and english, the stake.

#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <glm/gtc/quaternion.hpp>

#include <array>
#include <memory>
#include <vector>

namespace sandbox::activities {

class BarPool;

class PoolView {
public:
    PoolView();
    ~PoolView();

    void draw(const BarPool& pool, float dt, std::vector<redline::MeshInstance>& out);
    // Down the cue while Teo shoots, over the table while the balls run or the other player's up. False: the normal camera.
    bool camera(const BarPool& pool, float dt, glm::vec3& position, glm::vec3& lookAt, float& fovY);
    void drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const BarPool& pool, float now, bool hidden) const;

private:
    std::array<std::unique_ptr<redline::Mesh>, 16> m_balls;
    std::unique_ptr<redline::Mesh> m_cue, m_dot;
    std::array<glm::quat, 16> m_turn{};
    glm::vec3 m_camAt{0.0f}, m_camLook{0.0f};
    bool m_camSet = false;
};

} // namespace sandbox::activities
