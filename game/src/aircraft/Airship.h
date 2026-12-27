#pragma once
// Airships (fleet F9): a blimp floats on its helium, flown a little heavy and kept up by its hull's lift as it
// moves, the way real ones are. Below the pressure height the gas's lift stays the same as it climbs (the gas
// swells into the ballonets); above it the valves vent and the lift falls away with the air. The hull is a long
// body of revolution: drag along it and across it, a little lift with its angle to the air, and the Munk moment
// (the potential flow's turning of a long body broadside, here the share a real hull keeps) that the fins work
// against; the fins give lift at their angle to the local air (so they damp turns and pitching too), the
// elevators and rudders move them. The gas's lift acts at the envelope's centre, well above the centre of mass,
// so it hangs level like a pendulum. Two pusher propellers on the gondola, with reversing pitch.
//
// The controls (FlightInput): pitch the elevator wheel (pull back: nose up), yaw and roll both the rudders (a
// blimp has no ailerons), throttle the engines' levers, reverse (held, levers back) the propellers' reverse
// pitch, in the air too. The gear is fixed.
//
// Pure maths, like FlightModel.h.

#include "aircraft/FlightModel.h"

namespace sandbox::aircraft {

// The levers, the surfaces and the engines by one step.
void stepAirshipControls(const FlightSpec& spec, const FlightInput& in, FlightState& s, float dt);

// The forces on an airship this step (as aeroForces): its gas's lift, the hull's and fins' air, the propellers.
// (Its weight is the physics' gravity.)
AeroForces airshipForces(const FlightSpec& spec, FlightState& s, const glm::quat& rot, const glm::vec3& velocity,
                         const glm::vec3& angularVelocity, const glm::vec3& wind, float altitude, float dt);

// The gas's lift (N) at this height.
float airshipStaticLift(const FlightSpec& spec, float altitude);

// The Cumulus's numbers (Goodyear GZ-20A class).
const FlightSpec& cumulusFlight();

} // namespace sandbox::aircraft
