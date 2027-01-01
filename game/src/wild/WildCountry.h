#pragma once
// Kaskaw's wild country: where the woods are thick, the hiking trails up
// to the mountain lakes, and the places worth finding out there (the
// outdoors store, hunting stands and cabins, an abandoned mine, a plane
// crash, something big and hairy's footprints...). Worked out once per
// world from the island's shape; the chunk builder asks it what to put on
// each country block.

#include "World.h"

#include <redline/MeshBuilder.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace sandbox::wild {

enum class PoiKind {
    OutdoorStore, // Ironback Outdoor World: buy guns and licences, sell pelts
    Trailhead,    // a gravel lot and a board at the bottom of a trail
    HuntingStand, // a ladder stand at a wood's edge
    Cabin,        // an old hunting cabin by a lake
    Mine,         // Ironback Consolidated Mine No. 3, long closed
    PlaneCrash,   // a small plane that never made it over the ridge
    Bigfoot,      // a warning sign and very big footprints
    BearDen,      // where Old Ironjaw sleeps
    ElkMeadow,    // where the Kessick Ghost grazes
};

struct Poi {
    PoiKind kind;
    glm::vec2 position{0.0f};
    float yaw = 0.0f;       // which way it faces (radians, 0 = +Z)
    std::string name;
    float radius = 10.0f;   // how much ground it takes (trees keep clear)
};

struct Trail {
    std::string name;
    std::vector<glm::vec2> points;
};

class WildCountry {
public:
    explicit WildCountry(const World& world);

    const std::vector<Poi>& pois() const { return m_pois; }
    const std::vector<Trail>& trails() const { return m_trails; }
    const Poi* find(PoiKind kind) const;
    // Distance to the nearest trail (metres; large far from any).
    float trailDistance(glm::vec2 p) const;
    // Is something built near here (trees and bushes keep clear)?
    bool nearPoi(glm::vec2 p, float margin = 0.0f) const;

    // The outdoor store's shop floor (world space), where you trade at the counter.
    glm::vec3 storeCounter() const { return m_counter; }
    redline::Bounds storeRoom() const { return m_room; }

private:
    void placeStore(const World& w);
    void placeTrails(const World& w);
    void placeOthers(const World& w);

    std::vector<Poi> m_pois;
    std::vector<Trail> m_trails;
    glm::vec3 m_counter{0.0f};
    redline::Bounds m_room;
    // A coarse grid of which trail segments pass through each cell.
    struct Cell {
        std::vector<std::pair<uint16_t, uint16_t>> segments; // trail, segment
    };
    glm::vec2 m_gridOrigin{0.0f};
    float m_gridCell = 64.0f;
    int m_gridN = 0;
    std::vector<Cell> m_grid;
};

// The wild country of this world (worked out on first use; thread-safe).
const WildCountry& wildCountry(const World& world);

// How thick the woods are here: 0 open fields .. 1 deep forest.
float forestCover(const World& world, glm::vec2 p);
// How far p is cleared for a runway's approach: 1 inside the approach fan (mown grass, scrub), easing
// to 0 over an uneven band 40-150 m outside it, where the woods step down and thin out.
float approachClearing(const World& world, glm::vec2 p);

// The extra things on a country block: bushes, ferns, rocks and fallen logs
// (not when building collision: you walk through the undergrowth), trail
// dirt, and any place of interest standing on it.
void wildBlockDetails(redline::MeshBuilder& mb, const World& world, const BlockPlan& block, bool far, bool forCollision);

// The undergrowth's prepared plants (trees/Undergrowth) are built from these,
// standing at p: a fern's rosette of fronds, a shrub of leaf cards, a grass
// tuft (lush 0 dry .. 1 green).
void fernPlant(redline::MeshBuilder& mb, glm::vec3 p, uint64_t seed);
void shrubPlant(redline::MeshBuilder& mb, glm::vec3 p, uint64_t seed);
void tuftPlant(redline::MeshBuilder& mb, glm::vec3 p, uint64_t seed, float lush);

} // namespace sandbox::wild
