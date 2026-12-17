#include "map/MapRoute.h"

#include "../Streets.h"

#include <algorithm>
#include <glm/glm.hpp>
#include <cmath>
#include <queue>

namespace sandbox::map {

namespace {

// Junctions near a point that roads meet at, with the distance to each.
void nearbyJunctions(const World& w, glm::vec2 p, std::vector<std::pair<int, float>>& out)
{
    out.clear();
    const int n = w.blocksPerSide();
    const int cx = int(std::lround((p.x - w.origin().x) / w.pitch()));
    const int cz = int(std::lround((p.y - w.origin().y) / w.pitch()));
    for (int r = 1; r <= 12 && out.empty(); r += 3)
        for (int lz = std::max(0, cz - r); lz <= std::min(n, cz + r); ++lz)
            for (int lx = std::max(0, cx - r); lx <= std::min(n, cx + r); ++lx) {
                if (streets::armCount(w, lx, lz) == 0)
                    continue;
                out.push_back({lz * (n + 1) + lx, glm::distance(streets::junctionCentre(w, lx, lz), p)});
            }
    // The closest few are enough.
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    if (out.size() > 4)
        out.resize(4);
}

} // namespace

bool GpsRoute::plan(const World& w, glm::vec2 from, glm::vec2 to, std::vector<glm::vec2>& out)
{
    out.clear();
    const int n = w.blocksPerSide();
    const int side = n + 1;
    std::vector<std::pair<int, float>> starts, goals;
    nearbyJunctions(w, from, starts);
    nearbyJunctions(w, to, goals);
    if (starts.empty() || goals.empty())
        return false;
    constexpr float kOffRoad = 6.0f; // m/s getting to and from the road
    const float fastest = streets::speedLimit(RoadKind::Country);
    std::vector<float> g(size_t(side) * size_t(side), 1e30f);
    std::vector<float> finish(g.size(), -1.0f); // goal junctions: the last bit to the target
    std::vector<int> parent(g.size(), -1);
    for (const auto& goal : goals)
        finish[size_t(goal.first)] = goal.second / kOffRoad;
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    auto heuristic = [&](int id) {
        const glm::vec2 c = streets::junctionCentre(w, id % side, id / side);
        return glm::distance(c, to) / fastest;
    };
    for (const auto& s : starts) {
        g[size_t(s.first)] = s.second / kOffRoad;
        open.push({g[size_t(s.first)] + heuristic(s.first), s.first});
    }
    int best = -1;
    float bestCost = 1e30f;
    int expanded = 0;
    while (!open.empty() && expanded < 200000) {
        const auto [f, id] = open.top();
        open.pop();
        if (f >= bestCost)
            break;
        if (f > g[size_t(id)] + heuristic(id) + 1e-3f)
            continue; // stale
        ++expanded;
        if (finish[size_t(id)] >= 0.0f && g[size_t(id)] + finish[size_t(id)] < bestCost) {
            bestCost = g[size_t(id)] + finish[size_t(id)];
            best = id;
        }
        const int lx = id % side, lz = id / side;
        for (Heading h : {Heading::PosX, Heading::NegX, Heading::PosZ, Heading::NegZ}) {
            const RoadKind kind = streets::roadFrom(w, lx, lz, h);
            if (kind == RoadKind::None)
                continue;
            int nx = lx, nz = lz;
            step(nx, nz, h);
            if (nx < 0 || nz < 0 || nx > n || nz > n)
                continue;
            const int nid = nz * side + nx;
            // City streets: a little extra for the junctions (lights, turns).
            const float cost = w.pitch() / streets::speedLimit(kind) + (kind == RoadKind::Country ? 0.0f : 1.5f);
            const float ng = g[size_t(id)] + cost;
            if (ng < g[size_t(nid)]) {
                g[size_t(nid)] = ng;
                parent[size_t(nid)] = id;
                open.push({ng + heuristic(nid), nid});
            }
        }
    }
    if (best < 0)
        return false;
    std::vector<glm::vec2> junctions;
    for (int id = best; id >= 0; id = parent[size_t(id)])
        junctions.push_back(streets::junctionCentre(w, id % side, id / side));
    std::reverse(junctions.begin(), junctions.end());
    out.push_back(from);
    // Straight runs collapse to their ends (fewer, cleaner segments).
    for (size_t i = 0; i < junctions.size(); ++i) {
        if (i > 0 && i + 1 < junctions.size()) {
            const glm::vec2 a = junctions[i] - junctions[i - 1], b = junctions[i + 1] - junctions[i];
            if (std::abs(a.x * b.y - a.y * b.x) < 1e-3f && glm::dot(a, b) > 0.0f)
                continue;
        }
        out.push_back(junctions[i]);
    }
    out.push_back(to);
    return true;
}

void GpsRoute::update(const World& world, glm::vec2 from, glm::vec2 to, float time)
{
    const bool moved = glm::distance(to, m_target) > 1.0f;
    const bool wandered = glm::distance(from, m_plannedFrom) > world.pitch() * 0.7f;
    if (!moved && !wandered && time - m_plannedAt < 4.0f && !m_points.empty()) {
        m_points.front() = from;
        return;
    }
    if (!moved && time - m_plannedAt < 0.5f && !m_points.empty()) {
        m_points.front() = from; // don't plan every frame while driving fast
        return;
    }
    m_target = to;
    m_plannedFrom = from;
    m_plannedAt = time;
    if (!plan(world, from, to, m_points))
        m_points = {from, to}; // nothing by road: as the crow flies
    m_metres = 0.0f;
    for (size_t i = 1; i < m_points.size(); ++i)
        m_metres += glm::distance(m_points[i - 1], m_points[i]);
}

void GpsRoute::clear()
{
    m_points.clear();
    m_metres = 0.0f;
    m_target = glm::vec2(1e30f);
}

} // namespace sandbox::map
