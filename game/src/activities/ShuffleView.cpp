#include "activities/ShuffleView.h"

#include "activities/BarShuffle.h"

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

ShuffleView::ShuffleView()
{
    // A weight: a chrome steel base, a coloured cap with a chrome ring round it.
    for (int k = 0; k < 2; ++k) {
        MeshBuilder mb;
        const float R = 0.02935f;
        mb.cylinder({0.0f, 0.0f, 0.0f}, R, 0.012f, {0.78f, 0.78f, 0.8f}, Material::Metal, 24);
        mb.cylinder({0.0f, 0.012f, 0.0f}, R * 0.96f, 0.003f, {0.6f, 0.6f, 0.62f}, Material::Metal, 24);
        const glm::vec3 cap = k == 0 ? glm::vec3(0.72f, 0.06f, 0.05f) : glm::vec3(0.06f, 0.18f, 0.62f);
        mb.cylinder({0.0f, 0.015f, 0.0f}, R * 0.9f, 0.007f, cap, Material::Paint, 24);
        mb.cylinder({0.0f, 0.022f, 0.0f}, R * 0.35f, 0.001f, cap * 1.4f, Material::Paint, 16); // the moulded centre
        m_weight[k] = std::make_unique<redline::Mesh>(mb.data());
    }
    MeshBuilder db;
    db.cylinder({0.0f, 0.0f, 0.0f}, 0.004f, 0.0015f, {0.95f, 0.95f, 0.9f}, Material::Interior, 8);
    m_dot = std::make_unique<redline::Mesh>(db.data());
}

ShuffleView::~ShuffleView() = default;

void ShuffleView::draw(const BarShuffle& game, std::vector<redline::MeshInstance>& out) const
{
    if (!game.hasBoard())
        return;
    const glm::mat3 frame(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), game.axis()), glm::vec3(0.0f, 1.0f, 0.0f), game.axis()); // (a true rotation)
    // The weights in play (the dead lie in the alley until the round's done: drawn there).
    for (const Weight& w : game.game().board().weights()) {
        redline::MeshInstance m;
        m.mesh = m_weight[size_t(w.player)].get();
        m.rotation = frame;
        const ShuffleSpec& sp = game.game().board().spec();
        glm::vec2 p = w.p;
        float below = 0.0f;
        if (!w.live) {
            if (w.p.y < sp.length - sp.foul && std::abs(w.p.x) < sp.width * 0.5f)
                continue; // swept off short: back in the player's hand
            p.x = std::clamp(p.x, -sp.width * 0.5f - 0.035f, sp.width * 0.5f + 0.035f);
            p.y = std::min(p.y, sp.length + 0.1f);
            below = -0.07f;
        }
        m.position = game.toWorld(p, below);
        out.push_back(m);
    }
    // The weight in Teo's hand, and his line: dots down the board where it'd go straight.
    if (game.phase() == BarShuffle::Phase::Aim) {
        const ShuffleShot a = game.aim();
        const ShuffleSpec& sp = game.game().board().spec();
        redline::MeshInstance hand;
        hand.mesh = m_weight[0].get();
        hand.rotation = frame;
        hand.position = game.toWorld({a.x, sp.releaseY});
        out.push_back(hand);
        for (int k = 1; k <= 12; ++k) {
            const float d = 0.35f * float(k);
            redline::MeshInstance dot;
            dot.mesh = m_dot.get();
            dot.rotation = frame;
            dot.position = game.toWorld({a.x + std::sin(a.angle) * d, sp.releaseY + std::cos(a.angle) * d}, 0.0005f);
            out.push_back(dot);
        }
    }
}

bool ShuffleView::camera(const BarShuffle& game, float dt, glm::vec3& position, glm::vec3& lookAt, float& fovY)
{
    if (!game.playing() || !game.hasBoard()) {
        m_camSet = false;
        return false;
    }
    const ShuffleSpec& sp = game.game().board().spec();
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    glm::vec3 at, look;
    const BarShuffle::Phase ph = game.phase();
    if (ph == BarShuffle::Phase::Aim || ph == BarShuffle::Phase::Opponent) {
        // Low behind the shooting end, the whole run of the board ahead.
        at = game.toWorld({0.0f, -0.75f}, 0.8f);
        look = game.toWorld({0.0f, sp.length * 0.62f}, 0.0f);
        fovY = 30.0f;
    } else {
        // Over the scoring end: the weights, the lines, the hanger.
        at = game.toWorld({0.0f, sp.length - 1.6f}, 1.25f);
        look = game.toWorld({0.0f, sp.length - 0.35f}, 0.0f);
        fovY = 42.0f;
    }
    (void)up;
    if (!m_camSet) {
        m_camAt = at;
        m_camLook = look;
        m_camSet = true;
    }
    const float k = 1.0f - std::exp(-dt * 3.0f);
    m_camAt += (at - m_camAt) * k;
    m_camLook += (look - m_camLook) * k;
    position = m_camAt;
    lookAt = m_camLook;
    return true;
}

void ShuffleView::drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const BarShuffle& game, float now, bool hidden) const
{
    if (hidden || size.y <= 0)
        return;
    const float s = float(size.y) / 1080.0f, mid = float(size.x) * 0.5f;
    const Rgba gold{1.0f, 0.78f, 0.30f, 1.0f};
    if (!game.line().empty() && now - game.lineTime() < 4.0f && now >= game.lineTime()) {
        const float a = std::clamp((game.lineTime() + 4.0f - now) * 2.0f, 0.0f, 1.0f);
        hud.shadowedText(game.line(), {mid, float(size.y) - 330.0f * s}, 28.0f * s, Rgba::white(a), TextAlign::Center);
    }
    if (!game.prompt().empty()) {
        const float px = 28.0f * s, w = hud.textWidth(game.prompt(), px) + 40.0f * s, y = float(size.y) - 160.0f * s;
        hud.rect({mid - w * 0.5f, y - 33.0f * s}, {w, 46.0f * s}, Rgba::black(0.5f));
        hud.shadowedText(game.prompt(), {mid, y}, px, Rgba::white(), TextAlign::Center);
    }
    if (!game.playing())
        return;
    const ShuffleGame& g = game.game();
    // The scoreboard: score to 15, the weights each has left (red Teo's, blue the house's), the hammer.
    const float y = 120.0f * s, px = 34.0f * s;
    hud.rect({mid - 380.0f * s, y - 38.0f * s}, {760.0f * s, 56.0f * s}, Rgba{0.08f, 0.07f, 0.06f, 0.75f});
    hud.shadowedText("TEO  " + std::to_string(g.score(0)), {mid - 30.0f * s, y}, px, g.turn() == 0 ? gold : Rgba::white(0.75f), TextAlign::Right);
    hud.shadowedText(std::to_string(g.score(1)) + "  " + game.opponent(), {mid + 30.0f * s, y}, px,
                     g.turn() == 1 ? gold : Rgba::white(0.75f), TextAlign::Left);
    for (int p = 0; p < 2; ++p)
        for (int k = 0; k < ShuffleGame::kPerSide; ++k) {
            const bool left = k < g.left(p);
            const Rgba c = p == 0 ? Rgba{0.85f, 0.15f, 0.12f, left ? 1.0f : 0.2f} : Rgba{0.2f, 0.35f, 0.9f, left ? 1.0f : 0.2f};
            const float x = p == 0 ? mid - 60.0f * s - float(k) * 22.0f * s : mid + 45.0f * s + float(k) * 22.0f * s;
            hud.rect({x, y + 30.0f * s}, {15.0f * s, 15.0f * s}, c);
        }
    hud.shadowedText("$" + std::to_string(game.stake()) + (g.hammer(0) ? "    Teo has the hammer" : "    " + game.opponent() + " has the hammer"),
                     {mid, y + 78.0f * s}, 22.0f * s, gold, TextAlign::Center);
    // The swing meter, with a tick where the weight dies in the 3s (the feel a regular has in his arm).
    if (game.phase() == BarShuffle::Phase::Aim) {
        const float w = 420.0f * s, h = 18.0f * s, x0 = mid - w * 0.5f, y0 = float(size.y) - 240.0f * s;
        hud.rect({x0 - 3.0f * s, y0 - 3.0f * s}, {w + 6.0f * s, h + 6.0f * s}, Rgba::black(0.6f));
        hud.rect({x0, y0}, {w * game.power(), h}, game.power() > 0.92f ? Rgba{0.9f, 0.2f, 0.15f, 1.0f} : gold);
        const float tick = x0 + w * game.powerFor3s();
        hud.rect({tick - 1.5f * s, y0 - 6.0f * s}, {3.0f * s, h + 12.0f * s}, Rgba::white(0.85f));
    }
}

} // namespace sandbox::activities
