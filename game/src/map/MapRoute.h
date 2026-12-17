#pragma once
// The GPS: the quickest way by road from where you are to the waypoint,
// over the street grid's junctions (A*, faster roads preferred). Planned
// again when you leave the route's first block or the waypoint moves.

#include "../World.h"

#include <glm/vec2.hpp>
#include <vector>

namespace sandbox::map {

class GpsRoute {
public:
    // Keeps the route fresh: call every frame (cheap unless it has to plan).
    void update(const World& world, glm::vec2 from, glm::vec2 to, float time);
    void clear();
    bool active() const { return !m_points.empty(); }
    // From `from` along the roads to `to` (world metres).
    const std::vector<glm::vec2>& points() const { return m_points; }
    float metres() const { return m_metres; }

    // Plans a route now (also used by the checks in tests/).
    static bool plan(const World& world, glm::vec2 from, glm::vec2 to, std::vector<glm::vec2>& out);

private:
    std::vector<glm::vec2> m_points;
    float m_metres = 0.0f;
    glm::vec2 m_target{1e30f};
    glm::vec2 m_plannedFrom{1e30f};
    float m_plannedAt = -1e9f;
};

} // namespace sandbox::map
