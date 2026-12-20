#pragma once
// Winter S2: what the weather has done to the road under a tyre, as grip and
// drag for the car physics (redline::physics::WheelSurface), and how careful
// traffic drivers are because of it.
//
// Grip is the tyre's peak friction relative to dry asphalt (the handling
// files' tyre curves are dry-road curves). Numbers from the Burckhardt tyre
// model's road fits and winter-road friction surveys:
//   dry asphalt ~1.2, wet ~0.85 (0.70 of dry), packed snow ~0.25-0.35,
//   loose fresh snow ~0.3-0.4, slush ~0.4-0.5, black ice ~0.08 near 0 C
//   (a melt film on top) rising to ~0.2 at -20 C, glare ice ~0.05.
// Deep water and slush lift the tyre off the road at speed (hydroplaning,
// from ~80 km/h in standing water, lower in slush).

#include "weather/WeatherSystem.h"

#include <redline/physics/Vehicle.h>

#include <glm/glm.hpp>

namespace sandbox::weather {

// What is under one wheel.
enum class Ground : uint8_t {
    Road,     // paved: streets, country roads, expressways, car parks
    OffRoad,  // grass, dirt, fields (the open-ground snowpack)
    LakeIce,  // frozen lake, harbour or river (winter S5): bare ice, or snow lying on it
};

struct RoadGripInput {
    GroundWater ground;     // the tile's water, snow, slush, ice and salt
    Ground kind = Ground::Road;
    glm::vec2 position{0.0f}; // where the tyre is (black ice comes in patches)
    float iceSnow = 0.0f;     // LakeIce: m of snow lying on the ice
    float iceRot = 0.0f;      // LakeIce: 0..1 thawing (melt water lying on it)
    float speed = 0.0f;     // m/s of the car (hydroplaning)
};

struct RoadGrip {
    redline::physics::WheelSurface surface; // for the physics
    // What the tyre is mostly on (for sounds, effects and the dev overlay).
    float snow = 0.0f, slush = 0.0f, ice = 0.0f, wet = 0.0f;
    bool onIce = false;     // this wheel is on a black ice patch
    float planing = 0.0f;   // 0..1 how far the tyre has lifted off on water or slush
};

// Friction of ice by temperature (C): wettest and slickest at the melting point.
float iceFriction(float temperatureC);
// Is there a black ice patch at p, for a road glazed over `fraction` (0..1) of its surface?
// Patches ~6-12 m across that stay put (same answer at the same place).
bool blackIcePatch(glm::vec2 p, float fraction);
RoadGrip roadGrip(const RoadGripInput& in);
// The grip a driver expects of a stretch of road (no one sees black ice: they
// allow for it only partly, as a share of the road).
float expectedGrip(const GroundWater& ground);

// How a sensible driver treats a road with this grip (1 = dry): the share of
// the speed limit they drive at, and how hard they're willing to brake (a
// share of the dry braking they'd normally use).
struct WinterCaution {
    float speed = 1.0f;
    float braking = 1.0f;
    float gap = 1.0f; // following distance multiplier
};
WinterCaution winterCaution(float grip);

} // namespace sandbox::weather
