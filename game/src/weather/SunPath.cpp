#include "SunPath.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::weather {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kDeg = kPi / 180.0f;
constexpr float kLongitude = -87.63f; // Chicago
constexpr float kZoneMeridian = -90.0f; // Central time

// Solar declination (degrees) and the equation of time (minutes), NOAA's
// fractional-year series.
void solar(float day, float hour, float& decl, float& eqTime)
{
    const float g = 2.0f * kPi / 365.0f * (day + (hour - 12.0f) / 24.0f);
    eqTime = 229.18f * (0.000075f + 0.001868f * std::cos(g) - 0.032077f * std::sin(g) - 0.014615f * std::cos(2.0f * g) -
                        0.040849f * std::sin(2.0f * g));
    decl = (0.006918f - 0.399912f * std::cos(g) + 0.070257f * std::sin(g) - 0.006758f * std::cos(2.0f * g) +
            0.000907f * std::sin(2.0f * g) - 0.002697f * std::cos(3.0f * g) + 0.00148f * std::sin(3.0f * g)) /
           kDeg;
}

// Unit vector from altitude-free hour angle and declination (degrees).
glm::vec3 skyDirection(float hourAngleDeg, float declDeg)
{
    const float phi = kShyTownLatitude * kDeg, d = declDeg * kDeg, H = hourAngleDeg * kDeg;
    // East-north-up: the body's position on the celestial sphere.
    const float east = -std::cos(d) * std::sin(H);
    const float north = std::cos(phi) * std::sin(d) - std::sin(phi) * std::cos(d) * std::cos(H);
    const float up = std::sin(phi) * std::sin(d) + std::cos(phi) * std::cos(d) * std::cos(H);
    return glm::normalize(glm::vec3(east, up, -north));
}

// The sun's hour angle (degrees) at a clock hour.
float hourAngle(float day, float clockHour, float eqTime)
{
    const float standard = clockHour - (daylightSaving(day) ? 1.0f : 0.0f);
    const float solarMinutes = standard * 60.0f + eqTime + 4.0f * (kLongitude - kZoneMeridian);
    return solarMinutes / 4.0f - 180.0f;
}

float crossing(float day, bool setting)
{
    float decl, eq;
    solar(day, setting ? 17.0f : 7.0f, decl, eq);
    const float phi = kShyTownLatitude * kDeg, d = decl * kDeg;
    const float cosH = (std::sin(-0.833f * kDeg) - std::sin(phi) * std::sin(d)) / (std::cos(phi) * std::cos(d));
    const float H = std::acos(std::clamp(cosH, -1.0f, 1.0f)) / kDeg;
    const float solarNoon = 720.0f - 4.0f * (kLongitude - kZoneMeridian) - eq; // minutes, standard time
    const float m = solarNoon + (setting ? 4.0f : -4.0f) * H;
    return m / 60.0f + (daylightSaving(day) ? 1.0f : 0.0f);
}

} // namespace

bool daylightSaving(float day) { return day >= 70.0f && day < 307.0f; }

glm::vec3 sunDirectionAt(float day, float clockHour)
{
    float decl, eq;
    solar(day, clockHour, decl, eq);
    return skyDirection(hourAngle(day, clockHour, eq), decl);
}

float sunsetHour(float day) { return crossing(day, true); }
float sunriseHour(float day) { return crossing(day, false); }

glm::vec3 moonDirectionAt(float day, float clockHour, float* lit)
{
    // Days since a new moon (one fell on 2026-12-09, day 342 of 2026's year;
    // the game's years repeat, so the cycle just runs on the day number).
    const float age = std::fmod(std::fmod(day + clockHour / 24.0f - 342.0f, 29.53f) + 29.53f, 29.53f);
    const float phase = age / 29.53f; // 0 new, 0.5 full
    if (lit)
        *lit = 0.5f - 0.5f * std::cos(2.0f * kPi * phase);
    float decl, eq;
    solar(day, clockHour, decl, eq);
    // The moon runs behind the sun by its phase (~50 minutes a day) and its
    // declination swings opposite: a winter full moon rides high.
    const float moonDecl = 23.44f * std::sin(2.0f * kPi * ((284.0f + day) / 365.0f + phase));
    return skyDirection(hourAngle(day, clockHour, eq) - 360.0f * phase, moonDecl);
}

} // namespace sandbox::weather
