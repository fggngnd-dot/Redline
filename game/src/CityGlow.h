#pragma once
// How much light the island throws up into the sky at night, on a coarse
// grid (Unreal 5.9 study U6, for the clouds' night glow: low cloud over a
// city glows orange from below, as it does over every real one).
//
// Each cell adds up the street lamps on its blocks (the real fixture each one
// holds: StreetProps.h streetLampFixture) and the light leaking from lit
// windows, and keeps what goes UP: the share a lantern sends above the
// horizon (its upward light output ratio: old sodium lanterns send ~20%,
// shielded LED post tops ~3%) plus what the street reflects (~12%).
// Interior light: downtown towers at night leak a few Mlm per km^2.
// Sources: IDA / CIE 126 upward light ratios, Kyba et al. 2015 city light
// emission per area, Falchi et al. 2016 sky brightness atlas.

#include "World.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <vector>

namespace sandbox {

struct CityGlow {
    glm::vec2 origin{0.0f};  // world X/Z of cell (0, 0)'s corner
    float cellSize = 500.0f; // metres
    int cells = 0;           // per side
    // rgb: the upward light's colour (linear, luminance 1); a: lumens going
    // up per square kilometre with every light on.
    std::vector<glm::vec4> grid;

    // Bilinear between cell centres (0 outside the island).
    glm::vec4 at(glm::vec2 worldXZ) const;
};

// Built once per world (a few tens of ms; deterministic).
CityGlow buildCityGlow(const World& world, float cellSize = 500.0f);

} // namespace sandbox
