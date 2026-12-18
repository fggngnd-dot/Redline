#pragma once
// A substation's yard, in metres: where everything in it stands (so the
// simulation knows where the transformers are to shoot, where the breaker
// cabinet is to sabotage, where the gate is), its collision boxes, and its
// geometry. Shared by the world's collision (WorldMeshes.cpp), the power
// simulation (PowerGrid) and its drawing (PowerView).
//
// Local frame: x across the yard, z from the back fence (-z) to the gate
// (+z), y up from the gravel. The yard turns by the site's yaw so its gate
// faces the street.

#include "World.h"

#include <array>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <vector>

namespace sandbox::power {

struct YardLayout {
    static constexpr int kTransformers = 3;
    std::array<glm::vec3, kTransformers> transformers; // centre of each tank's footprint (local, on the gravel)
    glm::vec3 transformerHalf{1.5f, 1.35f, 1.1f};      // the tank (half sizes; it stands on y = 0)
    glm::vec3 cabinet{0.0f};      // the breaker cabinet's front (local): stand here to trip the breakers
    glm::vec3 gate{0.0f};         // the middle of the gate opening (local)
    float gateHalfWidth = 2.6f;
    glm::vec3 houseMin{0.0f}, houseMax{0.0f}; // the control house
    glm::vec3 crewSpot{0.0f};     // where a repair crew works (by the transformers)
};
const YardLayout& yardLayout();

// The yard's gravel height (world y): the street's kerb level in town, a
// level pad on the hillside out in the country.
float yardGround(const World& world, const UtilitySite& site);
glm::mat3 yardRotation(const UtilitySite& site);
glm::vec3 yardToWorld(const World& world, const UtilitySite& site, const glm::vec3& local);
glm::vec3 worldToYard(const World& world, const UtilitySite& site, const glm::vec3& world3);
// Is a point inside the fence?
bool insideYard(const World& world, const UtilitySite& site, const glm::vec3& p, float margin = 0.0f);

// Collision boxes, local to the yard (turn them with yardRotation() and move
// them to yardToWorld({0,0,0})): the pad, fence (but not the gate: PowerGrid
// opens and closes that), control house, transformers, breakers, gantry legs.
void yardColliders(const World& world, const UtilitySite& site, std::vector<redline::Bounds>& out);

// Geometry, local to the yard (draw it with yardRotation() at yardToWorld({0,0,0})).
enum class YardPart {
    Base,        // gravel, kerb, fence, control house, gantries, breakers, signs, light poles
    Lights,      // the lamps on the poles and over the door (drawn only while there's power)
    GateClosed,
    GateOpen,
    Count
};
redline::MeshData buildYard(const World& world, const UtilitySite& site, YardPart part, int seed);
// One transformer (local to its own footprint centre), whole or burnt out.
redline::MeshData buildTransformer(bool burnt, int number);

} // namespace sandbox::power
