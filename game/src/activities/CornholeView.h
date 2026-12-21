#pragma once
// Drawing bags (activities/BarCornhole.h): both boards (sloped birch decks with
// a real hole, the aprons and back legs, a painted band), the bags on the
// decks, in the air and dead on the grass, Teo's aim mark on the far board,
// the camera from behind the pitcher's box, and the HUD.

#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox::activities {

class BarCornhole;

class CornholeView {
public:
    CornholeView();
    ~CornholeView();
    void draw(const BarCornhole& game, float now, std::vector<redline::MeshInstance>& out) const;
    bool camera(const BarCornhole& game, float dt, glm::vec3& position, glm::vec3& lookAt, float& fovY);
    void drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const BarCornhole& game, float now, bool hidden) const;

private:
    std::unique_ptr<redline::Mesh> m_board, m_bag[2], m_mark;
    glm::vec3 m_camAt{0.0f}, m_camLook{0.0f};
    bool m_camSet = false;
};

} // namespace sandbox::activities
