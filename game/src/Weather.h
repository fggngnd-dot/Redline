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
void applyRegionalSky(const glm::vec3& camera, redline::Environment& env);

// Adjusts the time of day's colour grade (Environment::grade) for the sky
// here and for wet streets: flatter and cooler under cloud and after rain,
// softer and warmer in haze, colder toward the north coast.
void gradeForWeather(const SkyHere& sky, redline::Environment& env);

} // namespace sandbox
