#pragma once
// Keeps Shy Town's neon lit round the camera: the signs of every city block
// within reach are registered with the engine (redline/Neon.h), and taken down
// again once the camera has moved on. A block's signs come from the neon plan
// (NeonPlan.h), so they are the same every time it comes back.
#include "World.h"

#include <glm/glm.hpp>
#include <redline/Neon.h>

#include <cstdint>
#include <unordered_set>

namespace sandbox::buildings {

class NeonCity {
public:
    // Blocks nearer than this (metres, block centre to camera) carry their signs.
    float reach = 520.0f;

    // Call once a frame (cheap when nothing changes): adds and removes whole blocks.
    void update(const World& world, const glm::vec3& camera, redline::neon::SignSet& signs);
    // Takes every sign down (a new world, a teleport far away).
    void clear(redline::neon::SignSet& signs);

    size_t blocksLit() const { return m_lit.size(); }
    size_t signsLit() const { return m_signs; }

    static int64_t keyOf(int bx, int bz) { return (int64_t(0x4e) << 56) | (int64_t(uint32_t(bx) & 0xffffff) << 24) | int64_t(uint32_t(bz) & 0xffffff); }

private:
    std::unordered_set<int64_t> m_lit;
    glm::ivec2 m_lastBlock{INT32_MIN, INT32_MIN};
    size_t m_signs = 0;
};

} // namespace sandbox::buildings
