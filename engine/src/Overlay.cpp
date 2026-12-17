#include "redline/Overlay.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace redline {

uint32_t Rgba::packed() const
{
    const float alpha = std::clamp(a, 0.0f, 1.0f);
    auto byte = [](float v) { return uint32_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    return byte(r * alpha) | (byte(g * alpha) << 8) | (byte(b * alpha) << 16) | (byte(alpha) << 24);
}

OverlayCanvas::OverlayCanvas() : m_image(size_t(kImageWidth) * kImageHeight * 4, 0)
{
    // A solid 4x4 corner for plain shapes (sampled in its middle, so filtering can't blur in the letters).
    for (uint32_t y = 0; y < 4; ++y)
        for (uint32_t x = 0; x < 4; ++x)
            for (int k = 0; k < 4; ++k)
                m_image[(size_t(y) * kImageWidth + x) * 4 + size_t(k)] = 255;
    m_whiteUv = {2.0f / float(kImageWidth), 2.0f / float(kImageHeight)};
}

bool OverlayCanvas::loadFont(const std::string& path)
{
    Font font;
    if (!font.load(path))
        return false;
    m_sizes.clear();
    // Two baked sizes: small print stays crisp, big titles stay smooth.
    const float sizes[] = {28.0f, 72.0f};
    const uint8_t white[3] = {255, 255, 255};
    int penY = 8; // below the white corner
    for (float px : sizes) {
        BakedSize b;
        b.pixelHeight = px;
        b.ascent = font.ascent(px);
        b.descent = font.descent(px);
        b.cap = b.ascent * 0.76f;
        const int cellH = int(std::ceil(b.ascent + b.descent)) + 4;
        int penX = 0;
        for (int c = 32; c < 128; ++c) {
            const std::string s(1, char(c));
            const float adv = font.measure(s, px);
            const int cellW = int(std::ceil(adv)) + 6;
            if (penX + cellW > int(kImageWidth)) {
                penX = 0;
                penY += cellH + 2;
            }
            if (penY + cellH > int(kImageHeight))
                break; // out of room (never at these sizes)
            if (c > 32 && c < 127)
                font.draw(m_image, int(kImageWidth), int(kImageHeight), s, float(penX + 3), float(penY + 2) + b.ascent, px, white);
            Glyph& g = b.glyphs[size_t(c - 32)];
            g.uv0 = {float(penX) / float(kImageWidth), float(penY) / float(kImageHeight)};
            g.uv1 = {float(penX + cellW) / float(kImageWidth), float(penY + cellH) / float(kImageHeight)};
            g.advance = adv;
            penX += cellW + 2;
        }
        penY += cellH + 4;
        m_sizes.push_back(b);
    }
    // Font::draw writes coverage into the colour and makes alpha solid; the
    // overlay only reads red, but keep alpha matching for anyone looking at the image.
    for (size_t i = 0; i < m_image.size(); i += 4)
        m_image[i + 3] = m_image[i];
    return true;
}

const OverlayCanvas::BakedSize& OverlayCanvas::pick(float pixelHeight) const
{
    for (const BakedSize& b : m_sizes)
        if (b.pixelHeight >= pixelHeight * 0.92f)
            return b;
    return m_sizes.back();
}

void OverlayCanvas::begin(std::vector<OverlayVertex>& out)
{
    out.clear();
    m_out = &out;
}

void OverlayCanvas::triangle(glm::vec2 a, glm::vec2 b, glm::vec2 c, Rgba color)
{
    if (!m_out || color.a <= 0.0f)
        return;
    const uint32_t col = color.packed();
    m_out->push_back({a, m_whiteUv, col});
    m_out->push_back({b, m_whiteUv, col});
    m_out->push_back({c, m_whiteUv, col});
}

void OverlayCanvas::quad(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d, Rgba color)
{
    triangle(a, b, c, color);
    triangle(a, c, d, color);
}

void OverlayCanvas::rect(glm::vec2 p, glm::vec2 size, Rgba color)
{
    quad(p, {p.x + size.x, p.y}, p + size, {p.x, p.y + size.y}, color);
}

void OverlayCanvas::line(glm::vec2 a, glm::vec2 b, float width, Rgba color)
{
    glm::vec2 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f)
        return;
    d /= len;
    const glm::vec2 n = glm::vec2(-d.y, d.x) * (width * 0.5f);
    quad(a + n, b + n, b - n, a - n, color);
}

void OverlayCanvas::arc(glm::vec2 centre, float r0, float r1, float a0, float a1, Rgba color, int segments)
{
    if (segments <= 0)
        segments = std::clamp(int(std::abs(a1 - a0) * std::max(r1, 4.0f) / 6.0f), 6, 128);
    for (int i = 0; i < segments; ++i) {
        const float t0 = a0 + (a1 - a0) * float(i) / float(segments);
        const float t1 = a0 + (a1 - a0) * float(i + 1) / float(segments);
        const glm::vec2 d0(std::cos(t0), std::sin(t0)), d1(std::cos(t1), std::sin(t1));
        if (r0 <= 0.0f)
            triangle(centre, centre + d0 * r1, centre + d1 * r1, color);
        else
            quad(centre + d0 * r0, centre + d0 * r1, centre + d1 * r1, centre + d1 * r0, color);
    }
}

float OverlayCanvas::textWidth(const std::string& s, float pixelHeight) const
{
    if (m_sizes.empty())
        return 0.0f;
    const BakedSize& b = pick(pixelHeight);
    const float scale = pixelHeight / b.pixelHeight;
    float w = 0.0f;
    for (char ch : s) {
        const int c = static_cast<unsigned char>(ch);
        if (c >= 32 && c < 128)
            w += b.glyphs[size_t(c - 32)].advance * scale;
    }
    return w;
}

float OverlayCanvas::capHeight(float pixelHeight) const
{
    if (m_sizes.empty())
        return pixelHeight * 0.7f;
    const BakedSize& b = pick(pixelHeight);
    return b.cap * pixelHeight / b.pixelHeight;
}

float OverlayCanvas::text(const std::string& s, glm::vec2 pos, float pixelHeight, Rgba color, TextAlign align)
{
    if (m_sizes.empty() || !m_out || color.a <= 0.0f)
        return 0.0f;
    const float width = textWidth(s, pixelHeight);
    if (align == TextAlign::Center)
        pos.x -= width * 0.5f;
    else if (align == TextAlign::Right)
        pos.x -= width;
    const BakedSize& b = pick(pixelHeight);
    const float scale = pixelHeight / b.pixelHeight;
    const uint32_t col = color.packed();
    float pen = std::round(pos.x);
    for (char ch : s) {
        const int c = static_cast<unsigned char>(ch);
        if (c < 32 || c >= 128)
            continue;
        const Glyph& g = b.glyphs[size_t(c - 32)];
        if (c != 32) {
            const glm::vec2 cell = (g.uv1 - g.uv0) * glm::vec2(float(kImageWidth), float(kImageHeight)) * scale;
            const glm::vec2 p0(pen - 3.0f * scale, pos.y - (b.ascent + 2.0f) * scale);
            const glm::vec2 p1 = p0 + cell;
            m_out->push_back({p0, g.uv0, col});
            m_out->push_back({{p1.x, p0.y}, {g.uv1.x, g.uv0.y}, col});
            m_out->push_back({p1, g.uv1, col});
            m_out->push_back({p0, g.uv0, col});
            m_out->push_back({p1, g.uv1, col});
            m_out->push_back({{p0.x, p1.y}, {g.uv0.x, g.uv1.y}, col});
        }
        pen += g.advance * scale;
    }
    return width;
}

float OverlayCanvas::shadowedText(const std::string& s, glm::vec2 pos, float pixelHeight, Rgba color, TextAlign align)
{
    const float off = std::max(1.0f, pixelHeight * 0.05f);
    text(s, pos + glm::vec2(off, off), pixelHeight, Rgba::black(0.55f * color.a), align);
    return text(s, pos, pixelHeight, color, align);
}

} // namespace redline
