#pragma once
// Real interiors for the city's buildings (the interiors milestones I1+):
// which buildings get one, their floor plans placed in the world, and the
// geometry the world's interiors layer draws and collides with.
//
//   planForLot()     the plan of a lot's building, placed (or false: no interior)
//   buildInterior()  its rooms, walls, floors, ceilings, stairs and doors as a mesh
//   blockSummary()   homes, workplaces and their doors on a block (for NPC routines)
//
// Every Interior-tier building (buildings/Catalog.h) whose use has a plan
// pattern gets one. The facade (WorldMeshes.cpp) asks the same question, so
// its windows show the real rooms close up and its front gets a real door.

#include "World.h"
#include "buildings/Catalog.h"
#include "interiors/FloorPlan.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace redline { class MeshBuilder; }

namespace sandbox::interiors {

// A plan's frame in the world: u along the street front, v back into the lot.
struct Frame {
    glm::vec2 origin{0.0f};    // world x/z of u = 0, v = 0
    glm::vec2 u{1, 0}, v{0, 1}; // unit directions (world x/z)
    float baseY = 0.0f;        // the ground floor's finished floor (world y)
    int facing = 0;            // which way the front faces: 0 -Z, 1 +Z, 2 -X, 3 +X

    glm::vec3 P(float pu, float pv, float y) const
    {
        const glm::vec2 p = origin + u * pu + v * pv;
        return {p.x, baseY + y, p.y};
    }
    glm::vec3 dir(float du, float dv) const
    {
        const glm::vec2 p = u * du + v * dv;
        return {p.x, 0.0f, p.y};
    }
    // World x/z -> plan u/v.
    glm::vec2 toPlan(glm::vec2 world) const
    {
        const glm::vec2 d = world - origin;
        return {d.x * u.x + d.y * u.y, d.x * v.x + d.y * v.y};
    }
};
Frame frameFor(const Lot& lot, int facing, float baseY);
// Plan side (0 front, 1 back, 2 low u, 3 high u) -> world side (0 -Z, 1 +Z, 2 -X, 3 +X).
int worldSide(int facing, int planSide);

struct PlacedPlan {
    FloorPlan plan;
    Frame frame;
    buildings::BuildingInfo info;
    uint64_t lotSeed = 0;
    bool valid() const { return plan.valid(); }
};

// Floors with real rooms, at most (the rest keep the window shader's rooms).
constexpr int kMaxRealFloors = 8;

// The plan of a city lot's building, if it gets a real interior: an
// Interior-tier building of a plannable use whose plan passes every rule.
// `baseY`: the ground floor's level (the kerb top, as the city builds it).
bool planForLot(const BlockPlan& block, const Lot& lot, float baseY, PlacedPlan& out);

// A building's condition is worked out from its block, lot and seed (I11b); these
// overrides replace it for one building (by lot seed): the few things a save needs
// to remember on top of the seed (a building that burned in play, a flat done up),
// and screenshot flags. Thread-safe. Takes effect wherever the building is planned
// from then on (blocks already built keep what they had until they're built again).
void setConditionOverride(uint64_t lotSeed, const Condition& c);
void clearConditionOverride(uint64_t lotSeed);
bool conditionOverride(uint64_t lotSeed, Condition& out);

// The interior's geometry: floors, ceilings, the inside faces of the walls
// with their doors and windows, trim, stairs, landings and rails, lift doors,
// light fittings. `collision`: the shapes for physics instead (flights of
// stairs as smooth ramps, no trim or fittings).
void buildInterior(redline::MeshBuilder& mb, const PlacedPlan& placed, bool collision);

// Homes and workplaces on a block, from the plans (no geometry).
struct UnitSummary {
    uint64_t building = 0;   // the lot's seed (stable id)
    int unit = 0;            // index into its plan's units
    UnitKind kind = UnitKind::Flat;
    std::string label;       // "2R", "Suite 300"...
    glm::vec3 door{0.0f};    // the unit's own front door (world)
    glm::vec3 street{0.0f};  // the building's street door, on the sidewalk side (world)
    int floor = 0;
    int bedrooms = 0;
    std::string business;    // a shop unit's name and trade ("Kelly's Tap, a tavern"; I6), else empty
};
struct BlockSummary {
    std::vector<UnitSummary> units;
    int homes = 0;       // flats and lofts
    int beds = 0;        // people the homes hold (2 per bedroom, 1 for a studio)
    int jobPosts = 0;    // rough staff count of the shops, offices, hotel and warehouses
};
BlockSummary blockSummary(const BlockPlan& block, float baseY);

// Is this lot's building finished inside (I7): planned, furnished, fitted and
// dressed, every rule passing? The property empire puts a building up for
// sale only once this is true (vvslov 12-19: no properties before real
// interiors), via empire::Properties::setOpen. ~20 ms: work it out once per
// lot and keep the answer.
bool interiorReady(const BlockPlan& block, const Lot& lot, float baseY);

} // namespace sandbox::interiors
