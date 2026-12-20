#include "activities/PoolView.h"

#include "activities/Pool.h"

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
// The standard set's colours (sRGB): 1 yellow, 2 blue, 3 red, 4 purple, 5 orange, 6 green, 7 maroon, 8 black.
const glm::vec3 kColours[8] = {{0.96f, 0.78f, 0.06f}, {0.05f, 0.18f, 0.62f}, {0.80f, 0.06f, 0.06f}, {0.32f, 0.10f, 0.48f},
                               {0.95f, 0.42f, 0.05f}, {0.03f, 0.42f, 0.18f}, {0.45f, 0.06f, 0.08f}, {0.03f, 0.03f, 0.03f}};
const glm::vec3 kIvory{0.93f, 0.91f, 0.84f};

std::unique_ptr<redline::Mesh> ballMesh(int n, float r)
{
    MeshBuilder mb;
    mb.ellipsoid(glm::vec3(0.0f), glm::vec3(r), kIvory, Material::Paint, 28, 18);
    auto& vs = mb.data().vertices;
    const glm::vec3 c = n == 0 ? kIvory : kColours[size_t((n - 1) % 8)];
    for (redline::Vertex& v : vs) {
        const glm::vec3 p = v.position / r;
        // Stripes: a band round the middle, white caps. Solids: all colour but the two number circles.
        const bool numberSpot = std::abs(p.x) > 0.86f;
        if (n == 0)
            v.color = kIvory;
        else if (n >= 9)
            v.color = std::abs(p.y) < 0.52f && !numberSpot ? c : kIvory;
        else
            v.color = numberSpot ? kIvory : c;
        // The number in its circle: a dark dot standing in for the figures at this size.
        if (n > 0 && std::abs(p.x) > 0.975f && std::abs(p.y) < 0.13f && std::abs(p.z) < 0.1f)
            v.color = glm::vec3(0.05f);
        v.uv = glm::vec2(0.0f, 0.0f); // (Paint: a solid colour under a clear coat, like polished phenolic resin)
    }
    return std::make_unique<redline::Mesh>(mb.data());
}

std::unique_ptr<redline::Mesh> cueMesh()
{
    // 58" two-piece house cue, along +Y from the tip: white ferrule, maple shaft, a dark butt with a wrap.
    MeshBuilder mb;
    const float len = 1.47f;
    auto ring = [&](float y0, float y1, float r0, float r1, glm::vec3 c) {
        const int seg = 14;
        const uint32_t base = uint32_t(mb.data().vertices.size());
        for (int k = 0; k <= seg; ++k) {
            const float a = float(k) / float(seg) * 6.2831853f;
            const glm::vec3 n(std::cos(a), 0.0f, std::sin(a));
            for (int e = 0; e < 2; ++e) {
                redline::Vertex v{};
                const float r = e == 0 ? r0 : r1;
                v.position = glm::vec3(n.x * r, e == 0 ? y0 : y1, n.z * r);
                v.normal = n;
                v.color = c;
                v.material = float(int(Material::Interior));
                v.layer = -1.0f;
                mb.data().vertices.push_back(v);
            }
        }
        for (int k = 0; k < seg; ++k) {
            const uint32_t a = base + uint32_t(k * 2);
            mb.addTriangle(a, a + 2, a + 1); // (both windings: it's thin enough to see from any side)
            mb.addTriangle(a + 1, a + 2, a + 3);
            mb.addTriangle(a, a + 1, a + 2);
            mb.addTriangle(a + 1, a + 3, a + 2);
        }
    };
    ring(0.0f, 0.004f, 0.0060f, 0.0063f, {0.10f, 0.25f, 0.55f});  // the tip, blue with chalk
    ring(0.004f, 0.026f, 0.0064f, 0.0065f, {0.95f, 0.95f, 0.92f}); // ferrule
    ring(0.026f, 0.74f, 0.0065f, 0.0105f, {0.86f, 0.74f, 0.52f});  // the shaft, tapering
    ring(0.74f, 0.76f, 0.0105f, 0.0108f, {0.75f, 0.72f, 0.65f});   // the joint
    ring(0.76f, 1.05f, 0.0108f, 0.0130f, {0.25f, 0.12f, 0.06f});   // forearm
    ring(1.05f, 1.35f, 0.0130f, 0.0145f, {0.05f, 0.05f, 0.05f});   // the wrap
    ring(1.35f, len, 0.0145f, 0.0150f, {0.25f, 0.12f, 0.06f});     // butt sleeve
    ring(len - 0.005f, len, 0.015f, 0.0f, {0.05f, 0.05f, 0.05f}); // bumper
    return std::make_unique<redline::Mesh>(mb.data());
}

// A rotation whose +Y points along `d`.
glm::mat3 alongY(glm::vec3 d)
{
    d = glm::normalize(d);
    const glm::vec3 helper = std::abs(d.y) < 0.95f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 x = glm::normalize(glm::cross(helper, d));
    const glm::vec3 z = glm::cross(x, d);
    return glm::mat3(x, d, z);
}
} // namespace

PoolView::PoolView()
{
    const float r = PoolSpec{}.radius;
    for (int i = 0; i < 16; ++i)
        m_balls[size_t(i)] = ballMesh(i, r);
    m_cue = cueMesh();
    MeshBuilder mb;
    mb.ellipsoid(glm::vec3(0.0f), glm::vec3(0.0025f, 0.001f, 0.0025f), {0.9f, 0.9f, 0.85f}, Material::Interior, 8, 4);
    m_dot = std::make_unique<redline::Mesh>(mb.data());
    for (auto& q : m_turn)
        q = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
}

PoolView::~PoolView() = default;

void PoolView::draw(const BarPool& pool, float dt, std::vector<redline::MeshInstance>& out)
{
    if (!pool.hasTable())
        return;
    const PoolTable& t = pool.game().table();
    const float R = t.spec().radius;
    const glm::mat3 frame = pool.frame();
    for (int i = 0; i < PoolTable::kBalls; ++i) {
        const PoolBall& b = t.balls()[size_t(i)];
        if (!b.onTable)
            continue;
        // Turn the ball by its spin (table space -> world), so rolling, draw and english all show.
        const glm::vec3 w = frame * b.spin;
        const float a = glm::length(w) * dt;
        if (a > 1e-6f)
            m_turn[size_t(i)] = glm::normalize(glm::angleAxis(a, w / glm::length(w)) * m_turn[size_t(i)]);
        redline::MeshInstance mi;
        mi.mesh = m_balls[size_t(i)].get();
        mi.rotation = glm::mat3_cast(m_turn[size_t(i)]);
        mi.position = pool.toWorld(b.pos, R);
        mi.params = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f); // (Paint multiplies by the instance colour: white keeps the ball's own)
        out.push_back(mi);
    }
    if (!t.balls()[0].onTable)
        return;
    const bool mine = pool.phase() == BarPool::Phase::Aim && !pool.game().ballInHand();
    if (!mine && !pool.opponentLining())
        return;
    // The cue: down the aim line, butt raised ~6 degrees, drawn back with the power.
    const float angle = mine ? pool.aimAngle() : pool.opponentAim();
    const glm::vec2 d(-std::sin(angle), std::cos(angle));
    const glm::vec2 eng = mine ? pool.english() : glm::vec2(0.0f);
    const glm::vec3 fwd = pool.dirToWorld(d), up = frame[2], right = pool.dirToWorld({d.y, -d.x});
    const float back = 0.02f + (mine ? pool.power() * 0.22f : 0.08f);
    const glm::vec3 tip = pool.toWorld(t.balls()[0].pos, R) + right * (eng.x * 0.5f * R) + up * (eng.y * 0.5f * R) - fwd * (R + back);
    const glm::vec3 along = glm::normalize(-fwd + up * 0.105f);
    redline::MeshInstance cue;
    cue.mesh = m_cue.get();
    cue.rotation = alongY(along);
    cue.position = tip;
    out.push_back(cue);
    if (!mine)
        return;
    // The aim line: dots to where the cue ball first meets a ball or a cushion (no further: it's a bar, not a lesson).
    const glm::vec2 c = t.balls()[0].pos;
    float hit = 3.0f;
    for (int i = 1; i < PoolTable::kBalls; ++i) {
        const PoolBall& b = t.balls()[size_t(i)];
        if (!b.onTable)
            continue;
        const glm::vec2 m = b.pos - c;
        const float along = glm::dot(m, d);
        const float off = glm::length(m - d * along);
        if (along > 0.0f && off < 2.0f * R)
            hit = std::min(hit, along - std::sqrt(4.0f * R * R - off * off));
    }
    const float hw = t.spec().width * 0.5f - R, hl = t.spec().length * 0.5f - R;
    for (float s = 0.06f; s < hit; s += 0.04f) {
        const glm::vec2 p = c + d * s;
        if (std::abs(p.x) > hw || std::abs(p.y) > hl)
            break;
        redline::MeshInstance dot;
        dot.mesh = m_dot.get();
        dot.position = pool.toWorld(p, 0.002f);
        out.push_back(dot);
    }
}

bool PoolView::camera(const BarPool& pool, float dt, glm::vec3& position, glm::vec3& lookAt, float& fovY)
{
    if (!pool.playing() || !pool.hasTable()) {
        m_camSet = false;
        return false;
    }
    const PoolTable& t = pool.game().table();
    glm::vec3 at, look;
    if ((pool.phase() == BarPool::Phase::Aim && !pool.game().ballInHand()) || pool.opponentLining()) {
        // Down the cue: low behind the cue ball, the line to the pocket ahead.
        const float angle = pool.phase() == BarPool::Phase::Aim ? pool.aimAngle() : pool.opponentAim();
        const glm::vec2 d(-std::sin(angle), std::cos(angle));
        const glm::vec2 c = t.balls()[0].pos;
        at = pool.toWorld(c - d * 0.85f, 0.42f);
        look = pool.toWorld(c + d * 0.6f, 0.0f);
        fovY = 50.0f;
    } else {
        // From the side while the balls run (or the cue ball's in hand): high enough to see the whole bed,
        // low enough to look under the lamp's shade (a metre over the cloth).
        const float side = t.balls()[0].pos.x > 0.0f ? 1.0f : -1.0f; // the cue ball's side of the table
        at = pool.toWorld({side * (t.spec().width * 0.5f + 1.25f), 0.0f}, 1.15f);
        look = pool.toWorld({-side * 0.1f, 0.0f}, 0.0f);
        fovY = 52.0f;
    }
    if (!m_camSet) {
        m_camAt = at;
        m_camLook = look;
        m_camSet = true;
    }
    const float k = 1.0f - std::exp(-dt * 6.0f);
    m_camAt += (at - m_camAt) * k;
    m_camLook += (look - m_camLook) * k;
    position = m_camAt;
    lookAt = m_camLook;
    return true;
}

void PoolView::drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const BarPool& pool, float now, bool hidden) const
{
    if (hidden || size.y <= 0)
        return;
    const float s = float(size.y) / 1080.0f, mid = float(size.x) * 0.5f;
    const Rgba gold{1.0f, 0.78f, 0.30f, 1.0f};
    if (!pool.line().empty() && now - pool.lineTime() < 4.0f && now >= pool.lineTime()) {
        const float a = std::clamp((pool.lineTime() + 4.0f - now) * 2.0f, 0.0f, 1.0f);
        hud.shadowedText(pool.line(), {mid, float(size.y) - 330.0f * s}, 28.0f * s, Rgba::white(a), TextAlign::Center);
    }
    if (!pool.prompt().empty()) {
        const float px = 28.0f * s, w = hud.textWidth(pool.prompt(), px) + 40.0f * s, y = float(size.y) - 160.0f * s;
        hud.rect({mid - w * 0.5f, y - 33.0f * s}, {w, 46.0f * s}, Rgba::black(0.5f));
        hud.shadowedText(pool.prompt(), {mid, y}, px, Rgba::white(), TextAlign::Center);
    }
    if (!pool.playing())
        return;
    const EightBall& g = pool.game();
    // The scoreboard, top middle: whose shot, groups, what's left, the stake.
    auto groupName = [&](int p) {
        const PoolGroup gr = g.group(p);
        return gr == PoolGroup::Open ? std::string("open") : gr == PoolGroup::Solids ? std::string("solids") : std::string("stripes");
    };
    const std::string mine = "TEO  " + groupName(0) + (g.group(0) == PoolGroup::Open ? "" : "  " + std::to_string(g.ballsLeft(0)) + " left");
    const std::string theirs = pool.opponent() + "  " + groupName(1) +
                               (g.group(1) == PoolGroup::Open ? "" : "  " + std::to_string(g.ballsLeft(1)) + " left");
    const float y = 120.0f * s, px = 30.0f * s;
    hud.rect({mid - 420.0f * s, y - 36.0f * s}, {840.0f * s, 52.0f * s}, Rgba::black(0.55f));
    hud.shadowedText(mine, {mid - 30.0f * s, y}, px, g.turn() == 0 ? gold : Rgba::white(0.75f), TextAlign::Right);
    hud.shadowedText(theirs, {mid + 30.0f * s, y}, px, g.turn() == 1 ? gold : Rgba::white(0.75f), TextAlign::Left);
    hud.shadowedText("$" + std::to_string(pool.stake()), {mid, y + 44.0f * s}, 24.0f * s, gold, TextAlign::Center);
    if (pool.phase() != BarPool::Phase::Aim || g.ballInHand())
        return;
    // Power, bottom right: a bar that fills as the stroke draws back.
    const glm::vec2 pb{float(size.x) - 120.0f * s, float(size.y) - 520.0f * s};
    hud.rect(pb, {34.0f * s, 300.0f * s}, Rgba::black(0.5f));
    const float p = pool.power();
    hud.rect({pb.x + 4.0f * s, pb.y + (296.0f - 292.0f * p) * s}, {26.0f * s, 292.0f * p * s},
             Rgba{0.95f, 0.35f + 0.5f * (1.0f - p), 0.2f, 0.9f});
    // English: the cue ball face, with the tip's mark on it.
    const glm::vec2 ec{float(size.x) - 220.0f * s, float(size.y) - 280.0f * s};
    const float er = 52.0f * s;
    for (int k = 0; k < 24; ++k) {
        const float a0 = float(k) / 24.0f * 6.2831853f, a1 = float(k + 1) / 24.0f * 6.2831853f;
        hud.triangle(ec, ec + glm::vec2(std::cos(a0), std::sin(a0)) * er, ec + glm::vec2(std::cos(a1), std::sin(a1)) * er, Rgba{0.93f, 0.91f, 0.84f, 0.92f});
    }
    const glm::vec2 e = pool.english();
    const glm::vec2 tip = ec + glm::vec2(e.x, -e.y) * (er * 0.5f);
    hud.rect(tip - glm::vec2(6.0f * s), glm::vec2(12.0f * s), Rgba{0.15f, 0.3f, 0.75f, 1.0f});
    hud.shadowedText("ENGLISH", {ec.x, ec.y + er + 30.0f * s}, 20.0f * s, Rgba::white(0.75f), TextAlign::Center);
}

} // namespace sandbox::activities
