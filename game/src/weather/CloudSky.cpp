#include "weather/CloudSky.h"

#include "redline/Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sandbox::weather {

uint32_t CloudSky::texelFor(const WeatherHere& w)
{
    using namespace redline::clouds;
    const float stratus = std::clamp(w.stratus, 0.0f, 1.0f), towering = std::clamp(w.towering, 0.0f, 1.0f);
    // The same type scale as clouds::uniformMap: 0 a flat deck, 0.5 fair cumulus, 1 storm towers.
    const float type = std::clamp(0.5f - 0.4f * stratus * (1.0f - towering) + 0.5f * towering, 0.0f, 1.0f);
    const float base = (w.cloudBase - kLowestBase) / (kHighestBase - kLowestBase);
    // Water: storms and heavy rain are dense and dark (rain-laden cloud).
    const float rain = std::clamp(std::log(1.0f + std::max(w.rainRate + w.snowRate, 0.0f)) / std::log(61.0f), 0.0f, 1.0f);
    const float water = std::max(std::clamp(w.severity, 0.0f, 1.0f), 0.7f * rain);
    return packTexel(w.cloudCover, type, base, water);
}

void CloudSky::update(const WeatherSystem& wx, const WeatherHere& here, float halfSize, float dt, float time, float sunAbove,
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

float CloudSky::sightDistance(glm::vec3 p) const
{
    const float d = densityAt(p);
    if (d <= 0.001f)
        return 1.0e9f;
    // Meteorological sight: 3 / extinction (light down to 5%).
    return 3.0f / (d * redline::clouds::kExtinction);
}

} // namespace sandbox::weather
