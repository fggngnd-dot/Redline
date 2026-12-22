#pragma once
// Drawing the darts game (activities/BarDarts.h): the board face (sixty-two
// beds in their real colours, the number ring), the darts in flight and in the
// board, Teo's drifting reticle, the camera from the oche, and the HUD.

#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox::activities {

class BarDarts;

class DartsView {
public:
    DartsView();
    ~DartsView();
    void draw(const BarDarts& darts, std::vector<redline::MeshInstance>& out) const;
    bool camera(const BarDarts& darts, glm::vec3& position, glm::vec3& lookAt, float& fovY) const;
    void drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const BarDarts& darts, float now, bool hidden) const;

private:
    std::unique_ptr<redline::Mesh> m_board, m_dart, m_reticle;
};

} // namespace sandbox::activities
