#pragma once
// What you see of boats meeting the water (water milestone 6): the sheet of spray each hull
// throws off its bow where it parts the water, splashes as a hull slams down off a wave or
// someone goes in, drawn as CombatView particles. The white water in the wake itself is the
// water shader's foam (Wakes.h).

#include "water/BoatHull.h"
#include "water/Boats.h"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>
#include <algorithm>
#include <cstdint>
#include <map>

namespace sandbox {
class Simulation;
}
namespace sandbox::combat {
class CombatView;
}

namespace sandbox::water {

class BoatSpray {
public:
    // Once a frame after the simulation step: boats within `range` of the camera throw spray.
    void update(Simulation& sim, combat::CombatView& view, const glm::vec3& camera, float dt, float range = 90.0f);

    // Where a hull meets the water at station t (0 stern .. 1 bow), on one side (+1 port, -1
    // starboard), in the world: found by bisection between keel and gunwale against `surfaceAt`.
    template <class Surface>
    static glm::vec3 waterlineAt(const glm::vec3& origin, const glm::quat& rotation, int model, float t, float side,
                                 Surface&& surfaceAt);

    int splashes() const { return m_splashes; }

private:
    std::map<uint32_t, float> m_lastSlam;
    bool m_wasSwimming = false;
    int m_splashes = 0;
};

template <class Surface>
glm::vec3 BoatSpray::waterlineAt(const glm::vec3& origin, const glm::quat& rotation, int model, float t, float side,
                                 Surface&& surfaceAt)
{
    const HullModel& hull = boatHull(model);
    const HullModel::Station st = hull.station(t);
    const float cx = (float(std::max(hull.shape.hulls, 1) - 1) * 0.5f) * hull.shape.hullSpacing * side;
    auto point = [&](float y) {
        return origin + rotation * glm::vec3(cx + side * HullModel::halfWidthAt(st, y), y, st.z);
    };
    float lo = st.keelY, hi = st.sheerY;
    for (int i = 0; i < 7; ++i) {
        const float mid = 0.5f * (lo + hi);
        const glm::vec3 p = point(mid);
        if (p.y < surfaceAt(p))
            lo = mid; // still under: the waterline is higher
        else
            hi = mid;
    }
    return point(0.5f * (lo + hi));
}

} // namespace sandbox::water
