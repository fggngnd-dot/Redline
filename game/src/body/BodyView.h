#pragma once
// What you see of the body system: the cores HUD (health, stamina, focus
// rings with their cores inside), status lines ("Drunk", "Broken leg"),
// the pocket and body panel (I), shop menus, the screen effects (drunk,
// high, withdrawal, hurt...), aim sway, and the vendors' carts and
// storefronts in the street.

#include "body/BodyShops.h"

#include <glm/vec2.hpp>
#include <memory>
#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <string>
#include <vector>

namespace redline {
class Window;
}

namespace sandbox {
class Simulation;
}

namespace sandbox::body {

class Body;

struct PocketInput {
    bool togglePanel = false; // I
    int browse = 0;           // N / M while the panel is open
    bool use = false;         // U
};

class BodyView {
public:
    float ringsX = 64.0f; // (no longer drawn: the cores are bars on the main HUD) kept for the stealth eye
    float statusTop = 160.0f; // where the status lines start, under the main HUD's bars (pixels at 1080p)
    BodyView();
    ~BodyView();

    void loadHud();
    // Pocket keys (I, U, and N / M while the panel is open and no shop menu is).
    PocketInput readInput(redline::Window& window, bool onFoot, bool shopOpen) const;
    // Uses pocket items and turns the body's messages into toasts.
    void update(Simulation& sim, const PocketInput& in, float dt);
    bool panelOpen() const { return m_panel; }
    void setPanelOpen(bool open) { m_panel = open; }

    // The screen effects for this frame (smoothed), from the body and the health bar.
    redline::ScreenEffects screenEffects(const Simulation& sim, float dt);
    // Aim sway this frame (degrees to add to the camera's pitch and yaw) while aiming.
    glm::vec2 aimSway(const Simulation& sim, bool aiming, float dt);

    // Carts, storefronts and doorways (built the first time each is placed).
    void draw(const BodyShops& shops, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);
    // Adds the HUD to renderer.overlay.
    void drawHud(const Simulation& sim, const BodyShops& shops, int cash, redline::Renderer& renderer, glm::ivec2 size,
                 bool hidden);

private:
    void toast(const std::string& s, float time);

    redline::OverlayCanvas m_hud;
    bool m_hudReady = false;
    std::vector<redline::OverlayVertex> m_scratch;
    bool m_panel = false;
    int m_pocketSel = 0;
    struct Toast {
        std::string text;
        float time;
    };
    std::vector<Toast> m_toasts;
    float m_time = 0.0f;
    redline::ScreenEffects m_fx;
    double m_lastClock = -1.0;
    float m_fade = 0.0f; // after time passes (sleep, a workout): fades back in
    glm::vec2 m_swayLast{0.0f};
    std::vector<std::unique_ptr<redline::Mesh>> m_vendorMeshes; // per vendor (null: not built / nothing to draw)
    std::unique_ptr<redline::Mesh> m_barberPole; // the spinning striped pole by a barbershop's door (LB2)
    double m_poleClock = -1.0;
    float m_poleSpin = 0.0f;
};

} // namespace sandbox::body
