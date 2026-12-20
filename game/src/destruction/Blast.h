#pragma once
// How hard a blast hits at a distance: peak side-on overpressure from the
// charge's TNT-equivalent mass, by Hopkinson-Cranz cube-root scaling and
// Mills' (1987) fit to the free-air curve:
//
//     Z = R / W^(1/3)   (m / kg^(1/3))
//     P = 1772/Z^3 - 114/Z^2 + 108/Z   (kPa)
//
// and what that pressure does (NOAA ALOHA / DoD damage tables): windows
// crack from ~1 kPa and most panes go by 3.5-7 kPa (0.5-1 psi), plaster and
// partitions by ~15 kPa, wood-frame and brick walls fail at 35-55 kPa
// (5-8 psi), and by ~70 kPa (10 psi) a house is gone.
//
// Charges (TNT equivalent): a hand grenade ~0.25 kg (M67: 180 g Comp B), an
// RPG high-explosive warhead ~0.7 kg, a sticky bomb (a C4 block) ~1.3 kg, a
// car going up ~1.5 kg (fuel and tank, a deflagration more than a bang), a
// car bomb from ~200 kg (the DHS stand-off chart's "car": 500 lb).

#include <glm/vec3.hpp>

namespace sandbox::destruction {

// Peak overpressure (kPa) `distance` metres from `tntKg` of TNT equivalent.
float overpressureKpa(float tntKg, float distance);
// How far out the overpressure is still `kpa` (the inverse of the above).
float rangeForKpa(float tntKg, float kpa);

// Thresholds (kPa).
inline constexpr float kGlassCracks = 1.0f;  // the weakest, biggest panes
inline constexpr float kGlassBreaks = 3.5f;  // most windows (ALOHA's 1 psi level of concern is 6.9)
inline constexpr float kPlasterCracks = 15.0f;
inline constexpr float kWallsFail = 35.0f;   // wood frame, unreinforced brick
inline constexpr float kHouseGone = 70.0f;

// The charges the game sets off (kg TNT equivalent).
inline constexpr float kGrenadeKg = 0.25f;
inline constexpr float kRocketKg = 0.7f;
inline constexpr float kStickyKg = 1.3f;
inline constexpr float kCarFireKg = 1.5f;

// The older (radius, strength) blasts (Simulation::blastAt): the charge that
// reaches 20 kPa at `radius` (a burning car's 9 m comes out ~2.6 kg).
float chargeForRadius(float radius);
// And back: the radius and strength the older systems (cars, props, the
// fuel and reactor sims) take for a charge.
float blastRadius(float tntKg);
float blastStrength(float tntKg);

} // namespace sandbox::destruction
