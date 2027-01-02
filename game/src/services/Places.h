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
// The same names as numbers: 0..39 the east-west streets, 40..75 the north-south ones, in Places.cpp's order
// (the cells of the street name sheet, assets/props/street-names.png: tools/props/print_street_names.py).
int streetNumberAlongX(int lineZ);
int streetNumberAlongZ(int lineX);
constexpr int kStreetNames = 76;
// For the radio: the nearest corner (or "<street> near <cross street>"), then the district or town.
std::string radioPlace(const World& world, glm::vec3 where);
// The street someone is moving along and the next cross street ahead of them
// ("Michigain Avenue", "Madcap Street"). Both empty out of town; `toward`
// empty when standing still.
struct StreetTravel {
    std::string street, toward;
};
StreetTravel streetTravel(const World& world, glm::vec3 where, glm::vec3 velocity);

} // namespace services
} // namespace sandbox
