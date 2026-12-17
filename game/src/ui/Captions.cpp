#include "ui/Captions.h"
#include "ui/Theme.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::ui {

using redline::Rgba;

namespace {
const char* soundName(Captions::Sound k)
{
    switch (k) {
    case Captions::Sound::Gunfire: return "Gunfire";
    case Captions::Sound::Explosion: return "Explosion";
    case Captions::Sound::Siren: return "Siren";
    case Captions::Sound::Horn: return "Car horn";
    case Captions::Sound::Crash: return "Crash";
    case Captions::Sound::Animal: return "Animal";
    default: return "Loud noise";
    }
}
Rgba soundColor(Captions::Sound k)
{
    switch (k) {
    case Captions::Sound::Gunfire: return {1.0f, 0.3f, 0.28f, 1.0f};
    case Captions::Sound::Explosion: return {1.0f, 0.6f, 0.2f, 1.0f};
    case Captions::Sound::Siren: return {0.35f, 0.6f, 1.0f, 1.0f};
    case Captions::Sound::Horn: return {1.0f, 0.86f, 0.3f, 1.0f};
    case Captions::Sound::Crash: return {0.92f, 0.92f, 0.92f, 1.0f};
    case Captions::Sound::Animal: return {0.55f, 0.9f, 0.45f, 1.0f};
    default: return {0.9f, 0.9f, 0.9f, 1.0f};
    }
}
} // namespace

void Captions::subtitle(const std::string& speaker, const std::string& text, float seconds, Rgba color)
{
    m_lines.push_back({speaker, text, color, seconds, false, Sound::Other});
    while (m_lines.size() > 3)
        m_lines.pop_front();
}

void Captions::sound(Sound kind, const glm::vec3& position, const std::string& label)
{
    // The same kind of sound close by within a moment is the same event: refresh it.
    for (Cue& c : m_cues)
        if (c.kind == kind && glm::length(c.position - position) < 25.0f && c.timeLeft > 1.0f) {
            c.position = position;
            c.timeLeft = 2.5f;
            for (Line& l : m_lines)
                if (l.sound && l.kind == kind) {
                    l.timeLeft = 2.5f;
                    l.text = "[" + (label.empty() ? std::string(soundName(kind)) : label) + ", " + direction(position) + "]";
                }
            return;
        }
    m_cues.push_back({kind, position, 2.5f, 1.0f});
    while (m_cues.size() > 8)
        m_cues.pop_front();
    Line l;
    l.text = "[" + (label.empty() ? std::string(soundName(kind)) : label) + ", " + direction(position) + "]";
    l.timeLeft = 2.5f;
    l.sound = true;
    l.kind = kind;
    l.color = soundColor(kind);
    m_lines.push_back(l);
    while (m_lines.size() > 3)
        m_lines.pop_front();
}

void Captions::update(float dt, const glm::vec3& listener, const glm::vec3& forward)
{
    m_listener = listener;
    if (glm::length(glm::vec2(forward.x, forward.z)) > 1e-3f)
        m_forward = forward;
    for (Line& l : m_lines)
        l.timeLeft -= dt;
    while (!m_lines.empty() && m_lines.front().timeLeft <= 0.0f)
        m_lines.pop_front();
    m_lines.erase(std::remove_if(m_lines.begin(), m_lines.end(), [](const Line& l) { return l.timeLeft <= 0.0f; }), m_lines.end());
    for (Cue& c : m_cues)
        c.timeLeft -= dt;
    m_cues.erase(std::remove_if(m_cues.begin(), m_cues.end(), [](const Cue& c) { return c.timeLeft <= 0.0f; }), m_cues.end());
}

void Captions::clear()
{
    m_lines.clear();
    m_cues.clear();
}

float Captions::angleTo(const glm::vec3& p) const
{
    const glm::vec2 f = glm::normalize(glm::vec2(m_forward.x, m_forward.z));
    const glm::vec2 d = glm::vec2(p.x - m_listener.x, p.z - m_listener.z);
    if (glm::length(d) < 0.5f)
        return 0.0f;
    const glm::vec2 n = glm::normalize(d);
    const float cross = f.x * n.y - f.y * n.x; // + = to the right (screen space: x right, z toward the viewer)
    return std::atan2(cross, glm::dot(f, n));
}

std::string Captions::direction(const glm::vec3& p) const
{
    const float dist = glm::length(p - m_listener);
    if (dist < 4.0f)
        return "close by";
    const float a = angleTo(p);
    const float deg = a * 57.29578f;
    std::string where = std::abs(deg) < 35.0f ? "ahead" : std::abs(deg) > 135.0f ? "behind you" : deg > 0.0f ? "to the right" : "to the left";
    if (dist > 150.0f)
        where += ", far";
    return where;
}

void Captions::draw(redline::OverlayCanvas& c, glm::ivec2 screen, const GameSettings& st, float scale) const
{
    const glm::vec2 size(screen);
    // Direction marks round the middle of the screen.
    if (st.soundIndicators) {
        const glm::vec2 centre = size * 0.5f;
        const float r = size.y * 0.16f;
        for (const Cue& q : m_cues) {
            const float a = angleTo(q.position);
            const float fade = std::min(1.0f, q.timeLeft / 0.8f);
            const float screenAngle = a - 1.5707963f; // up = straight ahead
            const Rgba col = soundColor(q.kind).withAlpha(0.85f * fade);
            c.arc(centre, r, r + 7.0f * scale, screenAngle - 0.28f, screenAngle + 0.28f, col);
            const glm::vec2 d{std::cos(screenAngle), std::sin(screenAngle)};
            const glm::vec2 n{-d.y, d.x};
            const glm::vec2 tip = centre + d * (r + 26.0f * scale);
            c.triangle(tip, centre + d * (r + 11.0f * scale) + n * 9.0f * scale, centre + d * (r + 11.0f * scale) - n * 9.0f * scale, col);
        }
    }
    // Subtitles, newest at the bottom.
    static const float sizes[4] = {24.0f, 30.0f, 38.0f, 48.0f};
    const float px = sizes[std::clamp(st.subtitleSize, 0, 3)] * scale; // scale = screen height / 1080 x UI scale
    const float lineH = px * 1.35f;
    float y = size.y * 0.86f;
    c.setFont(st.readableFont ? theme::kReadableFont : theme::kTextFont);
    for (auto it = m_lines.rbegin(); it != m_lines.rend(); ++it) {
        const Line& l = *it;
        if (l.sound ? !st.soundCaptions : !st.subtitles)
            continue;
        const float fade = std::min(1.0f, l.timeLeft / 0.4f);
        std::string speaker = (!l.sound && st.speakerNames && !l.speaker.empty()) ? l.speaker + ": " : "";
        const float sw = c.textWidth(speaker, px), tw = c.textWidth(l.text, px);
        const float total = sw + tw;
        const float x = size.x * 0.5f - total * 0.5f;
        if (st.subtitleBackground > 0.0f)
            c.rect({x - px * 0.45f, y - px * 1.0f}, {total + px * 0.9f, lineH}, Rgba::black(st.subtitleBackground * fade));
        if (!speaker.empty())
            c.shadowedText(speaker, {x, y}, px, (st.speakerColors ? l.color : theme::text()).withAlpha(fade));
        const Rgba body = l.sound ? (st.speakerColors ? l.color : theme::text()).withAlpha(0.95f * fade) : theme::text(fade);
        c.shadowedText(l.text, {x + sw, y}, px, body);
        y -= lineH + px * 0.15f;
    }
    c.setFont(theme::kTitleFont);
}

} // namespace sandbox::ui
