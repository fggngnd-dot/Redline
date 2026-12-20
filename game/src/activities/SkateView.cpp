#include "activities/SkateView.h"

#include "activities/SkateSession.h"

#include <redline/Font.h>
#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <string>

namespace sandbox::activities {

using redline::Material;
using redline::MeshBuilder;
using redline::Rgba;
using redline::TextAlign;

namespace {
// Board local frame: +z the nose, +y up, origin on the ground under the middle (wheels touching).
constexpr float kHalfLen = 0.405f, kHalfW = 0.1025f, kTruckZ = 0.18f, kWheelR = 0.027f, kDeckY = 0.092f;

// A cylinder with its axis along x, centred on c.
void axleCylinder(MeshBuilder& b, glm::vec3 c, float r, float w, glm::vec3 col, Material m, int sides)
{
    const glm::mat3 onSide(glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    const size_t first = b.vertexCount();
    b.cylinder({0.0f, 0.0f, 0.0f}, r, w, col, m, sides);
    b.transformFrom(first, onSide, c - glm::vec3(w * 0.5f, 0.0f, 0.0f));
}

// The deck's centreline: flat between the trucks, kicked up ~20 degrees past them; its width rounds off at the ends.
float kickY(float z)
{
    const float a = std::abs(z) - 0.25f;
    return a > 0.0f ? a * std::tan(0.36f) + a * a * 0.6f : 0.0f;
}
float halfWidth(float z)
{
    const float a = std::abs(z) / kHalfLen;
    return a < 0.72f ? kHalfW : kHalfW * std::sqrt(std::max(0.0f, 1.0f - std::pow((a - 0.72f) / 0.28f, 2.0f)) * 0.85f + 0.15f);
}

std::string thousands(int v)
{
    std::string s = std::to_string(std::abs(v));
    for (int i = int(s.size()) - 3; i > 0; i -= 3)
        s.insert(size_t(i), ",");
    return (v < 0 ? "-" : "") + s;
}
} // namespace

SkateView::SkateView()
{
    MeshBuilder b;
    const glm::vec3 graphic{1.0f, 1.0f, 1.0f};          // the bottom graphic: painted by the instance's colour
    const glm::vec3 grip{0.035f, 0.035f, 0.037f};       // 80-grit black griptape, scuffed grey where the feet go
    const glm::vec3 ply{0.78f, 0.62f, 0.42f};           // the maple's edge
    std::vector<redline::LoftRing> deck, tape, edge;
    for (int i = 0; i <= 28; ++i) {
        const float z = -kHalfLen + 2.0f * kHalfLen * float(i) / 28.0f;
        const float y = kDeckY + kickY(z), w = halfWidth(z);
        edge.push_back({{0.0f, y + 0.0055f, z}, w, 0.0058f, ply});
        deck.push_back({{0.0f, y + 0.0035f, z}, w * 0.985f, 0.0045f, graphic});
        tape.push_back({{0.0f, y + 0.0074f, z}, w * 0.97f, 0.0042f, i % 9 == 4 ? glm::vec3(0.09f, 0.09f, 0.095f) : grip});
    }
    b.loft(edge, {1, 0, 0}, {0, 1, 0}, 20, Material::Plain);
    b.loft(deck, {1, 0, 0}, {0, 1, 0}, 20, Material::Paint);
    b.loft(tape, {1, 0, 0}, {0, 1, 0}, 20, Material::Plain);
    // Trucks: baseplate bolted under the deck (four bolt heads on the grip), the kingpin, bushings, the hanger and axle.
    const glm::vec3 alu{0.72f, 0.73f, 0.76f}, bush{0.95f, 0.75f, 0.12f}, wheel{0.95f, 0.94f, 0.88f}, core{0.25f, 0.25f, 0.27f};
    for (float s : {-1.0f, 1.0f}) {
        const float z = s * kTruckZ;
        b.box({-0.032f, kDeckY - 0.008f, z - 0.03f}, {0.032f, kDeckY, z + 0.03f}, alu, Material::Metal);               // baseplate
        for (float bx : {-0.02f, 0.02f})
            for (float bz : {-0.018f, 0.018f})
                b.cylinder({bx, kDeckY + 0.0112f, z + bz}, 0.004f, 0.0015f, {0.6f, 0.6f, 0.62f}, Material::Metal, 6); // bolt heads
        b.box({-0.008f, kDeckY - 0.04f, z - 0.006f * s - 0.006f}, {0.008f, kDeckY - 0.008f, z - 0.006f * s + 0.006f}, {0.5f, 0.5f, 0.52f},
              Material::Metal);                                                                                             // kingpin
        b.cylinder({0.0f, kDeckY - 0.034f, z - 0.004f * s}, 0.014f, 0.022f, bush, Material::Plain, 10);                   // bushings
        b.box({-0.07f, kWheelR - 0.006f, z - 0.012f}, {0.07f, kWheelR + 0.016f, z + 0.012f}, alu, Material::Metal);        // hanger
        b.box({-0.02f, kWheelR + 0.01f, z - 0.016f}, {0.02f, kDeckY - 0.02f, z + 0.016f}, alu, Material::Metal);           // hanger's body up to the pivot
        axleCylinder(b, {0.0f, kWheelR, z}, 0.004f, 0.212f, {0.55f, 0.55f, 0.57f}, Material::Metal, 8);                   // axle
        for (float x : {-0.087f, 0.087f}) {
            axleCylinder(b, {x, kWheelR, z}, kWheelR, 0.032f, wheel, Material::Plain, 16);        // 54 mm urethane
            axleCylinder(b, {x, kWheelR, z}, 0.011f, 0.034f, core, Material::Plain, 10);          // bearing shield
            axleCylinder(b, {x + (x > 0 ? 0.019f : -0.019f), kWheelR, z}, 0.005f, 0.006f, {0.6f, 0.6f, 0.62f}, Material::Metal, 6); // axle nut
        }
    }
    m_board = std::make_unique<redline::Mesh>(b.data());
}

SkateView::~SkateView() = default;

void SkateView::draw(const SkateSession& s, std::vector<redline::MeshInstance>& out) const
{
    if (!s.riding())
        return;
    const glm::vec3 up = s.boardUp(), nose = s.boardNose();
    const glm::vec3 fwd = glm::normalize(nose - up * glm::dot(nose, up));
    redline::MeshInstance m;
    m.mesh = m_board.get();
    m.rotation = glm::mat3(glm::cross(up, fwd), up, fwd);
    m.position = s.boardPosition();
    if (s.board().mode() == Skateboard::Mode::Bail) {
        // Kicked out ahead of him, skittering; back under his feet as he gets up.
        const float t = s.board().bailTime();
        const glm::vec2 d = s.board().bailDirection();
        const float out = t < 1.0f ? std::min(1.0f, t * 2.5f) : std::max(0.0f, 1.0f - (t - 1.0f) / 0.5f);
        m.position += s.worldDir({d.x, d.y, 0.0f}) * (1.4f * out) + glm::vec3(0.0f, 0.12f * out, 0.0f);
    }
    m.params = glm::vec4(0.92f, 0.22f, 0.55f, 0.0f); // Wheel Bite's rental graphic: a pink bite out of a yellow wheel (pink deck)
    out.push_back(m);
}

bool SkateView::camera(const SkateSession& s, float dt, glm::vec3& position, glm::vec3& lookAt, float& fovY)
{
    if (!s.riding()) {
        m_camInit = false;
        return false;
    }
    const Skateboard& b = s.board();
    const glm::vec3 at = s.boardPosition();
    // Follow the way it's travelling (the nose when still, or the last good direction in the air).
    glm::vec3 v = s.worldDir(b.velocity());
    v.y = 0.0f;
    if (glm::length(v) > 0.6f && b.mode() != Skateboard::Mode::Bail)
        m_dir = glm::normalize(glm::mix(m_dir, glm::normalize(v), m_camInit && dt > 0.0f ? std::min(1.0f, dt * 3.0f) : 1.0f));
    else if (!m_camInit) {
        const glm::vec3 n = s.boardNose();
        m_dir = glm::normalize(glm::vec3(n.x, 0.0f, n.z) * (b.fakie() ? -1.0f : 1.0f));
    }
    // A filmer's follow line: behind and above; on the ramps it rides up with the board but not into the air.
    const float ground = b.mode() == Skateboard::Mode::Air ? std::min(at.y, s.toWorld({0, 0}).y + 1.4f) : at.y;
    glm::vec3 wantAt = glm::vec3(at.x, ground, at.z) - m_dir * 3.6f + glm::vec3(0.0f, 1.8f, 0.0f);
    const glm::vec3 wantLook = at + glm::vec3(0.0f, 0.8f, 0.0f) + m_dir * 1.2f;
    // Keep the camera out of the concrete: above the plaza under it.
    {
        const glm::vec3 o = s.toWorld({0.0f, 0.0f});
        const glm::vec3 ax = s.worldDir({1, 0, 0}), ay = s.worldDir({0, 1, 0});
        const glm::vec2 lp(glm::dot(wantAt - o, ax), glm::dot(wantAt - o, ay));
        const float hgt = skatePlaza().height(glm::clamp(lp, glm::vec2(0.0f), glm::vec2(kSkateW, kSkateD)));
        wantAt.y = std::max(wantAt.y, o.y + hgt + 1.2f);
    }
    if (!m_camInit || dt <= 0.0f) {
        m_camAt = wantAt;
        m_camLook = wantLook;
        m_camInit = true;
    } else {
        const float a = 1.0f - std::exp(-dt * 4.0f), c = 1.0f - std::exp(-dt * 9.0f);
        m_camAt += (wantAt - m_camAt) * a;
        m_camLook += (wantLook - m_camLook) * c;
    }
    position = m_camAt;
    lookAt = m_camLook;
    fovY = 64.0f + std::clamp(glm::length(b.velocity()), 0.0f, 8.0f) * 0.6f;
    return true;
}

void SkateView::drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const SkateSession& s, float now, bool hidden) const
{
    if (hidden || size.y <= 0)
        return;
    const float k = float(size.y) / 1080.0f, mid = float(size.x) * 0.5f;
    const Rgba pink{1.0f, 0.24f, 0.65f, 1.0f}, teal{0.18f, 0.92f, 0.85f, 1.0f};
    if (!s.line().empty() && now - s.lineTime() < 4.5f && now >= s.lineTime()) {
        const float a = std::clamp((s.lineTime() + 4.5f - now) * 2.0f, 0.0f, 1.0f);
        hud.shadowedText(s.line(), {mid, float(size.y) - 300.0f * k}, 30.0f * k, Rgba::white(a), TextAlign::Center);
    }
    if (!s.prompt().empty()) {
        const float px = 24.0f * k, w = hud.textWidth(s.prompt(), px) + 40.0f * k, y = float(size.y) - 150.0f * k;
        hud.rect({mid - w * 0.5f, y - 30.0f * k}, {w, 42.0f * k}, Rgba::black(0.5f));
        hud.shadowedText(s.prompt(), {mid, y}, px, Rgba::white(), TextAlign::Center);
    }
    if (!s.riding())
        return;
    // The strip: the session's points, the best combo, the plaza's record.
    const float y = 104.0f * k;
    hud.rect({mid - 430.0f * k, y - 40.0f * k}, {860.0f * k, 58.0f * k}, Rgba{0.03f, 0.03f, 0.04f, 0.82f});
    hud.rect({mid - 430.0f * k, y + 18.0f * k}, {430.0f * k, 4.0f * k}, pink);
    hud.rect({mid, y + 18.0f * k}, {430.0f * k, 4.0f * k}, teal);
    hud.shadowedText("SESSION " + thousands(s.sessionPoints()), {mid - 410.0f * k, y}, 28.0f * k, Rgba::white(), TextAlign::Left);
    hud.shadowedText("BEST " + thousands(s.bestCombo()), {mid, y}, 26.0f * k, pink, TextAlign::Center);
    hud.shadowedText(s.recordBeaten() ? "RECORD: YOU" : "RECORD " + thousands(SkateSession::kRecord) + " (RAFI)", {mid + 410.0f * k, y}, 22.0f * k,
                     teal, TextAlign::Right);
    // The combo as it builds: the tricks, how many, the running total.
    const Skateboard& b = s.board();
    const float cy = float(size.y) * 0.8f; // under the rider
    if (b.comboCount() > 0) {
        std::string list;
        for (size_t i = 0; i < b.combo().size(); ++i)
            list += (i ? " + " : "") + b.combo()[i];
        hud.shadowedText(list, {mid, cy}, 26.0f * k, Rgba::white(), TextAlign::Center);
        hud.shadowedText(thousands(b.comboPoints()) + " x " + std::to_string(b.comboCount()), {mid, cy + 44.0f * k}, 40.0f * k, pink,
                         TextAlign::Center);
        // How long until it banks: a bar that fills as you roll away clean.
        if (b.mode() == Skateboard::Mode::Rolling) {
            const float f = std::clamp(b.sinceLanding() / 2.5f, 0.0f, 1.0f);
            hud.rect({mid - 120.0f * k, cy + 64.0f * k}, {240.0f * k, 6.0f * k}, Rgba::black(0.5f));
            hud.rect({mid - 120.0f * k, cy + 64.0f * k}, {240.0f * k * f, 6.0f * k}, teal);
        }
    } else if (now - s.lastComboTime() < 2.5f && now >= s.lastComboTime()) {
        const float a = std::clamp((s.lastComboTime() + 2.5f - now) * 2.0f, 0.0f, 1.0f);
        hud.shadowedText("+" + thousands(s.lastComboPoints()), {mid, cy + 30.0f * k}, 46.0f * k, Rgba{teal.r, teal.g, teal.b, a}, TextAlign::Center);
        hud.shadowedText(s.lastCombo(), {mid, cy - 16.0f * k}, 24.0f * k, Rgba::white(a), TextAlign::Center);
    }
    if (b.mode() == Skateboard::Mode::Grind)
        hud.shadowedText(b.sliding() ? "BOARDSLIDE" : "50-50", {mid, cy - 60.0f * k}, 30.0f * k, teal, TextAlign::Center);
    else if (b.mode() == Skateboard::Mode::Bail)
        hud.shadowedText("BAIL", {mid, cy - 60.0f * k}, 36.0f * k, Rgba{1.0f, 0.3f, 0.25f, 1.0f}, TextAlign::Center);
    else if (!s.lastTrick().empty() && now - s.lastTrickTime() < 1.6f && now >= s.lastTrickTime())
        hud.shadowedText(s.lastTrick(), {mid, cy - 60.0f * k}, 30.0f * k, Rgba::white(), TextAlign::Center);
}

} // namespace sandbox::activities
