#pragma once
// Helicopters (fleet F8): the main rotor's thrust along its disc, tilted by the cyclic, sized by the collective
// and the rotor's speed, with ground effect near the ground, translational lift once it moves, less thrust as
// it climbs through its own inflow (more as it sinks); the hub's moment and the rotor's damping turn the body;
// the tail rotor yaws it on the pedals; the fin and tailplane turn it into the airflow at speed; the fuselage
// drags along each axis. A "blade element"-free model of the kind training simulators' simple modes use:
// every number a measured or estimated size of the real type, nothing tuned to feel.
//
// The controls (FlightInput): pitch and roll are the cyclic (pull back: the disc tilts back and the nose comes
// up), yaw the pedals, throttle (held) the collective up and down, throttleIdle the collective right down.
// The thrust levers' place (FlightState::throttleLever) is the engines' condition: above half they run and the
// rotor comes up to flying speed over `spinUp` seconds.
//
// Pure maths, like FlightModel.h.

#include "aircraft/FlightModel.h"

namespace sandbox::aircraft {

// The collective, the engines and the rotor's speed by one step (and the gear, brakes and nosewheel, as on an
// aeroplane).
void stepRotorControls(const FlightSpec& spec, const FlightInput& in, FlightState& s, float dt);

// The forces on a helicopter this step (as aeroForces). s.hubAgl: the hub's height over the ground.
AeroForces rotorForces(const FlightSpec& spec, FlightState& s, const glm::quat& rot, const glm::vec3& velocity,
                       const glm::vec3& angularVelocity, const glm::vec3& wind, float altitude, float dt);

// The collective that holds a hover out of ground effect at this height (0..1).
float hoverCollective(const FlightSpec& spec, float altitude);

// The Lacewing's numbers (AgustaWestland AW109 Power class).
const FlightSpec& lacewingFlight();

// A helicopter's measured sizes (its maker's table and the model's own geometry), from which
// helicopterFlight() works out the rest by the Lacewing's numbers scaled with momentum theory and size:
// the thrust it has to spare from its power over the hover's, the inflow through its disc, its inertias,
// the hub's stiffness and the rotor's damping, the fuselage's drag from its top speed.
struct HelicopterNumbers {
    float emptyKg = 1000.0f, maxKg = 1500.0f; // flown at 60% of its useful load
    float powerKw = 300.0f;                   // all engines' take-off power
    int engines = 1;
    float topSpeed = 60.0f;                   // m/s
    bool turbine = true;                      // turboshafts (else piston engines: slower to start, quicker to spool)
    float rpm = 0.0f;                         // the main rotor's (0: from a 210 m/s blade tip)
    int blades = 3;                           // two: a teetering rotor, with next to no hub stiffness
    enum class Rotors { One, SideBySide, Meshing } rotors = Rotors::One; // twins: no tail rotor
    glm::vec3 hub{0.0f};                      // aircraft frame (twins: between the two)
    float radius = 5.0f;                      // m, each rotor
    float length = 10.0f, width = 2.0f, height = 3.0f; // the fuselage's (m)
    glm::vec3 centreOfMass{0.0f};
    bool fixedGear = true;
};
FlightSpec helicopterFlight(const HelicopterNumbers& n);

} // namespace sandbox::aircraft
