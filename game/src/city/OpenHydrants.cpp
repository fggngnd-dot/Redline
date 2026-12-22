#include "OpenHydrants.h"

#include "../Random.h"
#include "../ShyTown.h"
#include "../StreetProps.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::city {

namespace {

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

constexpr float kReach = 320.0f; // blocks this far round the player are lived in

// How readily a kind of block opens its hydrants: the two-flat and bungalow
// streets most (stoops, kids, nobody with central air), mid-rise some,
// never downtown or in the industrial yards.
float blockShare(DistrictKind k)
{
    switch (k) {
    case DistrictKind::Neighbour: return 1.0f;
    case DistrictKind::Bungalow: return 0.7f;
    case DistrictKind::Midrise: return 0.35f;
    default: return 0.0f;
    }
}

} // namespace

float OpenHydrants::openOdds(float heatIndexC) { return 0.45f * smooth(30.0f, 39.0f, heatIndexC); }

void OpenHydrants::step(double clock, float heatIndex, const glm::vec3& player)
{
    m_open.clear();
    m_forced.erase(std::remove_if(m_forced.begin(), m_forced.end(), [&](const OpenHydrant& h) { return float(clock) >= h.closesAt; }),
                   m_forced.end());
    m_open = m_forced;
    if (!m_world)
        return;
    const double day = std::floor(clock / 24.0);
    if (day != m_peakDay) {
        m_peakDay = day;
        m_peak = heatIndex;
    }
    m_peak = std::max(m_peak, heatIndex);
    const float odds = openOdds(m_peak);
    if (odds <= 0.0f)
        return;
    const float hour = float(clock - day * 24.0);
    if (hour < 11.0f || hour > 22.5f)
        return;
    const World& w = *m_world;
    const int bx0 = w.blockX(player.x - kReach), bx1 = w.blockX(player.x + kReach);
    const int bz0 = w.blockZ(player.z - kReach), bz1 = w.blockZ(player.z + kReach);
    std::vector<StreetProp> props;
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide() || w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const BlockPlan plan = w.planBlock(bx, bz);
            const float share = blockShare(plan.style);
            if (share <= 0.0f)
                continue;
            props.clear();
            streetPropsForBlock(w, bx, bz, props);
            for (const StreetProp& p : props) {
                if (p.kind != StreetPropKind::Hydrant || streetPropKnocked(p))
                    continue;
                if (glm::distance(glm::vec2(p.position.x, p.position.z), glm::vec2(player.x, player.z)) > kReach)
                    continue;
                const uint64_t id = streetPropId(p);
                Random rng(hashOf(id, int(day), 0x48d7));
                if (!rng.chance(odds * share))
                    continue;
                // Opened some time in the afternoon or the evening, run until
                // the water department gets round to it (or the evening cools).
                OpenHydrant h;
                h.id = id;
                h.at = p.position;
                h.opensAt = float(day * 24.0) + rng.range(12.0f, 19.5f);
                h.closesAt = std::min(h.opensAt + rng.range(0.6f, 3.2f), float(day * 24.0) + 22.5f);
                if (float(clock) < h.opensAt || float(clock) >= h.closesAt)
                    continue;
                h.sprayCap = rng.chance(0.3f);
                // The outlet faces the nearest kerb.
                const float dx0 = p.position.x - plan.x0, dx1 = plan.x1 - p.position.x;
                const float dz0 = p.position.z - plan.z0, dz1 = plan.z1 - p.position.z;
                const float m = std::min(std::min(dx0, dx1), std::min(dz0, dz1));
                h.out = m == dx0 ? glm::vec3(-1, 0, 0) : m == dx1 ? glm::vec3(1, 0, 0) : m == dz0 ? glm::vec3(0, 0, -1) : glm::vec3(0, 0, 1);
                m_open.push_back(h);
            }
        }
}

int OpenHydrants::openNear(const glm::vec3& at, float radius, double clock, float hours)
{
    if (!m_world)
        return 0;
    const World& w = *m_world;
    int n = 0;
    std::vector<StreetProp> props;
    for (int bz = w.blockZ(at.z - radius); bz <= w.blockZ(at.z + radius); ++bz)
        for (int bx = w.blockX(at.x - radius); bx <= w.blockX(at.x + radius); ++bx) {
            if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide() || w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const BlockPlan plan = w.planBlock(bx, bz);
            props.clear();
            streetPropsForBlock(w, bx, bz, props);
            for (const StreetProp& p : props) {
                if (p.kind != StreetPropKind::Hydrant || glm::distance(p.position, at) > radius)
                    continue;
                OpenHydrant h;
                h.id = streetPropId(p);
                h.at = p.position;
                h.opensAt = float(clock);
                h.closesAt = float(clock) + hours;
                h.sprayCap = (h.id >> 9) % 4 == 0;
                const float dx0 = p.position.x - plan.x0, dx1 = plan.x1 - p.position.x;
                const float dz0 = p.position.z - plan.z0, dz1 = plan.z1 - p.position.z;
                const float m = std::min(std::min(dx0, dx1), std::min(dz0, dz1));
                h.out = m == dx0 ? glm::vec3(-1, 0, 0) : m == dx1 ? glm::vec3(1, 0, 0) : m == dz0 ? glm::vec3(0, 0, -1) : glm::vec3(0, 0, 1);
                m_forced.push_back(h);
                m_open.push_back(h);
                ++n;
            }
        }
    return n;
}

} // namespace sandbox::city
