#pragma once
// Shy Town, Crook County: the big city on the west shore of Lake Kaskaw,
// laid out from the Shy Town map draft (the "Shy Town map draft" artifact,
// also in the project files as redline/mile-city/index.html).
//
// The draft is drawn in "map units": 1000 across, 1400 from north to south,
// with a street every 16 units. Here 16 units are one city block plus one
// road (78 m), so a map unit is 4.875 m and the city is about 4.9 km by
// 6.8 km. Map x grows east (world +X), map y grows south (world +Z).

#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace sandbox {

// What a district is like, which decides the buildings on its blocks.
enum class DistrictKind {
    Downtown,    // towers (The Ring, The Mile)
    Midrise,     // dense 4-20 storey streets
    Neighbour,   // 2-4 storey brick two-flats and corner shops
    Bungalow,    // small houses with yards
    Industrial,  // warehouses, mills, rail yards
};

struct District {
    const char* id;
    const char* name;
    DistrictKind kind;
    float density;                // 0..1, how built up (1 = the tallest downtown)
    std::vector<glm::vec2> poly;  // outline, map units
};

// A landmark: built by its own code (see Landmarks.cpp) on the blocks it covers.
enum class LandmarkId {
    None,
    WheeliesTower,       // the city's tallest: a stepped black tower of tubes
    HandcuffTower,       // tapering black tower with X braces and two masts
    WrigglyBuilding,     // white terracotta clock tower on the river
    TribulationTower,    // gothic newspaper tower with flying buttresses
    WashingtomeLibrary,  // Harold Washingtome Library: red granite and brick, green roof owls
    TheLegume,           // the mirror-polished bean sculpture in Millennial Park
    CourtlandFountain,   // pink marble wedding-cake fountain in Grant-ed Park
    NavelPier,           // the pier: halls, the Navel Gazer Ferris wheel
    FieldMuseum,         // Field Museum of Natural Hysteria: white marble, columns
    SheddingAquarium,    // octagonal dome on the lake
    AddledPlanetarium,   // copper dome on the point
    WrigglyField,        // the ballpark: brick, ivy, the red marquee
    ShoulderField,       // football stadium: colonnades and a bowl
    KaskawPoint,         // the nuclear plant: twin cooling towers, two domes, and Unit 0 (nuclear/Plant.h)
    MarinaPity,          // the Corncobs: two spiral parking towers on the river (buildings/MarinaPity.h)
    Count
};

struct LandmarkSite {
    LandmarkId id;
    const char* name;
    glm::vec2 map;   // centre, map units
    glm::vec2 size;  // footprint, metres (X, Z): which blocks it takes
};

// An El line (Constantly Tardy Authority), as a path in map units. The
// tracks follow the street grid, so the path is snapped to it.
struct ElLine {
    const char* name;
    glm::vec2 color; // unused for now (signage later)
    std::vector<glm::vec2> path;
};

namespace shytown {

constexpr float kMetresPerUnit = 4.875f; // 78 m (block + road) per 16 map units
constexpr float kMapWidth = 1000.0f, kMapHeight = 1400.0f;

const std::vector<District>& districts();
const std::vector<LandmarkSite>& landmarks();
const std::vector<ElLine>& elLines();
// City parks (ellipses: centre and radii, map units).
struct Park { glm::vec2 centre, radii; };
const std::vector<Park>& parks();
// The shore of Lake Kaskaw along the city (north to south), map units.
const std::vector<glm::vec2>& lakeShore();
// The Kessick River: main stem (from the lake, west), north and south branches; the Calder River.
const std::vector<std::vector<glm::vec2>>& rivers();

bool pointInPolygon(const std::vector<glm::vec2>& poly, glm::vec2 p);

// Where the map's (0, 0) street corner sits on the world's street grid:
// 65 streets east and 50 south of the world's corner.
constexpr int kGridLineX = 65, kGridLineZ = 50;
constexpr float kPitch = 78.0f; // must match WorldSettings: block 64 m + road 14 m
inline glm::vec2 toWorld(glm::vec2 map, glm::vec2 worldOrigin)
{
    return worldOrigin + glm::vec2(float(kGridLineX), float(kGridLineZ)) * kPitch + map * kMetresPerUnit;
}
inline glm::vec2 toMap(glm::vec2 world, glm::vec2 worldOrigin)
{
    return (world - worldOrigin - glm::vec2(float(kGridLineX), float(kGridLineZ)) * kPitch) / kMetresPerUnit;
}

} // namespace shytown

} // namespace sandbox
