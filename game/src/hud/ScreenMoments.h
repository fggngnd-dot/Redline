#pragma once
// Short full-screen moments that sell a hit, kept apart from the HUD so
// they can be tested: for now the hard landing (one over-exposed teal frame
// with strong colour fringing and a radial smear, settling back to normal
// over about 1.2 s, as measured in the reference footage). The death
// sequence and the menus' blurred backdrop join it later (HUD milestone 2).
//
// Pure: main.cpp feeds it the player's (or their car's) vertical speed every
// frame and folds effects() into Renderer::screenEffects after the body's.

#include <redline/Renderer.h>

namespace sandbox::hud {

// Spots a hard landing in a stream of vertical speeds: falling fast one frame,
// stopped (or nearly) the next.
class LandingDetector {
public:
    // Slowest fall that counts (m/s into the ground). On foot ~ a 2.6 m drop;
    // in a car ~ a 1.2 m drop (suspension takes the small ones).
    float threshold = 7.0f;
    // vy: vertical velocity this frame (m/s, + up). Returns the speed of the
    // landing (m/s) on the frame it happens, else 0.
    float feed(float vy, float dt);
    void reset() { m_prev = 0.0f; m_have = false; }

private:
    float m_prev = 0.0f;
    bool m_have = false;
};

class ScreenMoments {
public:
    static constexpr float kLandingSeconds = 1.2f;

    // A landing at `speed` m/s (LandingDetector::feed). `threshold`: the
    // detector's, so harder landings flash harder.
    void landing(float speed, float threshold);
    // Real seconds (the flash plays out even in slow motion).
    void step(float dt);
    // Adds this frame's moments to `fx` (keeps whatever is stronger).
    // `reduceMotion`: no fringing or smear, a gentler flash.
    void apply(redline::ScreenEffects& fx, bool reduceMotion) const;
    // 0..1: how hard the current landing hit (0 = none playing).
    float landingStrength() const { return m_landingLeft > 0.0f ? m_landingStrength : 0.0f; }
    // Seconds since the landing (for checks).
    float landingAge() const { return kLandingSeconds - m_landingLeft; }

private:
    float m_landingLeft = 0.0f;
    float m_landingStrength = 0.0f;
};

} // namespace sandbox::hud
