#include "story/MissionView.h"
#include "ui/Captions.h"

#include <cmath>
#include <cstdio>

#include <redline/Textures.h>

#include <algorithm>
#include <cctype>
#include <cmath>

namespace sandbox::story {

using redline::Rgba;
using redline::TextAlign;

namespace {

constexpr float kPi = 3.14159265f;
const Rgba kMarker{1.0f, 0.80f, 0.20f, 1.0f};   // where to go (gold)
const Rgba kTarget{0.35f, 0.75f, 1.0f, 1.0f};   // a car or person (blue)
const Rgba kStart{1.0f, 0.80f, 0.20f, 1.0f};
const Rgba kGood{1.0f, 0.80f, 0.25f, 1.0f};
const Rgba kBad{0.95f, 0.22f, 0.20f, 1.0f};

std::string upper(std::string s)
{
    for (char& c : s)
        c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

float fadeInOut(float age, float in, float hold, float out)
{
    if (age < in)
        return age / in;
    if (age < in + hold)
        return 1.0f;
    return std::max(0.0f, 1.0f - (age - in - hold) / out);
}

} // namespace

Rgba MissionView::speakerColour(int voice)
{
    switch (voice) {
    case 0: return {0.95f, 0.62f, 0.30f, 1.0f}; // Ozzie: amber
    case 1: return {0.55f, 0.85f, 1.0f, 1.0f};  // Teo: sky blue
    case 2: return {0.95f, 0.45f, 0.55f, 1.0f}; // Roz: rose
    case 4: return {0.98f, 0.85f, 0.35f, 1.0f}; // Chuy: gold
    case 5: return {0.80f, 0.70f, 0.95f, 1.0f}; // Pop: lavender
    case 6: return {0.60f, 0.95f, 0.85f, 1.0f}; // the teller: mint
    default: return {0.75f, 0.90f, 0.60f, 1.0f};
    }
}

void MissionView::loadFonts()
{
    m_ready = m_canvas.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
    if (!m_ready)
        return;
    const int body = m_canvas.addFont(redline::assetPath("fonts/barlow/Barlow-SemiBold.ttf"), {24.0f, 44.0f});
    m_text = body > 0 ? body : 0;
}

void MissionView::draw(const MissionSystem& ms, redline::Renderer& renderer, glm::ivec2 size, const glm::mat4& viewProj,
                       const glm::vec3& viewPos, float t, bool hidden, bool subtitles)
{
    if (!m_ready || size.x <= 0)
        return;
    m_canvas.append(renderer.overlay);
    redline::OverlayCanvas& c = m_canvas;
    const float W = float(size.x), H = float(size.y), u = H / 1080.0f;

    // Fade to black and cutscene bars first: everything else sits on top.
    if (ms.letterbox() > 0.001f) {
        // Bars to 2.39:1, the anamorphic frame of a crime film (138 px at 1080p).
        const float bar = std::max((H - W / 2.39f) * 0.5f, 60.0f * u) * ms.letterbox();
        c.rect({0.0f, 0.0f}, {W, bar}, Rgba::black(1.0f));
        c.rect({0.0f, H - bar}, {W, bar}, Rgba::black(1.0f));
    }
    if (!hidden && ms.letterbox() < 0.5f)
        drawMarkers(ms, W, H, u, viewProj, viewPos, t);
    if (ms.fade() > 0.001f)
        c.rect({0.0f, 0.0f}, {W, H}, Rgba::black(std::clamp(ms.fade(), 0.0f, 1.0f)));
    if (hidden)
        return;

    // A title card (bottom left, over the bars).
    if (!ms.cutsceneTitle().empty()) {
        const float a = fadeInOut(ms.cutsceneAge(), 0.8f, 4.5f, 1.2f);
        if (a > 0.0f) {
            c.setFont(0);
            const float lift = std::max((H - W / 2.39f) * 0.5f, 60.0f * u) - 118.0f * u; // the 2.39 bar is taller than the old one
            c.shadowedText(upper(ms.cutsceneTitle()), {120.0f * u, H - 190.0f * u - std::max(lift, 0.0f) - 30.0f * u}, 54.0f * u, Rgba::white(0.95f * a));
            c.rect({122.0f * u, H - 176.0f * u - std::max(lift, 0.0f) - 30.0f * u}, {90.0f * u, 5.0f * u}, kBad.withAlpha(a));
        }
    }

    // The banner: the mission's name as it starts, passed, failed.
    if (!ms.banner().empty()) {
        const bool failedNow = ms.failed() && ms.banner() == "MISSION FAILED";
        const float a = failedNow ? std::min(1.0f, ms.bannerAge() / 0.4f) : fadeInOut(ms.bannerAge(), 0.35f, 3.6f, 0.9f);
        if (a > 0.0f) {
            const bool big = ms.banner() == "MISSION PASSED" || ms.banner() == "MISSION FAILED";
            const Rgba col = ms.bannerGood() ? (big ? kGood : Rgba::white()) : kBad;
            const float y = H * (big ? 0.34f : 0.26f);
            c.setFont(0);
            const float px = big ? 104.0f * u : 84.0f * u;
            const float tw = c.textWidth(upper(ms.banner()), px);
            c.horizontalGradient({W * 0.5f - tw * 0.9f, y - px * 0.92f}, {tw * 0.9f, px * 1.3f}, Rgba::black(0.0f), Rgba::black(0.45f * a));
            c.horizontalGradient({W * 0.5f, y - px * 0.92f}, {tw * 0.9f, px * 1.3f}, Rgba::black(0.45f * a), Rgba::black(0.0f));
            c.shadowedText(upper(ms.banner()), {W * 0.5f, y}, px, col.withAlpha(a), TextAlign::Center);
            if (!ms.bannerSub().empty()) {
                c.setFont(m_text);
                c.shadowedText(ms.bannerSub(), {W * 0.5f, y + 50.0f * u}, 34.0f * u, Rgba::white(0.92f * a), TextAlign::Center);
            }
            if (failedNow) {
                c.setFont(0);
                c.shadowedText("ENTER / (A)  RETRY FROM CHECKPOINT       BACKSPACE / (Y)  GIVE UP", {W * 0.5f, y + 120.0f * u}, 30.0f * u,
                               Rgba::white(0.9f * a), TextAlign::Center);
            }
        }
    }

    // A countdown, under the compass: "DELIVER IT  1:42" (red in the last 15 seconds).
    if (ms.timerLeft() >= 0.0f && !ms.failed() && ms.letterbox() < 0.5f) {
        const int secs = int(std::ceil(ms.timerLeft()));
        char clock[16];
        std::snprintf(clock, sizeof clock, "%d:%02d", secs / 60, secs % 60);
        const bool late = ms.timerLeft() < 15.0f;
        const bool blink = late && std::fmod(ms.timerLeft(), 1.0f) < 0.35f;
        const float y = 168.0f * u;
        c.setFont(0);
        const std::string label = upper(ms.timerLabel());
        const float lw = label.empty() ? 0.0f : c.textWidth(label + "  ", 40.0f * u);
        const float cw = c.textWidth(clock, 60.0f * u);
        const float x0 = W * 0.5f - (lw + cw) * 0.5f;
        c.rect({x0 - 18.0f * u, y - 58.0f * u}, {lw + cw + 36.0f * u, 72.0f * u}, Rgba::black(0.4f));
        if (!label.empty())
            c.shadowedText(label, {x0, y - 4.0f * u}, 40.0f * u, Rgba::white(0.85f));
        c.shadowedText(clock, {x0 + lw, y}, 60.0f * u, late ? kBad.withAlpha(blink ? 0.55f : 1.0f) : Rgba::white());
    }

    // The objective (when it changes), and the hint under it.
    // Subtitles sit just above the cutscene's bottom bar (2.39:1), or where they always are.
    const float barNow = std::max((H - W / 2.39f) * 0.5f, 60.0f * u) * ms.letterbox();
    const float bottom = H - std::max(118.0f * u, barNow + 26.0f * u);
    float lineY = bottom;
    if (!ms.failed() && !ms.objective().empty() && ms.letterbox() < 0.5f) {
        const float a = fadeInOut(ms.objectiveAge(), 0.3f, 8.0f, 1.0f);
        if (a > 0.0f) {
            c.setFont(m_text);
            c.shadowedText(ms.objective(), {W * 0.5f, lineY}, 36.0f * u, Rgba::white(0.97f * a), TextAlign::Center);
            lineY -= 50.0f * u;
        }
    }
    if (!ms.hint().empty() && !ms.failed()) {
        c.setFont(m_text);
        c.shadowedText(ms.hint(), {W * 0.5f, bottom + 40.0f * u}, 28.0f * u, kGood.withAlpha(0.9f), TextAlign::Center);
    }
    // Subtitles, above the objective: in the shared stack when there is one.
    if (captions) {
        captions->bottomLimit = lineY - 4.0f * u;
        if (const SpokenLine* l = ms.line())
            captions->subtitle(upper(l->who) + (l->phone ? " (PHONE)" : ""), l->text, 0.35f, speakerColour(l->voice));
    } else if (subtitles)
        if (const SpokenLine* l = ms.line()) {
            c.setFont(m_text);
            const std::string who = upper(l->who) + (l->phone ? " (PHONE)" : "") + ":  ";
            const float px = 32.0f * u;
            const float ww = c.textWidth(who, px), tw = c.textWidth(l->text, px);
            const float x0 = W * 0.5f - (ww + tw) * 0.5f;
            const float y = lineY - 4.0f * u;
            c.rect({x0 - 16.0f * u, y - px * 0.95f}, {ww + tw + 32.0f * u, px * 1.35f}, Rgba::black(0.42f));
            c.shadowedText(who, {x0, y}, px, speakerColour(l->voice));
            c.shadowedText(l->text, {x0 + ww, y}, px, Rgba::white(0.97f));
        }

    if (ms.choice().open)
        drawChoice(ms.choice(), W, H, u, t);
    c.setFont(0);
}

void MissionView::drawChoice(const ChoiceView& ch, float W, float H, float u, float t)
{
    (void)t;
    redline::OverlayCanvas& c = m_canvas;
    const float rowH = 56.0f * u, width = 760.0f * u;
    const float top = H * 0.52f;
    const float h = 90.0f * u + rowH * float(ch.options.size()) + 30.0f * u;
    const glm::vec2 at{W * 0.5f - width * 0.5f, top};
    c.rect(at, {width, h}, Rgba::black(0.62f));
    c.rect(at, {width, 4.0f * u}, kBad);
    c.setFont(m_text);
    c.shadowedText(ch.prompt, {W * 0.5f, at.y + 48.0f * u}, 30.0f * u, Rgba::white(0.95f), TextAlign::Center);
    for (size_t i = 0; i < ch.options.size(); ++i) {
        const float y = at.y + 92.0f * u + rowH * float(i);
        const glm::vec2 key{at.x + 44.0f * u, y + 6.0f * u};
        const bool isDefault = int(i) + 1 == ch.defaultOption;
        c.disc(key, 19.0f * u, Rgba::white(0.92f));
        c.setFont(0);
        c.text(std::to_string(i + 1), {key.x, key.y + 11.0f * u}, 32.0f * u, Rgba::black(0.9f), TextAlign::Center);
        c.setFont(m_text);
        c.shadowedText(ch.options[i], {key.x + 40.0f * u, y + 18.0f * u}, 32.0f * u, Rgba::white(isDefault ? 0.75f : 0.97f));
        static const char* const kPad[] = {"D-PAD LEFT", "D-PAD UP", "D-PAD RIGHT", "D-PAD DOWN"};
        if (i < 4)
            c.text(kPad[i], {at.x + width - 24.0f * u, y + 16.0f * u}, 18.0f * u, Rgba::white(0.4f), TextAlign::Right);
    }
    // Time running out (the last option is what happens if you say nothing).
    const float f = std::clamp(ch.timeLeft / std::max(ch.timeTotal, 0.01f), 0.0f, 1.0f);
    const glm::vec2 bar{at.x, at.y + h - 10.0f * u};
    c.rect(bar, {width, 6.0f * u}, Rgba::white(0.15f));
    c.rect({bar.x + width * 0.5f * (1.0f - f), bar.y}, {width * f, 6.0f * u}, f < 0.3f ? kBad : kGood);
}

void MissionView::drawMarkers(const MissionSystem& ms, float W, float H, float u, const glm::mat4& viewProj,
                              const glm::vec3& viewPos, float t)
{
    redline::OverlayCanvas& c = m_canvas;
    auto project = [&](const glm::vec3& p, glm::vec2& out) {
        const glm::vec4 clip = viewProj * glm::vec4(p, 1.0f);
        if (clip.w < 0.1f)
            return false;
        out = {(clip.x / clip.w * 0.5f + 0.5f) * W, (1.0f - (clip.y / clip.w * 0.5f + 0.5f)) * H};
        return out.x > -200.0f && out.x < W + 200.0f && out.y > -200.0f && out.y < H + 200.0f;
    };
    for (const MissionBlip& b : ms.blips()) {
        const float dist = glm::length(b.at3 - viewPos);
        if (b.kind == MissionBlip::Kind::Start && dist > 140.0f)
            continue;
        if (dist > 900.0f)
            continue;
        const Rgba col = b.kind == MissionBlip::Kind::Car || b.kind == MissionBlip::Kind::Person ? kTarget
                       : b.kind == MissionBlip::Kind::Start ? kStart : kMarker;
        const float fadeNear = std::clamp((dist - 2.0f) / 6.0f, 0.25f, 1.0f);
        if (b.radius > 0.0f && dist < 260.0f) {
            // A ring on the ground and a soft column of light.
            const int n = 40;
            glm::vec2 prev{0.0f};
            bool havePrev = false;
            for (int i = 0; i <= n; ++i) {
                const float a = float(i) / float(n) * 2.0f * kPi;
                const glm::vec3 p = b.at3 + glm::vec3(std::cos(a) * b.radius, 0.15f, std::sin(a) * b.radius);
                glm::vec2 s;
                const bool ok = project(p, s);
                if (ok && havePrev)
                    c.line(prev, s, 4.0f * u, col.withAlpha(0.8f * fadeNear));
                havePrev = ok;
                prev = s;
            }
            glm::vec2 g, top;
            if (project(b.at3 + glm::vec3(0, 0.1f, 0), g) && project(b.at3 + glm::vec3(0, 6.0f, 0), top)) {
                const float wpx = std::clamp(b.radius * 900.0f * u / std::max(dist, 4.0f), 6.0f * u, 260.0f * u);
                c.quad(g - glm::vec2(wpx * 0.5f, 0.0f), g + glm::vec2(wpx * 0.5f, 0.0f), top + glm::vec2(wpx * 0.35f, 0.0f),
                       top - glm::vec2(wpx * 0.35f, 0.0f), col.withAlpha(0.32f * fadeNear), col.withAlpha(0.32f * fadeNear),
                       col.withAlpha(0.0f), col.withAlpha(0.0f));
            }
        }
        // An arrow over cars and people (and the start marker's letter).
        const float bob = std::sin(t * 3.0f) * 0.18f;
        glm::vec2 s;
        const glm::vec3 over = b.kind == MissionBlip::Kind::Destination || b.kind == MissionBlip::Kind::Start
                                   ? b.at3 + glm::vec3(0, 3.2f + bob, 0)
                                   : b.at3 + glm::vec3(0, bob, 0);
        if (!project(over, s))
            continue;
        const float r = std::clamp(420.0f * u / std::max(dist, 8.0f), 9.0f * u, 26.0f * u);
        if (b.kind == MissionBlip::Kind::Start) {
            c.disc(s, r * 1.3f, Rgba::black(0.5f));
            c.ring(s, r * 1.3f, 3.0f * u, col);
            c.setFont(0);
            c.text(std::string(1, b.letter ? b.letter : '?'), {s.x, s.y + r * 0.55f}, r * 1.7f, col, TextAlign::Center);
        } else if (b.kind != MissionBlip::Kind::Destination || dist > 30.0f) {
            c.triangle(s + glm::vec2(-r, -r * 1.1f), s + glm::vec2(r, -r * 1.1f), s + glm::vec2(0.0f, r * 0.6f), Rgba::black(0.45f));
            c.triangle(s + glm::vec2(-r * 0.8f, -r), s + glm::vec2(r * 0.8f, -r), s + glm::vec2(0.0f, r * 0.4f), col);
        }
    }
}

} // namespace sandbox::story
