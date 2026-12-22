#pragma once
// Era helpers that need the world (era/Era.h has the rules alone).

#include <glm/vec2.hpp>

namespace sandbox {
class World;
}

namespace sandbox::era {

// Where to set Teo (or the time car) down after a jump: `p` itself when it is
// open ground, else the middle of the nearest street. A spot that was a road
// today can be inside a building in another era (an expressway's corridor is
// city blocks before the 1950s), so nothing lands inside a wall.
glm::vec2 arrivalSpot(const World& world, glm::vec2 p);

} // namespace sandbox::era
