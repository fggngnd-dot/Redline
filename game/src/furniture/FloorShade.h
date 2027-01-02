#pragma once

// The shade a piece of furniture throws on the floor it stands on: the light
// its own shape keeps from each spot, worked out once from the model as it
// loads. A thin sheet just above the floor, dark in Vertex::uv.x (0..1), drawn
// with MeshInstance params.w = kFloorShadeDraw. Chair legs, castors and the dark
// under a sofa all come out by themselves.

#include <redline/Mesh.h>

#include <glm/glm.hpp>
#include <vector>

namespace sandbox::furniture {

// See-through (32) and "just darkens by uv.x" (8388608).
constexpr float kFloorShadeDraw = 8388640.0f;

struct ShadeTriangle {
    glm::vec3 a, b, c;
};

// The piece's triangles in its own space, floor at y = 0 (a lighter detail level will do). Empty if nothing of
// it comes near the floor. Its back (-z) usually has a wall close behind: the sheet stops short there.
redline::MeshData floorShade(const std::vector<ShadeTriangle>& piece);

} // namespace sandbox::furniture
