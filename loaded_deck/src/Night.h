#pragma once
// The night of 24 September 1964: the clock, the sun over Tokyo, and Typhoon
// Wilda's gales building toward the small hours.
#include <redline/Clouds.h>
#include <redline/Renderer.h>

namespace deck {

// Hours count on past midnight: 18 = 6 pm, 24 = midnight, 30 = 6 am.
inline constexpr float kNightFrom = 18.0f, kNightTo = 30.0f;

struct Weather {
    float wind = 6.0f;       // m/s, mean at street level
    float gust = 1.0f;       // the wind now over the mean
    float rain = 0.0f;       // mm/h
    float wet = 0.0f;        // 0..1 how wet the ground is
    float puddles = 0.0f;    // 0..1
    float severity = 0.0f;   // 0..1
    float sea = 0.6f;        // significant wave height in the bay, m
    glm::vec2 toward{0.0f, -1.0f}; // the way it blows
    float flash = 0.0f;      // lightning now
};
Weather weatherAt(float hour, float seconds);
// Direction toward the sun over Tokyo (+x east, +y up, +z south).
glm::vec3 sunAt(float hour);
// The typhoon's overcast: cloud from edge to edge, low, thicker here and there.
redline::clouds::CloudMap stormClouds();
redline::Environment lightAt(float hour, const Weather& w, float seconds);

} // namespace deck
