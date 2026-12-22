#pragma once
// The power grid of Kaskaw, as data: the eleven substations that carry the
// Kaskaw Point Nuclear Generating Station's power to the island, where each
// one stands on the map draft and the area it feeds. Pure data (glm only),
// so the world layout (World.cpp) can find each one a plot without knowing
// anything else about power.
//
// The order of the list is the map's numbering (Substation 01..11). The
// order the Blackout Sequence wants is a different one (BlackoutSequence.h).

#include <glm/vec2.hpp>

#include <vector>

namespace sandbox::power {

struct SubstationDef {
    const char* name;      // "Substation 04"
    const char* district;  // the area it feeds, as people say it ("the West Side")
    glm::vec2 map;         // where the map draft puts it (Shy Town map units)
    glm::vec2 areaMin, areaMax; // the area it feeds (map units, a box round the district)
    bool county;           // feeds a whole county (out in the country) rather than a city district
};

// The yard: a fenced gravel rectangle (metres, half width across the gate side, half depth).
inline constexpr glm::vec2 kYardHalf{15.0f, 11.0f};

// All eleven, in map order.
const std::vector<SubstationDef>& substationDefs();

// The utility company on the signs and the trucks (a parody, like every brand in Kaskaw).
inline constexpr const char* kUtilityName = "Lakeshore Electric";

// The nuclear plant that feeds them all (map units).
inline constexpr glm::vec2 kReactorMap{1790.0f, 880.0f};

} // namespace sandbox::power
