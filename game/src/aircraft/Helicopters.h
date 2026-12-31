#pragma once
// The Helicopters-01 set (vvslov's handed-over helicopters, 12-25): seventeen designs beside the Lacewing, from a
// one-seat ultralight to the twin-rotor Shoebill and the heavy flying crane. Each is flown by the rotor model
// (Rotorcraft.h) with numbers sized from its own maker's table and the model's geometry.

#include "aircraft/Aircraft.h"

#include <vector>

namespace sandbox::aircraft {

void addHelicopters(std::vector<AircraftDesign>& catalogue);

} // namespace sandbox::aircraft
