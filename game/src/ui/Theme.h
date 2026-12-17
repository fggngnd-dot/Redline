#pragma once
// Colours, fonts and small drawing helpers shared by every menu screen.

#include <redline/Overlay.h>

#include <string>
#include <vector>

namespace sandbox::ui::theme {

// Fonts baked into the overlay image (see FrontEnd::loadFonts).
constexpr int kTitleFont = 0;    // Bebas Neue: headings, menu items (same as the HUD)
constexpr int kTextFont = 1;     // Barlow SemiBold: everything you read
constexpr int kReadableFont = 2; // Atkinson Hyperlegible: the "easy to read" option

inline redline::Rgba red(float a = 1.0f) { return {0.93f, 0.13f, 0.18f, a}; }
inline redline::Rgba text(float a = 1.0f) { return {0.96f, 0.95f, 0.93f, a}; }
inline redline::Rgba muted(float a = 1.0f) { return {0.66f, 0.68f, 0.72f, a}; }
inline redline::Rgba panel(float a = 0.78f) { return {0.025f, 0.03f, 0.045f, a}; }
inline redline::Rgba gold(float a = 1.0f) { return {1.0f, 0.78f, 0.32f, a}; }

// Splits text into lines no wider than `width` at `px` (in the canvas's current font).
std::vector<std::string> wrap(const redline::OverlayCanvas& canvas, const std::string& text, float px, float width);

// A key or button label in a small box: [ ESC ]. Returns its width.
float keyCap(redline::OverlayCanvas& canvas, const std::string& label, glm::vec2 leftBaseline, float px, float alpha);

} // namespace sandbox::ui::theme
