#pragma once
// A vehicle that also floats (the Corvane Duckling amphibious truck): on land it drives on its wheels as any
// car; once water reaches its hull, the boats' own hull model (water/BoatHull.h: every hull panel cut by the
// water's surface, pressure, friction, slamming) holds it up, and its propeller and rudder drive and steer it.
// Nothing of the boats' code changes: this only borrows hullForces and buildHull, and pushes the car's body.

#include "water/BoatHull.h"

#include <glm/vec3.hpp>

#include <string>

namespace redline::physics {
class PhysicsWorld;
class Vehicle;
} // namespace redline::physics

namespace sandbox::vehicles {

struct AmphibianDesign {
    water::HullShape hull;           // its watertight hull, from a boat builder's numbers
    glm::vec3 keel{0.0f};            // the hull's origin (midships, the keel's lowest point) in the car frame
    glm::vec3 propeller{0.0f};       // car frame
    glm::vec3 rudder{0.0f};          // car frame (it turns with the steering)
    float staticThrust = 1500.0f;    // N, its propeller at a standstill
    float power = 9000.0f;           // W, delivered to the propeller
    float finArea = 0.12f;           // m², the rudder
    float rudderDegrees = 30.0f;     // the rudder's swing at full lock
};

// The amphibian of a model (by its slug), or nullptr.
const AmphibianDesign* amphibianFor(const std::string& slug);

// Carried from step to step (one per car).
struct AmphibianState {
    bool built = false;
    water::HullModel hull;
    water::HydroMemory memory;
    float displaced = 0.0f; // m³ last step
    float thrust = 0.0f;    // N last step
    bool afloat = false;    // the water carries most of its weight
};

// The water's push on its hull and its propeller's and rudder's, for this step (before the physics steps).
// throttle -1..1 (back to reverse), steer -1..1 (+ left, as DriverInput's).
void stepAmphibian(redline::physics::PhysicsWorld& physics, redline::physics::Vehicle& vehicle, float mass,
                   const AmphibianDesign& design, AmphibianState& state, water::WaterSampler& water, float throttle,
                   float steer, float dt);

} // namespace sandbox::vehicles
