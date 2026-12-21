#include "activities/CornholeView.h"

#include "activities/BarCornhole.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>

namespace sandbox::activities {

using redline::Material;
using redline::MeshBuilder;
using redline::Rgba;
using redline::TextAlign;

namespace {
constexpr float kPi = 3.14159265f;
} // namespace

CornholeView::CornholeView()
{
    // A regulation board in its own frame: origin at the front edge's middle on the ground, +z up the deck.
    const CornholeSpec sp;
    CornholeBoard ref(sp);
    const float th = ref.slope(), L = sp.boardLength, w = sp.boardWidth * 0.5f, ply = 0.019f;
    const glm::vec2 hole = ref.hole();
    const glm::vec3 n(0.0f, std::cos(th), -std::sin(th));
    auto deck = [&](float x, float s) { return glm::vec3(x, sp.frontHeight + s * std::sin(th), s * std::cos(th)); };
    const glm::vec3 birch{0.78f, 0.64f, 0.46f}, band{0.08f, 0.3f, 0.17f}, frame{0.55f, 0.42f, 0.28f};
    MeshBuilder mb;
    auto colourAt = [&](float s) { return s > 0.12f && s < 0.36f ? band : birch; }; // the garden's green band across the front
    auto rect = [&](float x0, float x1, float s0, float s1) {
        // (split where the band starts and ends, so it has straight edges)
        float cuts[4] = {s0, std::clamp(0.12f, s0, s1), std::clamp(0.36f, s0, s1), s1};
        for (int k = 0; k < 3; ++k)
            if (cuts[k + 1] > cuts[k] + 1e-4f)
                mb.quad(deck(x0, cuts[k]), deck(x0, cuts[k + 1]), deck(x1, cuts[k + 1]), deck(x1, cuts[k]), // (counter-clockwise from above)
                        colourAt((cuts[k] + cuts[k + 1]) * 0.5f), Material::Plain);
    };
    const float sq = 0.1f;
    rect(-w, w, 0.0f, hole.y - sq);
    rect(-w, w, hole.y + sq, L);
    rect(-w, -sq, hole.y - sq, hole.y + sq);
    rect(sq, w, hole.y - sq, hole.y + sq);
    // Round the hole: a ring from the circle out to the square around it, and the hole's cut edge going down.
    const int segs = 40;
    for (int i = 0; i < segs; ++i) {
        const float a0 = 2.0f * kPi * float(i) / float(segs), a1 = 2.0f * kPi * float(i + 1) / float(segs);
        auto onCircle = [&](float a) { return hole + sp.holeRadius * glm::vec2(std::cos(a), std::sin(a)); };
        auto onSquare = [&](float a) {
            const glm::vec2 d(std::cos(a), std::sin(a));
            return hole + d * (sq / std::max(std::abs(d.x), std::abs(d.y)));
        };
        const glm::vec2 c0 = onCircle(a0), c1 = onCircle(a1), q0 = onSquare(a0), q1 = onSquare(a1);
        mb.quad(deck(c0.x, c0.y), deck(c1.x, c1.y), deck(q1.x, q1.y), deck(q0.x, q0.y), birch, Material::Plain);
        // The bored edge (plywood end grain), then the dark inside of the board.
        const glm::vec3 e0 = deck(c0.x, c0.y), e1 = deck(c1.x, c1.y);
        for (int side = 0; side < 2; ++side) { // (both faces: seen from in the hole and from above at a slant)
            const glm::vec3 grain{0.82f, 0.72f, 0.55f}, dark{0.05f, 0.045f, 0.04f};
            const glm::vec3 f0 = glm::vec3(e0.x, 0.01f, e0.z), f1 = glm::vec3(e1.x, 0.01f, e1.z);
            if (side == 0) {
                mb.quad(e1, e1 - n * ply, e0 - n * ply, e0, grain, Material::Plain);
                mb.quad(e1 - n * ply, f1, f0, e0 - n * ply, dark, Material::Plain);
            } else {
                mb.quad(e0, e0 - n * ply, e1 - n * ply, e1, grain, Material::Plain);
                mb.quad(e0 - n * ply, f0, f1, e1 - n * ply, dark, Material::Plain);
            }
        }
    }
    mb.quadXZ(hole.x - 0.09f, deck(0, hole.y).z - 0.09f, hole.x + 0.09f, deck(0, hole.y).z + 0.09f, 0.005f, {0.04f, 0.04f, 0.035f}, Material::Plain);
    // The frame: 2x4 aprons down both sides and across the front, the back legs folded down.
    for (float sx : {-1.0f, 1.0f}) {
        const float x0 = sx * w - (sx > 0 ? 0.038f : 0.0f), x1 = x0 + 0.038f;
        for (int k = 0; k < 12; ++k) { // the side apron follows the slope in steps
            const float s0 = L * float(k) / 12.0f, s1 = L * float(k + 1) / 12.0f;
            const glm::vec3 a = deck(0, s0), b = deck(0, s1);
            mb.box({x0, a.y - ply - 0.089f, a.z}, {x1, b.y - ply, b.z}, frame, Material::Plain);
        }
        const glm::vec3 back = deck(sx * (w - 0.06f), L - 0.05f);
        mb.box({back.x - 0.03f, 0.0f, back.z - 0.06f}, {back.x + 0.03f, back.y - ply, back.z}, frame, Material::Plain);
    }
    mb.box({-w, 0.0f, 0.0f}, {w, sp.frontHeight - ply, 0.038f}, frame, Material::Plain);
    m_board = std::make_unique<redline::Mesh>(mb.data());
    // Bags: a 6" square pillow of duck cloth, red for Teo, blue for the house.
    for (int k = 0; k < 2; ++k) {
        MeshBuilder bb;
        const glm::vec3 c = k == 0 ? glm::vec3(0.62f, 0.06f, 0.05f) : glm::vec3(0.06f, 0.16f, 0.5f);
        bb.ellipsoid(glm::vec3(0.0f), glm::vec3(0.076f, 0.016f, 0.076f), c, Material::Plain, 16, 8);
        for (redline::Vertex& v : bb.data().vertices) {
            // Square it off: push the edge out toward the corners (filled bags keep their seams square).
            const glm::vec2 d(v.position.x, v.position.z);
            const float len = glm::length(d);
            if (len > 1e-5f) {
                const glm::vec2 u = d / len;
                v.position.x *= std::pow(1.0f / std::max(std::abs(u.x), std::abs(u.y)), 0.7f);
                v.position.z *= std::pow(1.0f / std::max(std::abs(u.x), std::abs(u.y)), 0.7f);
            }
        }
        m_bag[k] = std::make_unique<redline::Mesh>(bb.data());
    }
    MeshBuilder mk;
    for (int i = 0; i < 16; ++i) {
        const float a0 = 2.0f * kPi * float(i) / 16.0f, a1 = 2.0f * kPi * float(i + 1) / 16.0f;
        auto p = [&](float a, float r) { return glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r); };
        mk.quad(p(a0, 0.03f), p(a1, 0.03f), p(a1, 0.04f), p(a0, 0.04f), {1.0f, 0.95f, 0.6f}, Material::Emissive);
    }
    m_mark = std::make_unique<redline::Mesh>(mk.data());
}

CornholeView::~CornholeView() = default;

void CornholeView::draw(const BarCornhole& game, float now, std::vector<redline::MeshInstance>& out) const
{
    if (!game.hasLane())
        return;
    const CornholeBoard& b = game.game().board();
    const CornholeSpec& sp = b.spec();
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    // Both boards, front edges 27 ft apart, decks rising away from each other.
    redline::MeshInstance far, nearB;
    far.mesh = nearB.mesh = m_board.get();
    far.rotation = glm::mat3(game.across(), up, game.axis());
    far.position = game.toWorld({0.0f, 0.0f, sp.distance});
    nearB.rotation = glm::mat3(-game.across(), up, -game.axis());
    nearB.position = game.toWorld({0.0f, 0.0f, 0.0f});
    out.push_back(far);
    out.push_back(nearB);
    const float th = b.slope();
    const glm::mat3 onDeck = glm::mat3(game.across(), up, game.axis()) * glm::mat3_cast(glm::angleAxis(-th, glm::vec3(1.0f, 0.0f, 0.0f)));
    for (size_t i = 0; i < b.bags().size(); ++i) {
        const Bag& bag = b.bags()[i];
        redline::MeshInstance m;
        m.mesh = m_bag[size_t(bag.player)].get();
        const float twist = float(i) * 0.7f;
        switch (bag.state) {
        case Bag::State::Flying: {
            // A flat spin in the air, the way a good toss leaves the hand.
            m.rotation = glm::mat3(game.across(), up, game.axis()) * glm::mat3_cast(glm::angleAxis(now * 9.0f + twist, glm::vec3(0, 1, 0)));
            m.position = game.toWorld(bag.pos);
            break;
        }
        case Bag::State::Sliding:
        case Bag::State::Resting:
            m.rotation = onDeck * glm::mat3_cast(glm::angleAxis(twist, glm::vec3(0, 1, 0)));
            m.position = game.toWorld(b.deckToWorld(bag.deck) + glm::vec3(0.0f, 0.016f, 0.0f));
            break;
        case Bag::State::InHole: continue; // in the box under the deck
        case Bag::State::Dead: {
            // Lying in the grass where it came down (or slid off).
            glm::vec3 p = bag.pos;
            if (bag.deck != glm::vec2(0.0f))
                p = b.deckToWorld(bag.deck) + glm::vec3(0.0f, 0.0f, 0.1f);
            p.y = 0.016f;
            m.rotation = glm::mat3(game.across(), up, game.axis()) * glm::mat3_cast(glm::angleAxis(twist, glm::vec3(0, 1, 0)));
            m.position = game.toWorld(p);
            break;
        }
        }
        out.push_back(m);
    }
    if (game.phase() == BarCornhole::Phase::Aim) {
        const CornholeThrow& a = game.aim();
        redline::MeshInstance mark;
        mark.mesh = m_mark.get();
        mark.rotation = onDeck;
        const glm::vec3 at = a.s >= 0.0f && a.s <= sp.boardLength ? b.deckToWorld({a.x, a.s}) : glm::vec3(a.x, 0.0f, sp.distance + a.s);
        mark.position = game.toWorld(at + glm::vec3(0.0f, 0.004f, 0.0f));
        out.push_back(mark);
    }
}

bool CornholeView::camera(const BarCornhole& game, float dt, glm::vec3& position, glm::vec3& lookAt, float& fovY)
{
    if (!game.playing() || !game.hasLane()) {
        m_camSet = false;
        return false;
    }
    const CornholeBoard& b = game.game().board();
    const CornholeSpec& sp = b.spec();
    glm::vec3 at, look;
    if (game.phase() == BarCornhole::Phase::Tally || game.phase() == BarCornhole::Phase::Result) {
        at = game.toWorld({0.9f, 1.6f, sp.distance - 1.3f});
        look = game.toWorld(b.deckToWorld({0.0f, sp.boardLength * 0.55f}));
        fovY = 40.0f;
    } else {
        // From behind the near board, past Teo in the pitcher's box, the far board under the string lights.
        at = game.toWorld({-0.55f, 1.95f, -2.3f}); // (Teo throws from the other side of the board)
        look = game.toWorld(b.deckToWorld(b.hole()) - glm::vec3(0.0f, 0.0f, 0.4f));
        fovY = 24.0f;
    }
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

void CornholeView::drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const BarCornhole& game, float now, bool hidden) const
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
        const float px = 26.0f * s, w = hud.textWidth(game.prompt(), px) + 40.0f * s, y = float(size.y) - 160.0f * s;
        hud.rect({mid - w * 0.5f, y - 33.0f * s}, {w, 46.0f * s}, Rgba::black(0.5f));
        hud.shadowedText(game.prompt(), {mid, y}, px, Rgba::white(), TextAlign::Center);
    }
    if (!game.playing())
        return;
    const CornholeGame& g = game.game();
    const float y = 120.0f * s, px = 34.0f * s;
    hud.rect({mid - 380.0f * s, y - 38.0f * s}, {760.0f * s, 56.0f * s}, Rgba{0.06f, 0.1f, 0.07f, 0.75f});
    hud.shadowedText("TEO  " + std::to_string(g.score(0)), {mid - 30.0f * s, y}, px, g.turn() == 0 ? gold : Rgba::white(0.75f), TextAlign::Right);
    hud.shadowedText(std::to_string(g.score(1)) + "  " + game.opponent(), {mid + 30.0f * s, y}, px, g.turn() == 1 ? gold : Rgba::white(0.75f),
                     TextAlign::Left);
    for (int p = 0; p < 2; ++p)
        for (int k = 0; k < CornholeGame::kPerSide; ++k) {
            const bool left = k < g.left(p);
            const Rgba c = p == 0 ? Rgba{0.8f, 0.12f, 0.1f, left ? 1.0f : 0.2f} : Rgba{0.15f, 0.3f, 0.85f, left ? 1.0f : 0.2f};
            const float x = p == 0 ? mid - 60.0f * s - float(k) * 22.0f * s : mid + 45.0f * s + float(k) * 22.0f * s;
            hud.rect({x, y + 30.0f * s}, {15.0f * s, 15.0f * s}, c);
        }
    hud.shadowedText("$" + std::to_string(game.stake()) + "    inning " + std::to_string(g.inning() + 1), {mid, y + 78.0f * s}, 22.0f * s, gold,
                     TextAlign::Center);
    if (game.phase() == BarCornhole::Phase::Aim) {
        // The swing: let go at the top (the white mark) and the bag lands where it's aimed.
        const float w = 420.0f * s, h = 18.0f * s, x0 = mid - w * 0.5f, y0 = float(size.y) - 240.0f * s;
        hud.rect({x0 - 3.0f * s, y0 - 3.0f * s}, {w + 6.0f * s, h + 6.0f * s}, Rgba::black(0.6f));
        hud.rect({x0, y0}, {w * game.power(), h}, game.power() > 0.93f ? Rgba{0.3f, 0.85f, 0.35f, 1.0f} : gold);
        hud.rect({x0 + w - 3.0f * s, y0 - 6.0f * s}, {3.0f * s, h + 12.0f * s}, Rgba::white(0.85f));
    }
}

} // namespace sandbox::activities
