#pragma once
// Summer S10: opened fire hydrants. On a hot, muggy day in Shy Town's
// neighbourhoods people open the street's hydrants to cool off: most wide open
// (a 2.5-inch side outlet on a ~4.5 bar main throws a thick jet across the
// street), some with the spray caps the water department hands out at
// firehouses (a fine fan, ~25 gallons a minute instead of ~1,000). An open
// hydrant runs until the Department of Water Disappointment comes round and
// shuts it (an hour or three), or the evening cools.
//
// Which hydrants open is decided per hydrant and day from its id (the same
// day replays the same), only in the blocks around the player, and only in
// two-flat, bungalow and mid-rise blocks (nobody opens one downtown).

#include "../World.h"

#include <cstdint>
#include <glm/vec3.hpp>
#include <memory>
#include <vector>

namespace sandbox::city {

struct OpenHydrant {
    uint64_t id = 0;
    glm::vec3 at{0.0f};  // the hydrant's base
    glm::vec3 out{0.0f}; // the outlet faces the street (flat, unit)
    bool sprayCap = false; // a water department spray cap: a fine fan, not a jet
    float opensAt = 0.0f;  // game hours since the start
    float closesAt = 0.0f;
};

class OpenHydrants {
public:
    explicit OpenHydrants(std::shared_ptr<const World> world) : m_world(std::move(world)) {}

    // The share of a block's hydrants open some time in a day with this
    // afternoon heat index (C): none below ~30 C, a handful of a
    // neighbourhood's at 33 C, many in a 38 C+ heat wave.
    static float openOdds(float heatIndexC);

    // Every second or so: `clock` = game hours since the start, `heatIndex` =
    // now (C) where the player is (the day's peak so far decides).
    void step(double clock, float heatIndex, const glm::vec3& player);
    const std::vector<OpenHydrant>& open() const { return m_open; }
    // Dev/--hydrants: opens every hydrant within `radius` m for `hours`.
    int openNear(const glm::vec3& p, float radius, double clock, float hours);
    void clear() { m_open.clear(); m_forced.clear(); }

private:
    std::shared_ptr<const World> m_world;
    std::vector<OpenHydrant> m_open;
    std::vector<OpenHydrant> m_forced;
    double m_peakDay = -1.0;
    float m_peak = 0.0f; // the day's hottest heat index so far (people open them once it's been hot)
};

} // namespace sandbox::city
