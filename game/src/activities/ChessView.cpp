#include "activities/ChessView.h"

#include "activities/ParkChess.h"

#include <redline/Font.h>
#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <string>

namespace sandbox::activities {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;
using redline::Rgba;
using redline::TextAlign;

const float kChessLight[3] = {0.80f, 0.76f, 0.66f};
const float kChessDark[3] = {0.16f, 0.22f, 0.19f};

namespace {
constexpr float kPi = 3.14159265f;

// A turned profile: (radius, height) pairs from the base up, lathed round the y axis.
void lathe(MeshBuilder& mb, std::initializer_list<glm::vec2> profile, const glm::vec3& c, int segments = 20)
{
    std::vector<LoftRing> rings;
    for (const glm::vec2& p : profile)
        rings.push_back({{0.0f, p.y, 0.0f}, p.x, p.x, c});
    mb.loft(rings, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, segments, Material::Interior, true, true);
}

// Staunton pieces scaled for 5 cm squares (king 8.4 cm). Local +z is the way the piece faces.
redline::MeshData pieceMesh(int type, const glm::vec3& c)
{
    MeshBuilder mb;
    const glm::vec3 felt{0.05f, 0.16f, 0.08f};
    mb.cylinder({0.0f, 0.0f, 0.0f}, type == 1 ? 0.0145f : 0.017f, 0.0012f, felt, Material::Interior, 20); // baize under the base
    switch (type) {
    case 1: // pawn
        lathe(mb, {{0.0155f, 0.0012f}, {0.0155f, 0.004f}, {0.0125f, 0.0065f}, {0.0085f, 0.011f}, {0.0058f, 0.021f}, {0.0092f, 0.0235f},
                   {0.0092f, 0.0255f}, {0.0052f, 0.027f}},
              c);
        mb.ellipsoid({0.0f, 0.0335f, 0.0f}, {0.0085f, 0.0085f, 0.0085f}, c, Material::Interior, 16, 10);
        break;
    case 2: { // knight: a turned base, the neck leaning forward, the head with its muzzle, ears and mane
        lathe(mb, {{0.017f, 0.0012f}, {0.017f, 0.0045f}, {0.0135f, 0.0075f}, {0.0115f, 0.012f}, {0.0125f, 0.0145f}, {0.0095f, 0.016f}}, c);
        std::vector<LoftRing> neck;
        for (int k = 0; k <= 6; ++k) {
            const float t = float(k) / 6.0f;
            neck.push_back({{0.0f, 0.016f + t * 0.03f, -0.002f + t * 0.004f - t * t * 0.006f}, 0.0072f - t * 0.0012f, 0.0105f - t * 0.002f, c});
        }
        mb.loft(neck, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, 16, Material::Interior, false, false);
        const size_t head = mb.vertexCount();
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.0062f, 0.0075f, 0.0145f}, c, Material::Interior, 16, 10); // the head, nose forward
        const float tilt = 0.55f;                                                                      // nose dipped down
        const glm::mat3 rx(glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, std::cos(tilt), -std::sin(tilt)),
                           glm::vec3(0.0f, std::sin(tilt), std::cos(tilt)));
        mb.transformFrom(head, rx, {0.0f, 0.047f, 0.0045f});
        for (float side : {-1.0f, 1.0f}) // ears
            mb.ellipsoid({side * 0.0032f, 0.0565f, -0.0035f}, {0.0018f, 0.0042f, 0.0022f}, c, Material::Interior, 8, 6);
        mb.box({-0.0018f, 0.02f, -0.0125f}, {0.0018f, 0.052f, -0.0075f}, c * 0.85f, Material::Interior); // the mane down the back
        break;
    }
    case 3: // bishop: the mitre with its cut, a bead on top
        lathe(mb, {{0.0165f, 0.0012f}, {0.0165f, 0.0045f}, {0.0125f, 0.0075f}, {0.0078f, 0.014f}, {0.0058f, 0.032f}, {0.0098f, 0.0345f},
                   {0.0098f, 0.0365f}, {0.0058f, 0.038f}},
              c);
        mb.ellipsoid({0.0f, 0.0475f, 0.0f}, {0.0082f, 0.0115f, 0.0082f}, c, Material::Interior, 16, 12);
        mb.box({-0.0086f, 0.046f, 0.0005f}, {0.0086f, 0.0495f, 0.0022f}, c * 0.35f, Material::Interior); // the slit
        mb.ellipsoid({0.0f, 0.0605f, 0.0f}, {0.0032f, 0.0032f, 0.0032f}, c, Material::Interior, 10, 8);
        break;
    case 4: // rook: a tower with four merlons
        lathe(mb, {{0.0175f, 0.0012f}, {0.0175f, 0.0048f}, {0.0138f, 0.008f}, {0.0108f, 0.0135f}, {0.0098f, 0.0315f}, {0.0128f, 0.034f},
                   {0.0128f, 0.0405f}, {0.0098f, 0.0405f}},
              c);
        for (int k = 0; k < 4; ++k) {
            const float a = float(k) * kPi * 0.5f + kPi * 0.25f;
            const glm::vec3 m(std::sin(a) * 0.0098f, 0.0, std::cos(a) * 0.0098f);
            mb.box(m + glm::vec3(-0.0032f, 0.0405f, -0.0032f), m + glm::vec3(0.0032f, 0.0465f, 0.0032f), c, Material::Interior);
        }
        break;
    case 5: // queen: a tall stem, the coronet of beads, the ball on top
        lathe(mb, {{0.0185f, 0.0012f}, {0.0185f, 0.005f}, {0.014f, 0.0085f}, {0.0085f, 0.016f}, {0.0058f, 0.04f}, {0.0108f, 0.043f},
                   {0.0108f, 0.0455f}, {0.0068f, 0.0475f}, {0.0062f, 0.052f}, {0.0108f, 0.0605f}, {0.0098f, 0.0615f}, {0.0045f, 0.0625f}},
              c);
        for (int k = 0; k < 9; ++k) {
            const float a = float(k) * 2.0f * kPi / 9.0f;
            mb.ellipsoid({std::sin(a) * 0.0098f, 0.0625f, std::cos(a) * 0.0098f}, glm::vec3(0.0019f), c, Material::Interior, 6, 4);
        }
        mb.ellipsoid({0.0f, 0.0665f, 0.0f}, glm::vec3(0.0042f), c, Material::Interior, 10, 8);
        break;
    case 6: // king: the tallest, a cap and a cross
        lathe(mb, {{0.019f, 0.0012f}, {0.019f, 0.0052f}, {0.0145f, 0.009f}, {0.009f, 0.017f}, {0.0062f, 0.044f}, {0.0112f, 0.047f},
                   {0.0112f, 0.0495f}, {0.007f, 0.0515f}, {0.0066f, 0.056f}, {0.0108f, 0.0645f}, {0.0098f, 0.067f}, {0.004f, 0.0705f}},
              c);
        mb.box({-0.0016f, 0.0705f, -0.0016f}, {0.0016f, 0.084f, 0.0016f}, c, Material::Interior);
        mb.box({-0.0055f, 0.0755f, -0.0016f}, {0.0055f, 0.0787f, 0.0016f}, c, Material::Interior);
        break;
    default: break;
    }
    return mb.data();
}
} // namespace

ChessView::ChessView()
{
    const glm::vec3 boxwood{0.86f, 0.70f, 0.47f}, ebony{0.075f, 0.06f, 0.05f};
    for (int col = 0; col < 2; ++col)
        for (int t = 1; t <= 6; ++t)
            m_pieces[size_t(col * 7 + t)] = std::make_unique<redline::Mesh>(pieceMesh(t, col == 0 ? boxwood : ebony));
    MeshBuilder d;
    d.cylinder({0.0f, 0.0f, 0.0f}, 0.008f, 0.0015f, {0.25f, 0.85f, 0.4f}, Material::Emissive, 14);
    m_dot = std::make_unique<redline::Mesh>(d.data());
    MeshBuilder f; // the cursor: a thin gold frame round a square
    const float h = ParkChess::kSquare * 0.5f, w = 0.003f;
    const glm::vec3 gold{1.0f, 0.75f, 0.25f};
    f.box({-h, 0.0f, -h}, {h, 0.0015f, -h + w}, gold, Material::Emissive);
    f.box({-h, 0.0f, h - w}, {h, 0.0015f, h}, gold, Material::Emissive);
    f.box({-h, 0.0f, -h}, {-h + w, 0.0015f, h}, gold, Material::Emissive);
    f.box({h - w, 0.0f, -h}, {h, 0.0015f, h}, gold, Material::Emissive);
    m_frame = std::make_unique<redline::Mesh>(f.data());
    // Last-move marks: the square's own colour, warmed toward yellow.
    for (int k = 0; k < 2; ++k) {
        const float* base = k == 0 ? kChessLight : kChessDark;
        const glm::vec3 c = glm::mix(glm::vec3(base[0], base[1], base[2]), glm::vec3(0.85f, 0.75f, 0.2f), 0.45f);
        MeshBuilder m;
        m.quadXZ(-h, -h, h, h, 0.0006f, c, Material::Interior);
        (k == 0 ? m_lightMark : m_darkMark) = std::make_unique<redline::Mesh>(m.data());
    }
    // The chess clock: a walnut case leaning back a little, two faces, two buttons (local +z toward Teo, x along the case).
    MeshBuilder c;
    c.box({-0.075f, 0.0f, -0.03f}, {0.075f, 0.075f, 0.03f}, {0.28f, 0.16f, 0.08f}, Material::Interior);
    for (float side : {-1.0f, 1.0f}) {
        const float cx = side * 0.036f, r = 0.026f, z = 0.0303f;
        for (int k = 0; k < 16; ++k) { // the dial, facing Teo
            const float a0 = float(k) * 2.0f * kPi / 16.0f, a1 = float(k + 1) * 2.0f * kPi / 16.0f;
            c.triangle({cx, 0.0375f, z}, {cx + std::cos(a0) * r, 0.0375f + std::sin(a0) * r, z}, {cx + std::cos(a1) * r, 0.0375f + std::sin(a1) * r, z},
                       {0.93f, 0.91f, 0.85f}, Material::Interior);
        }
        c.box({cx - 0.0007f, 0.0375f, z}, {cx + 0.0007f, 0.0375f + r * 0.8f, z + 0.001f}, {0.05f, 0.05f, 0.05f}, Material::Interior); // minute hand
        c.box({cx + r * 0.45f, 0.0375f + r * 0.55f, z}, {cx + r * 0.6f, 0.0375f + r * 0.8f, z + 0.001f}, {0.8f, 0.1f, 0.08f}, Material::Interior); // the flag
        c.cylinder({side * 0.036f, 0.075f, 0.0f}, 0.008f, 0.009f, {0.75f, 0.74f, 0.72f}, Material::Metal, 12);        // buttons
    }
    m_clock = std::make_unique<redline::Mesh>(c.data());
}

ChessView::~ChessView() = default;

void ChessView::draw(const ParkChess& game, std::vector<redline::MeshInstance>& out) const
{
    if (!game.hasTable() || !game.atTable())
        return;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 wf = game.teoWhite() ? game.teoForward() : -game.teoForward();
    auto frame = [&](const glm::vec3& fwd) { return glm::mat3(glm::cross(up, fwd), up, fwd); };
    const ChessPosition& p = game.game().position();
    for (int sq = 0; sq < 64; ++sq) {
        const int v = p.at(sq);
        if (!v)
            continue;
        redline::MeshInstance m;
        m.mesh = m_pieces[size_t((v > 0 ? 0 : 7) + std::abs(v))].get();
        m.rotation = frame(v > 0 ? wf : -wf); // knights look at the other side
        m.position = game.squareAt(sq);
        if (sq == game.held())
            m.position = game.squareAt(game.cursor()) + up * 0.035f; // in Teo's hand, over where it would go
        out.push_back(m);
    }
    if (game.playing() || game.phase() == ParkChess::Phase::Result) {
        if (const ChessMove* last = game.lastMove())
            for (int sq : {int(last->from), int(last->to)}) {
                const bool light = ((sq & 7) + (sq >> 3)) % 2 == 1;
                redline::MeshInstance m;
                m.mesh = (light ? m_lightMark : m_darkMark).get();
                m.rotation = frame(wf);
                m.position = game.squareAt(sq);
                out.push_back(m);
            }
    }
    if (game.teoToMove()) {
        redline::MeshInstance c;
        c.mesh = m_frame.get();
        c.rotation = frame(wf);
        c.position = game.squareAt(game.cursor());
        out.push_back(c);
        if (game.held() >= 0)
            for (const ChessMove& mv : p.legalMoves())
                if (mv.from == game.held() && (mv.promo == 0 || mv.promo == Queen)) {
                    redline::MeshInstance d;
                    d.mesh = m_dot.get();
                    d.position = game.squareAt(mv.to) + up * (p.at(mv.to) ? 0.0f : 0.0004f);
                    out.push_back(d);
                }
    }
    // The clock on the table to Teo's right, faces toward him.
    redline::MeshInstance clock;
    clock.mesh = m_clock.get();
    const glm::vec3 right = glm::cross(game.teoForward(), up);
    clock.rotation = glm::mat3(glm::cross(up, -right), up, -right);
    clock.position = game.boardCentre() + right * 0.3f;
    out.push_back(clock);
}

bool ChessView::camera(const ParkChess& game, glm::vec3& position, glm::vec3& lookAt, float& fovY) const
{
    if (!game.hasTable() || (!game.playing() && game.phase() != ParkChess::Phase::Result && game.phase() != ParkChess::Phase::Offer))
        return false;
    const glm::vec3 f = game.teoForward();
    position = game.boardCentre() - f * 0.40f + glm::vec3(0.0f, 0.5f, 0.0f);
    lookAt = game.boardCentre() + f * 0.05f;
    fovY = 42.0f;
    return true;
}

void ChessView::drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const ParkChess& game, float now, bool hidden) const
{
    if (hidden || size.y <= 0)
        return;
    const float s = float(size.y) / 1080.0f, mid = float(size.x) * 0.5f;
    const Rgba gold{1.0f, 0.78f, 0.30f, 1.0f};
    if (!game.line().empty() && now - game.lineTime() < 5.0f && now >= game.lineTime()) {
        const float a = std::clamp((game.lineTime() + 5.0f - now) * 2.0f, 0.0f, 1.0f);
        hud.shadowedText(game.line(), {mid, float(size.y) - 250.0f * s}, 28.0f * s, Rgba::white(a), TextAlign::Center);
    }
    if (!game.prompt().empty()) {
        const float px = 26.0f * s, w = hud.textWidth(game.prompt(), px) + 40.0f * s, y = float(size.y) - 160.0f * s;
        hud.rect({mid - w * 0.5f, y - 31.0f * s}, {w, 44.0f * s}, Rgba::black(0.5f));
        hud.shadowedText(game.prompt(), {mid, y}, px, Rgba::white(), TextAlign::Center);
    }
    if (!game.playing() && game.phase() != ParkChess::Phase::Result)
        return;
    // The clocks: Teo's on the left, the hustler's on the right, the running one lit.
    auto mmss = [](float t) {
        const int sec = int(std::ceil(std::max(0.0f, t)));
        return std::to_string(sec / 60) + ":" + (sec % 60 < 10 ? "0" : "") + std::to_string(sec % 60);
    };
    const bool teoRuns = game.playing() && game.teoToMove(), theyRun = game.playing() && !game.teoToMove();
    const float y = 110.0f * s;
    hud.rect({mid - 400.0f * s, y - 46.0f * s}, {800.0f * s, 70.0f * s}, Rgba{0.07f, 0.07f, 0.06f, 0.78f});
    auto clockColour = [&](bool runs, float t) { return t < 20.0f && runs ? Rgba{1.0f, 0.3f, 0.25f, 1.0f} : runs ? gold : Rgba::white(0.6f); };
    hud.shadowedText("TEO", {mid - 380.0f * s, y}, 26.0f * s, Rgba::white(0.85f), TextAlign::Left);
    hud.shadowedText(mmss(game.clock(true)), {mid - 30.0f * s, y + 4.0f * s}, 44.0f * s, clockColour(teoRuns, game.clock(true)), TextAlign::Right);
    hud.shadowedText(mmss(game.clock(false)), {mid + 30.0f * s, y + 4.0f * s}, 44.0f * s, clockColour(theyRun, game.clock(false)),
                     TextAlign::Left);
    std::string them = game.opponent().name;
    std::transform(them.begin(), them.end(), them.begin(), [](unsigned char ch) { return char(std::toupper(ch)); });
    hud.shadowedText(them, {mid + 380.0f * s, y}, 26.0f * s, Rgba::white(0.85f), TextAlign::Right);
    hud.shadowedText(std::string(game.teoWhite() ? "Teo has white" : "Teo has black") + "    $" + std::to_string(game.stakeNow()) + " on it",
                     {mid, y + 46.0f * s}, 22.0f * s, gold, TextAlign::Center);
    // The moves so far, two columns, the last eight full moves.
    const auto& moves = game.game().moves();
    const float lx = float(size.x) - 300.0f * s, ly = 220.0f * s;
    const int firstFull = std::max(0, int(moves.size() + 1) / 2 - 8);
    hud.rect({lx - 20.0f * s, ly - 40.0f * s}, {280.0f * s, 8.0f * 34.0f * s + 30.0f * s}, Rgba::black(0.45f));
    for (int full = firstFull, row = 0; full * 2 < int(moves.size()); ++full, ++row) {
        const float yy = ly + float(row) * 34.0f * s;
        hud.shadowedText(std::to_string(full + 1) + ".", {lx, yy}, 22.0f * s, Rgba::white(0.55f), TextAlign::Left);
        hud.shadowedText(moves[size_t(full * 2)], {lx + 50.0f * s, yy}, 22.0f * s, Rgba::white(), TextAlign::Left);
        if (size_t(full * 2 + 1) < moves.size())
            hud.shadowedText(moves[size_t(full * 2 + 1)], {lx + 150.0f * s, yy}, 22.0f * s, Rgba::white(), TextAlign::Left);
    }
    if (game.phase() == ParkChess::Phase::Result && !game.outcome().empty()) {
        const float px = 40.0f * s, w = hud.textWidth(game.outcome(), px) + 60.0f * s, yy = float(size.y) * 0.42f;
        hud.rect({mid - w * 0.5f, yy - 50.0f * s}, {w, 70.0f * s}, Rgba{0.07f, 0.07f, 0.06f, 0.8f});
        hud.shadowedText(game.outcome(), {mid, yy}, px, gold, TextAlign::Center);
    }
}

} // namespace sandbox::activities
