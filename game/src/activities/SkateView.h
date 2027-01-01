#pragma once
// Drawing the Grindhouse skate plaza's session (activities/SkateSession.h):
// Teo's rental board (a 32" maple deck with concave and kicks, black grip,
// the graphic underneath, cast trucks with kingpins and bushings, four 54 mm
// urethane wheels), the follow camera a filmer would hold, and the HUD
// (session score, the combo building up, the last trick, the record board).

#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox::activities {

class SkateSession;

class SkateView {
public:
    SkateView();
    ~SkateView();
    void draw(const SkateSession& s, std::vector<redline::MeshInstance>& out) const;
    bool camera(const SkateSession& s, float dt, glm::vec3& position, glm::vec3& lookAt, float& fovY);
    void drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const SkateSession& s, float now, bool hidden) const;

private:
    std::unique_ptr<redline::Mesh> m_board;
    glm::vec3 m_camAt{0.0f}, m_camLook{0.0f}, m_dir{0.0f, 0.0f, 1.0f};
    bool m_camInit = false;
};

} // namespace sandbox::activities
