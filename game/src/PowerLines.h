#pragma once
// Wooden utility poles and the wires they carry: three power lines on a
// crossarm, a phone/cable line lower down, sagging between poles. They run
// along every country road and along the streets of the industrial and
// bungalow districts, one pole every 39 m on one side of the road. Some
// poles carry a transformer drum or a guy wire.
//
// Built into the chunks with the rest of the world (each road strip belongs
// to the block on its high side, as for the street furniture).

#include "World.h"

#include <redline/MeshBuilder.h>

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace sandbox {

// The poles and wires along the roads on the low-X and low-Z sides of block
// (bx, bz). far: poles only, simpler. forCollision: poles only (no wires to
// snag on).
void powerLinesForBlock(redline::MeshBuilder& mb, const World& world, int bx, int bz, bool far, bool forCollision);

// The spacing between poles (metres), and their height.
constexpr float kPoleSpacing = 39.0f;
constexpr float kPoleHeight = 10.6f;

// Where the poles of block (bx, bz)'s road strips stand (as powerLinesForBlock
// builds them): for the utility's line crews (city/LineCrews.cpp).
struct PoleSite {
    uint64_t id = 0;
    glm::vec3 base{0.0f};   // on the ground
    glm::vec3 top{0.0f};    // the pole-top (it leans a little)
    glm::vec3 along{0.0f};  // the road's direction (+X or +Z)
    glm::vec2 toRoad{0.0f}; // across, from the pole toward the road
    bool street = false;    // a city street (else a country road)
    bool transformer = false;
};
void polesForBlock(const World& world, int bx, int bz, std::vector<PoleSite>& out);

} // namespace sandbox
