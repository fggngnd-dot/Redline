#include "ui/Logo.h"
#include "ui/Theme.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace sandbox::ui {

using redline::Rgba;

namespace {

// Letters on a unit grid: y 0 (top) .. 1 (baseline), x from the letter's left.
// Each piece is a quad, listed round its edge.
struct Piece {
    glm::vec2 p[4];
};
struct Letter {
    float width;
    std::vector<Piece> pieces;
};

constexpr float kT = 0.25f;     // stroke
constexpr float kGap = 0.11f;   // between letters
constexpr float kSlant = 0.24f; // italic lean (x per unit of height)

Piece box(float x0, float y0, float x1, float y1) { return {{{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}}; }

const std::vector<Letter>& letters()
{
    static const std::vector<Letter> word = [] {
        std::vector<Letter> w;
        const float t = kT;
        // R
        {
            const float wd = 0.80f, c = 0.22f, mid = 0.56f;
            w.push_back({wd,
                         {box(0, 0, t, 1),
                          box(t, 0, wd - c, t),
                          {{{wd - c, 0}, {wd, c}, {wd - t, c}, {wd - c, t}}},
                          box(wd - t, c, wd, mid - t),
                          {{{wd - t, mid - t}, {wd, mid - t}, {wd - c * 0.6f, mid}, {wd - t - c * 0.25f, mid}}},
                          box(t, mid - t, wd - t, mid),
                          {{{0.34f, mid}, {0.60f, mid}, {wd, 1.0f}, {wd - 0.26f, 1.0f}}}}});
        }
        // E
        {
            const float wd = 0.66f;
            w.push_back({wd, {box(0, 0, t, 1), box(t, 0, wd, t), box(t, 0.5f - t * 0.45f, wd * 0.84f, 0.5f + t * 0.45f), box(t, 1 - t, wd, 1)}});
        }
        // D
        {
            const float wd = 0.82f, c = 0.30f;
            w.push_back({wd,
                         {box(0, 0, t, 1),
                          box(t, 0, wd - c, t),
                          {{{wd - c, 0}, {wd, c}, {wd - t, c}, {wd - c, t}}},
                          box(wd - t, c, wd, 1 - c),
                          {{{wd - t, 1 - c}, {wd, 1 - c}, {wd - c, 1}, {wd - c, 1 - t}}},
                          box(t, 1 - t, wd - c, 1)}});
        }
        // L
        w.push_back({0.62f, {box(0, 0, kT, 1), box(kT, 1 - kT, 0.62f, 1)}});
        // I
        w.push_back({kT, {box(0, 0, kT, 1)}});
        // N
        {
            // Wide, with the diagonal running the full height from the top of the
            // left stem to the foot of the right one, so it never reads as bars.
            const float wd = 1.06f, d = 0.2f;
            w.push_back({wd, {box(0, 0, t, 1), {{{0, 0}, {t + d, 0}, {wd, 1}, {wd - t - d, 1}}}, box(wd - t, 0, wd, 1)}});
        }
        // E
        {
            const float wd = 0.66f;
            w.push_back({wd, {box(0, 0, t, 1), box(t, 0, wd, t), box(t, 0.5f - t * 0.45f, wd * 0.84f, 0.5f + t * 0.45f), box(t, 1 - t, wd, 1)}});
        }
        return w;
    }();
    return word;
}

float easeOutBack(float x)
{
    const float c1 = 1.70158f, c3 = c1 + 1.0f;
    return 1.0f + c3 * std::pow(x - 1.0f, 3.0f) + c1 * std::pow(x - 1.0f, 2.0f);
}

} // namespace

float logoWidth(float height)
{
    float w = 0.0f;
    for (const Letter& l : letters())
        w += l.width + kGap;
    return (w - kGap + kSlant) * height;
}

void drawLogo(redline::OverlayCanvas& canvas, const LogoStyle& s)
{
    const float h = s.height;
    const auto& word = letters();
    const float total = logoWidth(h);
    // The red line: a long parallelogram under the letters that tapers to a point.
    if (s.stripe > 0.0f) {
        const float y0 = s.position.y + h * 1.13f, y1 = y0 + h * 0.085f;
        const float x0 = s.position.x - h * 0.05f;
        const float len = (total + h * 0.9f) * std::clamp(s.stripe, 0.0f, 1.0f);
        const float lean = kSlant * h * 0.085f;
        const Rgba red = theme::red().withAlpha(s.alpha), redFade = theme::red().withAlpha(0.0f);
        canvas.quad({x0 + lean, y0}, {x0 + len * 0.7f + lean, y0}, {x0 + len * 0.7f, y1}, {x0, y1}, red, red, red, red);
        canvas.quad({x0 + len * 0.7f + lean, y0}, {x0 + len + lean, y0 + (y1 - y0) * 0.45f}, {x0 + len, y0 + (y1 - y0) * 0.55f},
                    {x0 + len * 0.7f, y1}, red, redFade, redFade, red);
        // Tick marks above the tail, like the scale of a rev counter.
        for (int i = 0; i < 6; ++i) {
            const float tx = x0 + total + h * (0.12f + 0.11f * float(i));
            if (tx > x0 + len)
                break;
            const float th = h * (i % 2 == 0 ? 0.16f : 0.09f);
            canvas.quad({tx + lean * 2.0f, y0 - th - h * 0.04f}, {tx + h * 0.025f + lean * 2.0f, y0 - th - h * 0.04f},
                        {tx + h * 0.025f, y0 - h * 0.04f}, {tx, y0 - h * 0.04f}, red, red, red, red);
        }
        if (s.tagline && s.stripe > 0.6f) {
            canvas.setFont(theme::kTextFont);
            const float a = std::clamp((s.stripe - 0.6f) / 0.4f, 0.0f, 1.0f) * s.alpha;
            canvas.text("STATE OF KASKAW", {x0 + h * 0.02f, y1 + h * 0.34f}, h * 0.2f, theme::text(0.78f * a));
            canvas.setFont(theme::kTitleFont);
        }
    }
    // The letters, one after another, each dropping in from slightly above and to the right.
    // Two passes: every shadow first, then every letter, so no shadow falls across a letter.
    for (int pass = 0; pass < 2; ++pass) {
        float x = s.position.x;
        const float n = float(word.size());
        for (size_t i = 0; i < word.size(); ++i) {
            const Letter& l = word[i];
            const float start = float(i) / (n + 2.0f);
            const float k = std::clamp((s.reveal - start) / (3.0f / (n + 2.0f)), 0.0f, 1.0f);
            if (k > 0.0f) {
                const float e = easeOutBack(k);
                const float scale = 1.0f + (1.0f - e) * 0.35f;
                const glm::vec2 offset{(1.0f - e) * h * 0.5f, -(1.0f - e) * h * 0.2f};
                const float a = s.alpha * std::min(1.0f, k * 2.5f);
                const glm::vec2 centre{x + l.width * h * 0.5f, s.position.y + h * 0.5f};
                for (const Piece& p : l.pieces) {
                    glm::vec2 q[4];
                    Rgba c[4];
                    for (int v = 0; v < 4; ++v) {
                        const glm::vec2 u = p.p[v];
                        glm::vec2 px{x + (u.x + (1.0f - u.y) * kSlant) * h, s.position.y + u.y * h};
                        px = centre + (px - centre) * scale + offset;
                        q[v] = px;
                        // Warm white at the top to a cooler grey at the foot, flashing white on the hit.
                        const float shade = 1.0f - 0.22f * u.y;
                        Rgba base{0.97f * shade, 0.95f * shade, 0.93f * shade, a};
                        base.r += (1.0f - base.r) * s.glow;
                        base.g += (1.0f - base.g) * s.glow;
                        base.b += (1.0f - base.b) * s.glow;
                        c[v] = base;
                    }
                    if (pass == 0) {
                        // A soft drop shadow keeps the letters readable over a bright sky.
                        const glm::vec2 sh{h * 0.03f, h * 0.04f};
                        canvas.quad(q[0] + sh, q[1] + sh, q[2] + sh, q[3] + sh, Rgba::black(0.3f * a));
                    } else {
                        canvas.quad(q[0], q[1], q[2], q[3], c[0], c[1], c[2], c[3]);
                    }
                }
            }
            x += (l.width + kGap) * h;
        }
    }
}

void drawTachometer(redline::OverlayCanvas& canvas, glm::vec2 centre, float radius, float needle, float alpha, float ticksShown)
{
    const float a0 = 2.35619449f, a1 = 7.06858347f; // 135 deg .. 405 deg (clockwise on screen)
    const float red0 = 0.8f;
    canvas.disc(centre, radius * 1.04f, Rgba::black(0.45f * alpha));
    canvas.ring(centre, radius, radius * 0.025f, theme::text(0.55f * alpha));
    // The red zone.
    canvas.arc(centre, radius * 0.78f, radius * 0.97f, a0 + (a1 - a0) * red0, a1, theme::red().withAlpha(0.85f * alpha));
    // Ticks: ten big, with small ones between.
    const int ticks = 40;
    for (int i = 0; i <= ticks; ++i) {
        const float f = float(i) / float(ticks);
        if (f > ticksShown)
            break;
        const float ang = a0 + (a1 - a0) * f;
        const bool big = i % 4 == 0;
        const glm::vec2 d{std::cos(ang), std::sin(ang)};
        const float r0 = radius * (big ? 0.72f : 0.82f), r1 = radius * 0.95f;
        const Rgba col = f >= red0 ? theme::red().withAlpha(alpha) : theme::text(0.9f * alpha);
        canvas.line(centre + d * r0, centre + d * r1, radius * (big ? 0.035f : 0.016f), col);
    }
    // The needle, with a glow when it's in the red.
    const float ang = a0 + (a1 - a0) * std::clamp(needle, 0.0f, 1.08f);
    const glm::vec2 d{std::cos(ang), std::sin(ang)};
    const glm::vec2 n{-d.y, d.x};
    const Rgba nc = needle >= red0 ? Rgba{1.0f, 0.35f, 0.32f, alpha} : Rgba{1.0f, 0.55f, 0.2f, alpha};
    canvas.triangle(centre + n * radius * 0.04f - d * radius * 0.12f, centre + d * radius * 0.9f,
                    centre - n * radius * 0.04f - d * radius * 0.12f, nc);
    canvas.disc(centre, radius * 0.08f, Rgba{0.08f, 0.08f, 0.1f, alpha});
    canvas.ring(centre, radius * 0.08f, radius * 0.02f, theme::text(0.7f * alpha));
}

} // namespace sandbox::ui
