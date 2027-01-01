#pragma once
// Redline's death sequence (HUD milestone H2), timed from the reference
// footage, with our own word and look:
//
//   0.0 s  hard cut to a low side angle on Teo, the world at a quarter speed,
//          the HUD gone, the frame flooded deep red with sparks streaking out;
//   0.6 s  the red drains to near-monochrome grey while he tumbles;
//   1.8 s  cut to a wide, red-washed frame: the brush word FLATLINED lands in
//          the middle and a heart-monitor trace runs under it, one last beat,
//          then flat. The world comes back up to speed behind it and the word
//          holds until the player wakes up at the hospital.
//
// Getting arrested shows CUFFED the same way, without the slow motion,
// sparks or red (a plain grey hold).
//
// The timeline, the camera placement and the screen effects are pure (tests/
// HudChecks.cpp); draw() adds the sparks, the word and the trace to the overlay.

#include "camera/CameraHandoff.h"

#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <glm/vec3.hpp>
#include <string>

namespace redline::physics {
class PhysicsWorld;
}

namespace sandbox::hud {

class DeathScreen {
public:
    // Seconds of real time from the moment of death.
    static constexpr float kRedEnds = 0.6f;
    static constexpr float kGreyEnds = 1.4f;
    static constexpr float kWordAt = 1.8f;
    static constexpr float kSlow = 0.25f;       // game speed until the word
    static constexpr float kSpeedUp = 0.6f;     // then back to normal over this long

    enum class Kind { Death, Arrest };
    static const char* word(Kind k) { return k == Kind::Death ? "FLATLINED" : "CUFFED"; }

    // Starts the sequence. `body`: Teo's pelvis; `viewPos`/`viewForward`: the
    // camera he was seen from (the cut goes to his side of that line).
    // `physics` (may be null) keeps both camera spots out of walls.
    void begin(Kind kind, const glm::vec3& body, const glm::vec3& viewPos, const glm::vec3& viewForward,
               const redline::physics::PhysicsWorld* physics);
    void end() { m_active = false; }
    bool active() const { return m_active; }
    Kind kind() const { return m_kind; }
    float age() const { return m_age; }
    // Real seconds (it plays at its own pace whatever the world's speed).
    void step(float realDt);

    // How fast the world runs (multiply the sim's step).
    float timeScale() const;
    // The HUD hides from the cut until the end.
    bool hidesHud() const { return m_active; }
    // Where to look from: the low side shot, then the wide one. `body` is
    // where Teo's pelvis is now (the camera turns to keep him framed).
    cam::CameraPose camera(const glm::vec3& body) const;
    // The red flood, the grey drain and the red-washed hold. Adds to `fx`.
    void screenEffects(redline::ScreenEffects& fx, bool reduceMotion) const;
    // 0..1: how far the word has landed (0 before kWordAt).
    float wordIn() const;

    // The overlay: sparks, the word, the trace. `brushFont` < 0: title font.
    void loadFonts();
    void draw(redline::Renderer& renderer, glm::ivec2 size, bool reduceMotion);

private:
    redline::OverlayCanvas m_canvas;
    int m_brush = -1;
    bool m_ready = false;
    bool m_active = false;
    Kind m_kind = Kind::Death;
    float m_age = 0.0f;
    glm::vec3 m_low{0.0f}, m_wide{0.0f};  // the two camera spots
    glm::vec3 m_lookOffset{0.0f};         // where on him each looks (above the pelvis)
    uint32_t m_seed = 1;
};

} // namespace sandbox::hud
