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

namespace {
float readingTime(const std::string& text) { return std::clamp(float(text.size()) / 15.0f + 1.0f, 2.0f, 12.0f); }
} // namespace

void Captions::push(Line l)
{
    m_lines.push_back(std::move(l));
    // Over the limit: a sound caption goes before anything said.
    while (m_lines.size() > kMaxLines) {
        auto it = std::find_if(m_lines.begin(), m_lines.end(), [](const Line& x) { return x.sound; });
        if (it == m_lines.end() || it == m_lines.end() - 1)
            it = m_lines.begin();
        m_lines.erase(it);
    }
}

void Captions::subtitle(const std::string& speaker, const std::string& text, float seconds, Rgba color)
{
    if (text.empty())
        return;
    if (seconds <= 0.0f)
        seconds = readingTime(text);
    for (Line& l : m_lines)
        if (!l.sound && l.speaker == speaker && l.text == text) {
            l.timeLeft = std::max(l.timeLeft, seconds);
            return;
        }
    Line l;
    l.speaker = speaker;
    l.text = text;
    l.color = color;
    l.timeLeft = seconds;
    push(std::move(l));
}

void Captions::queued(int channel, const std::string& speaker, const std::string& text, float seconds, Rgba color)
{
    if (text.empty())
        return;
    if (seconds <= 0.0f)
        seconds = readingTime(text);
    float after = 0.0f;
    for (const Line& l : m_lines)
        if (l.channel == channel)
            after = std::max(after, l.timeLeft);
    for (const Line& l : m_waiting)
        if (l.channel == channel)
            after = std::max(after, l.wait + l.timeLeft);
    Line l;
    l.speaker = speaker;
    l.text = text;
    l.color = color;
    l.timeLeft = seconds;
    l.channel = channel;
    l.wait = after;
    if (after <= 0.0f)
        push(std::move(l));
    else
        m_waiting.push_back(std::move(l));
    while (m_waiting.size() > 12)
        m_waiting.pop_front();
}

std::vector<std::pair<std::string, std::string>> Captions::showing() const
{
    std::vector<std::pair<std::string, std::string>> out;
    for (const Line& l : m_lines)
        out.emplace_back(l.speaker, l.text);
    return out;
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
    push(l);
}

void Captions::update(float dt, const glm::vec3& listener, const glm::vec3& forward)
{
    m_listener = listener;
    if (glm::length(glm::vec2(forward.x, forward.z)) > 1e-3f)
        m_forward = forward;
    for (Line& l : m_lines) {
        l.timeLeft -= dt;
        l.age += dt;
    }
    for (auto it = m_waiting.begin(); it != m_waiting.end();) {
        it->wait -= dt;
        if (it->wait <= 0.0f) {
            push(*it);
            it = m_waiting.erase(it);
        } else {
            ++it;
        }
    }
    m_lines.erase(std::remove_if(m_lines.begin(), m_lines.end(), [](const Line& l) { return l.timeLeft <= 0.0f; }), m_lines.end());
    for (Cue& c : m_cues)
        c.timeLeft -= dt;
    m_cues.erase(std::remove_if(m_cues.begin(), m_cues.end(), [](const Cue& c) { return c.timeLeft <= 0.0f; }), m_cues.end());
}

void Captions::clear()
{
    m_lines.clear();
    m_waiting.clear();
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
    // Subtitles, newest at the bottom; a long line wraps onto more rows.
    static const float sizes[4] = {24.0f, 30.0f, 38.0f, 48.0f};
    const float px = sizes[std::clamp(st.subtitleSize, 0, 3)] * scale; // scale = screen height / 1080 x UI scale
    const float lineH = px * 1.3f;
    float y = size.y * 0.86f;
    if (bottomLimit > 0.0f)
        y = std::min(y, bottomLimit);
    c.setFont(st.readableFont ? theme::kReadableFont : theme::kTextFont);
    const float maxWidth = size.x * 0.6f;
    for (auto it = m_lines.rbegin(); it != m_lines.rend(); ++it) {
        const Line& l = *it;
        if (l.sound ? !st.soundCaptions : !(st.subtitles || forceSubtitles))
            continue;
        const float fade = std::min({1.0f, l.timeLeft / 0.4f, 0.25f + l.age / 0.2f});
        const std::string speaker = (!l.sound && st.speakerNames && !l.speaker.empty()) ? l.speaker + ": " : "";
        const float sw = c.textWidth(speaker, px);
        // The first row leaves room for the speaker's label.
        std::vector<std::string> rows = wrap(l.text, maxWidth - sw, [&](const std::string& r) { return c.textWidth(r, px); });
        if (rows.size() > 1) { // later rows may use the whole width: re-wrap what's after the first
            std::string rest;
            for (size_t i = 1; i < rows.size(); ++i)
                rest += (i > 1 ? " " : "") + rows[i];
            std::vector<std::string> more = wrap(rest, maxWidth, [&](const std::string& r) { return c.textWidth(r, px); });
            rows.resize(1);
            rows.insert(rows.end(), more.begin(), more.end());
        }
        const Rgba body = l.sound ? (st.speakerColors ? l.color : theme::text()).withAlpha(0.95f * fade) : theme::text(fade);
        // Bottom row first, going up.
        for (size_t r = rows.size(); r-- > 0;) {
            const bool first = r == 0;
            const float tw = c.textWidth(rows[r], px) + (first ? sw : 0.0f);
            const float x = size.x * 0.5f - tw * 0.5f;
            if (st.subtitleBackground > 0.0f)
                c.rect({x - px * 0.45f, y - px * 1.0f}, {tw + px * 0.9f, lineH}, Rgba::black(st.subtitleBackground * fade));
            if (first && !speaker.empty())
                c.shadowedText(speaker, {x, y}, px, (st.speakerColors ? l.color : theme::text()).withAlpha(fade));
            c.shadowedText(rows[r], {x + (first ? sw : 0.0f), y}, px, body);
            y -= lineH;
        }
        y -= px * 0.2f;
    }
    c.setFont(theme::kTitleFont);
}

} // namespace sandbox::ui
