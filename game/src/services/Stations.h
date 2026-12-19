#pragma once
// Where the emergency services work from: police stations, hospitals and
// firehouses. Shy Town's come from the map draft (its 16 police districts and
// 4 hospitals) plus the city's firehouses; every other town on the island has
// a sheriff's office and a firehouse, and each county seat a hospital.
//
// The agencies, in the game's playful style:
//   Shy Town P.D. ("We Serve and Protect. Mostly.")
//   Shy Town Fire Dept. (engines and ambulances run out of the firehouses)
//   Crook County Sheriff, and the sheriffs of the other counties
//   hospitals from the map draft: Northlake Memorial (Level 1 trauma),
//   St. Olaf, Lakeside Mercy, University Medical Center.

#include "../World.h"

#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace sandbox {

// Army: the Kaskaw National Guard (Fort Ironclad, and its armories in the city): only a
// six-star manhunt calls them out.
enum class StationKind { Police, Hospital, Fire, Army };

struct Station {
    StationKind kind = StationKind::Police;
    std::string name;      // "Shy Town P.D. 16th District"
    glm::vec2 door{0.0f};  // the front door, on the sidewalk
    glm::vec2 bay{0.0f};   // in the moving lane outside: where vehicles pull up
    float yaw = 0.0f;      // the way the front faces (toward the street; 0 = +Z)
    int bx = 0, bz = 0;    // the city block it stands on
    float headingYaw = 0.0f; // the way traffic in front of it drives (for parked vehicles)
};

namespace services {

// Every station on the island (worked out once per world).
const std::vector<Station>& stations(const World& world);
// The nearest of a kind (by straight-line distance), or nullptr.
const Station* nearest(const World& world, StationKind kind, glm::vec2 p);
const char* kindName(StationKind kind);

} // namespace services
} // namespace sandbox
