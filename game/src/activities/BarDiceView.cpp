#include "activities/BarDiceView.h"

#include "activities/BarDice.h"
#include "dice/DicePhysics.h"
#include "dice/DiceView.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/quaternion.hpp>
#include <string>

namespace sandbox::activities {

using redline::Material;
using redline::MeshBuilder;
using redline::Rgba;
using redline::TextAlign;

BarDiceView::BarDiceView()
{
    m_die = std::make_unique<redline::Mesh>(dice::barDieMesh());
    // The cup: worn brown leather, a stitched darker band at the lip, mouth down (drawn upside down when slammed).
    MeshBuilder mb;
    mb.cylinder({0.0f, 0.0f, 0.0f}, 0.045f, 0.012f, {0.16f, 0.08f, 0.04f}, Material::Interior, 24);
    mb.cylinder({0.0f, 0.012f, 0.0f}, 0.043f, 0.085f, {0.3f, 0.15f, 0.07f}, Material::Interior, 24);
    mb.cylinder({0.0f, 0.097f, 0.0f}, 0.041f, 0.004f, {0.22f, 0.11f, 0.05f}, Material::Interior, 24);
    m_cup = std::make_unique<redline::Mesh>(mb.data());
}

BarDiceView::~BarDiceView() = default;

void BarDiceView::draw(const BarDice& game, std::vector<redline::MeshInstance>& out) const
{
    if (!game.hasCounter() || !game.atCounter())
        return;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    for (int k = 0; k < 5; ++k) {
        // Turn the die so its face points up, a little twist each so they don't look laid out by hand.
        const int face = game.dice()[size_t(k)];
        const glm::vec3 n = dice::faceNormal(face);
        glm::quat q = glm::rotation(n, up);
        q = glm::angleAxis(0.35f * std::sin(float(k) * 2.3f + float(face)), up) * q;
        redline::MeshInstance m;
        m.mesh = m_die.get();
        m.rotation = glm::mat3_cast(q);
        glm::vec3 p = game.diePosition(k) + up * (dice::kDieSize * 0.5f);
        if (game.held() & (1u << k))
            p += game.counterOut() * 0.05f; // set aside, nearer Teo
        m.position = p;
        if (!game.cupDown() || (game.held() & (1u << k)))
            out.push_back(m);
    }
    redline::MeshInstance cup;
    cup.mesh = m_cup.get();
    if (game.cupDown()) {
        // Mouth down over the dice, the shooter's hand just lifting it off at the end.
        const float lift = std::max(0.0f, 0.25f - game.cupTime()) * 0.6f;
        cup.rotation = glm::mat3_cast(glm::angleAxis(3.14159265f, game.counterAcross()));
        cup.position = game.diePosition(2) + up * (0.1f + lift);
    } else {
        cup.rotation = glm::mat3(1.0f);
        cup.position = game.diePosition(4) + game.counterAcross() * 0.12f;
    }
    out.push_back(cup);
}

bool BarDiceView::camera(const BarDice& game, glm::vec3& position, glm::vec3& lookAt, float& fovY) const
{
    if (!game.playing() || !game.hasCounter() || game.phase() == BarDice::Phase::ShakeOfDay)
        return false;
    position = game.diePosition(2) + game.counterOut() * 0.42f + glm::vec3(0.0f, 0.38f, 0.0f);
    lookAt = game.diePosition(2) + game.counterOut() * 0.02f;
    fovY = 38.0f;
    return true;
}

void BarDiceView::drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const BarDice& game, float now, bool hidden) const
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
    const bool shake = game.phase() == BarDice::Phase::ShakeOfDay;
    if (!game.playing() && !shake)
        return;
    const float y = 120.0f * s, px = 34.0f * s;
    hud.rect({mid - 380.0f * s, y - 38.0f * s}, {760.0f * s, 56.0f * s}, Rgba{0.08f, 0.07f, 0.06f, 0.75f});
    if (shake) {
        hud.shadowedText("SHAKE OF THE DAY   $" + std::to_string(game.pot()), {mid, y}, px, gold, TextAlign::Center);
    } else {
        hud.shadowedText("TEO  " + std::to_string(game.hands(0)), {mid - 30.0f * s, y}, px, game.shooter() == 0 ? gold : Rgba::white(0.75f),
                         TextAlign::Right);
        hud.shadowedText(std::to_string(game.hands(1)) + "  BARTENDER", {mid + 30.0f * s, y}, px,
                         game.shooter() == 1 ? gold : Rgba::white(0.75f), TextAlign::Left);
        std::string sub = "$" + std::to_string(game.stake()) + "    shake " + std::to_string(game.shakes()) + " of " + std::to_string(game.limit());
        if (game.target().count > 0)
            sub += "    to beat: " + game.target().name();
        hud.shadowedText(sub, {mid, y + 44.0f * s}, 22.0f * s, gold, TextAlign::Center);
    }
    // The dice as they lie, set-aside ones lifted and outlined, with the key to set each aside under it.
    if (game.cupDown() && !shake)
        return;
    const float d = 64.0f * s, gap = 18.0f * s, x0 = mid - (5.0f * d + 4.0f * gap) * 0.5f, y0 = float(size.y) - 300.0f * s - d;
    static const float pips[7][6][2] = {{},
                                        {{0.5f, 0.5f}},
                                        {{0.25f, 0.25f}, {0.75f, 0.75f}},
                                        {{0.25f, 0.25f}, {0.5f, 0.5f}, {0.75f, 0.75f}},
                                        {{0.25f, 0.25f}, {0.75f, 0.25f}, {0.25f, 0.75f}, {0.75f, 0.75f}},
                                        {{0.25f, 0.25f}, {0.75f, 0.25f}, {0.5f, 0.5f}, {0.25f, 0.75f}, {0.75f, 0.75f}},
                                        {{0.25f, 0.22f}, {0.75f, 0.22f}, {0.25f, 0.5f}, {0.75f, 0.5f}, {0.25f, 0.78f}, {0.75f, 0.78f}}};
    for (int k = 0; k < 5; ++k) {
        const int v = game.dice()[size_t(k)];
        const bool held = game.held() & (1u << k);
        const float x = x0 + float(k) * (d + gap), yy = y0 - (held ? 14.0f * s : 0.0f);
        if (held)
            hud.rect({x - 4.0f * s, yy - 4.0f * s}, {d + 8.0f * s, d + 8.0f * s}, gold);
        hud.rect({x, yy}, {d, d}, Rgba{0.62f, 0.05f, 0.06f, 0.95f});
        for (int p = 0; p < v; ++p)
            hud.rect({x + pips[v][p][0] * d - 5.0f * s, yy + pips[v][p][1] * d - 5.0f * s}, {10.0f * s, 10.0f * s}, Rgba{0.95f, 0.93f, 0.88f, 1.0f});
        if (!shake && game.phase() == BarDice::Phase::Teo)
            hud.shadowedText(std::to_string(k + 1), {x + d * 0.5f, y0 + d + 30.0f * s}, 22.0f * s,
                             (game.locked() & (1u << k)) ? Rgba::white(0.3f) : Rgba::white(0.85f), TextAlign::Center);
    }
    hud.shadowedText(rankHand(game.dice()).name(), {mid, y0 - 30.0f * s}, 26.0f * s, Rgba::white(), TextAlign::Center);
}

} // namespace sandbox::activities
