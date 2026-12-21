#pragma once
// Drawing bar dice (activities/BarDice.h): five dice on the bar top showing
// what they show, the leather cup over them just after the slam, the camera
// from Teo's stool, and the HUD (the dice set aside, shakes, hands).

#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox::activities {

class BarDice;

class BarDiceView {
public:
    BarDiceView();
    ~BarDiceView();
    void draw(const BarDice& game, std::vector<redline::MeshInstance>& out) const;
    bool camera(const BarDice& game, glm::vec3& position, glm::vec3& lookAt, float& fovY) const;
    void drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const BarDice& game, float now, bool hidden) const;

private:
    std::unique_ptr<redline::Mesh> m_die, m_cup;
};

} // namespace sandbox::activities
