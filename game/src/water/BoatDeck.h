#pragma once
// Walking aboard (boats B1): the solid shape of a boat as the physics sees
// it, built so a person can stand in the cockpit, walk round the console and
// lean on the gunwale while the boat moves under them. Its outside is the
// hull, so it hits docks, the shore and other boats as before.
//
// Pieces (one Jolt compound, all convex):
//   - below the sole: the hull cut level at the cockpit sole (the deck you stand on);
//   - the decked-over ends forward and aft of the open cockpit, up to the gunwale;
//   - the cockpit's walls, one slab per station each side, gunwale to sole;
//   - the transom's inside wall;
//   - the design's blocks (console, leaning post, seats, cabin).
// The weight and inertia stay the plain hull's, so boats handle as they always did.
//
// Also here: the grips a swimmer climbs aboard by (along the gunwale, low
// points first) and the deck height at a point.

#include "water/BoatHull.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/MassProperties.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <glm/vec3.hpp>

#include <cstdint>
#include <vector>

namespace sandbox::water {

struct BoatDesign;

// A place on the gunwale to climb aboard from the water (hull frame).
struct BoatGrip {
    uint32_t boat = 0;          // Boat::id
    glm::vec3 point{0.0f};      // on top of the gunwale (where the hands go)
    glm::vec3 normal{1.0f, 0.0f, 0.0f}; // outward, level
    glm::vec3 standAt{0.0f};    // feet on the sole just inside
    float freeboard = 1.0f;     // gunwale height above the water at rest (m)
};

struct BoatShape {
    JPH::RefConst<JPH::Shape> shape; // centre of mass at the design's
    JPH::MassProperties mass;        // the solid hull's, scaled to the design's mass
    int pieces = 0;
};

BoatShape buildBoatShape(const BoatDesign& d, const HullModel& hull);

// The gunwale grips along both sides (and the transom's swim platform if it has one), hull frame.
std::vector<BoatGrip> boatGrips(const BoatDesign& d, const HullModel& hull, float restWaterline);

// The cockpit sole's height (hull frame) at a fraction t of the length, as the shape has it.
float soleHeight(const BoatDesign& d, const HullModel& hull, float t);

} // namespace sandbox::water
