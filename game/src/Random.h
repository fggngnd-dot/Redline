#pragma once
#include <cstdint>

namespace sandbox {

// Small deterministic random generator (PCG32). Unlike std:: distributions,
// it gives the same city on every compiler and platform for the same seed.
class Random {
public:
    explicit Random(uint64_t seed) : m_state(seed * 6364136223846793005ULL + 1442695040888963407ULL) { next(); }

    uint32_t next()
    {
        const uint64_t old = m_state;
        m_state = old * 6364136223846793005ULL + 1442695040888963407ULL;
        const auto xorshifted = uint32_t(((old >> 18u) ^ old) >> 27u);
        const auto rot = uint32_t(old >> 59u);
        return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
    }
    float unit() { return float(next() >> 8) * (1.0f / 16777216.0f); }      // [0, 1)
    float range(float lo, float hi) { return lo + (hi - lo) * unit(); }    // [lo, hi)
    int range(int lo, int hi) { return lo + int(next() % uint32_t(hi - lo + 1)); } // [lo, hi]
    bool chance(float p) { return unit() < p; }

private:
    uint64_t m_state;
};

} // namespace sandbox
