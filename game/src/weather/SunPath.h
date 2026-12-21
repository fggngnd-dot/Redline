#pragma once
// Seasons S11: where the sun and the moon are over Shy Town. Shy Town sits at
// Chicago's latitude (41.9 N) on Central time (90 W meridian; the city is at
// 87.6 W, so its solar noon comes ~10 minutes before 12 on standard time),
// with daylight saving from mid-March to early November. So a December day is
// dark by 4:20 PM and a June evening stays light until 8:30.
//
// World axes: +X is east (the lake), -Z is north.

#include <glm/vec3.hpp>

namespace sandbox::weather {

constexpr float kShyTownLatitude = 41.88f;

// True on the clock during daylight saving (US rules: second Sunday of March
// to first Sunday of November; taken as days 70-307 of the year).
bool daylightSaving(float dayOfYear);
// Unit vector toward the sun for a day of the year (0-365) at a clock hour
// (local time, 0-24). Below the horizon at night (y < 0).
glm::vec3 sunDirectionAt(float dayOfYear, float clockHour);
// The clock hour the sun sets / rises on that day (its centre at -0.83
// degrees: refraction and its half width).
float sunsetHour(float dayOfYear);
float sunriseHour(float dayOfYear);
// The moon: its direction and how much of it is lit (0 new .. 1 full), on a
// 29.53-day cycle; a full moon rides opposite the sun (high in winter).
glm::vec3 moonDirectionAt(float dayOfYear, float clockHour, float* lit = nullptr);

} // namespace sandbox::weather
