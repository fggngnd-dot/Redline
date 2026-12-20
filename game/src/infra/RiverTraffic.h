#pragma once
// Boats on the Kessick: tugs, tour boats, water taxis and cruisers running
// between Lake Kaskaw and the ends of the walled river through Shy Town,
// asking every bascule bridge in their way to open (infra/Bridges.h).
//
// Each one follows the river's middle at a river speed (about 6 knots),
// sounds one prolonged and one short blast a couple of hundred metres before
// a bridge, holds station short of it until the leaves are fully up, passes,
// and the bridge comes down behind it (boats following close keep it up).
// Real water physics (water/Boats.h): the helmsman only works the throttle
// and the wheel. Only round the player: boats come and go out of sight.

#include "World.h"

#include <glm/glm.hpp>
#include <vector>

namespace sandbox::water {
class BoatSystem;
struct Boat;
} // namespace sandbox::water

namespace sandbox::infra {

class BridgeSystem;

struct RiverRoute {
    std::vector<glm::vec2> points;  // world xz, the river's middle
    std::vector<float> s;           // distance along at each point
    std::vector<std::pair<float, int>> bridges; // (distance along, bridge index), in order
    float length() const { return s.empty() ? 0.0f : s.back(); }
    glm::vec2 at(float d, glm::vec2* dir = nullptr) const;
    float project(glm::vec2 p, float near, float window) const; // distance along of the nearest point (searching round `near`)
};

struct RiverBoat {
    water::Boat* boat = nullptr;
    int route = 0;
    bool forward = true;   // running with the route's points (lake -> upriver) or against
    float along = 0.0f;    // where it is along the route
    int askedFor = -1;     // the bridge it last sounded for
    float askAgain = 0.0f; // seconds until it may sound again (refused)
    float stuck = 0.0f;
    bool waiting = false;  // holding station short of a bridge
};

class RiverTraffic {
public:
    explicit RiverTraffic(const World& world, const BridgeSystem& bridges);

    // One fixed step: launch and take away boats round `focus`, steer them,
    // ask bridges to open. `playerBoat` is never taken over.
    void step(float dt, water::BoatSystem& boats, BridgeSystem& bridges, glm::vec3 focus, bool enabled,
              const water::Boat* playerBoat);
    void clear(water::BoatSystem& boats);

    const std::vector<RiverRoute>& routes() const { return m_routes; }
    const std::vector<RiverBoat>& boats() const { return m_boats; }
    int maxBoats = 3;
    float speed = 3.1f; // m/s on the river (about 6 knots)

    // Tests and dev: a boat on route `route` at `along`, running forward or back.
    water::Boat* launch(water::BoatSystem& boats, int route, float along, bool forward, int model);

private:
    void steer(RiverBoat& r, water::BoatSystem& boats, BridgeSystem& bridges, float dt);

    const World& m_world;
    std::vector<RiverRoute> m_routes;
    std::vector<RiverBoat> m_boats;
    float m_timer = 10.0f;
    uint32_t m_seed = 0x8A1D6E;
};

} // namespace sandbox::infra
