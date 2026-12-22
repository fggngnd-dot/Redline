#pragma once
// Umbrellas the wind has had: inside out (shape 1) and broken (shape 2). Same frame as a
// whole one: handle at the origin, shaft up +y. Kinds as People draws them.
#include <redline/Mesh.h>

namespace deck::tokyo {
redline::MeshData blownUmbrella(int kind, int shape);
} // namespace deck::tokyo
