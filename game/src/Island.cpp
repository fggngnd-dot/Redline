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

    // Lakes up in the mountains and the streams running out of them.
    placeTarns();
    runStreams();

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

float Island::computeHeight(glm::vec2 p) const { return carveStreams(p, carveTarns(p, baseHeight(p))); }

float Island::baseHeight(glm::vec2 p) const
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

// ---------------------------------------------------------------------------
// Mountain lakes and streams

namespace {

const char* const kTarnNames[] = {"Lake Lonesome", "Bluebell Tarn", "Hatchet Lake", "Mirror Pond",
                                  "Elkhorn Lake", "Widow's Tarn", "Cold Spoon Lake", "Little Kettle"};

} // namespace

void Island::placeTarns()
{
    struct Site {
        glm::vec2 p;
        float score;
    };
    std::vector<Site> sites;
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (const glm::vec2& r : m_ridge) {
        lo = glm::min(lo, r);
        hi = glm::max(hi, r);
    }
    lo -= glm::vec2(2400.0f);
    hi += glm::vec2(2400.0f);
    constexpr float kTau = 6.2831853f;
    for (float z = lo.y; z <= hi.y; z += 220.0f)
        for (float x = lo.x; x <= hi.x; x += 220.0f) {
            const glm::vec2 p(x, z);
            const float m = mountainAmount(p);
            if (m < 0.3f || m > 0.97f || shoreDistance(p) < 600.0f || flatness(p) > 0.0f)
                continue;
            const float hc = baseHeight(p);
            if (hc < 80.0f || hc > 540.0f)
                continue;
            float mn = 1e9f, mx = -1e9f, mean = 0.0f;
            for (int i = 0; i < 10; ++i) {
                const float a = kTau * float(i) / 10.0f;
                const float h = baseHeight(p + glm::vec2(std::cos(a), std::sin(a)) * 150.0f);
                mn = std::min(mn, h);
                mx = std::max(mx, h);
                mean += h * 0.1f;
            }
            sites.push_back({p, (mx - mn) + std::max(0.0f, hc - mean) * 2.0f});
        }
    std::sort(sites.begin(), sites.end(), [](const Site& a, const Site& b) { return a.score < b.score; });
    uint32_t n = 0;
    for (const Site& s : sites) {
        if (m_tarns.size() >= 7)
            break;
        bool clear = true;
        for (const Tarn& t : m_tarns)
            clear = clear && glm::distance(t.centre, s.p) > 1400.0f;
        if (!clear)
            continue;
        Tarn t;
        t.centre = s.p;
        const uint32_t h = uint32_t(m_seed) * 2654435761u + n * 40503u;
        t.radius = 65.0f + float((h >> 8) % 70u);
        float ring = 1e9f;
        for (int i = 0; i < 16; ++i) {
            const float a = kTau * float(i) / 16.0f;
            ring = std::min(ring, baseHeight(s.p + glm::vec2(std::cos(a), std::sin(a)) * (t.radius + 35.0f)));
        }
        t.level = ring - 1.2f;
        t.name = kTarnNames[n % 8];
        m_tarns.push_back(t);
        ++n;
    }
}

float Island::carveTarns(glm::vec2 p, float h) const
{
    for (const Tarn& t : m_tarns) {
        const float d = glm::distance(p, t.centre);
        if (d > t.radius + 85.0f)
            continue;
        float shaped;
        if (d < t.radius) {
            const float u = d / t.radius;
            shaped = t.level - 0.6f - 6.0f * (1.0f - u * u);
        } else {
            shaped = t.level + 0.35f + (d - t.radius) * 0.08f; // a gentle shore, a berm on the low side
        }
        h = glm::mix(shaped, h, smooth(t.radius + 20.0f, t.radius + 85.0f, d));
    }
    return h;
}

void Island::runStreams()
{
    constexpr float kTau = 6.2831853f;
    auto heightNoStreams = [&](glm::vec2 p) { return carveTarns(p, baseHeight(p)); };
    for (const Tarn& t : m_tarns) {
        // The outlet: the lowest point just outside the shore.
        float best = 1e9f, angle = 0.0f;
        for (int i = 0; i < 24; ++i) {
            const float a = kTau * float(i) / 24.0f;
            const float h = baseHeight(t.centre + glm::vec2(std::cos(a), std::sin(a)) * (t.radius + 110.0f));
            if (h < best) {
                best = h;
                angle = a;
            }
        }
        Stream s;
        glm::vec2 dir(std::cos(angle), std::sin(angle));
        glm::vec2 p = t.centre + dir * (t.radius - 4.0f);
        float level = t.level;
        s.points.push_back(p);
        s.levels.push_back(level);
        const float step = 18.0f;
        for (int k = 0; k < 600; ++k) {
            float bestH = 1e9f;
            glm::vec2 bestDir = dir;
            for (int c = -4; c <= 4; ++c) {
                const float a = float(c) * 0.26f;
                const glm::vec2 d(dir.x * std::cos(a) - dir.y * std::sin(a), dir.x * std::sin(a) + dir.y * std::cos(a));
                const float h = heightNoStreams(p + d * step) + std::abs(a) * 0.4f;
                if (h < bestH) {
                    bestH = h;
                    bestDir = d;
                }
            }
            p += bestDir * step;
            dir = glm::normalize(dir * 0.35f + bestDir * 0.65f);
            const float ground = heightNoStreams(p);
            level = std::min(level - 0.03f, ground - 0.6f);
            s.points.push_back(p);
            s.levels.push_back(level);
            const RiverInfo r = river(p);
            if (ground < kWaterLevel + 1.2f || shoreDistance(p) < 15.0f || r.distance < r.halfWidth + 6.0f ||
                flatness(p) > 0.25f || ground - level > 7.0f)
                break;
        }
        if (s.points.size() < 6)
            continue;
        s.halfWidth = 3.2f;
        s.min = glm::vec2(1e9f);
        s.max = glm::vec2(-1e9f);
        for (const glm::vec2& q : s.points) {
            s.min = glm::min(s.min, q);
            s.max = glm::max(s.max, q);
        }
        s.min -= glm::vec2(30.0f);
        s.max += glm::vec2(30.0f);
        m_streams.push_back(std::move(s));
    }
}

float Island::carveStreams(glm::vec2 p, float h) const
{
    for (const Stream& s : m_streams) {
        if (p.x < s.min.x || p.y < s.min.y || p.x > s.max.x || p.y > s.max.y)
            continue;
        const float reach = s.halfWidth + 16.0f;
        float bestD = 1e9f, level = 0.0f;
        for (size_t i = 0; i + 1 < s.points.size(); ++i) {
            const glm::vec2 a = s.points[i], b = s.points[i + 1];
            if (p.x < std::min(a.x, b.x) - reach || p.x > std::max(a.x, b.x) + reach || p.y < std::min(a.y, b.y) - reach ||
                p.y > std::max(a.y, b.y) + reach)
                continue;
            float t;
            const float d = segmentDistance(p, a, b, &t);
            if (d < bestD) {
                bestD = d;
                level = glm::mix(s.levels[i], s.levels[i + 1], t);
            }
        }
        if (bestD > reach)
            continue;
        const float hw = s.halfWidth;
        const float target = bestD < hw ? level - 0.8f + (bestD / hw) * (bestD / hw) * 0.9f : level + 0.1f + (bestD - hw) * 0.45f;
        h = std::min(h, target);
    }
    return h;
}

bool Island::inlandWater(glm::vec2 p, float* level) const
{
    for (const Tarn& t : m_tarns)
        if (glm::distance(p, t.centre) < t.radius) {
            if (level)
                *level = t.level;
            return true;
        }
    for (const Stream& s : m_streams) {
        if (p.x < s.min.x || p.y < s.min.y || p.x > s.max.x || p.y > s.max.y)
            continue;
        for (size_t i = 0; i + 1 < s.points.size(); ++i) {
            float t;
            if (segmentDistance(p, s.points[i], s.points[i + 1], &t) < s.halfWidth) {
                if (level)
                    *level = glm::mix(s.levels[i], s.levels[i + 1], t);
                return true;
            }
        }
    }
    return false;
}

float Island::heightAt(glm::vec2 p) const
{
    const glm::vec2 g = (p - m_origin) / kCell;
    if (!(g.x >= 0.0f && g.y >= 0.0f && g.x < float(m_n - 1) && g.y < float(m_n - 1))) // (NaN too)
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

void Island::reshape(glm::vec2 lo, glm::vec2 hi, const std::function<float(glm::vec2, float)>& f)
{
    const int x0 = std::max(0, int(std::floor((lo.x - m_origin.x) / kCell)));
    const int z0 = std::max(0, int(std::floor((lo.y - m_origin.y) / kCell)));
    const int x1 = std::min(m_n - 1, int(std::ceil((hi.x - m_origin.x) / kCell)));
    const int z1 = std::min(m_n - 1, int(std::ceil((hi.y - m_origin.y) / kCell)));
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            float& h = m_heights[size_t(z) * size_t(m_n) + size_t(x)];
            h = f(m_origin + glm::vec2(float(x), float(z)) * kCell, h);
        }
}

glm::vec2 Island::slopeAt(glm::vec2 p) const
{
    const float e = kCell;
    return {(heightAt(p + glm::vec2(e, 0)) - heightAt(p - glm::vec2(e, 0))) / (2.0f * e),
            (heightAt(p + glm::vec2(0, e)) - heightAt(p - glm::vec2(0, e))) / (2.0f * e)};
}

} // namespace sandbox
