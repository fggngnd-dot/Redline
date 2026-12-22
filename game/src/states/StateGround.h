#pragma once
// The ground of the two states beside Kaskaw (StateAtlas.h): each one's
// coast, rivers and terrain, in its own local metres (x east, y south; its
// World spans -9984..9984 on both axes). Island (Island.h) bakes it into
// its height grid, the same way it bakes Kaskaw's.
//
// Misery (west) is a worn-down plateau cut by deep river valleys with pale
// bluffs: the Big Muddy winds across it to St. Lose on the east coast,
// facing Kaskaw, and the Heel is dead-flat delta farmland in its south-east
// tail. Mittengan (east) is a mitten-shaped island of low, rolling glacial
// country with a wall of tall dunes along the shore facing Kaskaw, and a
// long, rugged island called the Upper across a narrow strait to the north.

#include "../Island.h"
#include "StateAtlas.h"

#include <glm/vec2.hpp>
#include <memory>
#include <string>
#include <vector>

namespace sandbox::states {

// A named place for the map and the people who talk about it.
struct StatePlace {
    std::string name;
    glm::vec2 centre{0.0f};
    float radius = 0.0f; // metres (a city: how far its streets reach; 0 = a name only for now)
    bool isCity = false;
    int county = 0;
    float peak = 0.0f;   // its main street's density (World::Settlement::peak)
};

class StateGround {
public:
    virtual ~StateGround() = default;
    State state() const { return m_state; }

    // The coast: polygons of land (local metres), the main island first.
    const std::vector<std::vector<glm::vec2>>& outline() const { return m_outline; }
    // Rivers (all at sea level, cut down to it the whole way).
    const std::vector<Island::River>& rivers() const { return m_rivers; }
    // Ground height at p. `coast` is the island's signed distance to the
    // shore there (Island::mainlandDistance, with its bays and points).
    virtual float height(glm::vec2 p, float coast) const = 0;
    // 0 lowland .. 1 high, bare rock (Island::mountainAmount).
    virtual float mountain(glm::vec2 p) const { return 0.0f; }
    // How tall a sea cliff stands here, and how rocky (Island::cliffHeight).
    virtual float cliff(glm::vec2 p, float coast, float* rocky) const;
    // Dunes heaped up off the shore (Mittengan's Dune Wall): 0 none; 0.3..0.6 dunes held by
    // jack pine and grass; 0.6..1 open, wind-blown sand with marram (Island::dune).
    // `mayHaveDunes` first: a cheap test, so the rest of the island pays nothing.
    virtual bool mayHaveDunes(glm::vec2 p) const { return false; }
    virtual float dune(glm::vec2 p, float coast) const { return 0.0f; }

    const std::vector<std::string>& counties() const { return m_counties; }
    const std::vector<StatePlace>& places() const { return m_places; }

    // The nearest river: distance to its centre line and its half width
    // (fast: rivers are bucketed on a grid; beyond `kRiverReach` it says so).
    struct RiverNear {
        float distance = 1e4f;
        float halfWidth = 0.0f;
        int index = -1;
    };
    static constexpr float kRiverReach = 1400.0f;
    RiverNear nearestRiver(glm::vec2 p) const;

protected:
    StateGround(State s, uint64_t seed) : m_state(s), m_seed(uint32_t(seed)) {}
    // Side valleys: dry hollows branching off every river and off each
    // other up into the high ground (the drainage of a dissected plateau).
    // `spacing` metres between branches along a river, `length` of the
    // first ones; each level branches again, shorter.
    void growCreeks(float spacing, float length, int levels);
    // The ground cut down by the nearest hollows: `upland` is the height
    // there without them, `floorAtMouth` where a hollow meets its river,
    // `deep` how far down the longest ones cut (0..1 of the upland).
    float carveCreeks(glm::vec2 p, float upland, float floorAtMouth, float deep) const;
    bool onLand(glm::vec2 p, float margin) const; // inside the outline by `margin` metres
    // Bends each river smoothly through its points and meanders it, then buckets it.
    void finishRivers();
    // The sea floor off the coast (coast < 0).
    float seaFloor(float coast, float shelf) const;

    State m_state;
    uint32_t m_seed;
    std::vector<std::vector<glm::vec2>> m_outline;
    std::vector<Island::River> m_rivers;
    std::vector<std::string> m_counties;
    std::vector<StatePlace> m_places;

private:
    struct Creek {
        std::vector<glm::vec2> points; // mouth -> head
        std::vector<float> along;      // metres from the mouth at each point
        float length = 0.0f;
        float size = 1.0f;             // 1 for the first level, smaller for each branch
    };
    std::vector<Creek> m_creeks;
    std::vector<std::vector<std::pair<int, int>>> m_creekBuckets;
    static constexpr float kCreekReach = 650.0f;
    static constexpr float kBucket = 512.0f;
    int m_bucketsN = 0;
    glm::vec2 m_bucketOrigin{-10240.0f};
    std::vector<std::vector<std::pair<int, int>>> m_buckets; // (river, segment) touching each cell (+ reach)
};

// The ground of `s` (not Kaskaw: Island builds that itself).
std::shared_ptr<const StateGround> makeGround(State s, uint64_t seed);

} // namespace sandbox::states
