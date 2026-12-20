#include "hud/DeathScreen.h"
#include "ui/Theme.h"

#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::hud {

using redline::Rgba;
using redline::TextAlign;

namespace {
constexpr float kPi = 3.14159265f;

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / std::max(b - a, 1e-4f), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}
float rand01(uint32_t seed, uint32_t i) { return float(hash(seed * 7919u + i) & 0xffffu) / 65535.0f; }

// The arrest has no slow motion: its grey settles and the word lands sooner.
float wordAtFor(DeathScreen::Kind k) { return k == DeathScreen::Kind::Death ? DeathScreen::kWordAt : 0.9f; }
} // namespace

void DeathScreen::begin(Kind kind, const glm::vec3& body, const glm::vec3& viewPos, const glm::vec3& viewForward,
                        const redline::physics::PhysicsWorld* physics)
{
    m_active = true;
    m_kind = kind;
    m_age = 0.0f;
    m_seed = hash(uint32_t(std::abs(body.x) * 13.0f) ^ uint32_t(std::abs(body.z) * 7.0f) ^ 0x9e3779b9u);
    glm::vec3 f(viewForward.x, 0.0f, viewForward.z);
    if (glm::dot(f, f) < 1e-6f)
        f = glm::vec3(body.x - viewPos.x, 0.0f, body.z - viewPos.z);
    f = glm::dot(f, f) > 1e-6f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::normalize(glm::cross(f, up));
    const glm::vec3 eye = body + glm::vec3(0.0f, 0.25f, 0.0f);
    // How far a camera can get toward `to` from just above him before a wall.
    auto clear = [&](const glm::vec3& to) {
        if (!physics)
            return 1.0f;
        return physics->sphereCast(eye, to, 0.25f, false);
    };
    auto place = [&](const glm::vec3& want) {
        const float frac = clear(want);
        return eye + (want - eye) * std::max(0.25f, frac - 0.05f);
    };
    // The low side shot: a knee-high camera 3 m off his side, a step behind.
    // Whichever side has more room (the right first: we were looking over his right shoulder).
    const glm::vec3 lowR = body + right * 3.0f - f * 0.8f + glm::vec3(0.0f, 0.35f, 0.0f);
    const glm::vec3 lowL = body - right * 3.0f - f * 0.8f + glm::vec3(0.0f, 0.35f, 0.0f);
    const bool useRight = clear(lowR) >= clear(lowL) - 0.05f;
    m_low = place(useRight ? lowR : lowL);
    // The wide: back, up and off to the same side.
    const glm::vec3 side = useRight ? right : -right;
    m_wide = place(body - f * 7.5f + side * 3.0f + glm::vec3(0.0f, 4.2f, 0.0f));
    m_lookOffset = glm::vec3(0.0f, 0.15f, 0.0f);
}

void DeathScreen::step(float realDt)
{
    if (m_active)
        m_age += std::max(realDt, 0.0f);
}

float DeathScreen::timeScale() const
{
    if (!m_active || m_kind != Kind::Death)
        return 1.0f;
    if (m_age < kWordAt)
        return kSlow;
    return kSlow + (1.0f - kSlow) * smooth(kWordAt, kWordAt + kSpeedUp, m_age);
}

cam::CameraPose DeathScreen::camera(const glm::vec3& body) const
{
    cam::CameraPose p;
    const bool wide = m_age >= wordAtFor(m_kind);
    p.position = wide ? m_wide : m_low;
    const glm::vec3 d = body + m_lookOffset - p.position;
    p.forward = glm::dot(d, d) > 1e-6f ? glm::normalize(d) : glm::vec3(0.0f, 0.0f, -1.0f);
    // The low shot: a wide lens close in. The wide: a longer lens from further back.
    p.fov = wide ? 46.0f : 58.0f;
    return p;
}

float DeathScreen::wordIn() const
{
    if (!m_active)
        return 0.0f;
    return smooth(wordAtFor(m_kind), wordAtFor(m_kind) + 0.3f, m_age);
}

void DeathScreen::screenEffects(redline::ScreenEffects& fx, bool reduceMotion) const
{
    if (!m_active)
        return;
    const float t = m_age;
    if (m_kind == Kind::Arrest) {
        fx.desaturate = std::max(fx.desaturate, 0.75f * smooth(0.0f, 0.5f, t));
        fx.vignette = std::max(fx.vignette, 0.45f * smooth(0.0f, 0.5f, t));
        return;
    }
    const float wordAt = kWordAt;
    if (t < wordAt) {
        // Red flood (strongest on the cut, draining by 0.6 s), then grey.
        const float red = 1.0f - smooth(kRedEnds * 0.5f, kRedEnds + 0.2f, t);
        const float grey = smooth(kRedEnds - 0.1f, kGreyEnds, t);
        fx.tint = {1.0f, 0.16f + 0.84f * (1.0f - red), 0.14f + 0.86f * (1.0f - red)};
        fx.tintAmount = std::max(fx.tintAmount, 0.9f * red);
        fx.desaturate = std::max(fx.desaturate, 0.9f * grey);
        fx.vignette = std::max(fx.vignette, 0.35f + 0.25f * red);
        // Going dark into the cut to the wide.
        fx.blackout = std::max(fx.blackout, 0.55f * smooth(kGreyEnds, wordAt, t));
        if (!reduceMotion)
            fx.fringe = std::max(fx.fringe, 0.35f * red * red);
    } else {
        // The wide hold: washed in red, colour mostly gone.
        fx.desaturate = std::max(fx.desaturate, 0.85f);
        fx.tint = {1.0f, 0.42f, 0.4f};
        fx.tintAmount = std::max(fx.tintAmount, 0.85f);
        fx.vignette = std::max(fx.vignette, 0.55f);
        fx.blackout = std::max(fx.blackout, 0.12f);
    }
}

void DeathScreen::loadFonts()
{
    m_brush = ui::theme::bakeMenuFonts(m_canvas);
    m_ready = m_canvas.capHeight(20.0f) > 0.0f || m_brush >= 0;
}

void DeathScreen::draw(redline::Renderer& renderer, glm::ivec2 size, bool reduceMotion)
{
    if (!m_active || !m_ready || size.x <= 0 || size.y <= 0)
        return;
    m_canvas.append(renderer.overlay);
    const float W = float(size.x), H = float(size.y), u = H / 1080.0f;
    const glm::vec2 centre(W * 0.5f, H * 0.5f);

    // Sparks: hot streaks flying out from round him for the red moment.
    if (m_kind == Kind::Death && !reduceMotion && m_age < kRedEnds + 0.15f) {
        for (uint32_t i = 0; i < 34; ++i) {
            const float born = rand01(m_seed, i * 5u) * 0.25f;
            const float life = 0.25f + rand01(m_seed, i * 5u + 1u) * 0.3f;
            const float a = (m_age - born) / life;
            if (a < 0.0f || a > 1.0f)
                continue;
            // Mostly out to the sides and up, a few down.
            const float ang = -kPi * 0.5f + (rand01(m_seed, i * 5u + 2u) - 0.5f) * kPi * 1.7f;
            const glm::vec2 dir(std::cos(ang), std::sin(ang));
            const float speed = (500.0f + rand01(m_seed, i * 5u + 3u) * 900.0f) * u;
            const glm::vec2 from = centre + glm::vec2(rand01(m_seed, i * 5u + 4u) - 0.5f, 0.1f) * glm::vec2(W * 0.18f, H * 0.2f);
            const glm::vec2 head = from + dir * speed * (m_age - born) + glm::vec2(0.0f, 900.0f * u) * (m_age - born) * (m_age - born);
            const glm::vec2 tail = head - dir * (40.0f + 120.0f * (1.0f - a)) * u;
            const float fade = 1.0f - a;
            m_canvas.line(tail, head, 3.0f * u, Rgba{1.0f, 0.55f, 0.18f, 0.55f * fade});
            m_canvas.line(tail + (head - tail) * 0.5f, head, 1.6f * u, Rgba{1.0f, 0.93f, 0.7f, 0.95f * fade});
        }
    }

    const float in = wordIn();
    if (in <= 0.0f)
        return;
    // The word: lands from a little bigger, white with a dark red drop shadow.
    const std::string w = word(m_kind);
    const float px = H * 0.2f * (1.0f + 0.12f * (1.0f - in));
    m_canvas.setFont(m_brush >= 0 ? m_brush : 0);
    const float cap = m_canvas.capHeight(px);
    const glm::vec2 base(centre.x, centre.y + cap * 0.5f);
    m_canvas.text(w, base + glm::vec2(5.0f, 7.0f) * u, px, Rgba{0.25f, 0.0f, 0.02f, 0.75f * in}, TextAlign::Center);
    m_canvas.text(w, base, px, Rgba::white(in), TextAlign::Center);
    m_canvas.setFont(0);

    // The heart monitor's trace under the word: drawn left to right, one last beat, then flat.
    if (m_kind == Kind::Death) {
        const float wordAt = kWordAt;
        const float draw = std::clamp((m_age - wordAt) / 0.9f, 0.0f, 1.0f);
        const float y = base.y + 48.0f * u;
        const float x0 = W * 0.16f, x1 = W * 0.84f;
        const float beatAt = 0.42f; // where along the line the last beat is
        auto at = [&](float s) {
            const float d = (s - beatAt) * 30.0f; // the beat's shape: a small dip, a spike, a deep dip, back
            float h = 0.0f;
            if (d > -1.0f && d < 3.0f) {
                if (d < 0.0f) h = -0.12f * std::sin((d + 1.0f) * kPi);
                else if (d < 1.0f) h = std::sin(d * kPi);
                else if (d < 2.0f) h = -0.45f * std::sin((d - 1.0f) * kPi);
                else h = 0.1f * std::sin((d - 2.0f) * kPi);
            }
            return glm::vec2(x0 + (x1 - x0) * s, y - h * 70.0f * u);
        };
        const int steps = 240;
        const int shown = int(float(steps) * draw);
        for (int i = 0; i < shown; ++i) {
            const float s0 = float(i) / float(steps), s1 = float(i + 1) / float(steps);
            const float edgeFade = std::min(1.0f, std::min(s0, 1.0f - s0) * 8.0f);
            m_canvas.line(at(s0), at(s1), 3.0f * u, Rgba::white(0.85f * in * edgeFade));
        }
        if (shown > 0 && shown < steps) // the bright dot at the pen
            m_canvas.disc(at(float(shown) / float(steps)), 5.0f * u, Rgba::white(in));
    }
}

} // namespace sandbox::hud
