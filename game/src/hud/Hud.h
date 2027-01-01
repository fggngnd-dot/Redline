#pragma once
// Redline's main HUD, the part that's always up while you play:
//
//   * Top left: health, stamina and focus as three slim bars, each with its
//     core (the body system's long-term reserve) as a thin strip under it.
//     Health you just lost shows as a pale chunk that drains away.
//   * Top right: the wanted stars (hollow until earned, flashing while the
//     police search) and your cash under them.
//   * Top centre: a compass strip that turns with the camera: N/E/S/W,
//     your heading in degrees, and marks for your waypoint and anything
//     else that wants one (the hunting store, legendary animals).
//   * Round the edge of the screen: a glow toward any police nearby,
//     flashing red and blue, and toward anyone suspicious of you or on the
//     phone to 911, in yellow. Strongest for those behind you.
//   * Round the middle: an arrow toward whoever just hurt you, red for
//     gunfire and yellow for fists, bats and bites.
//
// The minimap (bottom left, with its 3D buildings) is map/MapUi.

#include "hud/HudLogic.h"

#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::hud {

// A mark on the compass.
struct CompassMark {
    glm::vec2 position{0.0f}; // world x/z
    redline::Rgba colour = redline::Rgba::white();
    std::string label;        // short, shown above the mark (with the distance)
    float showWithin = 1e9f;  // metres
};

// What the HUD shows this frame (main.cpp fills it in).
struct HudFrame {
    glm::vec2 me{0.0f};                     // the player (or their car), world x/z
    glm::vec3 me3{0.0f};
    glm::vec2 forward{0.0f, -1.0f};         // where the camera looks (flat)
    // Bars, each 0..1; a core < 0 has none (the body system is off).
    float health = 1.0f, healthCore = -1.0f;
    float stamina = 1.0f, staminaCore = -1.0f;
    float focus = 1.0f, focusCore = -1.0f;
    bool bodyBars = true;                   // stamina and focus shown at all
    int stars = 0;
    bool searching = false;                 // stars flash
    bool hot = false;                       // they can see you
    int cash = 0;
    std::string cashNote;                   // a small line under it ("": none)
    bool quiet = false;                     // the time travel game: no empty stars, and bars only when they've something to say
    std::vector<Threat> threats;
    std::vector<CompassMark> marks;
    bool metric = false;                    // distances on the compass
    // Radiation (nuclear/): the dosimeter shows when the dose rate is above
    // background or the player has taken a dose. Sv/h and Sv.
    float doseRate = 0.0f, dose = 0.0f;
    bool dosimeter = false;
};

// Fills in the threats round the player: officers and patrol cars, people
// calling the police, and anyone whose stealth meter is filling for you.
void gatherThreats(const Simulation& sim, glm::vec2 me, std::vector<Threat>& out);

class Hud {
public:
    Hud();
    void loadFont();

    // Hits since last frame (from Simulation::takeAttacks), at game time `now`.
    void attacked(const std::vector<Attack>& attacks, float now);
    void clearAttacks() { m_damage.clear(); }

    // A test pattern for screenshots and the dev menu: police behind you to
    // the left, a caller to your right, a gunshot and a punch.
    void addDemo(const HudFrame& f, float now);
    bool demo = false; // keep the demo's threats up
    // 0..1: a blast close by tints the whole screen red-pink for a moment (fx::ExplosionFx::screenFlash).
    float blastFlash = 0.0f;

    // Adds the HUD to renderer.overlay. `realTime` drives the flashing
    // (seconds, runs while paused too); `gameTime` ages the damage arrows.
    void draw(const HudFrame& f, redline::Renderer& renderer, glm::ivec2 size, float realTime, float gameTime,
              bool hidden);

    // Where the top-left bars end (pixels at 1080p): things listed under them start here.
    static constexpr float kBarsBottom = 132.0f;
    // Where the top-right block (stars, cash) ends (pixels at 1080p).
    static constexpr float kTopRightBottom = 122.0f;

private:
    void drawBars(const HudFrame& f, float u, float t);
    void drawTopRight(const HudFrame& f, float W, float u, float t);
    void drawCompass(const HudFrame& f, float W, float u);
    void drawDosimeter(const HudFrame& f, float u, float t);
    void drawEdgeGlow(const HudFrame& f, float W, float H, float u, float t);
    void drawDamage(const HudFrame& f, float W, float H, float u, float now);
    void icon(int which, glm::vec2 c, float r, redline::Rgba col);
    void star(glm::vec2 c, float r, redline::Rgba fill, redline::Rgba outline, float outlineWidth);

    redline::OverlayCanvas m_canvas;
    bool m_ready = false;
    DamageIndicators m_damage;
    std::vector<EdgeSample> m_edge;
    std::vector<EdgeSample> m_edgeShown; // eased, so glows fade in and out
    float m_lastTime = -1.0f;
    float m_frameDt = 0.0f;
    float m_now = 0.0f; // game time of this frame (for the shooters' fading glow)
    float m_shownHealth = 1.0f;  // the pale "just lost" chunk drains to the real value
    float m_healthHold = 0.0f;   // seconds left before it starts draining
    float m_lastHealth = 1.0f;
    float m_hitFlash = 0.0f;
    int m_lastStars = 0;
    float m_starPop = 0.0f;      // a star just earned grows and settles
    float m_barsUp = 0.0f;       // quiet: 0..1 shown, eased
    float m_barsHold = 0.0f;     // and seconds they stay after the last change
};

} // namespace sandbox::hud
