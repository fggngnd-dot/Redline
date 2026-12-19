#pragma once
// The sky over Kaskaw changes from place to place: how cloudy it is drifts
// region by region (more over the Ironback Mountains in the west and up
// north), and on clear nights in the far north the northern lights come out.
//
// This is where weather systems will plug in later (fronts, storms, a
// hurricane coming ashore on one side of the island while the other side
// stays calm): anything that decides the sky at a point goes through
// skyAt(), and the renderer only ever sees the values for the camera.

#include <redline/Renderer.h>

#include <glm/vec3.hpp>

namespace sandbox {

namespace weather {
class WeatherSystem;
struct WeatherHere;
struct GroundWater;
} // namespace weather

// The game's weather (weather/WeatherSystem): once set, windAt() follows it
// (storm gusts, gust fronts, a tropical storm's winds) everywhere. Null = the
// old drifting regional wind only (tests, tools).
void setActiveWeather(const weather::WeatherSystem* system);
const weather::WeatherSystem* activeWeather();

struct SkyHere {
    float cloudCover = 0.45f; // 0 clear .. 1 overcast
    float cloudDensity = 1.0f;
    float aurora = 0.0f;      // 0 .. 1 (only shows at night)
    float haze = 0.5f;        // 0 crisp .. 1 a warm, milky summer haze (softer sun, paler distance)
};

// The sky at a point of the island (world metres; north is -Z) at a given
// time (seconds), starting from the time of day's own cloud cover.
SkyHere skyAt(const glm::vec3& position, float timeSeconds, float baseCloudCover);

// The wind at a point (metres per second, horizontal, with gusts): its
// direction and strength drift region by region (stronger on the lake shore
// and up the mountains). Hair, and later flags, smoke and trees, follow it.
glm::vec3 windAt(const glm::vec3& position, float timeSeconds);

// Sets the environment's sky for the camera's position.
// Also grades the picture for it (gradeForWeather).
// With `here` (the weather where the camera is), the weather's cloud cover
// replaces the drifting patches (which still add a little local variation).
void applyRegionalSky(const glm::vec3& camera, redline::Environment& env, const weather::WeatherHere* here = nullptr);

// The weather where the camera is, into the renderer's environment: rain
// (streak density from mm/h), the ground's wetness, true fog, storm darkness
// and the lightning's flicker. Call before applyRegionalSky (the grade reads
// the wetness) and applyCloudFog.
void applyWeather(const weather::WeatherHere& here, const weather::GroundWater& ground, float lightning, redline::Environment& env);
// Rain rate (mm/h) -> the renderer's 0..1 rain amount (drizzle 0.3, steady 0.6, downpour 1).
float rainAmount(float rainRate);

// Fog that follows the clouds (perf/look step 8, like RDR2's fog and clouds
// sharing one weather): call after the final cloud cover and rain are set.
//   - Overcast skies thicken and grey the haze and let it reach higher;
//     rain thickens it more.
//   - The cloud base comes down as the sky closes in (from ~1.5 km to a few
//     hundred metres in a downpour): up in the Ironback Mountains, or on a
//     tall roof, the camera ends up inside the cloud, in thick grey fog.
//   - Mist lies in the low ground at night and at dawn or dusk, most after
//     rain: thick near the ground, gone a few tens of metres up.
struct FogHere {
    float cloudBase = 1500.0f; // metres
    float inCloud = 0.0f;      // 0 .. 1: the camera is inside the cloud
    float mist = 0.0f;         // 0 .. 1: ground mist
};
FogHere fogAt(const glm::vec3& camera, const redline::Environment& env);
// Applies fogAt to the environment's fog (density, height falloff, colour, sun).
FogHere applyCloudFog(const glm::vec3& camera, redline::Environment& env);

// Adjusts the time of day's colour grade (Environment::grade) for the sky
// here and for wet streets: flatter and cooler under cloud and after rain,
// softer and warmer in haze, colder toward the north coast.
void gradeForWeather(const SkyHere& sky, redline::Environment& env);

} // namespace sandbox
