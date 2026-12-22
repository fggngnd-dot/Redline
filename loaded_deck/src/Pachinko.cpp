#include "Pachinko.h"

#include <algorithm>

namespace deck {
namespace {
constexpr float kTick = 1.0f / 2400.0f;
constexpr int kGrid = 20;
constexpr float kDown = kG * 0.985f; // the board leans back a few degrees
glm::vec2 polar(float a, float r) { return {std::cos(a) * r, std::sin(a) * r}; }
int square(float x) { return std::clamp(int((x / Pachinko::kField * 0.5f + 0.5f) * float(kGrid)), 0, kGrid - 1); }
} // namespace

Pachinko::Pachinko(uint64_t seed, float loose) : m_rng(seed), m_loose(loose)
{
    // The hammer never leaves two nails quite alike.
    auto nail = [&](float x, float y) { m_nails.push_back({x + m_rng.range(-0.00025f, 0.00025f), y + m_rng.range(-0.00025f, 0.00025f)}); };
    auto both = [&](float x, float y) { nail(x, y); nail(-x, y); };
    auto row = [&](glm::vec2 a, glm::vec2 b, int n) { // and its mirror
        for (int i = 0; i < n; ++i) {
            const glm::vec2 p = glm::mix(a, b, n > 1 ? float(i) / float(n - 1) : 0.0f);
            both(p.x, p.y);
        }
    };
    // A pocket, the life nails over it and the ones that keep its sides.
    auto pocket = [&](float x, float y, bool tulip, float ease) {
        Pocket p{{x, y}, tulip};
        p.petal = 0.0105f + 0.0022f * loose;
        p.gap = std::max(0.01105f, 0.0115f + 0.0006f * ease + 0.0016f * loose + m_rng.range(-0.0002f, 0.0002f));
        m_pockets.push_back(p);
        const float h = p.gap * 0.5f + kNail, over = 0.010f; // so close that nothing slips in from the side, but over an open petal
        m_nails.push_back({x - h, y + over});
        m_nails.push_back({x + h, y + over});
        nail(x, y + 0.0232f + 0.0016f * loose); // and one to part the stream, close on a tight machine
    };
    // Heaven nails, four pairs under the crown of the rail.
    for (float x : {-0.045f, -0.030f, -0.015f, 0.0f, 0.015f, 0.030f, 0.045f})
        nail(x, 0.154f - 0.10f * x * x / 0.036f);
    pocket(0.0f, 0.112f, false, -0.6f);
    // The slanting eights: down and out, then the windmills.
    row({0.052f, 0.136f}, {0.088f, 0.112f}, 5);
    row({0.030f, 0.112f}, {0.056f, 0.090f}, 4);
    row({0.108f, 0.122f}, {0.132f, 0.086f}, 5);
    for (float x : {-0.074f, 0.074f})
        m_mills.push_back({{x, 0.072f}});
    // The armour nails down both flanks, in steps.
    row({0.150f, 0.060f}, {0.158f, 0.012f}, 5);
    row({0.108f, 0.062f}, {0.124f, 0.044f}, 3);
    // Tulips in the shoulders.
    pocket(-0.098f, 0.008f, true, 0.0f);
    pocket(0.098f, 0.008f, true, 0.0f);
    row({0.128f, 0.016f}, {0.138f, -0.010f}, 3);
    row({0.082f, 0.034f}, {0.114f, 0.034f}, 2);
    // The skirt: two rows closing on the middle.
    row({0.058f, 0.044f}, {0.034f, 0.016f}, 5);
    nail(0.0f, 0.066f);
    row({0.012f, 0.058f}, {0.030f, 0.046f}, 2);
    nail(0.0f, 0.022f);
    row({0.017f, 0.010f}, {0.017f, 0.010f}, 1);
    pocket(0.0f, -0.022f, true, 0.2f);
    // Below: a field to scatter what's left, and two low pockets.
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i) {
            const float x = 0.034f + 0.029f * float(i) + (j % 2 ? 0.0145f : 0.0f), y = -0.034f - 0.021f * float(j);
            if (glm::length(glm::vec2(x, y)) < kField - kLane - 0.020f && !(std::abs(x - 0.070f) < 0.024f && y < -0.070f))
                both(x, y);
        }
    pocket(-0.070f, -0.098f, false, -0.2f);
    pocket(0.070f, -0.098f, false, -0.2f);
    pocket(0.0f, -0.100f, false, -0.5f);
    m_grid.resize(size_t(kGrid * kGrid));
    for (size_t i = 0; i < m_nails.size(); ++i) {
        const float r = kBall + kNail + 0.002f;
        for (int x = square(m_nails[i].x - r); x <= square(m_nails[i].x + r); ++x)
            for (int y = square(m_nails[i].y - r); y <= square(m_nails[i].y + r); ++y)
                m_grid[size_t(y * kGrid + x)].push_back(int(i));
    }
}

bool Pachinko::shoot(float power)
{
    if (m_since < kEvery)
        return false;
    m_since = 0.0f;
    // A spring and a thumb: the same pull never gives quite the same speed.
    const float speed = glm::mix(2.05f, 3.05f, std::clamp(power, 0.0f, 1.0f)) * (1.0f + 0.006f * (m_rng.unit() + m_rng.unit() + m_rng.unit() - 1.5f));
    const float a = kRailFrom - 0.06f;
    m_balls.push_back({polar(a, kField - kBall - 0.0002f), glm::vec2(std::sin(a), -std::cos(a)) * speed}); // clockwise
    return true;
}

bool Pachinko::bounce(Ball& b, glm::vec2 centre, float radius, float restitution, float* tangent)
{
    const glm::vec2 d = b.at - centre;
    const float reach = kBall + radius, l2 = glm::dot(d, d);
    if (l2 >= reach * reach || l2 < 1e-12f)
        return false;
    const float l = std::sqrt(l2);
    const glm::vec2 n = d / l, t{-n.y, n.x};
    b.at = centre + n * reach;
    const float in = glm::dot(b.v, n);
    if (in >= 0.0f)
        return false;
    const float push = -(1.0f + (in < -0.05f ? restitution : 0.0f)) * in;
    b.v += n * push;
    // Coulomb friction at the point that touches, on a solid sphere.
    const float slip = glm::dot(b.v, t) - b.spin * kBall - (tangent ? *tangent : 0.0f);
    const float grip = std::clamp(-slip * 2.0f / 7.0f, -0.16f * push, 0.16f * push);
    b.v += t * grip;
    b.spin -= grip * 2.5f / kBall;
    if (tangent)
        *tangent = -grip;
    return in < -0.12f;
}

void Pachinko::tick(float dt)
{
    for (Windmill& w : m_mills) {
        w.angle += w.rate * dt;
        w.rate *= std::exp(-1.1f * dt);
    }
    for (size_t i = 0; i < m_balls.size();) {
        Ball& b = m_balls[i];
        b.v.y -= kDown * dt;
        b.v -= b.v * (0.05f * dt); // the glass and the board
        const glm::vec2 was = b.at;
        b.at += b.v * dt;
        const float r = glm::length(b.at), a = wrapTau(std::atan2(b.at.y, b.at.x));
        auto hit = [&](What w) { m_events.push_back({w, b.at, glm::length(b.v)}); };
        // The outer rail, from inside.
        if (r > kField - kBall) {
            const glm::vec2 n = -b.at / r, t{-n.y, n.x};
            b.at = -n * (kField - kBall);
            const float in = glm::dot(b.v, n);
            if (in < 0.0f) {
                b.v -= n * in * (in < -0.3f ? 1.4f : 1.0f);
                const float slip = glm::dot(b.v, t) - b.spin * kBall, grip = std::clamp(-slip * 2.0f / 7.0f, 0.10f * in, -0.10f * in);
                b.v += t * grip;
                b.spin -= grip * 2.5f / kBall;
                if (in < -0.3f)
                    hit(What::Glass);
            }
        }
        // The rubber at the end of the crown throws a hard shot back.
        if (const glm::vec2 stop = polar(kStop, kField - 0.007f); bounce(b, stop, 0.005f, 0.45f))
            hit(What::Glass);
        // The inner rail, a strip as thin as its wire.
        if (a > kRailTo && a < kRailFrom) {
            const float rail = kField - kLane, d = r - rail;
            const float side = b.rail ? 1.0f : -1.0f;
            if (d * side < kBall) {
                const glm::vec2 n = b.at / r * side;
                b.at += n * (kBall - d * side);
                if (const float in = glm::dot(b.v, n); in < 0.0f)
                    b.v -= n * in * 1.3f;
            }
        } else
            bounce(b, polar(kRailTo, kField - kLane), 0.0006f, 0.4f);
        if (b.rail && a < kRailTo - 0.05f)
            b.rail = false;
        if (b.rail && a > kRailFrom && a < 4.6f) { // too soft: it rolls back to your hand
            m_events.push_back({What::Back, b.at, 0.0f});
            m_balls.erase(m_balls.begin() + std::ptrdiff_t(i));
            continue;
        }
        for (int n : m_grid[size_t(square(b.at.y) * kGrid + square(b.at.x))])
            if (bounce(b, m_nails[size_t(n)], kNail, 0.52f))
                hit(What::Nail);
        for (Windmill& w : m_mills) {
            float rim = w.rate * 0.0085f;
            const float before = rim;
            const glm::vec2 d = b.at - w.at;
            if (glm::dot(d, d) < 0.02f * 0.02f) {
                rim = -rim; // its rim runs the other way from the ball's tangent
                const bool knocked = bounce(b, w.at, 0.0085f, 0.35f, &rim);
                if (rim != -before)
                    w.rate += -rim / 0.0085f * 1.8f;
                w.rate = std::clamp(w.rate, -90.0f, 90.0f);
                if (knocked)
                    hit(What::Mill);
            }
        }
        for (size_t o = i + 1; o < m_balls.size(); ++o) { // steel on steel
            Ball& q = m_balls[o];
            const glm::vec2 d = q.at - b.at;
            const float l = glm::length(d);
            if (l < 2.0f * kBall && l > 1e-6f) {
                const glm::vec2 n = d / l;
                const float over = kBall - l * 0.5f, in = glm::dot(q.v - b.v, n);
                b.at -= n * over;
                q.at += n * over;
                if (in < 0.0f) {
                    b.v += n * in * 0.95f;
                    q.v -= n * in * 0.95f;
                }
            }
        }
        bool gone = false;
        for (size_t p = 0; p < m_pockets.size() && !gone; ++p) {
            Pocket& k = m_pockets[p];
            const float edge = k.half();
            if (was.y > k.at.y && b.at.y <= k.at.y && std::abs(b.at.x - k.at.x) < edge) {
                m_events.push_back({What::Pocket, k.at, glm::length(b.v), int(p)});
                ++k.won;
                if (k.tulip)
                    k.open = !k.open;
                gone = true;
            } else // its lips
                for (float s : {-1.0f, 1.0f})
                    bounce(b, k.at + glm::vec2(s * (edge + 0.0012f), 0.0f), 0.0012f, 0.35f);
        }
        if (!gone && !b.rail && b.at.y < -0.158f) { // the hole at the bottom
            m_events.push_back({What::Lost, b.at, 0.0f});
            gone = true;
        }
        // Balanced on two nails: the man behind thumps the machine.
        b.still = glm::length(b.v) < 0.02f ? b.still + dt : 0.0f;
        if (b.still > 0.7f) {
            b.v = {m_rng.range(-0.25f, 0.25f), 0.2f};
            b.still = 0.0f;
        }
        if (gone)
            m_balls.erase(m_balls.begin() + std::ptrdiff_t(i));
        else
            ++i;
    }
}

void Pachinko::step(float dt)
{
    m_since += dt;
    m_left = std::min(m_left + dt, 0.1f);
    for (; m_left >= kTick; m_left -= kTick)
        tick(kTick);
}

} // namespace deck
