#pragma once
// The emote wheel: hold the middle mouse button, move the mouse toward a
// gesture (wave, thumbs up, salute, arms crossed...), let go. Teo does it on
// the spot (motion/Emotes.h); moving off, drawing a weapon or a fight ends it.

#include "motion/Emotes.h"

#include <glm/vec2.hpp>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

namespace redline {
class Window;
}

namespace sandbox::ui {

class EmoteWheel {
public:
    void loadHud();
    // Reads the wheel; returns the gesture picked this frame (-1: none).
    // `allowed`: on foot and free to gesture.
    int readInput(redline::Window& window, bool allowed);
    bool open() const { return m_open; }
    void drawHud(redline::Renderer& renderer, glm::ivec2 size);

private:
    redline::OverlayCanvas m_hud;
    bool m_ready = false, m_open = false;
    glm::vec2 m_cursor{0.0f};
    int m_hover = -1;
};

} // namespace sandbox::ui
