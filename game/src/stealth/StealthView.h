#pragma once
#include <string>
// What you see of stealth: dumpsters and security cameras in the street,
// and the HUD: a detection meter over the head of everyone who's starting
// to notice you (an arc that fills, white "?" to amber to orange to a red
// "!"), arrows at the screen's edge for those behind you, how visible you
// are (the eye, bottom left), the F / E prompts, and a banner when the
// district you're in has no power.

#include <glm/mat4x4.hpp>
#include <memory>
#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::stealth {

class StealthView {
public:
    StealthView();
    ~StealthView();
    std::string extraPrompt; // another system's E prompt (a wallet to take, I4c), shown when nothing else is
    void loadHud();
    void draw(const Simulation& sim, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out);
    void drawHud(const Simulation& sim, redline::Renderer& renderer, glm::ivec2 size, const glm::mat4& viewProj,
                 const glm::vec3& viewPos, bool hidden);

    // Where the body's rings start at the bottom left (pixels at 1080p): the eye goes just right of them.
    float ringsX = 64.0f;

private:
    std::unique_ptr<redline::Mesh> m_dumpster, m_dumpsterOpen, m_camera, m_cameraLed;
    std::vector<std::unique_ptr<redline::Mesh>> m_dumpsterPaints; // a few colours
    redline::OverlayCanvas m_hud;
    bool m_hudReady = false;
    float m_shownVisibility = 1.0f;
};

} // namespace sandbox::stealth
