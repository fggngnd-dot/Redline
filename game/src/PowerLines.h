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

namespace sandbox {

// The poles and wires along the roads on the low-X and low-Z sides of block
// (bx, bz). far: poles only, simpler. forCollision: poles only (no wires to
// snag on).
void powerLinesForBlock(redline::MeshBuilder& mb, const World& world, int bx, int bz, bool far, bool forCollision);

// The spacing between poles (metres), and their height.
constexpr float kPoleSpacing = 39.0f;
constexpr float kPoleHeight = 10.6f;

} // namespace sandbox
