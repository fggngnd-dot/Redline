#pragma once
// The mini-mart's HUD (shops S2): the counter's shelf list in the station's
// colours, the receipt slip the till prints, prompts and the last sale.

#include "shops/MiniMart.h"

#include <glm/vec2.hpp>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

namespace sandbox::shops {

class MiniMartView {
public:
    void loadHud();
    void drawHud(const MiniMart& mart, const Simulation& sim, redline::Renderer& renderer, glm::ivec2 size, bool hidden);

private:
    redline::OverlayCanvas m_hud;
    bool m_ready = false;
};

} // namespace sandbox::shops
