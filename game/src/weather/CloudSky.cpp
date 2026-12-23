#include "weather/CloudSky.h"

#include "redline/Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sandbox::weather {

uint32_t CloudSky::texelFor(const WeatherHere& w)
{
    using namespace redline::clouds;
    // Snow showers and lake-effect bands are shallow (tops ~2-3 km in the cold air), never anvils.
    const float cold = std::clamp(w.snowFraction, 0.0f, 1.0f);
    const float stratus = std::clamp(w.stratus, 0.0f, 1.0f), towering = std::clamp(w.towering, 0.0f, 1.0f) * (1.0f - 0.75f * cold);
    // The same type scale as clouds::uniformMap: 0 a flat deck, 0.5 fair cumulus, 1 storm towers.
    const float type = std::clamp(0.5f - 0.4f * stratus * (1.0f - towering) + 0.5f * towering, 0.0f, 1.0f);
    const float base = (w.cloudBase - kLowestBase) / (kHighestBase - kLowestBase);
    // Water: storms and heavy rain are dense and dark (rain-laden cloud).
    const float rain = std::clamp(std::log(1.0f + std::max(w.rainRate + w.snowRate, 0.0f)) / std::log(61.0f), 0.0f, 1.0f);
    const float water = std::max(std::clamp(w.severity, 0.0f, 1.0f), 0.7f * rain);
    return packTexel(w.cloudCover, type, base, water);
}

float CloudSky::cirrusAmount(float time, float storms, float coverHere)
{
    // Two slow swells (about a day and a half and four days) so some days are clear blue,
    // some streaked, never the same pattern twice in a week.
    const float swell = 0.5f + 0.3f * std::sin(time * 4.6e-5f + 1.3f) + 0.2f * std::sin(time * 1.8e-5f + 4.1f);
    const float c = std::clamp((swell - 0.35f) * 1.2f + 0.6f * storms, 0.0f, 1.0f);
    return c * (1.0f - 0.8f * std::clamp((coverHere - 0.7f) / 0.3f, 0.0f, 1.0f)); // hidden above an overcast
}

constexpr float kCityGlow = 0.006f; // tuned by eye on the night skyline shot (lower since the darker night exposure)

void CloudSky::update(const WeatherSystem& wx, const WeatherHere& here, glm::vec3 camera, float halfSize, float dt, float time, float sunAbove,
                      redline::Renderer& renderer, redline::Environment& env)
{
    // The clouds move with the wind aloft: about twice the wind at the ground,
    // and never quite still (a fair-weather drift from the prevailing west wind).
    glm::vec2 aloft = glm::vec2(here.wind.x, here.wind.z) * 2.0f;
    if (glm::length(aloft) < 3.0f)
        aloft = glm::vec2(4.0f, 0.6f);
    m_sky.drift += aloft * std::clamp(dt, 0.0f, 0.25f);
    m_sky.drift = glm::mod(m_sky.drift + 1.0e6f, redline::clouds::kPlacementTile * 64.0f) - 1.0e6f; // stays precise
    m_sky.time = time;
    env.cloudDrift = m_sky.drift;
    env.cloudSun = sunAbove;
    // Night: the city's street and window light (warm sodium mixed with white LED) bounces off
    // the cloud base. Snow on the ground bounces far more of it back up: measured overcast
    // skyglow over a snowy suburb was ~33x the snowless overcast, and warmer (2600 K -> 2300 K;
    // Jechow & Hoelker 2019). (One level for the whole map for now; per-district glow needs light totals.)
    const float snowy = std::clamp(env.snow.y / 0.05f, 0.0f, 1.0f);
    env.cloudCityGlow = glm::mix(glm::vec3(1.0f, 0.72f, 0.5f), glm::vec3(1.0f, 0.62f, 0.4f), snowy)
                      * kCityGlow * (1.0f + 5.0f * snowy) * std::clamp(env.nightLights, 0.0f, 1.0f);
    // Sky light under the clouds: the coverage over the camera's sky (a few km round),
    // darker for wet storm cloud.
    if (m_map.valid()) {
        float sum = 0.0f;
        int n = 0;
        for (int i = -2; i <= 2; ++i)
            for (int j = -2; j <= 2; ++j, ++n) {
                const glm::vec4 w = m_map.sample(glm::vec2(camera.x + float(i) * 1500.0f, camera.z + float(j) * 1500.0f));
                sum += w.x * (0.5f + 0.5f * w.w);
            }
        env.cloudSkyDim = 1.0f - 0.6f * std::clamp(sum / float(n), 0.0f, 1.0f);
        // Cirrus: storms within ~30 km blow it off their anvils, and a front's warm side
        // brings sheets of it hours ahead; otherwise it comes and goes over the days.
        float storms = 0.0f;
        for (int i = -3; i <= 3; ++i)
            for (int j = -3; j <= 3; ++j) {
                const glm::vec4 w = m_map.sample(glm::vec2(camera.x + float(i) * 8000.0f, camera.z + float(j) * 8000.0f));
                storms = std::max(storms, w.w * w.y);
            }
        env.cloudCirrus = cirrusAmount(m_sky.time, storms, here.cloudCover);
    }

    if (!renderer.volumetricClouds && m_map.valid())
        return; // keep answering questions with the last map; nothing to draw
    const float extent = 2.0f * (halfSize + kMargin);
    if (m_building.size != kMapSize || m_building.extent != extent) {
        m_building.size = kMapSize;
        m_building.extent = extent;
        m_building.origin = glm::vec2(-extent * 0.5f);
        m_building.rgba.assign(size_t(kMapSize) * kMapSize * 4, 0);
        m_nextRow = 0;
    }
    const float cell = extent / float(kMapSize);
    const int rows = m_map.valid() ? kRowsPerFrame : kMapSize; // the first map at once
    for (int r = 0; r < rows && m_nextRow < kMapSize; ++r, ++m_nextRow) {
        const float z = m_building.origin.y + (float(m_nextRow) + 0.5f) * cell;
        for (int x = 0; x < kMapSize; ++x) {
            const glm::vec3 p(m_building.origin.x + (float(x) + 0.5f) * cell, 0.0f, z);
            const uint32_t t = texelFor(wx.at(p));
            std::memcpy(&m_building.rgba[(size_t(m_nextRow) * kMapSize + size_t(x)) * 4], &t, 4);
        }
    }
    if (m_nextRow >= kMapSize) {
        m_map = m_building;
        m_range = m_map.heightRange();
        m_nextRow = 0;
        renderer.setCloudMap(m_map);
    }
}

void CloudSky::buildAll(const WeatherSystem& wx, float halfSize)
{
    const float extent = 2.0f * (halfSize + kMargin);
    m_building.size = kMapSize;
    m_building.extent = extent;
    m_building.origin = glm::vec2(-extent * 0.5f);
    m_building.rgba.assign(size_t(kMapSize) * kMapSize * 4, 0);
    const float cell = extent / float(kMapSize);
    for (int z = 0; z < kMapSize; ++z)
        for (int x = 0; x < kMapSize; ++x) {
            const glm::vec3 p(m_building.origin.x + (float(x) + 0.5f) * cell, 0.0f, m_building.origin.y + (float(z) + 0.5f) * cell);
            const uint32_t t = texelFor(wx.at(p));
            std::memcpy(&m_building.rgba[(size_t(z) * kMapSize + size_t(x)) * 4], &t, 4);
        }
    m_map = m_building;
    m_range = m_map.heightRange();
    m_nextRow = 0;
}

void CloudSky::clear(redline::Renderer& renderer)
{
    if (renderer.cloudMap().valid())
        renderer.setCloudMap({});
}

float CloudSky::densityAt(glm::vec3 p) const
{
    if (!m_map.valid())
        return 0.0f;
    return redline::clouds::density(m_map, m_sky, p, true);
}

float CloudSky::visibility(glm::vec3 a, glm::vec3 b) const
{
    if (!m_map.valid())
        return 1.0f;
    return redline::clouds::transmittance(m_map, m_sky, a, b, 25.0f);
}

float CloudSky::sunVisibility(glm::vec3 p, glm::vec3 sunDir) const
{
    if (!m_map.valid() || sunDir.y <= 0.0f)
        return 1.0f;
    const glm::vec3 d = glm::normalize(sunDir);
    const float top = std::max(m_range.y, p.y);
    const float len = std::min((top - p.y) / std::max(d.y, 0.05f), 40000.0f);
    if (len <= 0.0f)
        return 1.0f;
    return redline::clouds::transmittance(m_map, m_sky, p, p + d * len, std::max(len / 48.0f, 25.0f));
}

float CloudSky::sightDistance(glm::vec3 p) const
{
    const float d = densityAt(p);
    if (d <= 0.001f)
        return 1.0e9f;
    // Meteorological sight: 3 / extinction (light down to 5%).
    return 3.0f / (d * redline::clouds::kExtinction);
}

} // namespace sandbox::weather
