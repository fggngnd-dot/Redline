#pragma once
// Drawing mini golf (activities/GolfRound.h): the ball (its height on the
// ramps), the putter at address and drawn back with the meter, the aim line,
// the lift bridge's leaf going up and down, the camera behind the ball (and
// riding with it while it rolls), the HUD (hole, strokes, meter, the card).

#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox::activities {

class GolfRound;

class GolfView {
public:
    GolfView();
    ~GolfView();
    // Every visible hole's bridge (the leaf moves whether or not anyone's playing) and, in a round, the rest.
    void draw(const GolfRound& round, std::vector<redline::MeshInstance>& out) const;
    bool camera(const GolfRound& round, float dt, glm::vec3& position, glm::vec3& lookAt, float& fovY);
    void drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const GolfRound& round, float now, bool hidden) const;

private:
    std::unique_ptr<redline::Mesh> m_ball, m_putter, m_dot, m_leaf;
    glm::vec3 m_camAt{0.0f}, m_camLook{0.0f};
    bool m_camInit = false;
};

} // namespace sandbox::activities
