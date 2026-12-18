#include "Occluders.h"

#include <algorithm>
#include <cmath>

namespace sandbox {

namespace {
uint64_t blockKey(int bx, int bz) { return (uint64_t(uint32_t(bx)) << 32) | uint32_t(bz); }
}

void CityOccluders::collect(const World& world, const redline::WorldStreamer& streamer, const glm::vec3& camera,
                            std::vector<redline::OccluderBox>& out)
{
    const float pitch = world.pitch();
    const glm::vec2 origin = world.origin();
    const int per = world.settings().blocksPerChunk;
    const int side = world.blocksPerSide();
    const int cbx = int(std::floor((camera.x - origin.x) / pitch));
    const int cbz = int(std::floor((camera.z - origin.y) / pitch));
    const int reach = int(std::ceil(radius / pitch)) + 1;
    const float kerb = world.settings().kerbHeight;

    // Forget blocks that are well out of reach.
    for (auto it = m_blocks.begin(); it != m_blocks.end();) {
        const int bx = int(uint32_t(it->first >> 32)), bz = int(uint32_t(it->first));
        if (std::abs(bx - cbx) > reach + 3 || std::abs(bz - cbz) > reach + 3)
            it = m_blocks.erase(it);
        else
            ++it;
    }

    m_sorted.clear();
    const glm::vec2 eye{camera.x, camera.z};
    for (int bz = std::max(0, cbz - reach); bz <= std::min(side - 1, cbz + reach); ++bz)
        for (int bx = std::max(0, cbx - reach); bx <= std::min(side - 1, cbx + reach); ++bx) {
            const glm::vec2 lo = world.blockMin(bx, bz);
            const glm::vec2 hi = lo + glm::vec2(world.settings().blockSize);
            const glm::vec2 nearest = glm::clamp(eye, lo, hi);
            if (glm::length(nearest - eye) > radius)
                continue;
            if (!streamer.chunkShown({bx / per, bz / per}))
                continue; // not drawn yet: it can't hide anything
            auto [it, fresh] = m_blocks.try_emplace(blockKey(bx, bz));
            if (fresh)
                occluderShapes(world.planBlock(bx, bz), kerb, it->second);
            for (const BuildingBox& b : it->second) {
                // Never from inside (or right against) a building: from there every wall faces away.
                const glm::vec2 m = glm::clamp(eye, b.min, b.max);
                const float dist = glm::length(m - eye);
                if (dist < 1.0f && camera.y > b.y0 - 1.0f && camera.y < b.y1 + 1.0f)
                    continue;
                if (dist > radius)
                    continue;
                m_sorted.push_back({dist, {{b.min.x, b.y0, b.min.y}, {b.max.x, b.y1, b.max.y}, b.farSide}});
            }
        }
    if (m_sorted.size() > maxBoxes) {
        std::nth_element(m_sorted.begin(), m_sorted.begin() + std::ptrdiff_t(maxBoxes), m_sorted.end(),
                         [](const auto& a, const auto& b) { return a.first < b.first; });
        m_sorted.resize(maxBoxes);
    }
    for (const auto& s : m_sorted)
        out.push_back(s.second);
}

} // namespace sandbox
