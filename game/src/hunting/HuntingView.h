#pragma once
#include "../hud/Hud.h"
// What hunting looks like on screen: the wind and how much you're giving
// yourself away, prompts ("Hold E to skin the elk") and the skinning bar,
// the store counter's menu, cash, health, the date and what's in season,
// the hunter's eye (track readings and animals named in the field), a
// compass with the store and the legends' haunts, and the rifle scope.
// Also reads the hunting keys: E (interact), C (hunter's eye), 1-8 (store).

#include "Hunting.h"

#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <glm/mat4x4.hpp>

namespace redline {
class Window;
}

namespace sandbox {
class Simulation;
}

namespace sandbox::hunting {

class HuntingView {
public:
    bool showDate = true;       // the hunting calendar's date (the time travel game has its own)
    bool besideMinimap = false; // the minimap is in the bottom-left corner: no health bar, wind gauge above it
    void loadHud(); // the same font as the combat HUD (same baked image)

    HuntingInput readInput(const redline::Window& window, const Hunting& hunting, bool onFoot);
    // Keys the hunting HUD has taken this frame from the weapons:
    // E (weapon cycle) while there's something to do here, the number keys at the counter.
    static bool takesInteractKey(const Hunting& h) { return !h.prompt().empty(); }
    static bool takesNumberKeys(const Hunting& h) { return h.storeOpen(); }

    // Adds the hunting HUD after the combat HUD. `cameraYaw`: radians (0 = north).
    // The compass marks for the main HUD (hud/Hud.h): the Ironback Outdoor store,
    // and each legendary animal once Earl has told you about it.
    void compassMarks(const Simulation& sim, std::vector<hud::CompassMark>& out) const;
    void drawHud(redline::Renderer& renderer, glm::ivec2 size, const Simulation& sim, float cameraYaw,
                 const glm::mat4& viewProj, bool scoped, bool flying);

private:
    redline::OverlayCanvas m_hud;
    bool m_ready = false;
};

} // namespace sandbox::hunting
