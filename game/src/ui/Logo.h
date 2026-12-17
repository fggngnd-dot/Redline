#pragma once
// The REDLINE wordmark and its tachometer badge, drawn from shapes (no
// image): sharp at any size, and every piece can be animated on its own.

#include <redline/Overlay.h>

namespace sandbox::ui {

struct LogoStyle {
    glm::vec2 position{0.0f}; // top-left of the letters
    float height = 100.0f;    // cap height in pixels
    float alpha = 1.0f;
    float reveal = 1.0f;      // 0..1: letters slam in one after another
    float stripe = 1.0f;      // 0..1: the red line under the letters runs out
    float glow = 0.0f;        // 0..1: a hot white flash on the letters (the hit)
    bool tagline = true;      // "STATE OF KASKAW" under the stripe
};

// Width of the letters at a cap height (without the stripe's tail).
float logoWidth(float height);
void drawLogo(redline::OverlayCanvas& canvas, const LogoStyle& style);

// A rev counter: a ring of ticks with the red zone at the top end, and a
// needle at `needle` (0 = idle .. 1 = the red line, a bit past is allowed).
void drawTachometer(redline::OverlayCanvas& canvas, glm::vec2 centre, float radius, float needle, float alpha,
                    float ticksShown = 1.0f);

} // namespace sandbox::ui
