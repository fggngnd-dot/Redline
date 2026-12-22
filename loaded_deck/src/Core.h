#pragma once
// Small shared things: a fair random generator and the ship's tilted "down".
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>

namespace deck {

constexpr float kPi = 3.14159265f;
constexpr float kTau = 6.28318531f;
constexpr float kG = 9.81f;
inline float radians(float deg) { return deg * kPi / 180.0f; }
inline float degrees(float rad) { return rad * 180.0f / kPi; }
inline float wrapTau(float a)
{
    a = std::fmod(a, kTau);
    return a < 0.0f ? a + kTau : a;
}
inline float wrapPi(float a) // -pi..pi
{
    a = wrapTau(a);
    return a > kPi ? a - kTau : a;
}

// PCG32 (Melissa O'Neill). below() has no modulo bias, so cards and reels are fair.
class Rng {
public:
    explicit Rng(uint64_t seed = 1) : m_state(seed * 6364136223846793005ULL + 1442695040888963407ULL) { next(); }
    uint32_t next()
    {
        const uint64_t old = m_state;
        m_state = old * 6364136223846793005ULL + 1442695040888963407ULL;
        const auto x = uint32_t(((old >> 18u) ^ old) >> 27u);
        const auto r = uint32_t(old >> 59u);
        return (x >> r) | (x << ((32u - r) & 31u));
    }
    uint32_t below(uint32_t n)
    {
        const uint32_t floor = (0u - n) % n;
        uint32_t v = next();
        while (v < floor)
            v = next();
        return v % n;
    }
    float unit() { return float(next() >> 8) * (1.0f / 16777216.0f); }
    float range(float lo, float hi) { return lo + (hi - lo) * unit(); }

private:
    uint64_t m_state;
};

} // namespace deck
