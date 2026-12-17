#pragma once
// Where something is, the way a dispatcher says it: "Michigain Avenue and
// Madcap Street, The Ring" in town, "the county road outside Oakview" out
// of it. Street names are playful parodies of Shy Town's real-life model,
// given to the grid's road lines in order.

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <string>

namespace sandbox {

class World;

namespace services {

// The street a road line is called (lineZ: roads running east-west; lineX: north-south).
std::string streetAlongX(int lineZ);
std::string streetAlongZ(int lineX);
// For the radio: the nearest corner (or "<street> near <cross street>"), then the district or town.
std::string radioPlace(const World& world, glm::vec3 where);

} // namespace services
} // namespace sandbox
