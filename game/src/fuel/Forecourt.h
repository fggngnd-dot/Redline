#pragma once
// A gas station, in metres: where everything on its forecourt stands (so the
// fuel simulation knows where the dispensers, the buried tanks' fill caps and
// vents, and the propane cage are), its collision boxes, and its geometry.
// Shared by the world's collision (WorldMeshes.cpp), the fuel simulation
// (FuelSystem) and its drawing (FuelView).
//
// Local frame: x along the street, z from the back of the plot (-z) to the
// street (+z), y up from the forecourt. The station turns by the site's yaw.
//
// Like a real US station: a kiosk (the shop) at the back, a canopy over two
// or three pump islands, a dispenser on each island with a hose each side,
// two or three tanks buried under the concrete between the pumps and the
// street (fill caps in the pavement, vent pipes up the back corner), a cage
// of 20 lb propane exchange cylinders by the kiosk door, and a price sign by
// the street.

#include "World.h"

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <string>
#include <vector>

namespace sandbox::fuel {

enum class Brand { Shill, Speedweigh, BigProfits, Other };
Brand brandOf(const std::string& name);
const char* brandName(Brand b);
// The brand's colours: its main livery colour and the accent stripe.
void brandColours(Brand b, glm::vec3& main, glm::vec3& accent);

struct ForecourtLayout {
    glm::vec2 half{15.0f, 12.0f};        // the plot (x along the street, z depth)
    glm::vec3 kioskMin{0.0f}, kioskMax{0.0f};
    glm::vec3 canopyMin{0.0f}, canopyMax{0.0f}; // the roof slab (underside at canopyMin.y)
    std::vector<glm::vec3> columns;      // canopy columns (base centres)
    std::vector<glm::vec3> dispensers;   // each dispenser's base centre (on its island)
    glm::vec3 dispenserHalf{0.55f, 0.95f, 0.38f}; // half size (x across the island, y up, z along it)
    std::vector<glm::vec3> fillCaps;     // one per buried tank, in the pavement
    std::vector<glm::vec3> tanks;        // each buried tank's middle (local; below y = 0)
    float tankRadius = 1.3f, tankLength = 9.0f; // ~12,000 gallons (45 m³)
    glm::vec3 vents{0.0f};               // the vent pipes' base (back corner)
    glm::vec3 propaneCage{0.0f};         // the cage's base centre (by the kiosk door)
    glm::vec3 propaneHalf{0.8f, 0.85f, 0.4f};
    int propaneCylinders = 12;
    // About a third of stations also sell propane by the gallon (RV and
    // forklift fills): a 1,000-gallon bulk tank on saddles, fenced, at the back.
    bool bulkTank = false;
    glm::vec3 bulkCentre{0.0f};          // the tank's middle (local)
    float bulkRadius = 0.52f, bulkLength = 4.9f; // 41 in x 16 ft; lies along x
    float bulkPropaneKg = 1500.0f;       // ~80 % full
    glm::vec3 sign{0.0f};                // the price sign's pole base
    glm::vec3 kioskDoor{0.0f};
};

ForecourtLayout forecourtLayout(const FuelSite& site);

// The forecourt's height (world y): the street's kerb.
float forecourtGround(const World& world);
glm::mat3 forecourtRotation(const FuelSite& site);
glm::vec3 forecourtToWorld(const World& world, const FuelSite& site, const glm::vec3& local);
glm::vec3 worldToForecourt(const World& world, const FuelSite& site, const glm::vec3& p);
bool onForecourt(const World& world, const FuelSite& site, const glm::vec3& p, float margin = 0.0f);

// Collision boxes, local (turn with forecourtRotation(), move to forecourtToWorld({0,0,0})):
// the walk-in kiosk (shops/Kiosk), canopy columns and roof, islands, dispensers, propane cage, vent pipes, sign pole.
void forecourtColliders(const FuelSite& site, std::vector<redline::Bounds>& out);

enum class ForecourtPart {
    Base,      // concrete, canopy, islands, cage, vents, sign (the kiosk is shops/Kiosk)
    Slab,      // only the concrete (a station being rebuilt: construction/ draws the rest)
    Lights,    // canopy lights and the sign's panel (drawn when the power's on)
    Count
};
redline::MeshData buildForecourt(const FuelSite& site, ForecourtPart part, int seed);
// One dispenser (local to its base centre), whole or burnt out.
// withoutHose: +1 / -1 leaves that face's nozzle and hose off (it's out, in someone's hand: fuel/RefuelView).
redline::MeshData buildDispenser(Brand brand, bool burnt, int withoutHose = 0);
// One 20 lb propane cylinder (local to its base), for the cage and for the ones that fly.
redline::MeshData buildCylinder();
// The canopy roof alone (local), so it can sag and fall when it burns.
redline::MeshData buildCanopy(const FuelSite& site, bool burnt);

} // namespace sandbox::fuel
