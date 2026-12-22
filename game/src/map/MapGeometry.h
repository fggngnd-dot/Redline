#pragma once
// The map's picture of the island, worked out once per world: coast and
// lakes, woods, hills and mountain tops (as clean contour shapes from the
// island's height field, at three levels of detail), city blocks and parks,
// every road, the rivers and streams, the El, and where the names go.
// MapRenderer draws it at any zoom.

#include "../World.h"
#include "../roads/RoadNetwork.h"

#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace sandbox::map {

// Shapes from a contour of one field over the island, on one grid.
struct ContourLevel {
    float cell = 16.0f;
    int n = 0;                       // cells per side
    std::vector<glm::vec2> verts;
    struct Poly {
        uint32_t first;
        uint16_t count;
        float minX, maxX;
    };
    std::vector<Poly> polys;
    std::vector<uint32_t> rowStart;  // polys of grid row r: [rowStart[r], rowStart[r + 1])
};
struct ContourLayer {
    std::vector<ContourLevel> levels; // finest first
};

struct MapRoad {
    glm::vec2 a, b;
    RoadKind kind;
    roads::StreetClass cls = roads::StreetClass::Side; // mile and half-mile arterials draw wider
};

struct MapBlock {
    glm::vec2 min, max;
    BlockKind kind;
};

struct MapLabel {
    std::string text;
    glm::vec2 position;
    int rank; // 0 county, 1 city / town, 2 district, 3 water / mountains
};

struct ElPath {
    std::string name;
    float r, g, b;
    std::vector<glm::vec2> points; // world metres
};

class MapGeometry {
public:
    explicit MapGeometry(const World& world);
    // A light picture of another state's island, straight from its ground (no World): coast and
    // hills on a coarse grid and its towns' names, for the pause map before that state is built.
    MapGeometry(std::shared_ptr<const states::StateGround> ground, uint64_t seed, glm::vec2 origin, float size);
    bool light() const { return m_light; }

    const ContourLayer& land() const { return m_land; }
    const ContourLayer& forest() const { return m_forest; }
    // Hills: from low (index 0) to the snowy tops.
    const std::vector<ContourLayer>& heights() const { return m_heights; }
    static constexpr int kHeightBands = 4;

    const std::vector<MapRoad>& roads() const { return m_roads; }
    const std::vector<MapBlock>& blocks() const { return m_blocks; }
    const std::vector<MapLabel>& labels() const { return m_labels; }
    const std::vector<ElPath>& el() const { return m_el; }
    struct Water {
        std::vector<glm::vec2> points;
        float halfWidth;
    };
    const std::vector<Water>& rivers() const { return m_rivers; }

    glm::vec2 worldMin() const { return m_min; }
    glm::vec2 worldMax() const { return m_max; }

private:
    glm::vec2 m_min{0.0f}, m_max{0.0f};
    bool m_light = false;
    ContourLayer m_land, m_forest;
    std::vector<ContourLayer> m_heights;
    std::vector<MapRoad> m_roads;
    std::vector<MapBlock> m_blocks;
    std::vector<MapLabel> m_labels;
    std::vector<ElPath> m_el;
    std::vector<Water> m_rivers;
};

} // namespace sandbox::map
