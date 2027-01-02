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
// kitPoles: the poles themselves are drawn as vvslov's models instead (props/StreetKit: main draws them near
// the camera), so only their wires are built here, hung from the models' own hang points.
void powerLinesForBlock(redline::MeshBuilder& mb, const World& world, int bx, int bz, bool far, bool forCollision,
                        bool kitPoles = false);

// The spacing between poles (metres), and their height.
constexpr float kPoleSpacing = 39.0f;
constexpr float kPoleHeight = 10.6f; // the older, code-built pole
// How tall the poles are now: vvslov's wooden pole (props/StreetKit) where it's been fetched, else kPoleHeight.
// Every pole is that height, whether drawn as the model or (further off, and for collision) as the simple one.
float poleHeight();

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
    // The wires (storm damage): the span from this pole on to the next one,
    // and the one coming in from the pole before, where they exist.
    bool hasNext = false;
    uint64_t nextId = 0;
    glm::vec3 nextBase{0.0f}, nextTop{0.0f};
    bool hasPrev = false;
    uint64_t prevId = 0;
};
// The points the three power lines and the cable hang from on a pole (as
// powerLinesForBlock builds them): [0], [1] the crossarm's ends, [2] the
// pole-top pin, [3] the cable clamp lower down.
void poleAttachPoints(const glm::vec3& base, const glm::vec3& along, glm::vec3 out[4]);
void polesForBlock(const World& world, int bx, int bz, std::vector<PoleSite>& out);

} // namespace sandbox
