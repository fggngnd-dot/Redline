#include "activities/Shuffleboard.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
constexpr float kG = 9.81f;
uint32_t mix(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
float unit(uint32_t& s) { return float((s = mix(s + 0x9e3779b9u)) >> 8) / 16777216.0f; }
float normal(uint32_t& s)
{
    const float u = std::max(unit(s), 1e-6f), v = unit(s);
    return std::sqrt(-2.0f * std::log(u)) * std::cos(6.2831853f * v);
}
} // namespace

void ShuffleBoard::shoot(int player, const ShuffleShot& shot)
{
    Weight w;
    w.player = player;
    w.live = w.moving = true;
    const float lane = m_spec.width * 0.5f - m_spec.radius;
    w.p = {std::clamp(shot.x, -lane, lane), m_spec.releaseY};
    w.v = shot.speed * glm::vec2(std::sin(shot.angle), std::cos(shot.angle));
    m_weights.push_back(w);
}

bool ShuffleBoard::moving() const
{
    for (const Weight& w : m_weights)
        if (w.live && w.moving)
            return true;
    return false;
}

float ShuffleBoard::speedFor(float y) const
{
    return std::sqrt(2.0f * m_spec.friction * kG * std::max(y - m_spec.releaseY, 0.0f));
}

void ShuffleBoard::step(float dt, std::vector<ShuffleEvent>* events)
{
    const float decel = m_spec.friction * kG, half = m_spec.width * 0.5f, R = m_spec.radius;
    // The crown: a parabola, so the slope (and the pull outward) grows with the distance from the middle.
    const float crownPull = kG * 8.0f * m_spec.crown / (m_spec.width * m_spec.width);
    int sub = std::max(1, int(std::ceil(dt / 0.002f))); // 2 ms: a weight moves <5 mm a substep
    const float h = dt / float(sub);
    for (int k = 0; k < sub; ++k) {
        for (Weight& w : m_weights) {
            if (!w.live || !w.moving)
                continue;
            const float sp = glm::length(w.v);
            if (sp <= decel * h) {
                w.v = {0.0f, 0.0f};
                w.moving = false;
                if (events)
                    events->push_back({ShuffleEvent::Stop, w.p, 0.0f});
                continue;
            }
            w.v -= w.v / sp * (decel * h);
            w.v.x += crownPull * w.p.x * h;
            w.p += w.v * h;
            // Over the side into the gutter, or off the far end into the alley (a hanger's centre is still on).
            if (std::abs(w.p.x) > half || w.p.y > m_spec.length || w.p.y < 0.0f) {
                w.live = w.moving = false;
                if (events)
                    events->push_back({ShuffleEvent::Drop, w.p, sp});
            }
        }
        // Weight on weight: equal discs, a near-elastic hit along the line of centres.
        for (size_t i = 0; i < m_weights.size(); ++i)
            for (size_t j = i + 1; j < m_weights.size(); ++j) {
                Weight &a = m_weights[i], &b = m_weights[j];
                if (!a.live || !b.live || (!a.moving && !b.moving))
                    continue;
                const glm::vec2 d = b.p - a.p;
                const float dist = glm::length(d);
                if (dist >= 2.0f * R || dist < 1e-6f)
                    continue;
                const glm::vec2 n = d / dist;
                const float closing = glm::dot(a.v - b.v, n);
                const float push = (2.0f * R - dist) * 0.5f;
                a.p -= n * push;
                b.p += n * push;
                if (closing <= 0.0f)
                    continue;
                const float j0 = 0.5f * (1.0f + m_spec.restitution) * closing;
                a.v -= n * j0;
                b.v += n * j0;
                a.moving = b.moving = true;
                if (events)
                    events->push_back({ShuffleEvent::Clack, (a.p + b.p) * 0.5f, closing});
            }
    }
}

void ShuffleBoard::settle(float maxTime)
{
    for (float t = 0.0f; t < maxTime && moving(); t += 0.02f)
        step(0.02f);
}

void ShuffleBoard::sweepShort()
{
    const float line = m_spec.length - m_spec.foul;
    for (Weight& w : m_weights)
        if (w.live && w.p.y + m_spec.radius < line)
            w.live = false;
}

int ShuffleBoard::zoneOf(const Weight& w) const
{
    if (!w.live)
        return 0;
    const float L = m_spec.length, R = m_spec.radius, back = w.p.y - R;
    if (w.p.y + R > L)
        return 4; // hanging over the end
    if (back >= L - m_spec.line3)
        return 3;
    if (back >= L - m_spec.line2)
        return 2;
    if (back >= L - m_spec.foul)
        return 1;
    return 0;
}

void ShuffleBoard::roundScore(int& player, int& points) const
{
    float best[2] = {-1.0f, -1.0f};
    for (const Weight& w : m_weights)
        if (w.live)
            best[w.player] = std::max(best[w.player], w.p.y);
    player = -1;
    points = 0;
    if (best[0] < 0.0f && best[1] < 0.0f)
        return;
    player = best[0] > best[1] ? 0 : 1;
    for (const Weight& w : m_weights)
        if (w.live && w.player == player && w.p.y > best[1 - player])
            points += zoneOf(w);
    if (points == 0)
        player = -1;
}

void ShuffleGame::start(int firstShooter)
{
    m_board.clear();
    m_score = {0, 0};
    m_left = {kPerSide, kPerSide};
    m_turn = m_first = firstShooter;
    m_round = 0;
    m_winner = -1;
}

bool ShuffleGame::hammer(int p) const { return p != m_first; }

void ShuffleGame::nextRound()
{
    m_board.clear();
    m_left = {kPerSide, kPerSide};
    m_turn = m_first;
    ++m_round;
}

std::string ShuffleGame::afterShot()
{
    m_board.sweepShort();
    --m_left[size_t(m_turn)];
    m_turn = 1 - m_turn;
    if (m_left[size_t(m_turn)] == 0)
        m_turn = 1 - m_turn;
    if (!roundDone())
        return {};
    int who = -1, pts = 0;
    m_board.roundScore(who, pts);
    std::string said;
    if (who >= 0) {
        m_score[size_t(who)] += pts;
        m_first = who; // the scorer shoots first; the other has the hammer
        said = std::string(who == 0 ? "Teo" : "House") + " scores " + std::to_string(pts);
    } else {
        said = "Nobody scores. Hammer stays.";
    }
    if (m_score[0] >= kTarget || m_score[1] >= kTarget)
        m_winner = m_score[0] >= kTarget ? 0 : 1;
    return said;
}

ShuffleShot ShuffleGame::wobble(ShuffleShot s, float skill, uint32_t seed)
{
    const float k = 1.0f - std::clamp(skill, 0.0f, 1.0f);
    // A good shooter holds speed to ~1% (a few inches over 20 ft), a poor one to ~7%.
    s.speed *= 1.0f + normal(seed) * (0.008f + 0.07f * k);
    s.angle += normal(seed) * (0.0015f + 0.008f * k);
    s.x += normal(seed) * (0.004f + 0.02f * k);
    return s;
}

ShuffleShot ShuffleGame::plan(float skill, uint32_t seed) const
{
    const ShuffleSpec& sp = m_board.spec();
    const int me = m_turn, them = 1 - me;
    const bool lastShot = m_left[size_t(them)] == 0 && m_left[size_t(me)] == 1;
    // Candidates: lag to spots in the scoring end down several lanes; hit each of the opponent's
    // weights (a firm knock to clear it); a soft tap to push one of ours into the 3s.
    std::vector<ShuffleShot> cands;
    const float lanes[] = {-0.17f, -0.09f, 0.0f, 0.09f, 0.17f};
    const float ends[] = {sp.length - 0.03f, sp.length - 0.08f, sp.length - 0.2f, sp.length - 0.5f};
    for (float lx : lanes)
        for (float y : ends)
            cands.push_back({lx, 0.0f, m_board.speedFor(y)});
    for (const Weight& w : m_board.weights()) {
        if (!w.live)
            continue;
        const glm::vec2 from(w.p.x * 0.3f, sp.releaseY);
        const glm::vec2 d = w.p - from;
        const float ang = std::atan2(d.x, d.y);
        if (w.player == them)
            for (float extra : {0.6f, 1.2f})
                cands.push_back({from.x, ang, m_board.speedFor(w.p.y) + extra});
        else
            cands.push_back({from.x, ang, m_board.speedFor(w.p.y) + 0.12f});
    }
    // Judge each by sliding it (and a couple of wobbled copies) to rest on a copy of the board.
    auto value = [&](const ShuffleBoard& b) {
        int who = -1, pts = 0;
        b.roundScore(who, pts);
        float v = who == me ? float(pts) : who == them ? -float(pts) : 0.0f;
        // Short of the last shot, a weight in the 3s is worth less if it's left open to be knocked off.
        if (!lastShot)
            v *= 0.7f;
        return v;
    };
    uint32_t s = seed;
    float bestV = -1e9f;
    ShuffleShot best = cands.front();
    for (const ShuffleShot& c : cands) {
        float total = 0.0f;
        for (int k = 0; k < 2; ++k) {
            ShuffleBoard b = m_board;
            b.shoot(me, k == 0 ? c : wobble(c, std::max(skill, 0.6f), s = mix(s)));
            b.settle();
            b.sweepShort();
            total += value(b);
        }
        if (total > bestV) {
            bestV = total;
            best = c;
        }
    }
    return best;
}

} // namespace sandbox::activities
