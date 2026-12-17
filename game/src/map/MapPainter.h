#pragma once
// Draws map shapes into the HUD (OverlayCanvas) through a view: world
// metres (x east, z south) to screen pixels, at any zoom and turned any way
// (the minimap turns with the camera), cut cleanly at the edge of a
// rectangle (the minimap's frame).

#include <redline/Overlay.h>

#include <glm/vec2.hpp>
#include <vector>

namespace sandbox::map {

struct MapView {
    glm::vec2 centre{0.0f};       // world point at the screen centre
    float scale = 1.0f;           // pixels per metre
    glm::vec2 up{0.0f, -1.0f};    // world direction that points up the screen (north = -Z)
    glm::vec2 screenCentre{0.0f}; // pixels
    glm::vec2 clipMin{0.0f}, clipMax{0.0f}; // the frame (pixels)
    bool clip = true;             // cut at the frame (off: the screen is the frame)

    glm::vec2 right() const { return {-up.y, up.x}; }
    glm::vec2 toScreen(glm::vec2 world) const
    {
        const glm::vec2 d = world - centre;
        return screenCentre + glm::vec2(d.x * right().x + d.y * right().y, -(d.x * up.x + d.y * up.y)) * scale;
    }
    glm::vec2 toWorld(glm::vec2 screen) const
    {
        const glm::vec2 s = (screen - screenCentre) / scale;
        return centre + right() * s.x - up * s.y;
    }
    // The world rectangle the frame shows (axis-aligned; generous when turned).
    void worldBounds(glm::vec2& mn, glm::vec2& mx) const;
    bool inside(glm::vec2 screen, float margin = 0.0f) const
    {
        return screen.x >= clipMin.x - margin && screen.y >= clipMin.y - margin && screen.x <= clipMax.x + margin &&
               screen.y <= clipMax.y + margin;
    }
};

class MapPainter {
public:
    MapPainter(redline::OverlayCanvas& canvas, const MapView& view) : m_canvas(canvas), m_view(view) {}

    // A convex polygon in screen pixels (cut at the frame).
    void convexScreen(const glm::vec2* pts, int count, redline::Rgba color);
    // The same in world metres.
    void convexWorld(const glm::vec2* pts, int count, redline::Rgba color);
    void rectWorld(glm::vec2 mn, glm::vec2 mx, redline::Rgba color);
    // A line `widthPx` pixels wide, between world points.
    void lineWorld(glm::vec2 a, glm::vec2 b, float widthPx, redline::Rgba color, bool roundEnds = false);
    void lineScreen(glm::vec2 a, glm::vec2 b, float widthPx, redline::Rgba color);
    void polylineWorld(const std::vector<glm::vec2>& pts, float widthPx, redline::Rgba color);
    // A disc / ring in screen pixels, cut at the frame.
    void discScreen(glm::vec2 c, float r, redline::Rgba color, int segments = 0);
    void ringScreen(glm::vec2 c, float r, float width, redline::Rgba color, int segments = 0);

    const MapView& view() const { return m_view; }
    redline::OverlayCanvas& canvas() { return m_canvas; }

private:
    redline::OverlayCanvas& m_canvas;
    const MapView& m_view;
    std::vector<glm::vec2> m_a, m_b;
};

} // namespace sandbox::map
