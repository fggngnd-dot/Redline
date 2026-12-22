#include "Night.h"

#include "Core.h"

#include <algorithm>

namespace deck {

namespace {
// (hour, mean wind m/s, rain mm/h, sea m). The storm passes over the Sea of
// Japan to the west: southerly gales here, worst from one to three.
struct Row { float hour, wind, rain, sea; };
constexpr Row kNight[] = {{18.0f, 6.0f, 0.4f, 0.5f},  {19.5f, 8.0f, 3.0f, 0.8f},  {21.0f, 11.0f, 7.0f, 1.3f}, {23.0f, 15.0f, 14.0f, 2.1f},
                          {25.0f, 21.0f, 26.0f, 3.2f}, {27.0f, 22.0f, 22.0f, 3.6f}, {28.5f, 15.0f, 6.0f, 2.6f}, {30.0f, 9.0f, 0.3f, 1.6f}};
float hash(float n) { return glm::fract(std::sin(n * 127.1f) * 43758.5453f); }
float wander(float t) // -1..1, smooth
{
    const float i = std::floor(t), f = t - i, u = f * f * (3.0f - 2.0f * f);
    return glm::mix(hash(i), hash(i + 1.0f), u) * 2.0f - 1.0f;
}
} // namespace

Weather weatherAt(float hour, float seconds)
{
    hour = std::clamp(hour, kNightFrom, kNightTo);
    Weather w;
    for (size_t i = 0; i + 1 < std::size(kNight); ++i) {
        const Row &a = kNight[i], &b = kNight[i + 1];
        if (hour < a.hour || hour > b.hour)
            continue;
        const float t = (hour - a.hour) / (b.hour - a.hour);
        w.wind = glm::mix(a.wind, b.wind, t);
        w.rain = glm::mix(a.rain, b.rain, t);
        w.sea = glm::mix(a.sea, b.sea, t);
    }
    // Rain comes in bands; gusts run half as strong again as the mean.
    w.rain *= 1.0f + 0.45f * wander(seconds * 0.021f);
    w.gust = 1.0f + 0.32f * wander(seconds * 0.13f) + 0.18f * wander(seconds * 0.61f + 40.0f);
    w.severity = glm::clamp((w.wind - 7.0f) / 15.0f, 0.0f, 1.0f);
    w.wet = glm::smoothstep(18.0f, 18.8f, hour) * 0.85f + 0.15f;
    w.puddles = glm::smoothstep(18.7f, 22.0f, hour);
    const float a = radians(8.0f) + 0.25f * wander(seconds * 0.017f + 9.0f); // from the south, wandering
    w.toward = {std::sin(a), -std::cos(a)};
    // Lightning over the bay, now and then once it is bad.
    const float slot = std::floor(seconds / 7.0f), in = seconds - slot * 7.0f - 1.0f;
    if (hash(slot + 3.0f) < 0.35f * w.severity && in > 0.0f && in < 0.6f)
        w.flash = std::exp(-in * 9.0f) * (0.6f + 0.4f * std::cos(in * 70.0f));
    return w;
}

glm::vec3 sunAt(float hour)
{
    // 35.67 N, the day after the equinox; the sun crosses due south at 11:33.
    const float lat = radians(35.67f), dec = radians(-0.4f), h = (hour - 11.55f) * kTau / 24.0f;
    const float east = -std::cos(dec) * std::sin(h), up = std::sin(lat) * std::sin(dec) + std::cos(lat) * std::cos(dec) * std::cos(h);
    const float north = std::cos(lat) * std::sin(dec) - std::sin(lat) * std::cos(dec) * std::cos(h);
    return glm::normalize(glm::vec3(east, up, -north));
}

redline::Environment lightAt(float hour, const Weather& w, float seconds)
{
    const glm::vec3 moon = glm::normalize(glm::vec3(0.55f, 0.6f, 0.35f));
    redline::Environment e = redline::Environment::forSun(sunAt(hour), moon);
    const float dark = glm::smoothstep(0.06f, -0.10f, sunAt(hour).y);
    // Under this much cloud there is no moon at all: its shadows would cost 2.5 ms to show nothing.
    e.sunIntensity *= glm::mix(0.35f, 0.0f, dark);
    e.nightLights = std::max(e.nightLights, glm::smoothstep(0.10f, -0.02f, sunAt(hour).y));
    // Rain cloud from edge to edge: the colour goes out of the sky.
    auto grey = [&](glm::vec3& c, float keep) {
        const float y = glm::dot(c, glm::vec3(0.2126f, 0.7152f, 0.0722f));
        c = glm::mix(glm::vec3(0.90f, 0.98f, 1.10f) * y, c, 0.18f) * keep;
    };
    const float keep = glm::mix(0.75f, 0.42f, dark);
    grey(e.skyZenith, keep);
    grey(e.skyHorizon, keep);
    grey(e.sunColor, 1.0f);
    e.time = seconds;
    e.cloudCover = 0.92f;
    e.cloudCityGlow = glm::vec3(0.030f, 0.018f, 0.013f) * dark; // neon on the cloud base
    e.fogDensity = 0.0006f + 0.0012f * glm::clamp(w.rain / 25.0f, 0.0f, 1.0f);
    e.wetness = w.wet;
    e.rain = glm::clamp(w.rain / 22.0f, 0.0f, 1.0f);
    e.wind = w.toward * (w.wind * w.gust);
    e.storm = {w.severity, 0.3f * w.severity, 1.0f, w.flash};
    e.rainFx = {w.rain, 420.0f, w.puddles, 0.15f + 0.05f * w.rain};
    return e;
}

redline::clouds::CloudMap stormClouds()
{
    redline::clouds::CloudMap m;
    m.size = 96;
    m.extent = 24000.0f;
    m.origin = glm::vec2(-m.extent * 0.5f);
    auto noise = [](glm::vec2 p) { // 0..1, smooth
        const glm::vec2 i = glm::floor(p), f = p - i, u = f * f * (3.0f - 2.0f * f);
        auto h = [](float x, float y) { return hash(x + y * 57.0f); };
        return glm::mix(glm::mix(h(i.x, i.y), h(i.x + 1, i.y), u.x), glm::mix(h(i.x, i.y + 1), h(i.x + 1, i.y + 1), u.x), u.y);
    };
    for (int z = 0; z < m.size; ++z)
        for (int x = 0; x < m.size; ++x) {
            const glm::vec2 p{float(x), float(z)};
            const float n = noise(p * 0.11f) * 0.65f + noise(p * 0.31f + 40.0f) * 0.35f;
            const uint32_t t = redline::clouds::packTexel(1.0f, 0.05f + 0.34f * n * n, 0.13f + 0.07f * noise(p * 0.2f + 90.0f), 0.45f + 0.5f * n);
            for (int k = 0; k < 4; ++k)
                m.rgba.push_back(uint8_t(t >> (8 * k)));
        }
    return m;
}

} // namespace deck
