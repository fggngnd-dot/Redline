#include "buildings/NeonCity.h"

#include "WorldMeshes.h"
#include "buildings/NeonPlan.h"

#include <cmath>
#include <vector>

namespace sandbox::buildings {

void NeonCity::update(const World& world, const glm::vec3& camera, redline::neon::SignSet& signs)
{
    const glm::ivec2 at{world.blockX(camera.x), world.blockZ(camera.z)};
    if (at == m_lastBlock)
        return; // only when the camera crosses into another block
    m_lastBlock = at;

    const float pitch = world.pitch();
    const int span = int(std::ceil(reach / pitch)) + 1;
    const int n = world.blocksPerSide();
    const float kerb = world.settings().kerbHeight;

    std::unordered_set<int64_t> want;
    for (int dz = -span; dz <= span; ++dz)
        for (int dx = -span; dx <= span; ++dx) {
            const int bx = at.x + dx, bz = at.y + dz;
            if (bx < 0 || bz < 0 || bx >= n || bz >= n)
                continue;
            const int64_t key = keyOf(bx, bz);
            if (m_lit.count(key)) {
                // Still near enough? (a little slack so blocks on the edge don't flick on and off)
                const BlockPlan b = world.planBlock(bx, bz);
                const glm::vec2 c{(b.x0 + b.x1) * 0.5f, (b.z0 + b.z1) * 0.5f};
                if (glm::length(c - glm::vec2(camera.x, camera.z)) < reach + pitch)
                    want.insert(key);
                continue;
            }
            const BlockPlan b = world.planBlock(bx, bz);
            if (b.kind != BlockKind::Urban || b.district < 0)
                continue;
            const glm::vec2 c{(b.x0 + b.x1) * 0.5f, (b.z0 + b.z1) * 0.5f};
            if (glm::length(c - glm::vec2(camera.x, camera.z)) > reach)
                continue;
            want.insert(key);
            for (const NeonSpot& s : neonSpots(b)) {
                if (s.lot >= 0 && lotRemoved(b.lots[size_t(s.lot)].seed))
                    continue; // blown up or fallen down
                for (const redline::neon::Sign& sign : neonSigns(s, kerb)) {
                    signs.add(sign, key);
                    ++m_signs;
                }
            }
        }
    for (int64_t key : m_lit)
        if (!want.count(key))
            signs.removeChunk(key);
    m_lit = std::move(want);
    m_signs = signs.size();
}

void NeonCity::clear(redline::neon::SignSet& signs)
{
    for (int64_t key : m_lit)
        signs.removeChunk(key);
    m_lit.clear();
    m_lastBlock = {INT32_MIN, INT32_MIN};
    m_signs = signs.size();
}

} // namespace sandbox::buildings
