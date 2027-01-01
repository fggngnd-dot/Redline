#pragma once
// Drawing table shuffleboard (activities/BarShuffle.h): the weights (chrome
// base, red or blue cap), Teo's line down the board while he aims, the camera
// behind the shooting end (then over the scoring end as the weight runs), and
// the scoreboard, the swing meter and the prompt.

#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox::activities {

class BarShuffle;

class ShuffleView {
public:
    ShuffleView();
    ~ShuffleView();
    void draw(const BarShuffle& game, std::vector<redline::MeshInstance>& out) const;
    bool camera(const BarShuffle& game, float dt, glm::vec3& position, glm::vec3& lookAt, float& fovY);
    void drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const BarShuffle& game, float now, bool hidden) const;

private:
    std::unique_ptr<redline::Mesh> m_weight[2], m_dot;
    glm::vec3 m_camAt{0.0f}, m_camLook{0.0f};
    bool m_camSet = false;
};

} // namespace sandbox::activities
