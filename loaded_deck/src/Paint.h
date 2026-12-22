#pragma once
// A small painter for the game's own printed things: felts, cards, chips, slot
// reels, carpet. Draws antialiased shapes and lettering into an image that
// becomes a texture layer. Everything on it is drawn by this code.
#include "Core.h"

#include <redline/Font.h>
#include <redline/Textures.h>

#include <functional>
#include <string>
#include <vector>

namespace deck {

struct Ink {
    glm::vec3 color{1.0f}; // sRGB
    float alpha = 1.0f;
};
constexpr glm::vec3 rgb(int hex)
{
    return {float((hex >> 16) & 255) / 255.0f, float((hex >> 8) & 255) / 255.0f, float(hex & 255) / 255.0f};
}

class Canvas {
public:
    Canvas(int width, int height, glm::vec3 background);
    int width() const { return m_w; }
    int height() const { return m_h; }

    // Everything below is in pixels from the top-left corner.
    void blend(int x, int y, const glm::vec3& c, float a);
    glm::vec3 at(int x, int y) const;
    void rect(glm::vec2 a, glm::vec2 b, Ink ink);
    void frame(glm::vec2 a, glm::vec2 b, float width, Ink ink);
    void roundRect(glm::vec2 a, glm::vec2 b, float radius, Ink ink, float outline = 0.0f); // outline 0 = filled
    void ellipse(glm::vec2 c, glm::vec2 r, Ink ink);
    void ring(glm::vec2 c, float inner, float outer, Ink ink, float a0 = 0.0f, float a1 = 7.0f);
    void line(glm::vec2 a, glm::vec2 b, float width, Ink ink);
    void polygon(const std::vector<glm::vec2>& pts, Ink ink); // any simple polygon
    void star(glm::vec2 c, float outer, float inner, int points, Ink ink, float turn = 0.0f);
    // Lettering, centred on c, turned clockwise by `angle`. size = capital height in pixels. Returns the width.
    float text(const redline::Font& font, const std::string& s, glm::vec2 c, float size, Ink ink, float angle = 0.0f,
               float stretch = 1.0f);
    // Round an arc: each letter turned to face the middle (or away from it).
    void textArc(const redline::Font& font, const std::string& s, glm::vec2 c, float radius, float midAngle, float size, Ink ink,
                 bool outward = true);
    // The playing-card suits (0 spade, 1 heart, 2 diamond, 3 club), h tall.
    void suit(int which, glm::vec2 c, float h, Ink ink, bool upsideDown = false);
    // Calls f(x, y, colour) for every pixel.
    void each(const std::function<void(int, int, glm::vec3&)>& f);

    std::shared_ptr<const std::vector<uint8_t>> pixels() const;

private:
    void shape(glm::vec2 lo, glm::vec2 hi, Ink ink, const std::function<float(glm::vec2)>& distance);
    int m_w, m_h;
    std::vector<glm::vec3> m_px;
};

// Value noise that tiles over `period` cells.
float tileNoise(float x, float y, int period, uint32_t seed);

// A texture layer from a painted canvas. `height` (metres of relief, tiling) gives the normal map;
// rough and metal are asked per pixel (null: the constants).
struct Finish {
    float roughness = 0.8f, metalness = 0.0f;
    float relief = 0.0f; // how strong the height map's slopes are
    std::function<float(int, int)> height, rough, metal;
};
int addPainted(redline::TextureLibrary& lib, const std::string& name, const Canvas& art, float tileMetres, const Finish& finish);

} // namespace deck
