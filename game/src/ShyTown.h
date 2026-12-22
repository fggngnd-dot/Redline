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
    WashingtomeLibrary,  // Shy Town Central Library: red granite and brick, green roof owls
    TheLegume,           // the mirror-polished bean sculpture in Millennial Park
    CourtlandFountain,   // pink marble wedding-cake fountain in Grant-ed Park
    NavelPier,           // the pier: halls, the Pier Wheel Ferris wheel
    FieldMuseum,         // Shy Town Museum of Natural History: white marble, columns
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

// An El line (Shy Town Transit Authority), as a path in map units. The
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
// The year each one opened (its real model's: sources in ShyTown.cpp). World
// leaves out what isn't there yet when WorldSettings::year is in the past.
int landmarkYear(LandmarkId id);
// Shy Town in a past year (WorldSettings::year; 0 = today, which has everything).
// What was built by then, after its real model (sources in ShyTown.cpp).
bool elIn(int year);           // the L: 1892 on
bool expresswaysIn(int year);  // limited access roads: 1951 on (tollways 1958)
bool tollwaysIn(int year);
bool parkwayIn(int year);      // the lakefront drive, a boulevard from the 1880s
bool highwaysIn(int year);     // paved state roads between towns: 1910s on
// The building code's limit on a lot's height, in storeys (0 = none), and
// whether the lot may put an occupied tower above it. `seed` picks which lots.
int heightLimitFloors(int year, uint64_t seed);
// The 1923 zoning: tall buildings step back above the cornice line.
bool setbacksIn(int year);
// Before the fire limits of 1872 most of the city was built of wood (WorldMeshes: clapboard walls).
bool woodenCity(int year);
// Whether this lot is one of the wooden ones in such a year (`density`: the block's, 0..1).
bool woodenLot(int year, uint64_t lotSeed, float density);
// The wooden city's business core (density 0.7 and up): masonry blocks of four and five storeys, cast-iron
// shopfronts and painted signs on the roofs.
bool businessCore(int year, float density);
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
// 97 streets east and 82 south of the world's corner (the world is 128
// chunks, 20 km, across; it was 96 chunks with the corner at 65, 50, and the
// grid lines moved with it, so world positions did not change).
constexpr int kGridLineX = 97, kGridLineZ = 82;
constexpr float kPitch = 78.0f; // must match WorldSettings: block 64 m + road 14 m

// The state grew taller when the world grew to 20 km (island shape milestone
// 4): everything north of y -4200 moves up to 2.25 km further north, and
// everything south of y 5000 up to 1.5 km further south, easing in so
// nothing tears. Shy Town and the middle of the state are untouched. Map
// units (and the coast data authored before the change) are in the old
// layout; growState() takes them to where they are now.
inline float growEase(float t)
{
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}
constexpr float kGrowNorth = 2250.0f, kGrowSouth = 1500.0f;
// West of the city the state widens too (12-19, so the Ironback Mountains
// have room for their valley towns): from x -2700 out over 4 km, up to
// 1.6 km further west. Shy Town's rectangle ends at x -2515: untouched.
constexpr float kGrowWest = 1600.0f, kGrowWestFrom = -2700.0f, kGrowWestEase = 4000.0f;
inline glm::vec2 growState(glm::vec2 p)
{
    return {p.x - kGrowWest * growEase((kGrowWestFrom - p.x) / kGrowWestEase),
            p.y - kGrowNorth * growEase((-4200.0f - p.y) / 2300.0f) + kGrowSouth * growEase((p.y - 5000.0f) / 1970.0f)};
}
inline glm::vec2 shrinkState(glm::vec2 q)
{
    // The stretch is monotonic in x and in y, each on its own: find the old
    // coordinates by bisection.
    float lo = q.y - kGrowSouth - 1.0f, hi = q.y + kGrowNorth + 1.0f;
    for (int i = 0; i < 40; ++i) {
        const float mid = (lo + hi) * 0.5f;
        (growState({0.0f, mid}).y < q.y ? lo : hi) = mid;
    }
    const float y = (lo + hi) * 0.5f;
    lo = q.x - 1.0f;
    hi = q.x + kGrowWest + 1.0f;
    for (int i = 0; i < 40; ++i) {
        const float mid = (lo + hi) * 0.5f;
        (growState({mid, 0.0f}).x < q.x ? lo : hi) = mid;
    }
    return {(lo + hi) * 0.5f, y};
}

inline glm::vec2 toWorld(glm::vec2 map, glm::vec2 worldOrigin)
{
    return growState(worldOrigin + glm::vec2(float(kGridLineX), float(kGridLineZ)) * kPitch + map * kMetresPerUnit);
}
inline glm::vec2 toMap(glm::vec2 world, glm::vec2 worldOrigin)
{
    return (shrinkState(world) - worldOrigin - glm::vec2(float(kGridLineX), float(kGridLineZ)) * kPitch) / kMetresPerUnit;
}

} // namespace shytown

} // namespace sandbox
