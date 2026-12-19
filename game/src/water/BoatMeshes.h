#pragma once
// What a boat looks like (water milestone 2): built in code from the same
// hull numbers the physics floats, so the drawn hull is the one in the water.
// Milestone 3 replaces these with Blender models for the whole roster.

#include <redline/Mesh.h>

#include <glm/vec3.hpp>

namespace sandbox::water {

struct BoatMeshes {
    redline::MeshData hull;    // hull, deck, console, T-top, rails (hull frame)
    redline::MeshData engine;  // the outboard, drawn turned by the steering about `enginePivot`
    glm::vec3 enginePivot{0.0f};
};

BoatMeshes boatMeshes(int model);

} // namespace sandbox::water
