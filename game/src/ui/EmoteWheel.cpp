#include "ui/EmoteWheel.h"

#include <redline/Textures.h>
#include <redline/Window.h>

#include <algorithm>
#include <cmath>

namespace sandbox::ui {

using redline::Rgba;
using redline::TextAlign;
using motion::kEmoteCount;

namespace {
constexpr float kPi = 3.14159265f;
}

void EmoteWheel::loadHud()
{
    m_ready = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
}

int EmoteWheel::readInput(redline::Window& window, bool allowed)
{
    if (!allowed) {
        m_open = false;
        return -1;
    }
    if (window.isMouseDown(redline::MouseButton::Middle)) {
        if (!m_open) {
            m_open = true;
            m_cursor = glm::vec2(0.0f);
            m_hover = -1;
        }
        m_cursor += window.mouseDelta();
        const float len = glm::length(m_cursor);
        if (len > 120.0f)
            m_cursor *= 120.0f / len;
        if (len > 22.0f) {
            // Slice 0 at the top, going clockwise.
            float a = std::atan2(m_cursor.y, m_cursor.x) + kPi * 0.5f;
            a = std::fmod(a + 2.0f * kPi + kPi / float(kEmoteCount), 2.0f * kPi);
            m_hover = std::clamp(int(a / (2.0f * kPi / float(kEmoteCount))), 0, kEmoteCount - 1);
        }
        return -1;
    }
    if (m_open) {
        m_open = false;
        return m_hover;
    }
    return -1;
}

void EmoteWheel::drawHud(redline::Renderer& renderer, glm::ivec2 size)
{
    if (!m_open || !m_ready || size.x <= 0)
        return;
    m_hud.append(renderer.overlay);
    const float s = float(size.y) / 1080.0f;
    const glm::vec2 centre(float(size.x) * 0.5f, float(size.y) * 0.5f);
    const Rgba accent{0.86f, 0.13f, 0.16f, 1.0f};
    const float r0 = 95.0f * s, r1 = 270.0f * s;
    m_hud.disc(centre, r1 + 16.0f * s, Rgba::black(0.35f));
    const float seg = 2.0f * kPi / float(kEmoteCount);
    for (int i = 0; i < kEmoteCount; ++i) {
        const float mid = -kPi * 0.5f + float(i) * seg;
        const bool hover = i == m_hover;
        m_hud.arc(centre, r0, r1, mid - seg * 0.5f + 0.012f, mid + seg * 0.5f - 0.012f, hover ? accent.withAlpha(0.85f) : Rgba::black(0.55f));
        const glm::vec2 at = centre + glm::vec2(std::cos(mid), std::sin(mid)) * ((r0 + r1) * 0.5f);
        std::string name = motion::emoteInfo(motion::Emote(i)).name, second;
        const size_t sp = name.find(' ');
        if (sp != std::string::npos && m_hud.textWidth(name, 26.0f * s) > (r1 - r0) * 0.8f) {
            second = name.substr(sp + 1);
            name = name.substr(0, sp);
        }
        m_hud.text(name, at + glm::vec2(0.0f, second.empty() ? 8.0f * s : -4.0f * s), 26.0f * s, Rgba::white(), TextAlign::Center);
        if (!second.empty())
            m_hud.text(second, at + glm::vec2(0.0f, 20.0f * s), 24.0f * s, Rgba::white(), TextAlign::Center);
    }
    m_hud.disc(centre, r0 - 6.0f * s, Rgba::black(0.6f));
    m_hud.text(m_hover >= 0 ? motion::emoteInfo(motion::Emote(m_hover)).name : "Emotes", centre + glm::vec2(0.0f, 9.0f * s), 28.0f * s,
               Rgba::white(), TextAlign::Center);
    m_hud.shadowedText("Let go to do it. Moving, a weapon or a fight ends it.", centre + glm::vec2(0.0f, r1 + 52.0f * s), 22.0f * s,
                       Rgba::white(0.8f), TextAlign::Center);
}

} // namespace sandbox::ui
