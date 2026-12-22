#pragma once
// Words and numbers over the picture. Sizes are in 1080p pixels and scale with
// the window.
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <string>
#include <vector>

namespace deck {

std::string dollars(int amount); // "$12,500"

class Hud {
public:
    explicit Hud(redline::Renderer& renderer);
    void begin(redline::Renderer& renderer, glm::ivec2 window);

    enum class Face { Plain, Deco };
    float width() const { return m_size.x / m_scale; } // in our pixels; the height is always 1080
    float text(const std::string& s, glm::vec2 at, float height, redline::Rgba c, redline::TextAlign align = redline::TextAlign::Left, Face face = Face::Plain);
    // Print on something pale: no dark edge.
    void ink(const std::string& s, glm::vec2 at, float height, redline::Rgba c, redline::TextAlign align) { m_canvas.text(s, at * m_scale, height * m_scale, c, align); }
    void triangle(glm::vec2 a, glm::vec2 b, glm::vec2 c, redline::Rgba k) { m_canvas.triangle(a * m_scale, b * m_scale, c * m_scale, k); }
    void rect(glm::vec2 at, glm::vec2 size, redline::Rgba c) { m_canvas.rect(at * m_scale, size * m_scale, c); }
    void disc(glm::vec2 at, float r, redline::Rgba c) { m_canvas.disc(at * m_scale, r * m_scale, c); }
    void ring(glm::vec2 at, float r, float w, redline::Rgba c) { m_canvas.ring(at * m_scale, r * m_scale, w * m_scale, c); }
    void line(glm::vec2 a, glm::vec2 b, float w, redline::Rgba c) { m_canvas.line(a * m_scale, b * m_scale, w * m_scale, c); }
    void panel(glm::vec2 at, glm::vec2 size); // dark glass with a brass edge
    // A row of "[Space] Spin   [R] Same again" along the bottom.
    void keys(const std::vector<std::pair<std::string, std::string>>& k);
    void chips(int chosen, int most); // the chip in your fingers
    void meter(glm::vec2 at, float width, float share, redline::Rgba c);

    static constexpr redline::Rgba kCream{0.93f, 0.88f, 0.76f, 1.0f}, kGold{0.86f, 0.66f, 0.32f, 1.0f}, kRed{0.86f, 0.25f, 0.18f, 1.0f}, kGreen{0.40f, 0.78f, 0.50f, 1.0f};

private:
    redline::OverlayCanvas m_canvas;
    int m_deco = 0;
    glm::vec2 m_size{1920, 1080};
    float m_scale = 1.0f;
};

} // namespace deck
