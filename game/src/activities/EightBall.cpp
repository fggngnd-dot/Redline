#include "activities/EightBall.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
bool solid(int b) { return b >= 1 && b <= 7; }
bool stripe(int b) { return b >= 9 && b <= 15; }
bool inGroup(PoolGroup g, int b) { return g == PoolGroup::Solids ? solid(b) : g == PoolGroup::Stripes ? stripe(b) : false; }

uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
float unit(uint32_t& s) // -1 .. 1
{
    s = hash(s + 0x9e3779b9u);
    return float(s & 0xFFFFu) / 32767.5f - 1.0f;
}

float angleOf(glm::vec2 d) { return std::atan2(-d.x, d.y); } // PoolShot's angle (0 = +y, counter-clockwise)

// Is the straight path from a to b (a ball of radius R travelling) clear of every ball but the two named?
bool pathClear(const PoolTable& t, glm::vec2 a, glm::vec2 b, int skipA, int skipB)
{
    const float R = t.spec().radius;
    const glm::vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    if (len2 < 1e-8f)
        return true;
    for (int i = 0; i < PoolTable::kBalls; ++i) {
        if (i == skipA || i == skipB || !t.balls()[size_t(i)].onTable)
            continue;
        const glm::vec2 p = t.balls()[size_t(i)].pos;
        const float u = std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f);
        if (glm::length(a + ab * u - p) < 2.0f * R * 0.98f)
            return false;
    }
    return true;
}
} // namespace

EightBall::EightBall() = default;

void EightBall::start(uint32_t seed, int breaker)
{
    m_seed = seed;
    m_breaker = breaker;
    m_table.rack(seed);
    m_turn = breaker;
    m_group = {PoolGroup::Open, PoolGroup::Open};
    m_inHand = false;
    m_break = true;
    m_winner = -1;
}

int EightBall::ballsLeft(int player) const
{
    const PoolGroup g = m_group[size_t(player)];
    if (g == PoolGroup::Open)
        return 7;
    int n = 0;
    for (int b = 1; b < PoolTable::kBalls; ++b)
        n += inGroup(g, b) && m_table.balls()[size_t(b)].onTable;
    return n;
}

bool EightBall::legalTarget(int player, int ball) const
{
    if (ball <= 0 || ball >= PoolTable::kBalls || !m_table.balls()[size_t(ball)].onTable)
        return false;
    const PoolGroup g = m_group[size_t(player)];
    if (m_break)
        return true;
    if (g == PoolGroup::Open)
        return ball != 8;
    if (ballsLeft(player) == 0)
        return ball == 8;
    return inGroup(g, ball);
}

bool EightBall::placeCueBall(glm::vec2 p)
{
    if (!m_table.clearSpot(p, 0))
        return false;
    PoolBall& c = m_table.balls()[0];
    c = PoolBall{};
    c.pos = p;
    return true;
}

void EightBall::shoot(const PoolShot& shot)
{
    for (int i = 0; i < PoolTable::kBalls; ++i)
        m_onBefore[size_t(i)] = m_table.balls()[size_t(i)].onTable;
    m_table.clearEvents();
    m_table.strike(shot);
    m_inHand = false;
}

void EightBall::settle(float maxSeconds)
{
    for (float t = 0.0f; t < maxSeconds; t += 0.05f)
        if (!m_table.step(0.05f))
            break;
}

PoolOutcome EightBall::judge(const PoolTable& after, int shooter, bool breakShot,
                             const std::array<bool, PoolTable::kBalls>& onBefore) const
{
    PoolOutcome o;
    std::vector<int> railed;
    bool railAfterHit = false;
    for (int i = 0; i < after.eventCount(); ++i) {
        const PoolEvent& e = after.events()[i];
        if (e.kind == PoolEvent::Kind::BallBall && o.firstHit < 0 && (e.a == 0 || e.b == 0))
            o.firstHit = e.a == 0 ? e.b : e.a;
        else if (e.kind == PoolEvent::Kind::Cushion) {
            if (o.firstHit >= 0)
                railAfterHit = true;
            if (e.a != 0 && std::find(railed.begin(), railed.end(), int(e.a)) == railed.end())
                railed.push_back(e.a);
        } else if (e.kind == PoolEvent::Kind::Pocket) {
            if (e.a == 0)
                o.scratch = true;
            else
                o.pocketed.push_back(e.a);
        }
    }
    const PoolGroup g = m_group[size_t(shooter)];
    const bool eightDown = std::find(o.pocketed.begin(), o.pocketed.end(), 8) != o.pocketed.end();
    if (breakShot) {
        o.legalBreak = !o.pocketed.empty() || railed.size() >= 4;
        o.foul = o.scratch;
        o.keepsTable = o.legalBreak && !o.foul && !o.pocketed.empty() &&
                       !(o.pocketed.size() == 1 && eightDown);
        o.call = !o.legalBreak ? "Illegal break: re-rack" : o.scratch ? "Scratch on the break" : eightDown ? "The 8 on the break: spotted"
                 : o.pocketed.empty() ? "Nothing down on the break" : "Good break";
        return o;
    }
    // Who's the 8 legal for: the shooter's seven were all down before this shot.
    int leftBefore = 0;
    for (int b = 1; b < PoolTable::kBalls; ++b)
        leftBefore += inGroup(g, b) && onBefore[size_t(b)];
    const bool onTheEight = g != PoolGroup::Open && leftBefore == 0;
    const bool rightFirst = o.firstHit > 0 && (onTheEight ? o.firstHit == 8 : g == PoolGroup::Open ? o.firstHit != 8 : inGroup(g, o.firstHit));
    if (o.scratch)
        o.call = "Foul: scratch";
    else if (o.firstHit < 0)
        o.call = "Foul: no ball hit";
    else if (!rightFirst)
        o.call = "Foul: wrong ball first";
    else if (!railAfterHit && o.pocketed.empty())
        o.call = "Foul: no rail after contact";
    o.foul = !o.call.empty();
    if (eightDown) {
        o.winner = onTheEight && !o.foul ? shooter : 1 - shooter;
        o.call = o.winner == shooter ? "The 8: game" : o.foul ? "Scratched on the 8: game over" : "The 8 went early: game over";
        return o;
    }
    if (o.foul)
        return o;
    bool own = false;
    for (int b : o.pocketed)
        own = own || g == PoolGroup::Open || inGroup(g, b);
    o.keepsTable = own;
    return o;
}

PoolOutcome EightBall::finishShot()
{
    const int shooter = m_turn;
    PoolOutcome o = judge(m_table, shooter, m_break, m_onBefore);
    if (m_break) {
        m_break = false;
        if (!o.legalBreak) { // re-racked, the other player breaks
            m_table.rack(m_seed = hash(m_seed));
            m_turn = 1 - shooter;
            m_break = true;
            return o;
        }
        if (!m_table.balls()[8].onTable)
            m_table.spot(8);
    } else if (o.winner >= 0) {
        m_winner = o.winner;
        return o;
    } else if (m_group[size_t(shooter)] == PoolGroup::Open && !o.foul && !o.pocketed.empty()) {
        // The first ball down after the break picks the groups.
        const bool s = solid(o.pocketed.front());
        m_group[size_t(shooter)] = s ? PoolGroup::Solids : PoolGroup::Stripes;
        m_group[size_t(1 - shooter)] = s ? PoolGroup::Stripes : PoolGroup::Solids;
        o.call = s ? "Solids" : "Stripes";
    }
    if (o.scratch) {
        PoolBall& c = m_table.balls()[0];
        c = PoolBall{};
        c.pos = {0.0f, m_table.spec().length * 0.25f + 0.12f};
        if (!m_table.clearSpot(c.pos, 0))
            for (float x = -0.4f; x <= 0.4f; x += 0.06f)
                if (m_table.clearSpot({x, c.pos.y}, 0)) {
                    c.pos.x = x;
                    break;
                }
    }
    if (o.foul) {
        m_inHand = true;
        m_turn = 1 - shooter;
    } else if (!o.keepsTable) {
        m_turn = 1 - shooter;
    }
    return o;
}

float EightBall::score(const PoolTable& before, const PoolShot& shot, int shooter) const
{
    // Plays it out on a copy: legal and own ball down is good, a foul bad, the 8 early terrible.
    PoolTable t = before;
    std::array<bool, PoolTable::kBalls> on{};
    for (int i = 0; i < PoolTable::kBalls; ++i)
        on[size_t(i)] = t.balls()[size_t(i)].onTable;
    t.clearEvents();
    t.strike(shot);
    for (float s = 0.0f; s < 12.0f; s += 0.05f)
        if (!t.step(0.05f))
            break;
    const PoolOutcome o = judge(t, shooter, m_break, on);
    if (o.winner >= 0)
        return o.winner == shooter ? 1000.0f : -1000.0f;
    float v = 0.0f;
    if (m_break)
        return float(o.pocketed.size()) * 5.0f + (o.scratch ? -20.0f : 0.0f);
    if (o.foul)
        v -= 40.0f;
    if (o.keepsTable)
        v += 30.0f + 5.0f * float(o.pocketed.size());
    // Shape: the cue ball ending up with a straight-ish look at another of ours.
    if (o.keepsTable && t.balls()[0].onTable) {
        const glm::vec2 cue = t.balls()[0].pos;
        float bestLook = 0.0f;
        for (int b = 1; b < PoolTable::kBalls; ++b) {
            const PoolBall& ob = t.balls()[size_t(b)];
            if (!ob.onTable || b == 8)
                continue;
            for (int p = 0; p < PoolTable::kPockets; ++p) {
                const glm::vec2 toPocket = glm::normalize(t.pocketAt(p) - ob.pos), toBall = glm::normalize(ob.pos - cue);
                bestLook = std::max(bestLook, glm::dot(toPocket, toBall));
            }
        }
        v += bestLook * 8.0f;
    }
    return v;
}

PoolShot EightBall::plan(float skill, uint32_t seed)
{
    const int me = m_turn;
    const float R = m_table.spec().radius;
    uint32_t rng = hash(seed ^ 0xB00Cu);
    if (m_break) {
        PoolShot s;
        s.speed = 5.5f + 2.0f * skill;
        s.angle = angleOf(m_table.footSpot() - m_table.balls()[0].pos);
        s.height = -0.1f;
        s.angle += unit(rng) * (1.0f - skill) * 0.01f;
        return s;
    }
    // Ball in hand: straight in on the easiest of ours, about a foot back.
    if (m_inHand) {
        float bestCut = -2.0f;
        glm::vec2 bestAt = m_table.balls()[0].pos;
        for (int b = 1; b < PoolTable::kBalls; ++b) {
            if (!legalTarget(me, b))
                continue;
            const glm::vec2 ob = m_table.balls()[size_t(b)].pos;
            for (int p = 0; p < PoolTable::kPockets; ++p) {
                const glm::vec2 dir = glm::normalize(m_table.pocketAt(p) - ob);
                const glm::vec2 at = ob - dir * 0.30f;
                if (!m_table.clearSpot(at, 0) || !pathClear(m_table, ob, m_table.pocketAt(p), b, -1) ||
                    !pathClear(m_table, at, ob - dir * 2.0f * R, 0, b))
                    continue;
                const float easy = -glm::length(m_table.pocketAt(p) - ob);
                if (easy > bestCut) {
                    bestCut = easy;
                    bestAt = at;
                }
            }
        }
        placeCueBall(bestAt);
    }
    const glm::vec2 cue = m_table.balls()[0].pos;
    PoolShot best;
    float bestScore = -1e9f;
    bool any = false;
    for (int b = 1; b < PoolTable::kBalls; ++b) {
        if (!legalTarget(me, b))
            continue;
        const glm::vec2 ob = m_table.balls()[size_t(b)].pos;
        for (int p = 0; p < PoolTable::kPockets; ++p) {
            const glm::vec2 toPocket = m_table.pocketAt(p) - ob;
            const glm::vec2 dir = glm::normalize(toPocket);
            const glm::vec2 ghost = ob - dir * (2.0f * R);
            const glm::vec2 line = ghost - cue;
            if (glm::length(line) < 1e-3f)
                continue;
            const float cut = std::acos(std::clamp(glm::dot(glm::normalize(line), dir), -1.0f, 1.0f));
            if (cut > 1.25f) // past ~72 degrees nobody makes it
                continue;
            if (!pathClear(m_table, cue, ghost, 0, b) || !pathClear(m_table, ob, m_table.pocketAt(p), b, 0))
                continue;
            const float dist = glm::length(line) + glm::length(toPocket);
            for (float speed : {0.9f + dist * 0.9f, 1.6f + dist * 1.3f})
                for (float height : {0.0f, -0.5f, 0.45f}) {
                    PoolShot s;
                    s.angle = angleOf(line);
                    s.speed = std::min(speed, 6.0f);
                    s.height = height;
                    const float v = score(m_table, s, me) - cut * 6.0f;
                    if (v > bestScore) {
                        bestScore = v;
                        best = s;
                        any = true;
                    }
                }
        }
    }
    if (!any) {
        // No shot: a safety, just a touch on one of ours into a cushion (no foul, no gift).
        for (int b = 1; b < PoolTable::kBalls; ++b) {
            if (!legalTarget(me, b))
                continue;
            const glm::vec2 ob = m_table.balls()[size_t(b)].pos;
            PoolShot s;
            s.angle = angleOf(ob - cue);
            s.speed = 1.2f + glm::length(ob - cue);
            const float v = score(m_table, s, me);
            if (v > bestScore) {
                bestScore = v;
                best = s;
                any = true;
            }
        }
    }
    // The wobble: a hustler is within a few hundredths of a degree, a drunk a degree or two.
    best.angle += unit(rng) * (1.0f - skill) * 0.022f + unit(rng) * 0.0015f;
    best.speed *= 1.0f + unit(rng) * (1.0f - skill) * 0.12f;
    return best;
}

} // namespace sandbox::activities
