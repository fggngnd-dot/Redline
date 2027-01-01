#pragma once
// vvslov's handed-over motorbikes (Round 1, bikes-models-*.zip), converted by tools/bikes/convert_bike.py into
// packs that live in private storage (Redline-Vehicles) and reach the game through cmake/VehiclePacks.cmake, in
// bin/assets/vehicles/<slug>/:
//
//   <slug>.bike             how it moves: wheels, pivots and axes, seat, lamps, tail pipes, sizes (text)
//   <slug>.bikepack         LOD1-3, each split into the groups the game moves ("<group>@<lod>")
//   <slug>.near.bikepack    the full model (up to 870,000 triangles), "<group>@0"
//
// Groups: body, steer (bars, clamps, upper fork, dash), fork (lower legs, axle, calipers: slides up the
// steering axis), wheel_front, wheel_rear (centred on their axle), swingarm (with the chain), stand, brake_lever,
// clutch_lever, throttle, brake_pedal, gear_lever, and each one's glass as "<group>_glass".
//
// A model whose pack isn't there (a clone without access) isn't spawned: the drawn motorbikes stand in.
// Bike frame as everywhere in bikes/: +Z forward, +Y up, +X to the rider's left, ground y = 0, origin midway
// between the axles.

#include <redline/Mesh.h>

#include <glm/vec3.hpp>

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sandbox::bikes {

struct BikeDesign;

struct BikePackPiece {
    glm::vec3 pivot{0.0f}, axis{1.0f, 0.0f, 0.0f};
    float lo = 0.0f, hi = 0.0f; // degrees (a slide: metres)
};

struct BikePackInfo {
    std::string slug, name;
    int year = 0;
    glm::vec3 size{0.0f};
    float wheelbase = 0.0f;
    glm::vec3 wheelCentre[2]{}; // front, rear (at rest)
    float wheelRadius[2]{}, wheelWidth[2]{};
    glm::vec3 seat{0.0f};
    glm::vec3 paint{-1.0f}; // the colour it was handed over in (sRGB; x < 0: none given)
    std::map<std::string, BikePackPiece> pieces;
    std::map<std::string, glm::vec3> points; // exhaust_tip_N, light_head_L, light_tail, engine...
    int triangles[4]{};
    const BikePackPiece* piece(const std::string& n) const
    {
        auto it = pieces.find(n);
        return it == pieces.end() ? nullptr : &it->second;
    }
};

// The model's .bike file, read once (null if the design has no pack or it isn't there).
const BikePackInfo* bikePackInfo(const BikeDesign& d);
// Is the model drawn from a pack (and so may be spawned)? Models with no pack slug are always available.
bool bikeAvailable(const BikeDesign& d);
// The pack's meshes, "<group>@<lod>" (near = the full model). Empty if it isn't there.
std::vector<std::pair<std::string, redline::MeshData>> readBikePack(const std::string& slug, bool near);

} // namespace sandbox::bikes
