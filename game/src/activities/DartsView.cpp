#include "activities/DartsView.h"

#include "activities/BarDarts.h"

#include <redline/Font.h>
#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <string>

namespace sandbox::activities {

using redline::Material;
using redline::MeshBuilder;
using redline::Rgba;
using redline::TextAlign;

namespace {
constexpr float kPi = 3.14159265f;

void annulus(MeshBuilder& mb, float r0, float r1, float a0, float a1, glm::vec3 c, float z, int steps = 6)
{
    auto& d = mb.data();
    for (int k = 0; k < steps; ++k) {
        const float b0 = a0 + (a1 - a0) * float(k) / float(steps), b1 = a0 + (a1 - a0) * float(k + 1) / float(steps);
        const glm::vec3 p[4] = {{std::sin(b0) * r0, std::cos(b0) * r0, z}, {std::sin(b0) * r1, std::cos(b0) * r1, z},
                                {std::sin(b1) * r1, std::cos(b1) * r1, z}, {std::sin(b1) * r0, std::cos(b1) * r0, z}};
        const uint32_t base = uint32_t(d.vertices.size());
        for (const glm::vec3& q : p) {
            redline::Vertex v{};
            v.position = q;
            v.normal = {0.0f, 0.0f, 1.0f};
            v.color = c;
            v.material = float(int(Material::Interior));
            v.layer = -1.0f;
            d.vertices.push_back(v);
        }
        mb.addTriangle(base, base + 2, base + 1);
        mb.addTriangle(base, base + 3, base + 2);
    }
}
} // namespace

DartsView::DartsView()
{
    // The board: sisal bristle singles black and cream, doubles and trebles red and green, the
    // bulls, the black number ring with its dull wire circle. Face at z = 0, +z out toward the thrower.
    MeshBuilder mb;
    const glm::vec3 black{0.06f, 0.06f, 0.06f}, cream{0.86f, 0.80f, 0.64f}, red{0.72f, 0.07f, 0.06f}, green{0.04f, 0.38f, 0.15f};
    for (int seg = 0; seg < 20; ++seg) {
        const float a0 = (float(seg) * 18.0f - 9.0f) * kPi / 180.0f, a1 = a0 + 18.0f * kPi / 180.0f;
        const bool dark = seg % 2 == 0; // 20 is a black bed
        const glm::vec3 single = dark ? black : cream, ring = dark ? red : green;
        annulus(mb, 0.0159f, 0.099f, a0, a1, single, 0.0f, 3);
        annulus(mb, 0.099f, 0.107f, a0, a1, ring, 0.0f, 3);
        annulus(mb, 0.107f, 0.162f, a0, a1, single, 0.0f, 3);
        annulus(mb, 0.162f, 0.170f, a0, a1, ring, 0.0f, 3);
    }
    annulus(mb, 0.00635f, 0.0159f, 0.0f, 2.0f * kPi, green, 0.0f, 20);
    annulus(mb, 0.0f, 0.00635f, 0.0f, 2.0f * kPi, red, 0.0001f, 12);
    annulus(mb, 0.170f, 0.2255f, 0.0f, 2.0f * kPi, black, 0.0f, 60);
    // The numbers' wire ring and a cream tick for each number (standing in for the figures).
    annulus(mb, 0.185f, 0.187f, 0.0f, 2.0f * kPi, {0.6f, 0.6f, 0.62f}, 0.0005f, 60);
    for (int seg = 0; seg < 20; ++seg) {
        const float a = float(seg) * 18.0f * kPi / 180.0f;
        annulus(mb, 0.195f, 0.212f, a - 0.04f, a + 0.04f, {0.92f, 0.92f, 0.9f}, 0.0005f, 2);
    }
    m_board = std::make_unique<redline::Mesh>(mb.data());
    // A steel-tip dart along +z from its point: tungsten barrel, shaft, three flights.
    MeshBuilder db;
    db.cylinder({0.0f, 0.0f, 0.0f}, 0.0012f, 0.02f, {0.7f, 0.7f, 0.72f}, Material::Metal, 8);   // point
    db.cylinder({0.0f, 0.02f, 0.0f}, 0.0035f, 0.05f, {0.45f, 0.45f, 0.48f}, Material::Metal, 10); // barrel
    db.cylinder({0.0f, 0.07f, 0.0f}, 0.0022f, 0.035f, {0.1f, 0.1f, 0.1f}, Material::Interior, 8);  // shaft
    for (int k = 0; k < 3; ++k) {
        const float a = float(k) * 2.0f * kPi / 3.0f;
        const glm::vec3 r(std::cos(a) * 0.016f, 0.0f, std::sin(a) * 0.016f);
        db.box(glm::vec3(std::min(0.0f, r.x) - 0.0004f, 0.088f, std::min(0.0f, r.z) - 0.0004f),
               glm::vec3(std::max(0.0f, r.x) + 0.0004f, 0.122f, std::max(0.0f, r.z) + 0.0004f), {0.1f, 0.3f, 0.75f}, Material::Interior);
    }
    m_dart = std::make_unique<redline::Mesh>(db.data());
    MeshBuilder rb;
    annulus(rb, 0.006f, 0.0085f, 0.0f, 2.0f * kPi, {1.0f, 1.0f, 1.0f}, 0.0f, 16);
    m_reticle = std::make_unique<redline::Mesh>(rb.data());
}

DartsView::~DartsView() = default;

void DartsView::draw(const BarDarts& darts, std::vector<redline::MeshInstance>& out) const
{
    if (!darts.hasBoard())
        return;
    const glm::mat3 f = darts.boardFrame();
    redline::MeshInstance board;
    board.mesh = m_board.get();
    board.rotation = f;
    board.position = darts.onBoard({0.0f, 0.0f}, 0.004f); // (just proud of the cabinet's placeholder face)
    out.push_back(board);
    // Darts: the dart mesh's +Y along the board's out, a few degrees nose-up as they land.
    const glm::mat3 stick(f[0], f[2], -f[1]);
    const glm::vec3 hand = darts.oche() + glm::vec3(0.0f, 1.6f, 0.0f) - f[0] * 0.2f;
    for (const StuckDart& d : darts.darts()) {
        redline::MeshInstance m;
        m.mesh = m_dart.get();
        m.rotation = stick;
        const glm::vec3 at = darts.onBoard(d.at, 0.004f);
        const float t = std::clamp(d.flight / BarDarts::kFlight, 0.0f, 1.0f);
        m.position = t < 1.0f ? glm::mix(hand, at, t) + glm::vec3(0.0f, 0.25f * t * (1.0f - t), 0.0f) : at - f[2] * 0.012f;
        out.push_back(m);
    }
    if (darts.phase() == BarDarts::Phase::Throw) {
        redline::MeshInstance r;
        r.mesh = m_reticle.get();
        r.rotation = f;
        r.position = darts.onBoard(darts.reticle(), 0.006f);
        out.push_back(r);
    }
}

bool DartsView::camera(const BarDarts& darts, glm::vec3& position, glm::vec3& lookAt, float& fovY) const
{
    if (!darts.playing() || !darts.hasBoard())
        return false;
    // From behind Teo's throwing shoulder at the oche, the board filling the middle.
    const glm::mat3 f = darts.boardFrame();
    position = darts.onBoard({0.08f, -0.03f}, 2.37f + 0.25f);
    lookAt = darts.onBoard({0.0f, 0.0f});
    fovY = 22.0f;
    return true;
}

void DartsView::drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const BarDarts& darts, float now, bool hidden) const
{
    if (hidden || size.y <= 0)
        return;
    const float s = float(size.y) / 1080.0f, mid = float(size.x) * 0.5f;
    const Rgba gold{1.0f, 0.78f, 0.30f, 1.0f};
    if (!darts.line().empty() && now - darts.lineTime() < 4.0f && now >= darts.lineTime()) {
        const float a = std::clamp((darts.lineTime() + 4.0f - now) * 2.0f, 0.0f, 1.0f);
        hud.shadowedText(darts.line(), {mid, float(size.y) - 330.0f * s}, 28.0f * s, Rgba::white(a), TextAlign::Center);
    }
    if (!darts.prompt().empty()) {
        const float px = 28.0f * s, w = hud.textWidth(darts.prompt(), px) + 40.0f * s, y = float(size.y) - 160.0f * s;
        hud.rect({mid - w * 0.5f, y - 33.0f * s}, {w, 46.0f * s}, Rgba::black(0.5f));
        hud.shadowedText(darts.prompt(), {mid, y}, px, Rgba::white(), TextAlign::Center);
    }
    if (!darts.playing())
        return;
    const DartsGame& g = darts.game();
    // The chalkboard: both scores, whose throw, which dart.
    const float y = 120.0f * s, px = 34.0f * s;
    hud.rect({mid - 360.0f * s, y - 38.0f * s}, {720.0f * s, 56.0f * s}, Rgba{0.08f, 0.1f, 0.09f, 0.75f});
    hud.shadowedText("TEO  " + std::to_string(g.remaining(0)), {mid - 30.0f * s, y}, px, g.turn() == 0 ? gold : Rgba::white(0.75f), TextAlign::Right);
    hud.shadowedText(std::to_string(g.remaining(1)) + "  " + darts.opponent(), {mid + 30.0f * s, y}, px,
                     g.turn() == 1 ? gold : Rgba::white(0.75f), TextAlign::Left);
    std::string pips;
    for (int k = 0; k < 3; ++k)
        pips += k < g.dartInVisit() ? "o " : "| ";
    hud.shadowedText("$" + std::to_string(darts.stake()) + "    " + pips, {mid, y + 44.0f * s}, 24.0f * s, gold, TextAlign::Center);
}

} // namespace sandbox::activities
