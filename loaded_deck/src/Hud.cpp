#include "Hud.h"

#include "Layout.h"

#include <redline/Textures.h>

#include <algorithm>
#include <cmath>

namespace deck {
using redline::Rgba;
using redline::TextAlign;

std::string dollars(int amount)
{
    std::string d = std::to_string(std::abs(amount));
    for (int i = int(d.size()) - 3; i > 0; i -= 3)
        d.insert(size_t(i), ",");
    return (amount < 0 ? "-$" : "$") + d;
}

Hud::Hud(redline::Renderer& renderer)
{
    m_canvas.loadFont(redline::assetPath("fonts/barlow/Barlow-SemiBold.ttf"));
    m_deco = std::max(0, m_canvas.addFont(redline::assetPath("fonts/abrilfatface/AbrilFatface-Regular.ttf"), {30.0f, 64.0f}));
    renderer.setOverlayImage(m_canvas.imageWidth(), m_canvas.imageHeight(), m_canvas.image());
}

void Hud::begin(redline::Renderer& renderer, glm::ivec2 window)
{
    m_size = glm::vec2(window);
    m_scale = m_size.y / 1080.0f;
    m_canvas.begin(renderer.overlay);
}

float Hud::text(const std::string& s, glm::vec2 at, float height, Rgba c, TextAlign align, Face face)
{
    m_canvas.setFont(face == Face::Deco ? m_deco : 0);
    // Light words need a dark edge: behind them may be a lamp or a shop window.
    if (c.r + c.g + c.b > 1.2f)
        for (int k = 0; k < 8; ++k) {
            const float a = 0.7854f * float(k), out = std::max(1.0f, (0.8f + height * 0.035f) * m_scale);
            m_canvas.text(s, at * m_scale + glm::vec2(std::cos(a), std::sin(a)) * out, height * m_scale, {0.02f, 0.02f, 0.03f, 0.42f * c.a}, align);
        }
    const float w = m_canvas.shadowedText(s, at * m_scale, height * m_scale, c, align) / m_scale;
    m_canvas.setFont(0);
    return w;
}

void Hud::panel(glm::vec2 at, glm::vec2 size)
{
    rect(at, size, {0.02f, 0.035f, 0.045f, 0.72f});
    m_canvas.frame(at * m_scale, size * m_scale, std::max(1.0f, 1.5f * m_scale), kGold.withAlpha(0.55f));
}

void Hud::keys(const std::vector<std::pair<std::string, std::string>>& k)
{
    constexpr float h = 24.0f;
    float w = 0.0f;
    for (const auto& [key, does] : k)
        w += (m_canvas.textWidth(key, h * m_scale) + m_canvas.textWidth(does, h * m_scale)) / m_scale + 20.0f + 12.0f + 34.0f;
    float x = (width() - w + 34.0f) * 0.5f;
    for (const auto& [key, does] : k) {
        const float kw = m_canvas.textWidth(key, h * m_scale) / m_scale + 20.0f;
        panel({x, 1012.0f}, {kw, 36.0f});
        text(key, {x + 10.0f, 1038.0f}, h, kGold);
        x += kw + 12.0f;
        x += text(does, {x, 1038.0f}, h, kCream) + 34.0f;
    }
}

void Hud::chips(int chosen, int most)
{
    static const Rgba body[] = {{0.90f, 0.89f, 0.85f}, {0.70f, 0.12f, 0.15f}, {0.10f, 0.46f, 0.28f}, {0.10f, 0.10f, 0.12f}, {0.34f, 0.18f, 0.52f}, {0.88f, 0.38f, 0.11f}};
    static const char* label[] = {"1", "5", "25", "100", "500", "1K"};
    for (int i = 0; i < layout::kDenoms; ++i) {
        const glm::vec2 at{width() - 60.0f, 700.0f + 58.0f * float(i)};
        const bool can = layout::kDenom[i] <= most;
        const float a = can ? 1.0f : 0.3f, r = i == chosen ? 27.0f : 21.0f;
        if (i == chosen)
            disc(at, r + 4.0f, kGold.withAlpha(a));
        disc(at, r, body[i].withAlpha(a));
        ring(at, r * 0.72f, 2.0f, Rgba{0.95f, 0.92f, 0.82f, 0.8f * a});
        text(label[i], {at.x, at.y + 7.0f}, 20.0f, i == 0 ? Rgba{0.1f, 0.1f, 0.12f, a} : Rgba{1, 1, 1, a}, TextAlign::Center);
    }
}

void Hud::meter(glm::vec2 at, float w, float share, Rgba c)
{
    rect(at, {w, 7.0f}, {0, 0, 0, 0.5f});
    rect(at, {w * std::clamp(share, 0.0f, 1.0f), 7.0f}, c);
}

} // namespace deck
