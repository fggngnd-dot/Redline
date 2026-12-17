#include "Island.h"
#include "Random.h"
#include "ShyTown.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <thread>

namespace sandbox {

namespace {

// Smooth value noise in [0, 1].
float valueNoise(glm::vec2 p, uint32_t seed)
{
    const glm::vec2 i = glm::floor(p), f = p - i;
    auto h = [&](int x, int y) {
        uint32_t n = uint32_t(x) * 0x27d4eb2du ^ uint32_t(y) * 0x165667b1u ^ seed * 0x9e3779b9u;
        n = (n ^ (n >> 15)) * 0x2c1b3c6du;
        n = (n ^ (n >> 12)) * 0x297a2d39u;
        n ^= n >> 15;
        return float(n >> 8) * (1.0f / 16777216.0f);
    };
    const int x = int(i.x), y = int(i.y);
    const glm::vec2 u = f * f * (3.0f - 2.0f * f);
    return glm::mix(glm::mix(h(x, y), h(x + 1, y), u.x), glm::mix(h(x, y + 1), h(x + 1, y + 1), u.x), u.y);
}

float fbm(glm::vec2 p, uint32_t seed, int octaves)
{
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int o = 0; o < octaves; ++o) {
        sum += valueNoise(p, seed + uint32_t(o) * 101u) * amp;
        norm += amp;
        amp *= 0.5f;
        p = glm::vec2(p.x * 1.6f - p.y * 1.2f, p.x * 1.2f + p.y * 1.6f); // rotate and double
    }
    return sum / norm;
}

// Sharp-crested noise for mountain ridges, in [0, 1].
float ridged(glm::vec2 p, uint32_t seed, int octaves)
{
    float sum = 0.0f, amp = 0.5f, norm = 0.0f, weight = 1.0f;
    for (int o = 0; o < octaves; ++o) {
        float n = 1.0f - std::abs(valueNoise(p, seed + uint32_t(o) * 131u) * 2.0f - 1.0f);
        n *= n * weight;
        weight = std::clamp(n * 1.6f, 0.0f, 1.0f);
        sum += n * amp;
        norm += amp;
        amp *= 0.5f;
        p = glm::vec2(p.x * 1.7f - p.y * 1.1f, p.x * 1.1f + p.y * 1.7f);
    }
    return sum / norm;
}

float segmentDistance(glm::vec2 p, glm::vec2 a, glm::vec2 b, float* t = nullptr)
{
    const glm::vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float s = len2 > 0.0f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    if (t)
        *t = s;
    return glm::length(p - (a + ab * s));
}

float polylineDistance(const std::vector<glm::vec2>& line, glm::vec2 p, glm::vec2* dir = nullptr)
{
    float best = 1e30f;
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        const float d = segmentDistance(p, line[i], line[i + 1]);
        if (d < best) {
            best = d;
            if (dir)
                *dir = glm::normalize(line[i + 1] - line[i]);
        }
    }
    return best;
}

// Signed distance to a polygon: negative inside.
float polygonDistance(const std::vector<glm::vec2>& poly, glm::vec2 p)
{
    float best = 1e30f;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
        best = std::min(best, segmentDistance(p, poly[j], poly[i]));
    return shytown::pointInPolygon(poly, p) ? -best : best;
}

float smooth(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

Island::Island(uint64_t seed, glm::vec2 origin, float size, std::vector<FlatArea> flat)
    : m_seed(seed), m_origin(origin), m_size(size), m_flat(std::move(flat))
{
    auto city = [&](float mx, float my) { return shytown::toWorld({mx, my}, origin); };

    // Lake Kaskaw: the city's shore from the map draft, then round the far
    // side and up through the Kaskaw Narrows to the open sea in the north.
    m_lake = {{1050, -7800}, {1000, -6400}, {1150, -5600}, {900, -4500}};
    for (const glm::vec2& s : shytown::lakeShore())
        m_lake.push_back(city(s.x, s.y));
    const std::vector<glm::vec2> farSide = {{3000, 2620}, {3800, 2880}, {4600, 2500}, {5100, 1500}, {5300, -500},
                                            {5100, -2600}, {4400, -4300}, {3200, -5200}, {2000, -5700},
                                            {1750, -6400}, {1700, -7800}};
    m_lake.insert(m_lake.end(), farSide.begin(), farSide.end());
    // The museum campus: made land reaching out into the lake.
    m_peninsula = {city(800, 699), city(853, 699), city(855, 743), city(800, 746)};

    // Rivers: the Kessick (walled downtown, as in the draft) running out to
    // the coast north and south, and the Calder through Steel Harbor.
    for (const auto& r : shytown::rivers()) {
        River river;
        for (const glm::vec2& p : r)
            river.points.push_back(city(p.x, p.y));
        river.halfWidth = &r == &shytown::rivers().back() ? 34.0f : 29.0f;
        river.walled = &r != &shytown::rivers().back();
        m_rivers.push_back(river);
    }
    m_rivers.push_back({{m_rivers[1].points.back(), {-650, -4700}, {-400, -5600}, {-700, -6500}, {-650, -7800}}, 24.0f, false});
    m_rivers.push_back({{m_rivers[2].points.back(), {-3400, 2300}, {-3900, 3400}, {-3600, 4600}, {-4200, 5800}, {-4300, 7800}},
                        24.0f, false});
    m_rivers.push_back({{m_rivers[3].points.back(), {200, 4300}, {500, 5500}, {300, 6600}, {400, 7800}}, 26.0f, false});

    // The Ironback Mountains: a spine down the west of the island.
    m_ridge = {{-4500, -4900}, {-4950, -2900}, {-4700, -300}, {-4500, 2000}, {-3700, 3900}};

    // Bake the heights.
    m_n = int(std::ceil(size / kCell)) + 1;
    m_heights.assign(size_t(m_n) * size_t(m_n), 0.0f);
    const unsigned threads = std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; ++t)
        pool.emplace_back([this, t, threads] {
            for (int z = int(t); z < m_n; z += int(threads))
                for (int x = 0; x < m_n; ++x)
                    m_heights[size_t(z) * size_t(m_n) + size_t(x)] =
                        computeHeight(m_origin + glm::vec2(float(x), float(z)) * kCell);
        });
    for (std::thread& t : pool)
        t.join();
}

float Island::coastDistance(glm::vec2 p) const
{
    const float r = glm::length(p);
    const float a = std::atan2(p.y, p.x);
    const auto s = uint32_t(m_seed);
    float R = 6450.0f + 320.0f * std::sin(3.0f * a + 0.7f) + 200.0f * std::sin(5.0f * a + 2.1f) +
              110.0f * std::sin(9.0f * a + 4.0f);
    R += (fbm(p / 900.0f, s + 7, 4) - 0.5f) * 700.0f; // bays and headlands
    return R - r;
}

float Island::lakeDistance(glm::vec2 p) const
{
    float d = polygonDistance(m_lake, p);
    // A ragged far shore (the city's shore is the one from the map).
    d += (fbm(p / 420.0f, uint32_t(m_seed) + 9, 3) - 0.5f) * 160.0f * smooth(2600.0f, 3400.0f, p.x);
    const float pen = -polygonDistance(m_peninsula, p); // positive inside the campus
    return std::max(d, pen);
}

float Island::shoreDistance(glm::vec2 p) const { return std::min(coastDistance(p), lakeDistance(p)); }

bool Island::inLake(glm::vec2 p) const { return lakeDistance(p) < 0.0f; }

float Island::flatness(glm::vec2 p) const
{
    float f = 0.0f;
    for (const FlatArea& a : m_flat) {
        const glm::vec2 d = glm::max(glm::max(a.min - p, p - a.max), glm::vec2(0.0f));
        f = std::max(f, 1.0f - smooth(0.0f, a.margin, glm::length(d)));
    }
    return f;
}

float Island::mountainAmount(glm::vec2 p) const
{
    return smooth(2600.0f, 400.0f, polylineDistance(m_ridge, p));
}

RiverInfo Island::river(glm::vec2 p) const
{
    RiverInfo best;
    for (const River& r : m_rivers) {
        glm::vec2 dir;
        const float d = polylineDistance(r.points, p, &dir);
        if (d - r.halfWidth < best.distance - best.halfWidth) {
            best.distance = d;
            best.halfWidth = r.halfWidth;
            best.direction = dir;
            best.walled = r.walled;
        }
    }
    return best;
}

float Island::computeHeight(glm::vec2 p) const
{
    const auto seed = uint32_t(m_seed);
    const float shore = shoreDistance(p);
    float h;
    if (shore < 0.0f) {
        // Under water: shelving gently, then deep.
        const float depth = std::min(-shore * 0.045f, 9.0f) + std::max(0.0f, -shore - 400.0f) * 0.02f;
        h = kWaterLevel - 0.15f - std::min(depth, 45.0f);
    } else {
        // A beach up from the waterline to street level, then the land.
        h = kWaterLevel + (0.0f - kWaterLevel) * smooth(0.0f, 45.0f, shore);
        const float hills = 22.0f * fbm(p / 1700.0f, seed + 1, 4) + 7.0f * fbm(p / 380.0f, seed + 2, 3);
        const float m = mountainAmount(p);
        float peaks = 0.0f;
        if (m > 0.0f) {
            peaks = m * m * (250.0f + 560.0f * ridged(p / 1500.0f, seed + 3, 5)) + m * 45.0f * fbm(p / 260.0f, seed + 4, 3);
        }
        const float coastEase = smooth(30.0f, 500.0f + 500.0f * m, shore);
        h += (hills + peaks) * coastEase * (1.0f - flatness(p));
    }
    // Rivers cut through everything.
    for (const River& r : m_rivers) {
        const float d = polylineDistance(r.points, p);
        if (r.walled) {
            if (d < r.halfWidth + 2.0f)
                h = std::min(h, glm::mix(-5.0f, 0.0f, smooth(r.halfWidth - 2.0f, r.halfWidth + 2.0f, d)));
        } else {
            const float bed = d < r.halfWidth ? kWaterLevel - 0.3f - 3.0f * (1.0f - (d / r.halfWidth) * (d / r.halfWidth))
                                              : kWaterLevel + 0.4f + (d - r.halfWidth) * 0.09f + std::max(0.0f, d - r.halfWidth - 600.0f) * 0.6f; // a valley, not a plain
            h = std::min(h, bed);
        }
    }
    return h;
}

float Island::heightAt(glm::vec2 p) const
{
    const glm::vec2 g = (p - m_origin) / kCell;
    if (g.x < 0.0f || g.y < 0.0f || g.x >= float(m_n - 1) || g.y >= float(m_n - 1))
        return kWaterLevel - 45.0f;
    const int x = int(g.x), z = int(g.y);
    const float fx = g.x - float(x), fz = g.y - float(z);
    const float* row0 = &m_heights[size_t(z) * size_t(m_n) + size_t(x)];
    const float* row1 = row0 + m_n;
    // Two triangles per cell (the same split the terrain meshes use), so
    // what you stand on matches what you see.
    if (fx + fz <= 1.0f)
        return row0[0] + (row0[1] - row0[0]) * fx + (row1[0] - row0[0]) * fz;
    return row1[1] + (row1[0] - row1[1]) * (1.0f - fx) + (row0[1] - row1[1]) * (1.0f - fz);
}

glm::vec2 Island::slopeAt(glm::vec2 p) const
{
    const float e = kCell;
    return {(heightAt(p + glm::vec2(e, 0)) - heightAt(p - glm::vec2(e, 0))) / (2.0f * e),
            (heightAt(p + glm::vec2(0, e)) - heightAt(p - glm::vec2(0, e))) / (2.0f * e)};
}

} // namespace sandbox
