#include "weather/BodyCold.h"

#include <algorithm>
#include <cmath>

namespace sandbox::weather {

namespace {
float smooth01(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
constexpr float kHeatCapacity = 129000.0f; // J per K per m^2 of skin
} // namespace

float windChillC(float airC, float windMs10)
{
    const float v = std::max(windMs10, 0.0f) * 3.6f;
    if (airC > 10.0f || v < 4.8f)
        return airC;
    const float p = std::pow(v, 0.16f);
    return 13.12f + 0.6215f * airC - 11.37f * p + 0.3965f * airC * p;
}

float frostbiteMinutes(float wc)
{
    if (wc > -27.0f)
        return 1e6f;
    if (wc > -40.0f)
        return 30.0f + (wc + 27.0f) / 13.0f * 20.0f; // -27: 30 min .. -40: 10 min
    if (wc > -48.0f)
        return 10.0f + (wc + 40.0f) / 8.0f * 5.0f;   // -40: 10 .. -48: 5
    return std::max(5.0f + (wc + 48.0f) / 7.0f * 3.0f, 1.5f); // -55: 2
}

void stepCold(ColdState& s, const ColdInput& in, float dt)
{
    if (dt <= 0.0f)
        return;
    // Wet: soaked by a swim, damped by rain (and snow, once it melts on him);
    // dries indoors in half an hour, slowly outside (hardly at all in the cold).
    if (in.swimming) {
        s.wet = 1.0f;
    } else if (in.sheltered || in.inCar) {
        s.wet = std::max(s.wet - dt / 1800.0f, 0.0f);
    } else {
        s.wet = std::min(s.wet + dt / 3600.0f * (0.45f * in.rainMmh + (in.airC > -1.0f ? 0.15f : 0.03f) * in.snowMmh), 1.0f);
        s.wet = std::max(s.wet - dt / 3600.0f * (0.15f + 0.03f * std::max(in.airC, 0.0f) + 0.05f * in.windMs), 0.0f);
    }
    const float chillFeel = windChillC(in.airC, in.windMs * 1.4f);
    // Heat made: by how hard he moves, plus shivering when he's cold.
    s.shiver = smooth01(0.25f, 1.6f, s.chill) * (1.0f - smooth01(2.6f, 3.4f, s.chill)); // too cold even to shiver
    const float made = 58.0f + 60.0f * std::min(in.speed, 6.0f) + 150.0f * s.shiver;
    float lost;
    if (in.swimming) {
        lost = 7.0f * std::max(34.0f - in.waterC, 0.0f);
    } else {
        const float outside = in.sheltered ? 21.0f : in.inCar ? 22.0f : chillFeel;
        const float clo = in.clo * (1.0f - 0.7f * s.wet);
        lost = (34.0f - outside) / (0.155f * clo + 0.12f);
        lost *= 1.0f - 0.25f * smooth01(0.1f, 0.6f, s.chill); // blood kept back from the skin
    }
    s.chill = std::clamp(s.chill + (lost - made) * dt / kHeatCapacity, 0.0f, 5.0f);
    // Bare hands and face.
    const float minutes = in.sheltered || in.inCar || in.swimming ? 1e6f : frostbiteMinutes(chillFeel);
    if (minutes < 1e5f)
        s.frost += dt / (minutes * 60.0f) * (in.gloves ? 0.6f : 1.0f); // the face is still bare
    else
        s.frost = std::max(s.frost - dt / 600.0f, 0.0f);
}

} // namespace sandbox::weather
