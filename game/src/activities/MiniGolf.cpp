#include "activities/MiniGolf.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
using V = glm::vec2;

GolfHole make(const char* name, int par, V cell, V tee, V cup, std::vector<V> outline)
{
    GolfHole h;
    h.name = name;
    h.par = par;
    h.offset = cell;
    h.tee = tee;
    h.cup = cup;
    h.outline = std::move(outline);
    return h;
}

std::vector<V> lane(float x0, float x1, float y0, float y1) { return {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}; }

// The nearest point on segment ab to p.
V closest(V a, V b, V p)
{
    const V ab = b - a;
    const float t = std::clamp(glm::dot(p - a, ab) / std::max(1e-9f, glm::dot(ab, ab)), 0.0f, 1.0f);
    return a + ab * t;
}
} // namespace

const std::vector<GolfHole>& golfCourse()
{
    static const std::vector<GolfHole> course = [] {
        std::vector<GolfHole> c;
        auto cell = [](int k) { return V(float(k % 3) * 7.0f, float(k / 3) * 9.0f); };
        // 1. The Straightaway: a warm-up, dead straight.
        c.push_back(make("The Straightaway", 2, cell(0), {3.0f, 1.0f}, {3.0f, 7.2f}, lane(2.2f, 3.8f, 0.5f, 8.0f)));
        // 2. Dogleg Left (it goes right: the sign's wrong and everyone says so).
        c.push_back(make("Dogleg Left", 3, cell(1), {1.3f, 1.2f}, {4.7f, 7.2f},
                         {{0.6f, 0.5f}, {2.0f, 0.5f}, {2.0f, 6.4f}, {5.4f, 6.4f}, {5.4f, 8.0f}, {0.6f, 8.0f}}));
        // 3. The Hump: up a 7-degree ramp and over the top.
        {
            GolfHole h = make("The Hump", 2, cell(2), {3.0f, 1.0f}, {3.0f, 7.2f}, lane(2.2f, 3.8f, 0.5f, 8.0f));
            h.slopes.push_back({{{2.2f, 3.0f}, {3.8f, 4.25f}}, 0.0f, {0.0f, 0.12f}});
            h.slopes.push_back({{{2.2f, 4.25f}, {3.8f, 5.5f}}, 0.15f, {0.0f, -0.12f}});
            c.push_back(h);
        }
        // 4. The Lift Bridge: a moat right across, a bascule deck that goes up and down over it.
        {
            GolfHole h = make("The Lift Bridge", 3, cell(3), {3.0f, 1.0f}, {3.0f, 7.2f}, lane(1.9f, 4.1f, 0.5f, 8.0f));
            h.water.push_back({{1.9f, 3.8f}, {4.1f, 4.6f}});
            h.bridges.push_back({{{2.65f, 3.8f}, {3.35f, 4.6f}}, 7.0f});
            c.push_back(h);
        }
        // 5. Bank Shot: a rail across the way with a gap on the far side; play it off the side rail.
        {
            GolfHole h = make("Bank Shot", 3, cell(4), {1.6f, 1.0f}, {2.0f, 7.0f}, lane(0.8f, 5.2f, 0.5f, 8.0f));
            h.walls.push_back({{0.8f, 5.0f}, {4.1f, 5.0f}});
            c.push_back(h);
        }
        // 6. Under the El: through the gap between the viaduct's footings.
        {
            GolfHole h = make("Under the El", 2, cell(5), {3.0f, 1.0f}, {3.0f, 7.2f}, lane(2.0f, 4.0f, 0.5f, 8.0f));
            for (float x0 : {2.0f, 3.16f}) { // two footings, 0.32 m between them
                const float x1 = x0 + 0.84f;
                h.walls.push_back({{x0, 4.0f}, {x1, 4.0f}});
                h.walls.push_back({{x1, 4.0f}, {x1, 5.2f}});
                h.walls.push_back({{x1, 5.2f}, {x0, 5.2f}});
                h.walls.push_back({{x0, 5.2f}, {x0, 4.0f}});
            }
            c.push_back(h);
        }
        // 7. The Causeway: a strip of green with the lagoon both sides.
        {
            GolfHole h = make("The Causeway", 3, cell(6), {3.0f, 1.0f}, {3.0f, 7.2f}, lane(1.8f, 4.2f, 0.5f, 8.0f));
            h.water.push_back({{1.8f, 3.0f}, {2.72f, 5.5f}});
            h.water.push_back({{3.28f, 3.0f}, {4.2f, 5.5f}});
            c.push_back(h);
        }
        // 8. Pinball: bumper posts in the way.
        {
            GolfHole h = make("Pinball", 3, cell(7), {3.0f, 1.0f}, {3.0f, 7.3f}, lane(1.8f, 4.2f, 0.5f, 8.0f));
            for (V p : {V(3.0f, 3.2f), V(2.4f, 4.2f), V(3.6f, 4.2f), V(3.0f, 5.2f), V(2.4f, 6.2f), V(3.6f, 6.2f)})
                h.bumpers.push_back({p, 0.09f});
            c.push_back(h);
        }
        // 9. Last Call: uphill all the way to a cup tucked in at the top. An ace plays the next round free.
        {
            GolfHole h = make("Last Call", 3, cell(8), {3.0f, 1.0f}, {3.0f, 7.4f}, lane(2.2f, 3.8f, 0.5f, 8.0f));
            h.slopes.push_back({{{2.2f, 1.6f}, {3.8f, 6.8f}}, 0.0f, {0.0f, 0.05f}});
            h.slopes.push_back({{{2.2f, 6.8f}, {3.8f, 8.0f}}, 0.26f, {0.0f, 0.0f}});
            c.push_back(h);
        }
        return c;
    }();
    return course;
}

float GolfBall::heightAt(glm::vec2 p) const
{
    for (const GolfSlope& s : m_hole->slopes)
        if (s.r.inside(p))
            return s.base + glm::dot(s.grad, p - s.r.min);
    return 0.0f;
}

bool GolfBall::bridgeDown(const GolfBridge& b) const { return std::fmod(m_time, b.period) < b.period * 0.5f; }

void GolfBall::strike(float angle, float speed)
{
    m_rest = m_pos;
    m_vel = V(-std::sin(angle), std::cos(angle)) * std::clamp(speed, 0.0f, m_spec.maxPutt);
    m_moving = m_vel != V(0.0f);
    m_holed = false;
}

std::vector<GolfEvent> GolfBall::step(float dt)
{
    std::vector<GolfEvent> ev;
    const float h = 0.002f;
    for (float t = 0.0f; t < dt - 1e-6f; t += h) {
        m_time += h;
        if (m_moving)
            substep(std::min(h, dt - t), ev);
    }
    return ev;
}

std::vector<GolfEvent> GolfBall::settle(float maxSeconds)
{
    std::vector<GolfEvent> ev;
    for (float t = 0.0f; t < maxSeconds && m_moving; t += 0.002f) {
        m_time += 0.002f;
        substep(0.002f, ev);
    }
    return ev;
}

void GolfBall::substep(float h, std::vector<GolfEvent>& ev)
{
    const GolfSpec& s = m_spec;
    // Gravity down the slope (a rolling ball takes 5/7 of it) and the carpet's rolling resistance.
    V grad(0.0f);
    for (const GolfSlope& sl : m_hole->slopes)
        if (sl.r.inside(m_pos)) {
            grad = sl.grad;
            break;
        }
    const V downhill = -grad * (9.81f * 5.0f / 7.0f);
    const float speed = glm::length(m_vel);
    if (speed < 1e-4f) {
        // At rest: stays put unless the slope beats the carpet's grip.
        if (glm::length(downhill) <= s.rolling) {
            m_vel = V(0.0f);
            m_moving = false;
            ev.push_back({GolfEvent::Stop, m_pos, 0.0f});
            return;
        }
        m_vel += (downhill - glm::normalize(downhill) * s.rolling) * h;
    } else {
        const V dir = m_vel / speed;
        V vel = m_vel + downhill * h;
        const float drop = s.rolling * h;
        const float along = glm::dot(vel, dir);
        if (along <= drop && glm::length(downhill) <= s.rolling) {
            m_vel = V(0.0f); // the carpet stops it
        } else {
            vel -= dir * drop;
            m_vel = vel;
        }
    }
    m_pos += m_vel * h;

    // The cup.
    const V toCup = m_hole->cup - m_pos;
    const float d = glm::length(toCup), v = glm::length(m_vel);
    if (d < s.cupR) {
        const float off = d / s.cupR;
        const float window = s.captureSpeed * std::sqrt(std::max(0.0f, 1.0f - off * off * 0.85f));
        if (v <= window) {
            m_holed = true;
            m_moving = false;
            m_pos = m_hole->cup;
            m_vel = V(0.0f);
            ev.push_back({GolfEvent::Cup, m_pos, v});
            return;
        }
        // Over the hole too fast: catches the far lip, is bent off line and loses some pace.
        if (glm::dot(m_vel, toCup) < 0.0f && d > s.cupR * 0.5f) {
            const float side = (toCup.x * m_vel.y - toCup.y * m_vel.x) >= 0.0f ? 1.0f : -1.0f;
            const float bend = 0.35f * (1.0f - std::min(1.0f, (v - window) / 1.5f)) * side;
            const float c = std::cos(bend), sn = std::sin(bend);
            m_vel = V(c * m_vel.x - sn * m_vel.y, sn * m_vel.x + c * m_vel.y) * 0.8f;
            m_pos = m_hole->cup - glm::normalize(toCup) * (s.cupR + 0.001f);
            ev.push_back({GolfEvent::LipOut, m_pos, v});
        }
    }

    // Water (unless the bridge deck is down over it here).
    for (const GolfRect& w : m_hole->water) {
        if (!w.inside(m_pos))
            continue;
        bool onDeck = false;
        for (const GolfBridge& b : m_hole->bridges)
            onDeck = onDeck || (b.deck.inside(m_pos) && bridgeDown(b));
        if (onDeck)
            continue;
        ev.push_back({GolfEvent::Water, m_pos, v});
        m_pos = m_rest;
        m_vel = V(0.0f);
        m_moving = false;
        return;
    }

    // Rails: the outline and the extra walls; bumper posts; a raised bridge deck's edge blocks like a rail.
    auto collide = [&](V a, V b, float e, GolfEvent::Kind kind) {
        const V q = closest(a, b, m_pos);
        const V n0 = m_pos - q;
        const float dist = glm::length(n0);
        if (dist >= s.ballR || dist < 1e-7f)
            return;
        const V n = n0 / dist;
        const float vn = glm::dot(m_vel, n);
        m_pos = q + n * s.ballR;
        if (vn < 0.0f) {
            const V vt = m_vel - n * vn;
            m_vel = vt * s.wallSlide - n * vn * e;
            ev.push_back({kind, m_pos, -vn});
        }
    };
    const auto& o = m_hole->outline;
    for (size_t i = 0; i < o.size(); ++i)
        collide(o[i], o[(i + 1) % o.size()], s.wallE, GolfEvent::Wall);
    for (const GolfWall& w : m_hole->walls)
        collide(w.a, w.b, s.wallE, GolfEvent::Wall);
    for (const GolfBridge& b : m_hole->bridges)
        if (!bridgeDown(b)) // up: the deck's raised leaf stands at the near edge of the moat
            collide({b.deck.min.x, b.deck.min.y}, {b.deck.max.x, b.deck.min.y}, s.wallE, GolfEvent::Wall);
    for (const GolfBumper& bp : m_hole->bumpers) {
        const V n0 = m_pos - bp.c;
        const float dist = glm::length(n0);
        if (dist >= bp.r + s.ballR || dist < 1e-7f)
            continue;
        const V n = n0 / dist;
        const float vn = glm::dot(m_vel, n);
        m_pos = bp.c + n * (bp.r + s.ballR);
        if (vn < 0.0f) {
            m_vel -= n * vn * (1.0f + s.bumperE);
            ev.push_back({GolfEvent::Bumper, m_pos, -vn});
        }
    }
    if (m_vel == V(0.0f) && glm::length(downhill) <= s.rolling) {
        m_moving = false;
        ev.push_back({GolfEvent::Stop, m_pos, 0.0f});
    }
}

GolfPlan wobble(const GolfPlan& p, float skill, uint32_t seed)
{
    auto gauss = [&]() {
        // Box-Muller from two hashed uniforms.
        auto u = [&]() {
            seed = seed * 747796405u + 2891336453u;
            uint32_t x = ((seed >> ((seed >> 28u) + 4u)) ^ seed) * 277803737u;
            return (float((x >> 22u) ^ x) + 0.5f) / 4294967296.0f;
        };
        const float a = std::max(1e-6f, u()), b = u();
        return std::sqrt(-2.0f * std::log(a)) * std::cos(6.2831853f * b);
    };
    const float k = 1.0f - std::clamp(skill, 0.0f, 1.0f);
    GolfPlan w = p;
    w.angle += gauss() * (0.4f + 2.2f * k) * 3.14159265f / 180.0f;
    w.speed *= 1.0f + gauss() * (0.025f + 0.10f * k);
    return w;
}

GolfPlan planPutt(const GolfBall& ball)
{
    GolfPlan best;
    const V to = ball.hole().cup - ball.position();
    const float direct = std::atan2(-to.x, to.y);
    auto tryPutt = [&](float a, float v) {
        GolfBall b = ball;
        b.strike(a, v);
        const std::vector<GolfEvent> ev = b.settle();
        bool wet = false;
        for (const GolfEvent& e : ev)
            wet = wet || e.kind == GolfEvent::Water;
        const float leave = b.holed() ? 0.0f : glm::length(b.position() - ball.hole().cup) + (wet ? 5.0f : 0.0f);
        // Among holing putts, the softer the better (more of the cup to use).
        const float score = leave - (b.holed() ? 0.0f : 0.0f) + (b.holed() ? v * 0.001f : 0.0f);
        if (score < best.leave) {
            best = {a, v, score};
        }
    };
    for (int i = -60; i <= 60; i += 2)
        for (int k = 1; k <= 20; ++k)
            tryPutt(direct + float(i) * 0.75f * 3.14159265f / 180.0f, ball.spec().maxPutt * float(k) / 20.0f);
    // Refine round the best.
    const GolfPlan coarse = best;
    for (int i = -5; i <= 5; ++i)
        for (int k = -5; k <= 5; ++k)
            tryPutt(coarse.angle + float(i) * 0.15f * 3.14159265f / 180.0f, coarse.speed + float(k) * 0.02f);
    if (best.leave < 0.01f)
        best.leave = 0.0f;
    return best;
}

} // namespace sandbox::activities
