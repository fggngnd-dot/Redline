#pragma once
// Small pieces the plant builders share (trees/CoastPlants, trees/CityPlants):
// grass blades, seed spikes, flower and berry dots, woody stems, season
// colours, and leaf-card shrubs.

#include "Random.h"
#include "trees/Species.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <redline/MeshBuilder.h>

namespace sandbox::trees::kit {

// A grass blade: a thin arching strip of a few segments, both sides, wide at
// the foot and pointed at the tip.
void blade(redline::MeshBuilder& mb, glm::vec3 foot, glm::vec2 dir, float height, float arch, float width, glm::vec3 base,
           glm::vec3 tip, int segments = 2);
// A seed head: a slim spike standing up off a stalk.
void spike(redline::MeshBuilder& mb, glm::vec3 top, float length, float width, glm::vec3 colour, Random& rng);
// Small coloured dots over a shrub's outside: flowers, berries, hips, plums.
void dots(redline::MeshBuilder& mb, Random& rng, glm::vec3 centre, glm::vec3 radii, int count, float size, glm::vec3 colour,
          float spread);
// Twigs: a few thin woody stems from the foot out to the crown's edge.
void stems(redline::MeshBuilder& mb, Random& rng, glm::vec3 radii, int count, glm::vec3 colour);
// Summer's colour, turning to `fall` and then `late` through the year.
glm::vec3 seasonTint(Season s, glm::vec3 summer, glm::vec3 fall, glm::vec3 late);

struct ShrubForm {
    glm::vec3 radii{0.8f, 0.6f, 0.8f};
    int cell = 3;
    float card = 0.55f, density = 34.0f;
    glm::vec3 leaf{1.0f};
    float leafShare = 1.0f; // of the summer's leaves still on
    glm::vec3 wood{0.35f, 0.3f, 0.26f};
};

// A leafy shrub of overlapping leaf-card masses over a few stems.
redline::MeshData shrub(const ShrubForm& f, uint64_t seed, int variant);

} // namespace sandbox::trees::kit
