#pragma once
// Where Teo's phone gets a signal: full bars in town, fewer out in the
// country, weak high in the Ironback Mountains and far out on the water, none
// underground (an expressway trench's tunnel, a basement, under water).

#include <glm/vec3.hpp>

namespace sandbox {
class World;
}

namespace sandbox::phone {

// Bars 0..4 at a point (feet or the car's position).
int signalBars(const World& world, const glm::vec3& at);

} // namespace sandbox::phone
