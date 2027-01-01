#pragma once
// What a boat looks like (water milestone 2): built in code from the same
// hull numbers the physics floats, so the drawn hull is the one in the water.
// Milestone 3: the whole roster, each with its own deck, cabin, gear and drive.

#include <redline/Mesh.h>

#include <glm/vec3.hpp>

#include <string>

namespace sandbox::water {

struct BoatMeshes {
    redline::MeshData hull;    // hull, deck, console, T-top, rails (hull frame)
    redline::MeshData engine;  // what the helm turns (outboard, jet nozzle, rudder, paddle) about `enginePivot`
    glm::vec3 enginePivot{0.0f};
    float waterline = 0.0f;    // where it floats at rest (hull frame height)
};

BoatMeshes boatMeshes(int model);
// The height (hull frame) the boat floats at, at rest on flat water.
float boatRestWaterline(int model);

// Boats B1: a model built in Blender (tools/boats/build_boat.py) ships as a boat pack,
// assets/boats/<slug>/<slug>.boatpack (magic RLBOATP1, layout in MeshPack.h): "hull" in the hull frame,
// "engine" about the engine pivot. boatMeshes() uses it when it is there, the code-built boat otherwise.
std::string boatSlug(int model);
// The game's own numbers for a model, for build_boat.py (tools/boats/designs/<slug>.json):
// the hull's stations and sections, the sole, the waterline, the deck blocks, the helm, the drive.
std::string boatDesignJson(int model);

} // namespace sandbox::water
