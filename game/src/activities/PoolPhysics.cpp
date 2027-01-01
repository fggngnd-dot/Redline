#include "activities/PoolPhysics.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
constexpr float kG = 9.81f;
constexpr float kStep = 0.001f;           // 1 ms: a ball at break speed moves 8 mm, well under its radius
constexpr float kCushionFriction = 0.14f; // ball on rubber
constexpr float kRest = 0.004f;           // m/s: still

glm::vec3 v3(glm::vec2 v) { return {v.x, v.y, 0.0f}; }
glm::vec2 v2(glm::vec3 v) { return {v.x, v.y}; }

uint32_t mix(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
} // namespace

PoolTable::PoolTable(const PoolSpec& spec) : m_spec(spec)
{
    const float hw = spec.width * 0.5f, hl = spec.length * 0.5f;
    // Corner jaws: the mouth across the diagonal, so each rail stops mouth/sqrt(2) short of the corner.
    const float gc = spec.cornerMouth / std::sqrt(2.0f), gs = spec.sideMouth * 0.5f;
    m_rails[0] = {{-hw, -hl + gc}, {-hw, -gs}, {1.0f, 0.0f}};
    m_rails[1] = {{-hw, gs}, {-hw, hl - gc}, {1.0f, 0.0f}};
    m_rails[2] = {{hw, -hl + gc}, {hw, -gs}, {-1.0f, 0.0f}};
    m_rails[3] = {{hw, gs}, {hw, hl - gc}, {-1.0f, 0.0f}};
    m_rails[4] = {{-hw + gc, -hl}, {hw - gc, -hl}, {0.0f, 1.0f}};
    m_rails[5] = {{-hw + gc, hl}, {hw - gc, hl}, {0.0f, -1.0f}};
    // Pockets: 0 foot left, 1 foot right, 2 side left, 3 side right, 4 head left, 5 head right.
    const float co = 0.015f, so = 0.025f;
    m_pockets = {glm::vec2(-hw - co, -hl - co), glm::vec2(hw + co, -hl - co), glm::vec2(-hw - so, 0.0f),
                 glm::vec2(hw + so, 0.0f),      glm::vec2(-hw - co, hl + co),  glm::vec2(hw + co, hl + co)};
    m_drop = {0.07f, 0.07f, 0.058f, 0.058f, 0.07f, 0.07f};
    for (PoolBall& b : m_balls)
        b = PoolBall{};
}

void PoolTable::rack(uint32_t seed)
{
    const float r = m_spec.radius * 1.0004f; // racked tight, a hair apart
    const glm::vec2 apex = footSpot();
    // The 8 in the middle (row 3), a solid and a stripe in the back corners, the rest shuffled.
    // The corner balls: one solid and one stripe, picked by the seed; the other twelve shuffled.
    const int cornerSolid = 1 + int(mix(seed) % 7u), cornerStripe = 9 + int(mix(seed * 7u + 1u) % 7u);
    std::array<int, 12> rest{};
    int n = 0;
    for (int ball = 1; ball <= 15; ++ball)
        if (ball != 8 && ball != cornerSolid && ball != cornerStripe)
            rest[size_t(n++)] = ball;
    for (int i = 11; i > 0; --i)
        std::swap(rest[size_t(i)], rest[size_t(mix(seed * 13u + uint32_t(i)) % uint32_t(i + 1))]);
    const bool solidLeft = (mix(seed + 99u) & 1u) != 0;
    int next = 0;
    for (int row = 0; row < 5; ++row)
        for (int j = 0; j <= row; ++j) {
            int ball;
            if (row == 2 && j == 1)
                ball = 8;
            else if (row == 4 && j == 0)
                ball = solidLeft ? cornerSolid : cornerStripe;
            else if (row == 4 && j == 4)
                ball = solidLeft ? cornerStripe : cornerSolid;
            else
                ball = rest[size_t(next++)];
            PoolBall& b = m_balls[size_t(ball)];
            b = PoolBall{};
            b.pos = apex + glm::vec2((float(j) - float(row) * 0.5f) * 2.0f * r, -float(row) * std::sqrt(3.0f) * r);
        }
    m_balls[0] = PoolBall{};
    m_balls[0].pos = {0.0f, m_spec.length * 0.25f + 0.12f}; // behind the head string
    clearEvents();
}

void PoolTable::strike(const PoolShot& shot)
{
    PoolBall& c = m_balls[0];
    if (!c.onTable)
        return;
    const float R = m_spec.radius;
    const float side = std::clamp(shot.side, -1.0f, 1.0f), height = std::clamp(shot.height, -1.0f, 1.0f);
    // Squirt: english pushes the cue ball off the line a little, away from the side hit.
    const float angle = shot.angle + side * 0.015f;
    const glm::vec2 d(-std::sin(angle), std::cos(angle));
    const glm::vec2 right(d.y, -d.x);
    const float speed = std::clamp(shot.speed, 0.05f, 9.0f);
    c.vel = d * speed;
    // The tip's hit point (at most half the radius off centre: further is a miscue) and the spin it gives.
    const glm::vec3 r = v3(right) * (side * 0.5f * R) + glm::vec3(0.0f, 0.0f, height * 0.5f * R);
    const glm::vec3 J = v3(d) * (m_spec.mass * speed);
    const float I = 0.4f * m_spec.mass * R * R;
    c.spin = glm::cross(r, J) / I;
    m_time = 0.0f;
    m_accum = 0.0f;
}

void PoolTable::clearEvents()
{
    m_eventCount = 0;
    m_time = 0.0f;
}

void PoolTable::event(PoolEvent::Kind kind, int a, int b, float speed)
{
    if (m_eventCount >= kMaxEvents)
        return;
    PoolEvent& e = m_events[size_t(m_eventCount++)];
    e.kind = kind;
    e.a = uint8_t(a);
    e.b = uint8_t(b);
    e.speed = speed;
    e.time = m_time;
}

bool PoolTable::moving() const
{
    for (const PoolBall& b : m_balls)
        if (b.onTable && (glm::length(b.vel) > 0.0f || std::abs(b.spin.z) > 0.0f))
            return true;
    return false;
}

bool PoolTable::step(float dt)
{
    m_accum += dt;
    while (m_accum >= kStep) {
        m_accum -= kStep;
        substep(kStep);
    }
    return moving();
}

void PoolTable::substep(float h)
{
    const float R = m_spec.radius;
    m_time += h;
    for (int i = 0; i < kBalls; ++i) {
        PoolBall& b = m_balls[size_t(i)];
        if (!b.onTable)
            continue;
        // The cloth: sliding friction until the contact point stops slipping, then rolling.
        const glm::vec2 slip = b.vel + glm::vec2(-R * b.spin.y, R * b.spin.x);
        const float s = glm::length(slip);
        if (s > 1e-4f) {
            // Slip changes 3.5x as fast as the velocity does (v and the spin together, solid sphere).
            const float cut = std::min(1.0f, s / (3.5f * m_spec.slide * kG * h));
            const glm::vec2 u = slip / s * (m_spec.slide * kG * h * cut);
            b.vel -= u;
            b.spin.x -= 2.5f / R * u.y;
            b.spin.y += 2.5f / R * u.x;
        } else {
            const float v = glm::length(b.vel);
            const float dv = m_spec.roll * kG * h;
            b.vel = v > dv ? b.vel * ((v - dv) / v) : glm::vec2(0.0f);
            b.spin.x = -b.vel.y / R;
            b.spin.y = b.vel.x / R;
        }
        const float dz = m_spec.spinDecay * h;
        b.spin.z = std::abs(b.spin.z) > dz ? b.spin.z - std::copysign(dz, b.spin.z) : 0.0f;
        if (glm::length(b.vel) < kRest && glm::length(glm::vec2(b.spin.x, b.spin.y)) * R < kRest) {
            b.vel = glm::vec2(0.0f);
            b.spin.x = b.spin.y = 0.0f;
        }
        b.pos += b.vel * h;
        cushions(b, i);
        // Down a pocket: its centre over the drop, past the cushion line.
        const float hw = m_spec.width * 0.5f, hl = m_spec.length * 0.5f;
        const bool past = std::abs(b.pos.x) > hw - 0.5f * R || std::abs(b.pos.y) > hl - 0.5f * R;
        for (int p = 0; p < kPockets && b.onTable; ++p)
            if (past && glm::length(b.pos - m_pockets[size_t(p)]) < m_drop[size_t(p)]) {
                event(PoolEvent::Kind::Pocket, i, p, glm::length(b.vel));
                b.onTable = false;
                b.pocket = p;
                b.vel = glm::vec2(0.0f);
                b.spin = glm::vec3(0.0f);
            }
        // (Anything that's got through the jaws anyway is in the nearest pocket.)
        if (b.onTable && (std::abs(b.pos.x) > hw + 0.04f || std::abs(b.pos.y) > hl + 0.04f)) {
            int best = 0;
            for (int p = 1; p < kPockets; ++p)
                if (glm::length(b.pos - m_pockets[size_t(p)]) < glm::length(b.pos - m_pockets[size_t(best)]))
                    best = p;
            event(PoolEvent::Kind::Pocket, i, best, glm::length(b.vel));
            b.onTable = false;
            b.pocket = best;
            b.vel = glm::vec2(0.0f);
            b.spin = glm::vec3(0.0f);
        }
    }
    for (int i = 0; i < kBalls; ++i)
        for (int j = i + 1; j < kBalls; ++j)
            collide(i, j);
}

void PoolTable::cushions(PoolBall& b, int index)
{
    const float R = m_spec.radius;
    for (const Rail& r : m_rails) {
        const glm::vec2 ab = r.b - r.a;
        const float t = std::clamp(glm::dot(b.pos - r.a, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
        const glm::vec2 q = r.a + ab * t;
        glm::vec2 d = b.pos - q;
        float dist = glm::length(d);
        // On the face (not the jaw), measured along the inward normal so a fast ball can't cross it.
        if (t > 0.0f && t < 1.0f) {
            dist = glm::dot(b.pos - q, r.inward);
            d = r.inward * std::max(dist, 1e-6f);
        }
        if (dist >= R || (t > 0.0f && t < 1.0f && dist < -R))
            continue;
        const glm::vec2 n = t > 0.0f && t < 1.0f ? r.inward : (dist > 1e-6f ? d / dist : r.inward);
        const float vn = glm::dot(b.vel, n);
        b.pos = q + n * R;
        if (vn >= 0.0f)
            continue;
        // Livelier slow, deader hard (Mathavan et al.): ~0.88 at walking pace down to ~0.6 on a break.
        const float e = std::clamp(0.88f - 0.035f * -vn, 0.6f, 0.88f);
        const glm::vec2 vt = b.vel - n * vn;
        b.vel = vt - n * (vn * e);
        // The rubber grips the ball's surface: english changes the angle off and loses spin.
        const glm::vec3 rc = v3(-n * R);
        const glm::vec2 slipAll = v2(v3(vt) + glm::cross(b.spin, rc));
        const glm::vec2 slip = slipAll - n * glm::dot(slipAll, n);
        const float s = glm::length(slip);
        if (s > 1e-5f) {
            const float p = std::min(kCushionFriction * (1.0f + e) * -vn, s / 3.5f);
            const glm::vec2 dir = -slip / s;
            b.vel += dir * p;
            b.spin += glm::cross(rc, v3(dir * p)) * (2.5f / (R * R));
        }
        event(PoolEvent::Kind::Cushion, index, 0, -vn);
    }
}

void PoolTable::collide(int i, int j)
{
    PoolBall& a = m_balls[size_t(i)];
    PoolBall& b = m_balls[size_t(j)];
    if (!a.onTable || !b.onTable)
        return;
    const float R = m_spec.radius;
    glm::vec2 d = b.pos - a.pos;
    const float dist = glm::length(d);
    if (dist >= 2.0f * R || dist < 1e-7f)
        return;
    const glm::vec2 n = d / dist;
    // Pushed apart where they overlap (a substep can sink them a fraction of a mm into each other).
    const glm::vec2 fix = n * ((2.0f * R - dist) * 0.5f);
    a.pos -= fix;
    b.pos += fix;
    const float closing = glm::dot(a.vel - b.vel, n);
    if (closing <= 0.0f)
        return;
    const float jn = (1.0f + m_spec.ballRestitution) * 0.5f * closing; // per unit mass, equal balls
    a.vel -= n * jn;
    b.vel += n * jn;
    // Throw: the balls' surfaces rub at the contact (cut angle and english push the object ball off line).
    const glm::vec3 ra = v3(n * R), rb = v3(-n * R);
    const glm::vec2 ua = v2(v3(a.vel) + glm::cross(a.spin, ra)), ub = v2(v3(b.vel) + glm::cross(b.spin, rb));
    glm::vec2 slip = ua - ub;
    slip -= n * glm::dot(slip, n);
    const float s = glm::length(slip);
    if (s > 1e-5f) {
        const float p = std::min(m_spec.ballFriction * jn, s / 7.0f);
        const glm::vec2 dir = slip / s;
        a.vel -= dir * p;
        b.vel += dir * p;
        a.spin += glm::cross(ra, v3(-dir * p)) * (2.5f / (R * R));
        b.spin += glm::cross(rb, v3(dir * p)) * (2.5f / (R * R));
    }
    event(PoolEvent::Kind::BallBall, i, j, closing);
}

bool PoolTable::clearSpot(glm::vec2 p, int except) const
{
    const float R = m_spec.radius;
    if (std::abs(p.x) > m_spec.width * 0.5f - R || std::abs(p.y) > m_spec.length * 0.5f - R)
        return false;
    for (int i = 0; i < kBalls; ++i)
        if (i != except && m_balls[size_t(i)].onTable && glm::length(m_balls[size_t(i)].pos - p) < 2.0f * R + 0.001f)
            return false;
    return true;
}

void PoolTable::spot(int ball)
{
    PoolBall& b = m_balls[size_t(ball)];
    b = PoolBall{};
    glm::vec2 p = footSpot();
    // Straight back from the foot spot toward the foot rail; failing that, up toward the head.
    for (float y = p.y; y > -m_spec.length * 0.5f + m_spec.radius; y -= 0.002f)
        if (clearSpot({0.0f, y}, ball)) {
            b.pos = {0.0f, y};
            return;
        }
    for (float y = p.y; y < m_spec.length * 0.5f - m_spec.radius; y += 0.002f)
        if (clearSpot({0.0f, y}, ball)) {
            b.pos = {0.0f, y};
            return;
        }
    b.pos = p;
}

} // namespace sandbox::activities
