#include "activities/GolfView.h"

#include "activities/GolfRound.h"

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

GolfView::GolfView()
{
    MeshBuilder b; // a dimpled-white ball (the dimples are below what a screen shows at this size)
    b.ellipsoid({0.0f, 0.0f, 0.0f}, glm::vec3(0.021335f), {0.95f, 0.95f, 0.93f}, Material::Interior, 16, 12);
    m_ball = std::make_unique<redline::Mesh>(b.data());
    // The putter, local: shaft up +y from the head, the face toward +z. A rental: chrome shaft, black rubber grip, a scuffed blade.
    MeshBuilder p;
    p.box({-0.05f, 0.0f, -0.012f}, {0.05f, 0.022f, 0.012f}, {0.35f, 0.35f, 0.37f}, Material::Metal);
    p.box({-0.003f, 0.02f, -0.003f}, {0.003f, 0.82f, 0.003f}, {0.8f, 0.8f, 0.82f}, Material::Metal);
    p.box({-0.012f, 0.6f, -0.012f}, {0.012f, 0.86f, 0.012f}, {0.05f, 0.05f, 0.05f}, Material::Interior);
    m_putter = std::make_unique<redline::Mesh>(p.data());
    MeshBuilder d;
    d.cylinder({0.0f, 0.0f, 0.0f}, 0.008f, 0.002f, {1.0f, 0.95f, 0.75f}, Material::Emissive, 10);
    m_dot = std::make_unique<redline::Mesh>(d.data());
    // The bridge leaf: local x across the moat's width, z along the deck, hinged at z = 0; painted steel, a timber running surface.
    MeshBuilder l;
    l.box({-0.35f, -0.04f, 0.0f}, {0.35f, 0.0f, 0.8f}, {0.12f, 0.24f, 0.32f}, Material::Plain);
    l.box({-0.33f, 0.0f, 0.0f}, {0.33f, 0.006f, 0.8f}, {0.06f, 0.36f, 0.12f}, Material::Interior); // carpet over it
    for (float x : {-0.35f, 0.33f})
        l.box({x, 0.0f, 0.0f}, {x + 0.02f, 0.06f, 0.8f}, {0.7f, 0.15f, 0.1f}, Material::Plain); // the leaf's side rails
    m_leaf = std::make_unique<redline::Mesh>(l.data());
}

GolfView::~GolfView() = default;

void GolfView::draw(const GolfRound& round, std::vector<redline::MeshInstance>& out) const
{
    if (!round.hasCourse())
        return;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    // The lift bridge on hole 4: down for the first half of each period, then up (with a few seconds' travel).
    const GolfHole& h4 = golfCourse()[3];
    for (const GolfBridge& b : h4.bridges) {
        const float t = std::fmod(round.bridgeTime(), b.period), half = b.period * 0.5f, travel = 0.8f;
        float raise = 0.0f; // 0 down .. 1 up (vertical)
        if (t >= half)
            raise = std::min(1.0f, (t - half) / travel);
        if (t >= b.period - travel)
            raise = std::max(0.0f, (b.period - t) / travel);
        const float a = raise * 1.45f;
        const glm::vec3 x = round.courseX(), z = round.courseY();
        const glm::vec3 zz = z * std::cos(a) + up * std::sin(a), yy = glm::cross(zz, x);
        redline::MeshInstance leaf;
        leaf.mesh = m_leaf.get();
        leaf.rotation = glm::mat3(x, glm::dot(glm::cross(x, yy), zz) > 0.0f ? yy : -yy, zz);
        // Hinged on the deck's near edge, at the middle of its width (course coords of hole 4).
        const glm::vec2 hinge = h4.offset + glm::vec2((b.deck.min.x + b.deck.max.x) * 0.5f, b.deck.min.y);
        leaf.position = round.toWorld(hinge - round.hole().offset);
        out.push_back(leaf);
    }
    if (!round.playing() || !round.ball())
        return;
    const GolfBall& ball = *round.ball();
    if (!(ball.holed() && round.phase() != GolfRound::Phase::Rolling)) {
        redline::MeshInstance m;
        m.mesh = m_ball.get();
        m.position = round.toWorld(ball.position(), ball.height() + ball.spec().ballR + 0.003f) - (ball.holed() ? up * 0.06f : glm::vec3(0.0f));
        out.push_back(m);
    }
    if (round.phase() == GolfRound::Phase::Aim) {
        const glm::vec2 dir(-std::sin(round.aim()), std::cos(round.aim()));
        for (int k = 1; k <= 6; ++k) {
            const glm::vec2 p = ball.position() + dir * (0.12f * float(k));
            redline::MeshInstance dot;
            dot.mesh = m_dot.get();
            dot.position = round.toWorld(p, ball.heightAt(p) + 0.004f);
            out.push_back(dot);
        }
        // The putter: face square to the line, drawn back as the meter rises.
        const glm::vec3 fwd = glm::normalize(round.courseX() * dir.x + round.courseY() * dir.y);
        const glm::vec3 across = glm::cross(up, fwd);
        redline::MeshInstance putter;
        putter.mesh = m_putter.get();
        // The shaft leans in toward Teo's hands: toward the side of the line he stands on (GolfRound::standAtBall).
        const glm::vec3 toTeo = glm::normalize(round.courseX() * dir.y - round.courseY() * dir.x);
        const float lean = 0.38f;
        const glm::vec3 yAxis = glm::normalize(up * std::cos(lean) + toTeo * std::sin(lean));
        const glm::vec3 zAxis = glm::normalize(fwd - yAxis * glm::dot(fwd, yAxis)), xAxis = glm::cross(yAxis, zAxis);
        putter.rotation = glm::mat3(xAxis, yAxis, zAxis);
        (void)across;
        putter.position = round.toWorld(ball.position() - dir * (0.035f + round.power() * 0.25f), ball.height() + 0.002f);
        out.push_back(putter);
    }
}

bool GolfView::camera(const GolfRound& round, float dt, glm::vec3& position, glm::vec3& lookAt, float& fovY)
{
    if (!round.playing() || !round.ball() || round.phase() == GolfRound::Phase::Card) {
        m_camInit = false;
        return false;
    }
    const GolfBall& ball = *round.ball();
    const glm::vec3 b = round.toWorld(ball.position(), ball.height());
    glm::vec3 at, look;
    if (round.phase() == GolfRound::Phase::Aim) {
        // Behind the ball down the line, crouched like reading a putt.
        const glm::vec2 dir(-std::sin(round.aim()), std::cos(round.aim()));
        const glm::vec3 fwd = glm::normalize(round.courseX() * dir.x + round.courseY() * dir.y);
        at = b - fwd * 1.5f + glm::vec3(0.0f, 0.75f, 0.0f);
        look = b + fwd * 2.0f;
    } else {
        // Up and back, following the ball toward the cup.
        const glm::vec3 cup = round.toWorld(round.hole().cup);
        glm::vec3 toCup = cup - b;
        toCup.y = 0.0f;
        const glm::vec3 fwd = glm::length(toCup) > 0.2f ? glm::normalize(toCup) : round.courseY();
        at = b - fwd * 2.2f + glm::vec3(0.0f, 1.7f, 0.0f);
        look = b + fwd * 0.6f;
    }
    if (!m_camInit || glm::length(at - m_camAt) > 6.0f) {
        m_camAt = at, m_camLook = look, m_camInit = true;
    } else {
        const float k = 1.0f - std::exp(-dt * 4.0f);
        m_camAt += (at - m_camAt) * k;
        m_camLook += (look - m_camLook) * k;
    }
    position = m_camAt;
    lookAt = m_camLook;
    fovY = 50.0f;
    return true;
}

void GolfView::drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const GolfRound& round, float now, bool hidden) const
{
    if (hidden || size.y <= 0)
        return;
    const float s = float(size.y) / 1080.0f, mid = float(size.x) * 0.5f;
    const Rgba gold{1.0f, 0.78f, 0.30f, 1.0f};
    if (!round.line().empty() && now - round.lineTime() < 4.0f && now >= round.lineTime()) {
        const float a = std::clamp((round.lineTime() + 4.0f - now) * 2.0f, 0.0f, 1.0f);
        hud.shadowedText(round.line(), {mid, float(size.y) - 300.0f * s}, 30.0f * s, Rgba::white(a), TextAlign::Center);
    }
    if (!round.prompt().empty()) {
        const float px = 26.0f * s, w = hud.textWidth(round.prompt(), px) + 40.0f * s, y = float(size.y) - 160.0f * s;
        hud.rect({mid - w * 0.5f, y - 31.0f * s}, {w, 44.0f * s}, Rgba::black(0.5f));
        hud.shadowedText(round.prompt(), {mid, y}, px, Rgba::white(), TextAlign::Center);
    }
    if (!round.playing())
        return;
    const GolfHole& h = round.hole();
    const float y = 110.0f * s;
    hud.rect({mid - 360.0f * s, y - 44.0f * s}, {720.0f * s, 64.0f * s}, Rgba{0.05f, 0.2f, 0.1f, 0.8f});
    hud.shadowedText("HOLE " + std::to_string(round.holeIndex() + 1) + "  " + h.name, {mid - 340.0f * s, y}, 28.0f * s, Rgba::white(), TextAlign::Left);
    hud.shadowedText("PAR " + std::to_string(h.par) + "   STROKES " + std::to_string(round.strokes()), {mid + 340.0f * s, y}, 28.0f * s, gold,
                     TextAlign::Right);
    if (round.phase() == GolfRound::Phase::Aim) {
        // The meter: a tall bar right of centre, filling as the putter goes back.
        const float bx = mid + 420.0f * s, by = float(size.y) * 0.5f + 180.0f * s, bh = 360.0f * s, bw = 34.0f * s;
        hud.rect({bx - 4.0f * s, by - bh - 4.0f * s}, {bw + 8.0f * s, bh + 8.0f * s}, Rgba::black(0.55f));
        const float p = round.power();
        hud.rect({bx, by - bh * p}, {bw, bh * p}, Rgba{0.3f + 0.7f * p, 0.85f - 0.5f * p, 0.25f, 0.95f});
        for (int k = 1; k < 4; ++k)
            hud.rect({bx, by - bh * float(k) / 4.0f}, {bw, 2.0f * s}, Rgba::white(0.5f));
    }
    if (round.phase() == GolfRound::Phase::Card || (round.phase() == GolfRound::Phase::Holed && round.holeIndex() == 8)) {
        // The card: nine holes, par and Teo's strokes.
        const float cw = 900.0f * s, cx = mid - cw * 0.5f, cy = float(size.y) * 0.34f, col = cw / 11.0f;
        hud.rect({cx - 10.0f * s, cy - 50.0f * s}, {cw + 20.0f * s, 170.0f * s}, Rgba{0.97f, 0.95f, 0.88f, 0.95f});
        const Rgba ink{0.1f, 0.12f, 0.2f, 1.0f};
        hud.text("HOLE", {cx, cy}, 22.0f * s, ink);
        hud.text("PAR", {cx, cy + 45.0f * s}, 22.0f * s, ink);
        hud.text("TEO", {cx, cy + 90.0f * s}, 22.0f * s, ink);
        int par = 0;
        for (int k = 0; k < 9; ++k) {
            const float x = cx + col * float(k + 1.5f);
            par += golfCourse()[size_t(k)].par;
            hud.text(std::to_string(k + 1), {x, cy}, 22.0f * s, ink, TextAlign::Center);
            hud.text(std::to_string(golfCourse()[size_t(k)].par), {x, cy + 45.0f * s}, 22.0f * s, ink, TextAlign::Center);
            const int st = round.strokesOn(k);
            hud.text(st ? std::to_string(st) : "-", {x, cy + 90.0f * s}, 24.0f * s,
                     st == 1 ? Rgba{0.8f, 0.1f, 0.1f, 1.0f} : st && st < golfCourse()[size_t(k)].par ? Rgba{0.1f, 0.45f, 0.15f, 1.0f} : ink,
                     TextAlign::Center);
        }
        hud.text("OUT", {cx + col * 10.5f, cy}, 22.0f * s, ink, TextAlign::Center);
        hud.text(std::to_string(par), {cx + col * 10.5f, cy + 45.0f * s}, 22.0f * s, ink, TextAlign::Center);
        hud.text(std::to_string(round.total()), {cx + col * 10.5f, cy + 90.0f * s}, 26.0f * s, ink, TextAlign::Center);
    }
}

} // namespace sandbox::activities
