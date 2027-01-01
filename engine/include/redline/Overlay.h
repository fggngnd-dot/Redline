#pragma once
// Builds the 2D overlay (HUD) the renderer draws over each frame: plain
// shapes and text in pixels, from the top-left corner of the window.
//
//   OverlayCanvas hud;
//   hud.loadFont("assets/fonts/bebasneue/BebasNeue-Regular.ttf");
//   renderer.setOverlayImage(hud.imageWidth(), hud.imageHeight(), hud.image()); // once
//   ...every frame:
//   hud.begin(renderer.overlay);
//   hud.text("12 / 84", {40, 60}, 32, Rgba::white());
//   (the renderer draws whatever is in renderer.overlay)

#include "redline/Font.h"
#include "redline/Renderer.h"

#include <array>
#include <cstdint>
#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace redline {

// A colour in sRGB with alpha, each 0..1.
struct Rgba {
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
    static Rgba white(float alpha = 1.0f) { return {1.0f, 1.0f, 1.0f, alpha}; }
    static Rgba black(float alpha = 1.0f) { return {0.0f, 0.0f, 0.0f, alpha}; }
    Rgba withAlpha(float alpha) const { return {r, g, b, a * alpha}; }
    uint32_t packed() const; // premultiplied, as OverlayVertex wants it
};

enum class TextAlign { Left, Center, Right };

class OverlayCanvas {
public:
    OverlayCanvas();
    // Bakes the printable ASCII letters of a font into the image. Without a
    // font, text() draws nothing (shapes still work). This is font 0.
    bool loadFont(const std::string& path);
    // Bakes another font into the free space below the first, at the given
    // pixel sizes (the first font's place in the image never changes, so
    // canvases that baked only it can share the image). Returns its number
    // for setFont(), or -1 (missing file, or no room left).
    int addFont(const std::string& path, const std::vector<float>& sizes);
    // The same, baking only the letters in `only` (the rest draw as nothing):
    // a big display face for a few words (the death screen's brush lettering).
    int addFont(const std::string& path, const std::vector<float>& sizes, const std::string& only);
    // Bakes a font again in the same place (same sizes): to swap the text face
    // at run time. False if it doesn't fit there.
    bool replaceFont(int font, const std::string& path);
    // Which font text() and friends use from now on.
    void setFont(int font) { m_font = (font >= 0 && size_t(font) < m_fonts.size()) ? font : 0; }
    int font() const { return m_font; }

    const std::vector<uint8_t>& image() const { return m_image; }
    uint32_t imageWidth() const { return kImageWidth; }
    uint32_t imageHeight() const { return kImageHeight; }

    // Starts drawing into `out` (cleared), until the next begin().
    void begin(std::vector<OverlayVertex>& out);
    // Starts drawing into `out` after what is already there (a second HUD
    // layer sharing the same font image).
    void append(std::vector<OverlayVertex>& out) { m_out = &out; }

    void triangle(glm::vec2 a, glm::vec2 b, glm::vec2 c, Rgba color);
    void quad(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d, Rgba color);
    void rect(glm::vec2 topLeft, glm::vec2 size, Rgba color);
    // A quad with its own colour at each corner (a, b, c, d in order round it): gradients.
    void quad(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d, Rgba ca, Rgba cb, Rgba cc, Rgba cd);
    void verticalGradient(glm::vec2 topLeft, glm::vec2 size, Rgba top, Rgba bottom);
    // Part of the renderer's picture image (Renderer::setOverlayPictures): `uv0`..`uv1`
    // in it (0..1), drawn over `topLeft`..+`size`, tinted (white = as it is).
    void picture(glm::vec2 topLeft, glm::vec2 size, glm::vec2 uv0, glm::vec2 uv1, Rgba tint = Rgba::white());
    void horizontalGradient(glm::vec2 topLeft, glm::vec2 size, Rgba left, Rgba right);
    // A rectangle outline `width` pixels thick, inside the rectangle.
    void frame(glm::vec2 topLeft, glm::vec2 size, float width, Rgba color);
    // A straight line `width` pixels thick.
    void line(glm::vec2 a, glm::vec2 b, float width, Rgba color);
    // Part of a ring between two radii, from angle a0 to a1 (radians; 0 =
    // right, growing clockwise on screen, i.e. toward +y).
    void arc(glm::vec2 centre, float innerRadius, float outerRadius, float a0, float a1, Rgba color, int segments = 0);
    void disc(glm::vec2 centre, float radius, Rgba color) { arc(centre, 0.0f, radius, 0.0f, 6.2831853f, color); }
    void ring(glm::vec2 centre, float radius, float width, Rgba color)
    {
        arc(centre, radius - width * 0.5f, radius + width * 0.5f, 0.0f, 6.2831853f, color);
    }

    // A line of text: `position` is the left / centre / right end of its
    // baseline (the line the letters sit on). Returns its width in pixels.
    float text(const std::string& text, glm::vec2 position, float pixelHeight, Rgba color,
               TextAlign align = TextAlign::Left);
    // The same with a soft dark shadow under it, readable over a bright sky.
    float shadowedText(const std::string& text, glm::vec2 position, float pixelHeight, Rgba color,
                       TextAlign align = TextAlign::Left);
    float textWidth(const std::string& text, float pixelHeight) const;
    float capHeight(float pixelHeight) const; // how tall capital letters are

private:
    static constexpr uint32_t kImageWidth = 1024, kImageHeight = 1280; // (1280: room for a display face under the menu fonts)
    struct Glyph {
        glm::vec2 uv0{0.0f}, uv1{0.0f}; // the cell in the image
        float advance = 0.0f;           // pixels at the baked size
    };
    struct BakedSize {
        float pixelHeight = 0.0f, ascent = 0.0f, descent = 0.0f, cap = 0.0f;
        std::array<Glyph, 96> glyphs{}; // ' ' .. '~'
    };
    struct BakedFont {
        std::vector<BakedSize> sizes;
        int top = 0, bottom = 0; // rows of the image it takes
        std::string path;
        std::string only; // baked letters only (empty: all of them)
    };
    const BakedSize& pick(float pixelHeight) const;
    bool bake(BakedFont& out, const std::string& path, const std::vector<float>& sizes, int top, int limit,
              const std::string& only = {});

    std::vector<uint8_t> m_image;
    std::vector<OverlayVertex>* m_out = nullptr;
    std::vector<BakedFont> m_fonts;
    int m_font = 0;
    glm::vec2 m_whiteUv{0.0f};
};

} // namespace redline
