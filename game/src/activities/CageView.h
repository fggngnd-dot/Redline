#pragma once
// Drawing the batting cages (activities/BattingCage.h): the ball in and out,
// the bat coming round (cocked, through the zone, follow-through), the
// machine's ready light, the catcher's-eye camera and the board.

#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox::activities {

class BattingCage;

class CageView {
public:
    CageView();
    ~CageView();
    void draw(const BattingCage& cage, std::vector<redline::MeshInstance>& out) const;
    bool camera(const BattingCage& cage, glm::vec3& position, glm::vec3& lookAt, float& fovY) const;
    void drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const BattingCage& cage, float now, bool hidden) const;

private:
    std::unique_ptr<redline::Mesh> m_ball, m_bat, m_lightOn, m_lightOff;
};

} // namespace sandbox::activities
