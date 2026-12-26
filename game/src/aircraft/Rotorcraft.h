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

} // namespace sandbox::aircraft
