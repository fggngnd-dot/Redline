#pragma once
// Draws map shapes into the HUD (OverlayCanvas) through a view: world
// metres (x east, z south) to screen pixels, at any zoom and turned any way
// (the minimap turns with the camera), cut cleanly at the edge of a
// rectangle (the minimap's frame).

#include <redline/Overlay.h>

#include <algorithm>
#include <cmath>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace sandbox::map {

struct MapView {
    glm::vec2 centre{0.0f};       // world point at the screen centre
    float scale = 1.0f;           // pixels per metre (at the centre)
    glm::vec2 up{0.0f, -1.0f};    // world direction that points up the screen (north = -Z)
    glm::vec2 screenCentre{0.0f}; // pixels
    glm::vec2 clipMin{0.0f}, clipMax{0.0f}; // the frame (pixels)
    bool clip = true;             // cut at the frame (off: the screen is the frame)
    // The pause map's 3D view: a camera `tilt` radians off straight down,
    // looking at `centre` from `distance` metres away (perspective). At tilt 0
    // the ground maps exactly as the flat map (heights still lean away from
    // the middle, as from a helicopter overhead).
    float tilt = 0.0f;
    float distance = 0.0f;        // 0: flat (no perspective at all)

    glm::vec2 right() const { return {-up.y, up.x}; }
    bool perspective() const { return distance > 0.0f; }
    // A world point at height h (metres above the ground) to the screen.
    glm::vec2 toScreen(glm::vec2 world, float h = 0.0f) const
    {
        const glm::vec2 d = world - centre;
        const float rx = d.x * right().x + d.y * right().y, ry = d.x * up.x + d.y * up.y;
        if (!perspective())
            return screenCentre + glm::vec2(rx, -ry) * scale;
        const float st = std::sin(tilt), ct = std::cos(tilt);
        const float depth = std::max(distance * 0.05f, distance + ry * st - h * ct);
        const float k = scale * distance / depth;
        return screenCentre + glm::vec2(rx, -(ry * ct + h * st)) * k;
    }
    // How many pixels a metre is at a ground point (the scale shrinks into the distance when tilted).
    float scaleAt(glm::vec2 world, float h = 0.0f) const
    {
        if (!perspective())
            return scale;
        const glm::vec2 d = world - centre;
        const float ry = d.x * up.x + d.y * up.y;
        const float depth = std::max(distance * 0.05f, distance + ry * std::sin(tilt) - h * std::cos(tilt));
        return scale * distance / depth;
    }
    // Where the camera is (world x, z) and how high: for which walls face it.
    glm::vec3 eye() const
    {
        const float st = std::sin(tilt), ct = std::cos(tilt);
        const glm::vec2 g = centre - up * (distance * st);
        return {g.x, distance * ct, g.y};
    }
    // How far a world point is up the screen from the centre (metres, along `up`).
    float along(glm::vec2 world) const { const glm::vec2 d = world - centre; return d.x * up.x + d.y * up.y; }
    // Tilted, nothing nearer the camera than this (along `up`) is drawn: points
    // behind the eye would fly off across the screen.
    float nearAlong() const
    {
        const float st = std::sin(tilt);
        return perspective() && st > 1e-3f ? -0.8f * distance / st : -1e30f;
    }
    bool inFront(glm::vec2 world) const { return along(world) >= nearAlong(); }
    // A screen point to the ground (h = 0) under it.
    glm::vec2 toWorld(glm::vec2 screen) const
    {
        if (!perspective()) {
            const glm::vec2 s = (screen - screenCentre) / scale;
            return centre + right() * s.x - up * s.y;
        }
        const float F = scale * distance;
        const float a = (screen.x - screenCentre.x) / F, b = (screenCentre.y - screen.y) / F;
        const float st = std::sin(tilt), ct = std::cos(tilt);
        const float den = std::max(ct - b * st, 0.08f); // above the horizon: clamp far away
        const float ry = b * distance / den;
        const float depth = distance + ry * st;
        const float rx = a * depth;
        return centre + right() * rx + up * ry;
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
    // A screen segment (or point, a == b) grown by `pad` pixels lies wholly outside the frame.
    bool offScreen(glm::vec2 a, glm::vec2 b, float pad) const;
    // Cuts a world segment where it passes behind the tilted view's eye (false: all behind).
    bool clipNear(glm::vec2& a, glm::vec2& b) const;
    redline::OverlayCanvas& m_canvas;
    const MapView& m_view;
    std::vector<glm::vec2> m_a, m_b;
};

} // namespace sandbox::map
