#pragma once
// The Planes-01 set (vvslov's handed-over aeroplanes, 12-26): nineteen aircraft from a 1903 canard biplane to a
// swing-wing giant. The eleven the files call "Vvslov Aircraft" are Kestren Aerospace (re-exported with Kestren
// badges and lettering). Each propeller aeroplane flies on the Whinchat's measured stability and control
// derivatives (they are per unit of wing, speed and size), sized by planeFlight() from its own type's table:
// wing, weights, power, propeller and top speed.

#include "aircraft/Aircraft.h"

#include <vector>

namespace sandbox::aircraft {

struct PlaneNumbers {
    float emptyKg = 767.0f, maxKg = 1157.0f;
    float wingArea = 16.2f, span = 11.0f, length = 8.28f;
    float powerKw = 134.0f;      // each engine, take-off
    int engines = 1;
    float propDiameter = 1.93f;  // m
    float topSpeed = 63.8f;      // m/s, level at full power near sea level
    bool turbine = false;        // a turboprop: slower to spool, reverse pitch on the ground
    bool fixedGear = true;
    bool tailwheel = false;
    float restPitch = 0.0f;      // radians nose up, parked (a taildragger)
    bool biplane = false;        // two wings, one above the other: less induced drag for the span (Munk's biplane
                                 // factor, about 0.8 at the flyer's gap), and the era's thin, deeply cambered wing
                                 // (1 in 20) lifts more at no angle
    bool flaps = true;           // has flaps (the 1903 flyer has none: every notch flies as the first)
    bool dropsGear = false;      // its wheels are a trolley it lets go of (FlightSpec::dropsGear)
    float jetKn = 0.0f;          // a jet: each engine's static thrust (kN; with reheat where it has it) instead of
                                 // propellers. The jets fly on the Zephyrine's (Learjet) derivatives, the heavies
                                 // (over 60 t) on the Cloudbreak's, a heavy turboprop (over 15 t) on the Brambling's
    bool reversers = false;      // a jet with thrust reversers
    float rocketKn = 0.0f;       // a rocket motor's thrust (kN) instead of propellers; and its fuel, as seconds
    float rocketBurn = 0.0f;     // at full throttle
    glm::vec3 centreOfMass{0.0f};
};

// The flight numbers from a type's table, the rest a yardstick's (the Whinchat's, Cessna 172, for light propeller
// aeroplanes) scaled by mass, size and power.
FlightSpec planeFlight(const PlaneNumbers& n);

void addPlanesOne(std::vector<AircraftDesign>& catalogue);

} // namespace sandbox::aircraft
