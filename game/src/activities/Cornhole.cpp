#include "activities/Cornhole.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
constexpr float kG = 9.81f;
constexpr float kBagThick = 0.03f; // a filled bag lies about an inch thick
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

float CornholeBoard::slope() const { return std::asin((m_spec.backHeight - m_spec.frontHeight) / m_spec.boardLength); }

float CornholeBoard::deckHeight(float s) const { return m_spec.frontHeight + s * std::sin(slope()); }

glm::vec3 CornholeBoard::deckToWorld(glm::vec2 d) const
{
    return {d.x, deckHeight(d.y), m_spec.distance + d.y * std::cos(slope())};
}

glm::vec3 CornholeBoard::launchFor(const CornholeThrow& t) const
{
    const glm::vec3 from(t.release, m_spec.releaseHeight, 0.0f);
    const glm::vec3 to = deckToWorld({t.x, t.s}) + glm::vec3(0.0f, kBagThick * 0.5f, 0.0f);
    const glm::vec2 flat(to.x - from.x, to.z - from.z);
    const float d = glm::length(flat), dy = to.y - from.y, a = t.arc;
    const float denom = 2.0f * std::cos(a) * std::cos(a) * (d * std::tan(a) - dy);
    float v = denom > 1e-4f ? std::sqrt(kG * d * d / denom) : 12.0f;
    const glm::vec2 dir = flat / std::max(d, 1e-4f);
    auto velocity = [&](float sp) { return glm::vec3(dir.x * sp * std::cos(a), sp * std::sin(a), dir.y * sp * std::cos(a)); };
    // Air drag takes a little off over 8 m: put it back, the way a thrower's arm learns to: fly it, see
    // how far short it comes down at the target's height, throw a touch harder.
    for (int it = 0; it < 4; ++it) {
        glm::vec3 p = from, vel = velocity(v);
        const float h = 0.002f;
        for (int k = 0; k < 4000; ++k) {
            vel += glm::vec3(0.0f, -kG, 0.0f) * h - vel * (m_spec.drag * glm::length(vel) * h);
            p += vel * h;
            if (vel.y < 0.0f && p.y <= to.y)
                break;
        }
        const float got = glm::length(glm::vec2(p.x - from.x, p.z - from.z));
        if (got < 1e-3f)
            break;
        v *= std::sqrt(d / got);
    }
    return velocity(v);
}

void CornholeBoard::toss(int player, const CornholeThrow& t)
{
    Bag b;
    b.player = player;
    b.slick = t.slick;
    b.pos = {t.release, m_spec.releaseHeight, 0.0f};
    b.v = launchFor(t);
    b.state = Bag::State::Flying;
    m_bags.push_back(b);
}

bool CornholeBoard::moving() const
{
    for (const Bag& b : m_bags)
        if (b.state == Bag::State::Flying || b.state == Bag::State::Sliding)
            return true;
    return false;
}

void CornholeBoard::land(Bag& b, std::vector<CornholeEvent>* ev)
{
    const float th = slope();
    const glm::vec3 along(0.0f, std::sin(th), std::cos(th));
    const float s = (b.pos.z - m_spec.distance) / std::cos(th);
    b.deck = {b.pos.x, s};
    // Straight in: the bag's middle over the hole, it folds through (a 6" bag in a 6" hole).
    if (glm::length(b.deck - hole()) < m_spec.holeRadius * 0.8f) {
        b.state = Bag::State::InHole;
        if (ev)
            ev->push_back({CornholeEvent::Hole, b.pos, glm::length(b.v)});
        return;
    }
    const float into = -glm::dot(b.v, glm::vec3(0.0f, std::cos(th), -std::sin(th)));
    b.vel = glm::vec2(b.v.x, glm::dot(b.v, along)) * m_spec.landKeep;
    b.state = Bag::State::Sliding;
    if (ev)
        ev->push_back({CornholeEvent::Land, b.pos, std::max(0.0f, into)});
}

void CornholeBoard::step(float dt, std::vector<CornholeEvent>* ev)
{
    const float th = slope(), half = m_spec.boardWidth * 0.5f, L = m_spec.boardLength, r = m_spec.bagSize * 0.5f;
    const int sub = std::max(1, int(std::ceil(dt / 0.002f)));
    const float h = dt / float(sub);
    for (int k = 0; k < sub; ++k) {
        for (Bag& b : m_bags) {
            if (b.state == Bag::State::Flying) {
                b.v += glm::vec3(0.0f, -kG, 0.0f) * h - b.v * (m_spec.drag * glm::length(b.v) * h);
                b.pos += b.v * h;
                const float s = (b.pos.z - m_spec.distance) / std::cos(th);
                const bool over = std::abs(b.pos.x) <= half + r * 0.3f && s >= 0.0f && s <= L;
                if (over && b.pos.y - kBagThick * 0.5f <= deckHeight(s)) {
                    // Onto another bag already there? It lands on it and knocks it on (handled as a deck hit).
                    land(b, ev);
                } else if (!over && b.pos.y <= kBagThick * 0.5f) {
                    b.state = Bag::State::Dead; // the ground first: off it comes
                    if (ev)
                        ev->push_back({CornholeEvent::Ground, b.pos, glm::length(b.v)});
                } else if (b.pos.z > m_spec.distance - 0.02f && s < 0.0f && b.pos.y < m_spec.frontHeight && std::abs(b.pos.x) < half) {
                    b.state = Bag::State::Dead; // into the board's front face
                    if (ev)
                        ev->push_back({CornholeEvent::Thud, b.pos, glm::length(b.v)});
                }
                continue;
            }
            if (b.state != Bag::State::Sliding)
                continue;
            const float mu = b.slick ? m_spec.slickFriction : m_spec.stickyFriction;
            const float sp = glm::length(b.vel);
            glm::vec2 a(0.0f, -kG * std::sin(th));
            if (sp > 1e-4f)
                a -= b.vel / sp * (mu * kG * std::cos(th));
            if (sp < 0.02f && mu > std::tan(th)) {
                b.vel = {0.0f, 0.0f};
                b.state = Bag::State::Resting;
                continue;
            }
            b.vel += a * h;
            b.deck += b.vel * h;
            if (glm::length(b.deck - hole()) < m_spec.holeRadius * 0.7f) {
                b.state = Bag::State::InHole; // slid over the lip and down
                if (ev)
                    ev->push_back({CornholeEvent::Hole, deckToWorld(b.deck), sp});
            } else if (std::abs(b.deck.x) > half + r * 0.5f || b.deck.y > L + r * 0.5f || b.deck.y < -r * 0.5f) {
                b.state = Bag::State::Dead; // off the deck: hanging more than half over, it tips off
                if (ev)
                    ev->push_back({CornholeEvent::Ground, deckToWorld(b.deck), sp});
            }
        }
        // Bags on the deck shove each other: soft, almost dead hits (the pellets again).
        for (size_t i = 0; i < m_bags.size(); ++i)
            for (size_t j = i + 1; j < m_bags.size(); ++j) {
                Bag &p = m_bags[i], &q = m_bags[j];
                const bool pOn = p.state == Bag::State::Sliding || p.state == Bag::State::Resting;
                const bool qOn = q.state == Bag::State::Sliding || q.state == Bag::State::Resting;
                if (!pOn || !qOn || (p.state == Bag::State::Resting && q.state == Bag::State::Resting))
                    continue;
                const glm::vec2 d = q.deck - p.deck;
                const float dist = glm::length(d);
                if (dist >= 2.0f * r || dist < 1e-5f)
                    continue;
                const glm::vec2 n = d / dist;
                const float closing = glm::dot(p.vel - q.vel, n);
                p.deck -= n * ((2.0f * r - dist) * 0.5f);
                q.deck += n * ((2.0f * r - dist) * 0.5f);
                if (closing <= 0.0f)
                    continue;
                const float j0 = 0.5f * (1.0f + 0.15f) * closing;
                p.vel -= n * j0;
                q.vel += n * j0;
                p.state = q.state = Bag::State::Sliding;
                if (ev)
                    ev->push_back({CornholeEvent::Thud, deckToWorld((p.deck + q.deck) * 0.5f), closing});
            }
    }
}

void CornholeBoard::settle(float maxTime)
{
    for (float t = 0.0f; t < maxTime && moving(); t += 0.02f)
        step(0.02f);
}

int CornholeBoard::pointsOf(const Bag& b) const
{
    if (b.state == Bag::State::InHole)
        return 3;
    if (b.state == Bag::State::Resting || b.state == Bag::State::Sliding)
        return 1;
    return 0;
}

void CornholeBoard::inningScore(int& player, int& points) const
{
    int pts[2] = {0, 0};
    for (const Bag& b : m_bags)
        pts[b.player] += pointsOf(b);
    player = pts[0] == pts[1] ? -1 : pts[0] > pts[1] ? 0 : 1;
    points = std::abs(pts[0] - pts[1]);
}

void CornholeGame::start(int first)
{
    m_board.clear();
    m_score = {0, 0};
    m_left = {kPerSide, kPerSide};
    m_turn = m_first = first;
    m_inning = 0;
    m_winner = -1;
}

std::string CornholeGame::afterThrow()
{
    --m_left[size_t(m_turn)];
    m_turn = 1 - m_turn;
    if (m_left[size_t(m_turn)] == 0)
        m_turn = 1 - m_turn;
    if (!inningDone())
        return {};
    int who = -1, pts = 0;
    m_board.inningScore(who, pts);
    std::string said = "A wash.";
    if (who >= 0) {
        m_score[size_t(who)] += pts;
        m_first = who; // whoever scored throws first next inning
        said = std::string(who == 0 ? "Teo" : "They") + " +" + std::to_string(pts);
    }
    if (m_score[0] >= kTarget || m_score[1] >= kTarget)
        m_winner = m_score[0] > m_score[1] ? 0 : 1;
    return said;
}

void CornholeGame::nextInning()
{
    m_board.clear();
    m_left = {kPerSide, kPerSide};
    m_turn = m_first;
    ++m_inning;
}

CornholeThrow CornholeGame::wobble(CornholeThrow t, float skill, uint32_t seed)
{
    const float k = 1.0f - std::clamp(skill, 0.0f, 1.0f);
    // Landing error: a league thrower lands within a few inches, a beginner anywhere on the board or off it.
    t.x += normal(seed) * (0.03f + 0.12f * k);
    t.s += normal(seed) * (0.05f + 0.3f * k);
    t.arc += normal(seed) * (0.01f + 0.05f * k);
    return t;
}

CornholeThrow CornholeGame::plan(float skill, uint32_t seed) const
{
    const int me = m_turn, them = 1 - me;
    const glm::vec2 hole = m_board.hole();
    std::vector<CornholeThrow> cands;
    for (float x : {-0.06f, 0.0f, 0.06f})
        for (float d : {0.2f, 0.3f, 0.4f, 0.55f})
            cands.push_back({x, hole.y - d, 0.62f, true});
    cands.push_back({0.0f, hole.y, 1.0f, true});  // airmail
    cands.push_back({0.0f, hole.y, 1.15f, true}); // a higher lob
    for (const Bag& b : m_board.bags())
        if (b.state == Bag::State::Resting) // a push: land just behind it and drive it on (or a blocker's knocked away)
            cands.push_back({b.deck.x, b.deck.y - 0.22f, 0.5f, true});
    auto value = [&](const CornholeBoard& b) {
        int who = -1, pts = 0;
        b.inningScore(who, pts);
        return who == me ? float(pts) : who == them ? -float(pts) : 0.0f;
    };
    uint32_t s = seed;
    float bestV = -1e9f;
    CornholeThrow best = cands.front();
    for (const CornholeThrow& c : cands) {
        float total = 0.0f;
        for (int k = 0; k < 4; ++k) {
            CornholeBoard b = m_board;
            b.toss(me, wobble(c, skill, s = mix(s)));
            b.settle();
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
