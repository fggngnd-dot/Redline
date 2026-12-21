#include "activities/Darts.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
constexpr float kPi = 3.14159265f;
const int kOrder[20] = {20, 1, 18, 4, 13, 6, 10, 15, 2, 17, 3, 19, 7, 16, 8, 11, 14, 9, 12, 5};
// Ring radii (m), WDF/BDO.
constexpr float kBull = 0.00635f, kOuterBull = 0.0159f, kTrebleIn = 0.099f, kTrebleOut = 0.107f, kDoubleIn = 0.162f,
                kDoubleOut = 0.170f;

uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
} // namespace

std::string DartHit::name() const
{
    if (number == 0)
        return "Miss";
    if (number == 25)
        return multiplier == 2 ? "Bull" : "25";
    return (multiplier == 3 ? "T" : multiplier == 2 ? "D" : "") + std::to_string(number);
}

DartHit scoreAt(glm::vec2 p)
{
    const float r = glm::length(p);
    DartHit h;
    if (r <= kBull)
        return {25, 2};
    if (r <= kOuterBull)
        return {25, 1};
    if (r > kDoubleOut)
        return h;
    // Clockwise from the top, each bed 18 degrees, 20 centred straight up.
    float a = std::atan2(p.x, p.y) * 180.0f / kPi; // 0 = up, clockwise positive
    if (a < 0.0f)
        a += 360.0f;
    const int seg = int(std::floor((a + 9.0f) / 18.0f)) % 20;
    h.number = kOrder[seg];
    h.multiplier = r >= kDoubleIn ? 2 : (r >= kTrebleIn && r <= kTrebleOut) ? 3 : 1;
    return h;
}

glm::vec2 aimPoint(int number, int multiplier)
{
    if (number == 25)
        return glm::vec2(0.0f);
    int seg = 0;
    for (int i = 0; i < 20; ++i)
        if (kOrder[i] == number)
            seg = i;
    const float r = multiplier == 3 ? (kTrebleIn + kTrebleOut) * 0.5f : multiplier == 2 ? (kDoubleIn + kDoubleOut) * 0.5f : 0.06f;
    const float a = float(seg) * 18.0f * kPi / 180.0f;
    return {std::sin(a) * r, std::cos(a) * r};
}

void DartsGame::start(int firstThrower)
{
    m_left = {kStart, kStart};
    m_turn = firstThrower;
    m_dart = 0;
    m_visit = 0;
    m_winner = -1;
    m_startOfVisit = kStart;
}

void DartsGame::endVisit(bool bust)
{
    if (bust)
        m_left[size_t(m_turn)] = m_startOfVisit;
    m_turn = 1 - m_turn;
    m_dart = 0;
    m_visit = 0;
    m_startOfVisit = m_left[size_t(m_turn)];
}

std::string DartsGame::throwDart(const DartHit& hit)
{
    if (over())
        return "";
    int& left = m_left[size_t(m_turn)];
    const int after = left - hit.score();
    if (after < 0 || after == 1 || (after == 0 && !hit.isDouble())) {
        endVisit(true);
        return hit.name() + " - bust";
    }
    left = after;
    m_visit += hit.score();
    if (after == 0) {
        m_winner = m_turn;
        return hit.name() + " - game shot!";
    }
    const std::string said = hit.name();
    if (++m_dart >= 3) {
        const int visit = m_visit;
        endVisit(false);
        return said + "  (" + std::to_string(visit) + ")";
    }
    return said;
}

glm::vec2 DartsGame::plan(int left, int dartInVisit, DartHit& target)
{
    (void)dartInVisit;
    // On a finish: the double (or the bull for 50).
    if (left == 50) {
        target = {25, 2};
        return aimPoint(25, 2);
    }
    if (left <= 40 && left % 2 == 0) {
        target = {left / 2, 2};
        return aimPoint(left / 2, 2);
    }
    // An odd number or a small one: a single to leave a double (32, 16, 8 preferred).
    if (left <= 60) {
        for (int want : {32, 16, 40, 24, 20, 8, 36, 12, 4, 2})
            if (left - want >= 1 && left - want <= 20) {
                target = {left - want, 1};
                return aimPoint(left - want, 1);
            }
    }
    // A big shot: a treble to bring a finish in range, else T20.
    if (left <= 100)
        for (int t = 20; t >= 10; --t)
            if (left - 3 * t >= 2 && left - 3 * t <= 40 && (left - 3 * t) % 2 == 0) {
                target = {t, 3};
                return aimPoint(t, 3);
            }
    target = {20, 3};
    return aimPoint(20, 3);
}

glm::vec2 DartsGame::scatterThrow(glm::vec2 aim, float scatter, uint32_t seed)
{
    // Box-Muller: a round normal spread.
    const uint32_t a = hash(seed * 2u + 1u), b = hash(seed * 2u + 2u);
    const float u1 = std::max(1e-7f, float(a & 0xFFFFFFu) / float(0x1000000)), u2 = float(b & 0xFFFFFFu) / float(0x1000000);
    const float r = std::sqrt(-2.0f * std::log(u1)) * scatter;
    return aim + glm::vec2(std::cos(2.0f * kPi * u2), std::sin(2.0f * kPi * u2)) * r;
}

} // namespace sandbox::activities
