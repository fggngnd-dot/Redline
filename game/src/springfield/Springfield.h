#pragma once
// Springfield, Missouri: the time travel game's town, on the same engine as
// Shy Town. Its streets are the real ones (US Census), laid on the world's
// grid at 16 blocks to the mile, and its land is the real land (USGS), both
// baked by tools/springfield/bake_map.py into assets/maps/.
//
// The land inside the town is flat, as all the engine's streets are. Outside
// it the hills keep their real shape, measured up from their valley floors.
//
// World asks this for everything ShyTown.h, Island.cpp and RoadPlan.cpp know
// about Shy Town (WorldSettings::town).

#include "../ShyTown.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace sandbox::springfield {

constexpr int kBlocks = 200;                      // along each side of the map
constexpr int kSquareLine = kBlocks / 2;          // Park Central Square: the crossing of these grid lines
constexpr float kPitch = 1609.344f / 16.0f;       // a block and its road (metres)

enum class Ground : uint8_t { Country, Town, Park };

struct Freeway {
    const char* name;
    const char* shield;
    int lanesEachWay;
    std::vector<glm::vec2> points; // metres from the square
};

class Map {
public:
    // The town as it was in `year` (0 = today).
    explicit Map(int year);
    bool ok() const { return m_ok; }

    // What stands on a block, its district (an index into districts(), -1 in the country) and how built up it is.
    Ground ground(int bx, int bz) const { return Ground(m_ground[at(bx, bz)]); }
    int district(int bx, int bz) const { return m_district[at(bx, bz)]; }
    float density(int bx, int bz) const { return m_density[at(bx, bz)]; }
    // Floors a new building there could have (0: no limit of its own).
    int maxFloors(int bx, int bz) const;

    // The strips of street, as World's roadX and roadZ: 0 none, 1 highway, 2 street.
    int streetX(int bx, int lineZ) const { return m_x[line(lineZ, bx)]; }
    int streetZ(int lineX, int bz) const { return m_z[line(lineX, bz)]; }

    // The ground's height on the island grid (metres; the town is at 0).
    float height(glm::vec2 fromSquare) const;

    const std::vector<Freeway>& freeways() const { return m_freeways; }

private:
    static size_t at(int bx, int bz) { return size_t(bz) * size_t(kBlocks) + size_t(bx); }
    static size_t line(int l, int i) { return size_t(l) * size_t(kBlocks) + size_t(i); }
    void classify();

    bool m_ok = false;
    int m_year = 0;
    std::vector<uint8_t> m_x, m_z, m_ground;
    std::vector<int8_t> m_district;
    std::vector<float> m_density, m_flat;
    std::vector<Freeway> m_freeways;
};

const std::vector<District>& districts(); // outlines in grid lines from the square

// The years its map changes (parks, freeways, how far the town reaches; 1941 and 1953 for the cottages and
// first ranch houses either side of the war; 1949 and 1955 for the new cars in its streets), oldest first.
const std::vector<int>& changeYears();

// A street's name today ("" where the map has none).
std::string streetAlongX(int lineZ, int bx);
std::string streetAlongZ(int lineX, int bz);

} // namespace sandbox::springfield
