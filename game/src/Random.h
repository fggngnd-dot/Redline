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

// Mixes numbers into one well-scrambled 64-bit value (SplitMix64). Used to give
// every block, lot and road its own random stream from the world seed, so any
// piece of the world can be built on its own, in any order, and always comes
// out the same.
inline uint64_t mixHash(uint64_t h, uint64_t v)
{
    uint64_t z = h ^ (v + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2));
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

// Blocks are hashed by their number in the 15 km world: the world grew by
// 32 blocks on each side (island shape milestone 4), and keeping the old
// numbers keeps every block's buildings, props and people as they were.
constexpr int kLegacyBlockShift = 32;
inline int64_t legacyBlock(int b) { return int64_t(b) - kLegacyBlockShift; }

template <typename... Ts>
uint64_t hashOf(uint64_t seed, Ts... values)
{
    uint64_t h = seed;
    ((h = mixHash(h, uint64_t(int64_t(values)))), ...);
    return h;
}

} // namespace sandbox
