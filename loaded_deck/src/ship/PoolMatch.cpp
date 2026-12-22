#include "PoolMatch.h"

#include <algorithm>

namespace deck {

void PoolMatch::start(uint32_t seed, int breaker)
{
    *this = PoolMatch{};
    m_table.rack(seed);
    m_table.balls()[0].on = false;
    m_phase = Phase::Aim;
    m_turn = breaker;
    m_racked = m_inHand = true;
}

void PoolMatch::concede(int who)
{
    if (!on())
        return;
    m_gaveUp = who;
    m_phase = Phase::Over;
    m_time = 0.0f;
}

int PoolMatch::winner() const
{
    if (m_gaveUp >= 0)
        return 1 - m_gaveUp;
    return score(0) == score(1) ? -1 : score(0) > score(1) ? 0 : 1;
}

glm::vec2 PoolMatch::behindString(glm::vec2 p)
{
    return glm::clamp(p, glm::vec2(-SeaPool::kWidth * 0.5f + SeaPool::kR, SeaPool::headSpot().y), glm::vec2(SeaPool::kWidth, SeaPool::kLength) * 0.5f - SeaPool::kR);
}

bool PoolMatch::place(glm::vec2 p)
{
    p = behindString(p);
    if (m_phase != Phase::Aim || !m_inHand || !m_table.clear(p))
        return false;
    m_table.balls()[0] = SeaBall{};
    m_table.balls()[0].pos = p;
    m_inHand = false;
    return true;
}

void PoolMatch::shoot(const SeaShot& s)
{
    if (m_phase != Phase::Aim || m_inHand || !m_table.balls()[0].on)
        return;
    m_table.strike(s);
    m_racked = m_scratch = false;
    m_stroke.clear();
    m_phase = Phase::Run;
    m_time = 0.0f;
}

void PoolMatch::pass(bool inHand)
{
    m_turn = 1 - m_turn;
    m_inHand = m_inHand || inHand;
    if (m_inHand)
        m_table.balls()[0].on = false;
    m_wait = 0.0f;
}

bool PoolMatch::settled() const // nothing left that could change who wins
{
    const int left = m_table.left();
    return left == 0 || std::abs(score(0) - score(1)) > left;
}

void PoolMatch::step(float dt, const glm::vec3& g)
{
    m_time += dt;
    if (!on())
        return;
    if (!m_racked) // the triangle holds them till the break
        m_table.step(dt, g);
    for (const SeaEvent& e : m_table.takeEvents()) {
        m_events.push_back(e);
        if (e.kind != SeaEvent::Kind::Pocket)
            continue;
        if (m_phase == Phase::Run) {
            if (e.ball)
                m_stroke.push_back(e.ball);
            else
                m_scratch = true;
        } else if (e.ball) {
            m_down[2].push_back(e.ball);
            m_call = "The sea takes the " + std::to_string(e.ball) + ".";
        } else {
            m_inHand = true;
            m_call = "The sea has the cue ball. Put it back.";
        }
    }
    if (m_phase == Phase::Aim) {
        if (settled()) {
            m_phase = Phase::Over;
            m_time = 0.0f;
        } else if ((m_wait += dt) > kClock) {
            m_call = "Time.";
            pass(false);
        }
        return;
    }
    // Not in its first moment, before the ball has got going.
    if (m_time < kStroke && !(m_time > 0.25f && m_table.still()))
        return;
    auto& to = m_down[m_scratch ? 2 : size_t(m_turn)];
    to.insert(to.end(), m_stroke.begin(), m_stroke.end());
    const int n = int(m_stroke.size());
    m_stroke.clear();
    m_time = m_wait = 0.0f;
    m_phase = settled() ? Phase::Over : Phase::Aim;
    if (m_phase == Phase::Over)
        return;
    if (m_scratch) {
        m_call = n ? std::string("Scratch. The sea keeps ") + (n == 1 ? "that ball." : "those balls.") : "Scratch.";
        pass(true);
    } else if (!n)
        pass(false);
}

} // namespace deck
