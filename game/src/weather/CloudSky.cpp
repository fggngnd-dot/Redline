#include "weather/CloudSky.h"

#include "redline/Parallel.h"
#include "redline/Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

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

float CloudSky::cloudSunFor(float sunAbove, const redline::Environment& env)
{
    // By night the "sun" is the moon (its phase is already in sunAbove). A low moon shines
    // through far more air, dimmed and reddened, so clouds lit by a just-risen moon shouldn't
    // glow pale against the dark sky: its light on the clouds goes with its height.
    const float night = std::clamp(env.nightLights, 0.0f, 1.0f);
    const float high = std::clamp((env.sunDirection.y - 0.05f) / 0.55f, 0.0f, 1.0f);
    return sunAbove * (1.0f - night + night * 0.6f * (0.3f + 0.7f * high * high * (3.0f - 2.0f * high)));
}

float CloudSky::bankAmount(float time, float sunHeight, float coverHere)
{
    // Some days only (a slow swell, out of step with the cirrus one): roughly one evening in three.
    const float swell = 0.5f + 0.35f * std::sin(time * 3.1e-5f + 2.2f) + 0.15f * std::sin(time * 1.1e-5f + 0.4f);
    const float day = std::clamp((swell - 0.62f) * 4.0f, 0.0f, 1.0f);
    // While the sun is low (from ~15 degrees up to just after it sets).
    auto smooth = [](float a, float b, float x) {
        const float k = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
        return k * k * (3.0f - 2.0f * k);
    };
    const float low = smooth(-0.06f, 0.0f, sunHeight) * (1.0f - smooth(0.18f, 0.3f, sunHeight));
    // Fair days only: under an overcast or a storm there is nothing to see them against.
    return day * low * (1.0f - smooth(0.5f, 0.8f, coverHere));
}

uint32_t CloudSky::withLowDeck(uint32_t texel, float deck)
{
    if (deck <= 0.0f)
        return texel;
    using namespace redline::clouds;
    float cover = float(texel & 255u) / 255.0f, type = float((texel >> 8) & 255u) / 255.0f;
    float base = float((texel >> 16) & 255u) / 255.0f;
    const float water = float((texel >> 24) & 255u) / 255.0f;
    if (water > 0.3f)
        return texel; // a storm keeps its own look
    cover = cover + (0.97f - cover) * deck;
    type = type + (0.04f - type) * deck; // a flat deck ~200 m deep, thinning out from ~130 m: the towers stand out of it
    base = base * (1.0f - deck); // as low as cloud goes (kLowestBase, 40 m): over the low-rise roofs
    return packTexel(cover, type, base, water);
}

uint32_t CloudSky::withBanks(uint32_t texel, glm::vec2 p, float halfSize, float banks)
{
    if (banks <= 0.0f)
        return texel;
    using namespace redline::clouds;
    float cover = float(texel & 255u) / 255.0f, type = float((texel >> 8) & 255u) / 255.0f;
    float base = float((texel >> 16) & 255u) / 255.0f;
    const float water = float((texel >> 24) & 255u) / 255.0f;
    if (water > 0.3f)
        return texel; // a storm keeps its own look
    // Round the island, past the coast: low on the horizon from anywhere in town.
    const float r = glm::length(p);
    const float w = banks * std::clamp((r - 0.7f * halfSize) / (0.35f * halfSize), 0.0f, 1.0f);
    if (w <= 0.0f)
        return texel;
    cover = std::max(cover, cover + (0.8f - cover) * w);
    type = std::max(type, type + (0.62f - type) * w); // towering cumulus, not anvils
    base = base + ((700.0f - kLowestBase) / (kHighestBase - kLowestBase) - base) * w;
    return packTexel(cover, type, base, water);
}

constexpr float kCityGlow = 0.003f; // tuned by eye on the night skyline shot (lower since the darker night exposure)

void CloudSky::update(const WeatherSystem& wx, const WeatherHere& here, glm::vec3 camera, float halfSize, float dt, float time, float sunAbove,
                      redline::Renderer& renderer, redline::Environment& env)
{
    // The clouds move with the wind aloft: about twice the wind at the ground,
    // and never quite still (a fair-weather drift from the prevailing west wind).
    glm::vec2 aloft = glm::vec2(here.wind.x, here.wind.z) * 2.0f;
    if (glm::length(aloft) < 3.0f)
        aloft = glm::vec2(4.0f, 0.6f);
    m_aloft = aloft;
    m_sky.drift += aloft * std::clamp(dt, 0.0f, 0.25f);
    m_sky.drift = glm::mod(m_sky.drift + 1.0e6f, redline::clouds::kPlacementTile * 64.0f) - 1.0e6f; // stays precise
    m_sky.time = time;
    env.cloudDrift = m_sky.drift;
    m_sky.aloft = glm::length(aloft) > 0.1f ? glm::normalize(aloft) : glm::vec2(1.0f, 0.0f);
    for (int i = 0; i < 4; ++i)
        env.cloudStorms[i] = m_sky.storms[i];
    env.cloudAloft = m_sky.aloft;
    env.cloudSun = cloudSunFor(sunAbove, env);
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
    m_lowDeck = forcedLowDeck >= 0.0f ? std::clamp(forcedLowDeck, 0.0f, 1.0f) : 0.0f;
    m_banks = forcedBanks >= 0.0f ? std::clamp(forcedBanks, 0.0f, 1.0f) : bankAmount(m_sky.time, sunAbove > 0.0f ? env.sunDirection.y : -1.0f, here.cloudCover);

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
    const int rows = m_map.valid() ? kRowsPerFrame : kMapSize; // the first map at once
    const int last = std::min(kMapSize, m_nextRow + rows);
    buildRows(wx, halfSize, m_nextRow, last);
    m_nextRow = last;
    if (m_nextRow >= kMapSize) {
        m_map = m_building;
        m_nextRow = 0;
        findStorms(); // also sets m_range
        renderer.setCloudMap(m_map);
    }
}

void CloudSky::buildRows(const WeatherSystem& wx, float halfSize, int firstRow, int endRow)
{
    // Each texel asks the weather what the sky is there (~1.2 us each; 12 rows of 96 every
    // frame were 1.45 ms of the main thread on vvslov's PC on 12-30). The weather is only read
    // here (at() is const and keeps no cache) and every texel writes its own 4 bytes, so the
    // texels are shared out over the worker threads; the map is the same texel for texel.
    const float cell = m_building.extent / float(kMapSize);
    const size_t first = size_t(firstRow) * kMapSize, count = size_t(endRow - firstRow) * kMapSize;
    redline::parallelRanges(count, kMapSize * 2, [&](size_t begin, size_t end) {
        for (size_t i = begin; i < end; ++i) {
            const size_t idx = first + i;
            const int x = int(idx % kMapSize), z = int(idx / kMapSize);
            const glm::vec3 p(m_building.origin.x + (float(x) + 0.5f) * cell, 0.0f, m_building.origin.y + (float(z) + 0.5f) * cell);
            const uint32_t t = withBanks(withLowDeck(texelFor(wx.at(p)), m_lowDeck), glm::vec2(p.x, p.z), halfSize, m_banks);
            std::memcpy(&m_building.rgba[idx * 4], &t, 4);
        }
    });
}

void CloudSky::buildAll(const WeatherSystem& wx, float halfSize)
{
    const float extent = 2.0f * (halfSize + kMargin);
    m_building.size = kMapSize;
    m_building.extent = extent;
    m_building.origin = glm::vec2(-extent * 0.5f);
    m_building.rgba.assign(size_t(kMapSize) * kMapSize * 4, 0);
    buildRows(wx, halfSize, 0, kMapSize);
    m_map = m_building;
    m_nextRow = 0;
    findStorms(); // also sets m_range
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

void LensWater::update(float density, float speed, float dt)
{
    const float wetting = std::clamp(density / 0.15f, 0.0f, 1.0f); // even a cloud's thin skin wets the glass
    if (wetting > 0.0f)
        water += (wetting - water) * (1.0f - std::exp(-dt / 1.5f));
    else
        water -= water * (1.0f - std::exp(-dt / (speed > 30.0f ? 3.0f : 8.0f))); // the slipstream clears it faster
    water = std::clamp(water, 0.0f, 1.0f);
    streak = std::clamp(speed / 70.0f, 0.0f, 1.0f);
}

float cloudBuffet(float density, float speed)
{
    if (density <= 0.0f || speed < 8.0f)
        return 0.0f;
    const float inCloud = std::clamp(density / 0.4f, 0.0f, 1.0f);
    const float fast = std::clamp((speed - 8.0f) / 60.0f, 0.0f, 1.0f);
    return (0.06f + 0.3f * inCloud) * (0.4f + 0.6f * fast);
}

void CloudSky::findStorms()
{
    // Storm towers are the cumulonimbus texels (type near 1). Clump them greedily: the strongest
    // texel left, everything storm-like within 4 km of it is that storm; up to four storms.
    for (glm::vec4& s : m_sky.storms)
        s = glm::vec4(0.0f);
    if (!m_map.valid()) {
        m_range = m_map.heightRange();
        return;
    }
    const int n = m_map.size;
    const float cell = m_map.extent / float(n);
    std::vector<float> cb(size_t(n) * n, 0.0f);
    for (int i = 0; i < n * n; ++i) {
        const uint8_t* t = &m_map.rgba[size_t(i) * 4];
        const float type = float(t[1]) / 255.0f;
        cb[size_t(i)] = t[0] > 2 ? std::clamp((type - 0.7f) / 0.3f, 0.0f, 1.0f) : 0.0f;
    }
    const int reach = int(std::ceil(4000.0f / cell));
    for (int k = 0; k < 4; ++k) {
        int best = -1;
        for (int i = 0; i < n * n; ++i)
            if (cb[size_t(i)] > 0.5f && (best < 0 || cb[size_t(i)] > cb[size_t(best)]))
                best = i;
        if (best < 0)
            break;
        const int bx = best % n, bz = best / n;
        glm::vec2 sum(0.0f);
        float weight = 0.0f, strength = 0.0f;
        for (int z = std::max(bz - reach, 0); z <= std::min(bz + reach, n - 1); ++z)
            for (int x = std::max(bx - reach, 0); x <= std::min(bx + reach, n - 1); ++x) {
                float& c = cb[size_t(z) * n + x];
                if (c <= 0.2f)
                    continue;
                sum += glm::vec2(float(x), float(z)) * c;
                weight += c;
                strength = std::max(strength, c);
                c = 0.0f;
            }
        const glm::vec2 centre = m_map.origin + (sum / weight + 0.5f) * cell;
        // A mature storm's tower is about as wide as it is tall: 4.5-6.5 km in radius however
        // small its core in the map.
        const float tower = std::clamp(std::sqrt(weight * cell * cell / 3.14159f) * 2.0f, 4500.0f, 6500.0f);
        // Its base is broad and flat, level with the cumulus round it (they condense at the same
        // height) or a little lower under the updraft: not a plug hanging below them. Take the
        // ordinary cloud base in a ring round the storm, then flatten every texel under it to that.
        const int cx = int((centre.x - m_map.origin.x) / cell), cz = int((centre.y - m_map.origin.y) / cell);
        const int outer = int(std::ceil((tower + 4000.0f) / cell)), inner = int(std::ceil((tower + 1000.0f) / cell));
        std::vector<float> ring;
        for (int z = std::max(cz - outer, 0); z <= std::min(cz + outer, n - 1); ++z)
            for (int x = std::max(cx - outer, 0); x <= std::min(cx + outer, n - 1); ++x) {
                const int d2 = (x - cx) * (x - cx) + (z - cz) * (z - cz);
                const uint8_t* t = &m_map.rgba[(size_t(z) * n + x) * 4];
                if (d2 > inner * inner && d2 <= outer * outer && t[0] > 20 && t[1] < 180)
                    ring.push_back(float(t[2]));
            }
        const float coreBase = float(m_map.rgba[(size_t(std::clamp(cz, 0, n - 1)) * n + std::clamp(cx, 0, n - 1)) * 4 + 2]);
        float flat = coreBase;
        if (!ring.empty()) {
            std::nth_element(ring.begin(), ring.begin() + ring.size() / 2, ring.end());
            flat = std::clamp(ring[ring.size() / 2] - 15.0f, coreBase, 140.0f); // ~150 m lower, at most ~1.45 km up
        }
        for (int z = std::max(cz - inner, 0); z <= std::min(cz + inner, n - 1); ++z)
            for (int x = std::max(cx - inner, 0); x <= std::min(cx + inner, n - 1); ++x)
                if ((x - cx) * (x - cx) + (z - cz) * (z - cz) <= inner * inner)
                    m_map.rgba[(size_t(z) * n + x) * 4 + 2] = uint8_t(flat);
        const float base = redline::clouds::kLowestBase + (redline::clouds::kHighestBase - redline::clouds::kLowestBase) * flat / 255.0f;
        m_sky.storms[k] = glm::vec4(centre, tower, std::floor(base) + std::min(strength, 0.999f));
    }
    m_range = m_map.heightRange();
}

} // namespace sandbox::weather
