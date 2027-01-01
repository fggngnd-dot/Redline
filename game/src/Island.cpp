#include "Island.h"
#include "Random.h"
#include "ShyTown.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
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

// A smooth curve through every point of a polyline (centripetal-ish
// Catmull-Rom, `per` pieces a segment): passes through the originals, so
// anything placed on a corner stays on the line.
std::vector<glm::vec2> curveThrough(const std::vector<glm::vec2>& pts, int per)
{
    if (pts.size() < 3)
        return pts;
    std::vector<glm::vec2> out;
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const glm::vec2 p0 = i > 0 ? pts[i - 1] : pts[i] * 2.0f - pts[i + 1];
        const glm::vec2 p1 = pts[i], p2 = pts[i + 1];
        const glm::vec2 p3 = i + 2 < pts.size() ? pts[i + 2] : pts[i + 1] * 2.0f - pts[i];
        for (int k = 0; k < per; ++k) {
            const float t = float(k) / float(per), t2 = t * t, t3 = t2 * t;
            out.push_back(0.5f * (2.0f * p1 + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                                  (3.0f * p1 - p0 - 3.0f * p2 + p3) * t3));
        }
    }
    out.push_back(pts.back());
    return out;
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
    // (Points drawn for the 15 km world are grown north and south: shytown::growState.)
    const auto grow = [](std::vector<glm::vec2> v) {
        for (glm::vec2& p : v)
            p = shytown::growState(p);
        return v;
    };
    m_lake = grow({{1050, -7800}, {1000, -6400}, {1150, -5600}, {900, -4500}});
    m_lake.front().y = origin.y - 400.0f; // the Narrows run out to the open sea
    for (const glm::vec2& s : shytown::lakeShore())
        m_lake.push_back(city(s.x, s.y));
    std::vector<glm::vec2> farSide = {{3000, 2620}, {3800, 2880}, {4600, 2500}, {5100, 1500}, {5300, -500},
                                            {5100, -2600}, {4400, -4300}, {3200, -5200}, {2000, -5700},
                                            {1750, -6400}, {1700, -7800}};
    farSide = grow(farSide);
    farSide.back().y = origin.y - 400.0f;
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
    m_rivers.push_back({grow({m_rivers[1].points.back(), {-650, -4700}, {-400, -5600}, {-700, -6500}, {-650, -7800}}), 24.0f, false});
    m_rivers.back().points.front() = m_rivers[1].points.back();
    m_rivers.push_back({grow({m_rivers[2].points.back(), {-3400, 2300}, {-3900, 3400}, {-3600, 4600}, {-4200, 5800}, {-4300, 7800}}),
                        24.0f, false});
    m_rivers.back().points.front() = m_rivers[2].points.back();
    m_rivers.push_back({grow({m_rivers[3].points.back(), {200, 4300}, {500, 5500}, {300, 6600}, {400, 7800}}), 26.0f, false});
    m_rivers.back().points.front() = m_rivers[3].points.back();
    // The Cedar River's delta at Confluence Point: two side channels split
    // off above the mouth and wander out through the toe's sand.
    m_rivers.push_back({grow({{320, 6250}, {120, 6520}, {-120, 6780}, {-260, 7100}, {-300, 7600}}), 13.0f, false});
    m_rivers.push_back({grow({{360, 6380}, {560, 6600}, {700, 6820}, {860, 7300}}), 11.0f, false});
    // Out in the country the rivers bend: a smooth course through every
    // drawn point (no straight runs and sharp elbows), with small meanders.
    for (size_t i = shytown::rivers().size(); i < m_rivers.size(); ++i) {
        std::vector<glm::vec2> c = curveThrough(m_rivers[i].points, 10);
        for (size_t k = 1; k + 1 < c.size(); ++k) {
            const glm::vec2 along = glm::normalize(c[k + 1] - c[k - 1]);
            const float ends = std::min(smooth(0.0f, 6.0f, float(k)), smooth(0.0f, 6.0f, float(c.size() - 1 - k)));
            const float bend = (fbm(c[k] / 520.0f, uint32_t(seed) + 71u + uint32_t(i), 2) - 0.5f) * 2.0f * 70.0f * ends;
            c[k] += glm::vec2(-along.y, along.x) * bend;
        }
        m_rivers[i].points = std::move(c);
    }

    // The coast and the islands (IslandShape.cpp), baked to a grid.
    bakeShape();

    // The Ironback Mountains: a spine down the west of the island.
    m_ridge = grow({{-4500, -4900}, {-4950, -2900}, {-4700, -300}, {-4500, 2000}, {-3700, 3900}});
    // The mountain towns' valleys.
    for (const FlatArea& a : m_flat) {
        if (a.valley.size() < 2)
            continue;
        Valley v;
        v.path = curveThrough(a.valley, 16);
        v.s.resize(v.path.size());
        for (size_t i = 1; i < v.path.size(); ++i)
            v.s[i] = v.s[i - 1] + glm::distance(v.path[i - 1], v.path[i]);
        v.length = v.s.back();
        float best = 1e30f;
        for (size_t i = 0; i < v.path.size(); ++i)
            if (glm::distance(v.path[i], a.centre) < best) {
                best = glm::distance(v.path[i], a.centre);
                v.townS = v.s[i];
            }
        v.radius = a.radius * std::sqrt(a.across); // the floor's half-width at the town
        v.rise = a.valleyRise;
        v.lo = glm::vec2(1e9f);
        v.hi = glm::vec2(-1e9f);
        for (const glm::vec2& q : v.path) {
            v.lo = glm::min(v.lo, q);
            v.hi = glm::max(v.hi, q);
        }
        v.lo -= glm::vec2(a.radius + 1400.0f);
        v.hi += glm::vec2(a.radius + 1400.0f);
        m_valleys.push_back(std::move(v));
    }

    // Lakes up in the mountains and the streams running out of them.
    placeTarns();
    runStreams();

    bakeHeights([this](glm::vec2 p) { return computeHeight(p); });
}

Island::Island(uint64_t seed, glm::vec2 origin, float size, const Inland& land)
    : m_inland(true), m_seed(seed), m_origin(origin), m_size(size)
{
    bakeHeights(land.height);
}

void Island::bakeHeights(const std::function<float(glm::vec2)>& height)
{
    m_n = int(std::ceil(m_size / kCell)) + 1;
    m_heights.assign(size_t(m_n) * size_t(m_n), 0.0f);
    const unsigned threads = std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; ++t)
        pool.emplace_back([&, t] {
            for (int z = int(t); z < m_n; z += int(threads))
                for (int x = 0; x < m_n; ++x)
                    m_heights[size_t(z) * size_t(m_n) + size_t(x)] = height(m_origin + glm::vec2(float(x), float(z)) * kCell);
        });
    for (std::thread& t : pool)
        t.join();
    carveGullies();
}

void Island::carveGullies()
{
    // Water running off the slopes gathers in the hollows and cuts them down:
    // rills, then gullies and ravines where enough hillside drains through
    // (stream power: cut ~ sqrt(area drained) x slope). The water is routed
    // over the ground plus a little micro-relief (the bumps and swales a real
    // slope has, which the 8 m grid can't hold) and shared between all the
    // lower neighbours by steepness (multiple flow directions), so it only
    // gathers where the slope folds into a hollow; an even slope just sheds
    // it. The area draining through each point is summed from the top down.
    // The cut fades out on the flats below (where the water spreads and drops
    // its load), at the towns' level ground, the water's edge and high rock.
    if (std::getenv("REDLINE_NO_GULLIES"))
        return; // for comparing (debugging)
    const int n = m_n;
    const size_t cells = size_t(n) * size_t(n);
    const int dx[8] = {1, -1, 0, 0, 1, 1, -1, -1}, dz[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    const float dist[8] = {kCell, kCell, kCell, kCell, kCell * 1.41421f, kCell * 1.41421f, kCell * 1.41421f, kCell * 1.41421f};
    const unsigned threads = std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
    auto parallelRows = [&](const auto& body) {
        std::vector<std::thread> pool;
        for (unsigned t = 0; t < threads; ++t)
            pool.emplace_back([&, t] {
                for (int z = 1 + int(t); z < n - 1; z += int(threads))
                    body(z);
            });
        for (std::thread& t : pool)
            t.join();
    };
    // The routing surface: the ground plus ~1.5 m of swales and spurs.
    std::vector<float> rh(cells, 0.0f);
    parallelRows([&](int z) {
        for (int x = 0; x < n; ++x) {
            const size_t i = size_t(z) * size_t(n) + size_t(x);
            const glm::vec2 p = m_origin + glm::vec2(float(x), float(z)) * kCell;
            rh[i] = m_heights[i] + 1.6f * (fbm(p / 140.0f, 977u, 3) - 0.5f);
        }
    });
    // Land points from the top down.
    std::vector<int32_t> order;
    order.reserve(cells / 2);
    for (int z = 1; z < n - 1; ++z)
        for (int x = 1; x < n - 1; ++x) {
            const size_t i = size_t(z) * size_t(n) + size_t(x);
            if (m_heights[i] > kWaterLevel + 1.0f)
                order.push_back(int32_t(i));
        }
    std::sort(order.begin(), order.end(), [&](int32_t a, int32_t b) { return rh[size_t(a)] > rh[size_t(b)]; });
    std::vector<float> area(cells, 1.0f), drop(cells, 0.0f);
    std::vector<int32_t> down(cells, -1);
    for (const int32_t i : order) {
        const int z = i / n, x = i % n;
        float w[8], total = 0.0f, best = 0.0f;
        for (int k = 0; k < 8; ++k) {
            const size_t j = size_t(z + dz[k]) * size_t(n) + size_t(x + dx[k]);
            const float s = (rh[size_t(i)] - rh[j]) / dist[k];
            w[k] = s > 0.0f ? s * s * s * s : 0.0f; // steeper takes more, sharply (p = 4)
            total += w[k];
            if (s > best) {
                best = s;
                down[size_t(i)] = int32_t(j);
            }
        }
        drop[size_t(i)] = best;
        if (total <= 0.0f)
            continue;
        const float a = area[size_t(i)];
        for (int k = 0; k < 8; ++k)
            if (w[k] > 0.0f)
                area[size_t(z + dz[k]) * size_t(n) + size_t(x + dx[k])] += a * w[k] / total;
    }
    std::vector<float>().swap(rh);
    // The cut at each point, then softened a little so the channels have sloping sides.
    std::vector<float> cut(cells, 0.0f);
    {
        std::vector<std::thread> pool;
        for (unsigned t = 0; t < threads; ++t)
            pool.emplace_back([&, t] {
                for (int z = 1 + int(t); z < n - 1; z += int(threads))
                    for (int x = 1; x < n - 1; ++x) {
                        const size_t i = size_t(z) * size_t(n) + size_t(x);
                        const float a = area[i];
                        if (a < 40.0f || down[i] < 0) // under ~2500 m2 drained: sheet wash, no channel
                            continue;
                        const float slope = drop[i];
                        if (slope < 0.04f)
                            continue;
                        // Only where the water converges (a channel: more drains through
                        // here than round about), not the even sheet off a plain slope.
                        float around = 0.0f;
                        for (int k = 0; k < 8; ++k)
                            around += area[size_t(z + dz[k]) * size_t(n) + size_t(x + dx[k])];
                        const float converge = std::clamp((a / (around / 8.0f) - 1.0f) / 0.2f, 0.0f, 1.0f);
                        if (converge <= 0.0f)
                            continue;
                        const glm::vec2 p = m_origin + glm::vec2(float(x), float(z)) * kCell;
                        const float h = m_heights[i];
                        // Channels start where enough water gathers, deepen with more, and
                        // stay shallow on gentle ground and in hard high rock.
                        const float onset = std::clamp((a - 40.0f) / 80.0f, 0.0f, 1.0f);
                        float depth = 0.45f * std::sqrt(a) * std::min(slope, 0.7f) * onset * converge;
                        depth *= std::clamp((slope - 0.04f) / 0.08f, 0.0f, 1.0f);
                        depth *= 1.0f - 0.6f * std::clamp((h - 420.0f) / 200.0f, 0.0f, 1.0f);
                        depth = std::min(depth, 5.5f);
                        if (depth < 0.05f)
                            continue;
                        // Not in the towns' level ground, nor right at the water.
                        const float keep = flatness(p);
                        if (keep > 0.98f)
                            continue;
                        depth *= (1.0f - keep) * std::clamp((h - kWaterLevel - 1.0f) / 4.0f, 0.0f, 1.0f);
                        const RiverInfo r = river(p);
                        if (r.walled && r.distance < r.halfWidth + 200.0f)
                            continue;
                        cut[i] = depth;
                    }
            });
        for (std::thread& t : pool)
            t.join();
    }
    // Spread each cut over its neighbours (a V with sloping sides, ~3 cells across).
    std::vector<float> soft(cells, 0.0f);
    for (int z = 1; z < n - 1; ++z)
        for (int x = 1; x < n - 1; ++x) {
            const size_t i = size_t(z) * size_t(n) + size_t(x);
            float c = cut[i];
            for (int k = 0; k < 8; ++k)
                c = std::max(c, cut[size_t(z + dz[k]) * size_t(n) + size_t(x + dx[k])] * (k < 4 ? 0.42f : 0.25f));
            soft[i] = c;
        }
    // Never cut a point below where its water runs to (no pits that hold water).
    for (size_t i = 0; i < cells; ++i)
        if (soft[i] > 0.0f) {
            float h = m_heights[i] - soft[i];
            if (down[i] >= 0)
                h = std::max(h, m_heights[size_t(down[i])] - soft[size_t(down[i])]);
            m_heights[i] = std::min(m_heights[i], h);
        }
    m_gullyCells = 0;
    m_gully.assign(cells, 0);
    for (size_t i = 0; i < cells; ++i) {
        m_gullyCells += cut[i] > 0.5f;
        m_gully[i] = uint8_t(std::clamp(soft[i] / 0.025f + 0.5f, 0.0f, 255.0f));
    }
}

float Island::gullyDepth(glm::vec2 p) const
{
    if (m_gully.empty())
        return 0.0f;
    const glm::vec2 g = (p - m_origin) / kCell;
    if (!(g.x >= 0.0f && g.y >= 0.0f && g.x < float(m_n - 1) && g.y < float(m_n - 1)))
        return 0.0f;
    const int x = int(g.x), z = int(g.y);
    const float fx = g.x - float(x), fz = g.y - float(z);
    const uint8_t* r0 = &m_gully[size_t(z) * size_t(m_n) + size_t(x)];
    const uint8_t* r1 = r0 + m_n;
    return 0.025f * glm::mix(glm::mix(float(r0[0]), float(r0[1]), fx), glm::mix(float(r1[0]), float(r1[1]), fx), fz);
}

namespace {

// Rounds a polygon's corners (Chaikin's corner cutting, closed).
std::vector<glm::vec2> chaikin(std::vector<glm::vec2> poly, int passes)
{
    for (int k = 0; k < passes; ++k) {
        std::vector<glm::vec2> out;
        out.reserve(poly.size() * 2);
        for (size_t i = 0; i < poly.size(); ++i) {
            const glm::vec2 a = poly[i], b = poly[(i + 1) % poly.size()];
            out.push_back(a * 0.75f + b * 0.25f);
            out.push_back(a * 0.25f + b * 0.75f);
        }
        poly = std::move(out);
    }
    return poly;
}

// How far an island's shore wanders from its spine (metres) and at what scale.
float isleRagged(IsleKind k) { return k == IsleKind::Key ? 22.0f : k == IsleKind::Barrier ? 18.0f : k == IsleKind::Bluff ? 60.0f : 12.0f; }
float isleRaggedScale(IsleKind k) { return k == IsleKind::Key ? 70.0f : k == IsleKind::Barrier ? 220.0f : k == IsleKind::Bluff ? 160.0f : 35.0f; }
// How far out round an island its shallows reach (beyond it, the open seabed).
constexpr float kIsleReach = 1400.0f;

} // namespace

void Island::bakeShape()
{
    std::vector<std::vector<glm::vec2>> polys;
    for (const auto& poly : islandshape::mainland())
        polys.push_back(chaikin(poly, 3));
    const std::vector<IsleSpec>& isles = islandshape::isles();
    for (const IsleSpec& s : isles) {
        glm::vec2 lo(1e9f), hi(-1e9f);
        for (size_t k = 0; k < s.spine.size(); ++k) {
            lo = glm::min(lo, s.spine[k] - glm::vec2(s.halfWidth[k]));
            hi = glm::max(hi, s.spine[k] + glm::vec2(s.halfWidth[k]));
        }
        m_isleBoxes.push_back({lo - glm::vec2(kIsleReach), hi + glm::vec2(kIsleReach)});
    }
    m_shapeN = int(std::ceil(m_size / kShapeCell)) + 1;
    m_landSdf.assign(size_t(m_shapeN) * size_t(m_shapeN), -1e4f);
    m_isleId.assign(size_t(m_shapeN) * size_t(m_shapeN), int16_t(-1));
    const unsigned threads = std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; ++t)
        pool.emplace_back([&, t] {
            for (int z = int(t); z < m_shapeN; z += int(threads))
                for (int x = 0; x < m_shapeN; ++x) {
                    const glm::vec2 p = m_origin + glm::vec2(float(x), float(z)) * kShapeCell;
                    float d = -1e9f;
                    for (const auto& poly : polys)
                        d = std::max(d, -polygonDistance(poly, p));
                    const size_t at = size_t(z) * size_t(m_shapeN) + size_t(x);
                    m_landSdf[at] = d;
                    float best = -kIsleReach;
                    for (size_t i = 0; i < isles.size(); ++i) {
                        const IsleSpec& s = isles[i];
                        float sd = -1e9f;
                        for (size_t k = 0; k < s.spine.size(); ++k) {
                            if (k + 1 == s.spine.size() && s.spine.size() > 1)
                                break;
                            float u = 0.0f;
                            const glm::vec2 b = s.spine.size() > 1 ? s.spine[k + 1] : s.spine[k];
                            const float dist = segmentDistance(p, s.spine[k], b, &u);
                            const float hw = s.spine.size() > 1 ? glm::mix(s.halfWidth[k], s.halfWidth[k + 1], u) : s.halfWidth[k];
                            sd = std::max(sd, hw - dist);
                        }
                        if (sd > best) {
                            best = sd;
                            m_isleId[at] = int16_t(i);
                        }
                    }
                }
        });
    for (std::thread& t : pool)
        t.join();
}

float Island::mainlandDistance(glm::vec2 p) const
{
    if (m_inland)
        return 1e4f;
    const glm::vec2 g = (p - m_origin) / kShapeCell;
    float base;
    if (!(g.x >= 0.0f && g.y >= 0.0f && g.x < float(m_shapeN - 1) && g.y < float(m_shapeN - 1))) {
        base = -1e4f;
    } else {
        const int x = int(g.x), z = int(g.y);
        const float fx = g.x - float(x), fz = g.y - float(z);
        const float* r0 = &m_landSdf[size_t(z) * size_t(m_shapeN) + size_t(x)];
        const float* r1 = r0 + m_shapeN;
        base = glm::mix(glm::mix(r0[0], r0[1], fx), glm::mix(r1[0], r1[1], fx), fz);
    }
    if (base < -1500.0f || base > 1500.0f)
        return base;
    // Bays and headlands, then coves and points on top.
    const auto s = uint32_t(m_seed);
    return base + (fbm(p / 900.0f, s + 7, 4) - 0.5f) * 460.0f + (fbm(p / 170.0f, s + 11, 3) - 0.5f) * 70.0f;
}

Island::IsleField Island::isleField(glm::vec2 p) const
{
    if (m_inland)
        return {};
    const glm::vec2 g = (p - m_origin) / kShapeCell + glm::vec2(0.5f);
    if (!(g.x >= 0.0f && g.y >= 0.0f && g.x < float(m_shapeN) && g.y < float(m_shapeN)))
        return {};
    return isleFieldOf(m_isleId[size_t(int(g.y)) * size_t(m_shapeN) + size_t(int(g.x))], p);
}

Island::IsleField Island::isleFieldOf(int id, glm::vec2 p) const
{
    IsleField f;
    if (id < 0)
        return f;
    const IsleSpec& s = islandshape::isles()[size_t(id)];
    f.index = id;
    glm::vec2 seaward = glm::length(s.seaward) > 0.0f ? glm::normalize(s.seaward) : glm::vec2(0.0f);
    for (size_t k = 0; k < s.spine.size(); ++k) {
        if (k + 1 == s.spine.size() && s.spine.size() > 1)
            break;
        float u = 0.0f;
        const glm::vec2 a = s.spine[k], b = s.spine.size() > 1 ? s.spine[k + 1] : s.spine[k];
        const float dist = segmentDistance(p, a, b, &u);
        const float hw = s.spine.size() > 1 ? glm::mix(s.halfWidth[k], s.halfWidth[k + 1], u) : s.halfWidth[k];
        if (hw - dist > f.d) {
            f.d = hw - dist;
            f.halfWidth = hw;
            const glm::vec2 off = p - (a + (b - a) * u);
            glm::vec2 n = s.spine.size() > 1 ? glm::vec2(-(b - a).y, (b - a).x) : seaward;
            if (glm::length(n) > 0.0f)
                n = glm::normalize(n);
            if (glm::dot(n, seaward) < 0.0f)
                n = -n;
            f.lateral = glm::dot(off, n);
        }
    }
    f.d += (fbm(p / isleRaggedScale(s.kind), uint32_t(m_seed) + 31u + uint32_t(id) * 7u, 3) - 0.5f) * 2.0f *
           isleRagged(s.kind) * std::min(1.0f, f.halfWidth / 60.0f);
    return f;
}

int Island::isleAt(glm::vec2 p, float margin) const
{
    const IsleField f = isleField(p);
    return f.index >= 0 && f.d + margin >= 0.0f ? f.index : -1;
}

float Island::coastDistance(glm::vec2 p) const { return std::max(mainlandDistance(p), isleField(p).d); }

float Island::isleHeight(const IsleField& f, glm::vec2 p) const
{
    const IsleSpec& s = islandshape::isles()[size_t(f.index)];
    const auto seed = uint32_t(m_seed) + 50u + uint32_t(f.index) * 13u;
    const float d = f.d;
    if (d < 0.0f) {
        // The shallows round it: keys sit on wide, knee-deep flats; sand
        // barriers shelve faster; rock drops away.
        const float out = -d;
        float depth;
        switch (s.kind) {
        case IsleKind::Key: depth = std::min(out * 0.011f, 1.8f) + std::max(0.0f, out - 350.0f) * 0.042f; break;
        case IsleKind::Barrier: depth = std::min(out * 0.03f, 4.0f) + std::max(0.0f, out - 250.0f) * 0.036f; break;
        case IsleKind::Bluff: depth = out * 0.06f; break;
        default: depth = out * 0.18f; break;
        }
        return kWaterLevel - 0.15f - std::min(depth, 45.0f);
    }
    const float water = kWaterLevel;
    switch (s.kind) {
    case IsleKind::Key: {
        // Low coral rock, rising a metre or two; a mangrove fringe at the edge.
        const float rise = smooth(0.0f, 45.0f + f.halfWidth * 0.3f, d);
        return water + 0.25f + (s.top - 0.25f) * rise * (0.7f + 0.6f * fbm(p / 90.0f, seed, 3));
    }
    case IsleKind::Barrier: {
        // Sea side: beach, then the dune ridge; land side: flats, then marsh.
        const float fromSea = f.halfWidth - f.lateral, fromSound = f.halfWidth + f.lateral;
        const float ends = smooth(0.0f, 40.0f, d);
        const float beach = smooth(0.0f, 30.0f, fromSea);
        const float duneAt = std::min(55.0f, f.halfWidth * 0.6f);
        const float dune = std::exp(-((fromSea - duneAt) * (fromSea - duneAt)) / (2.0f * 22.0f * 22.0f)) *
                           (0.45f + 0.9f * fbm(p / 110.0f, seed, 3));
        const float back = 0.3f + 0.9f * smooth(0.0f, 45.0f, fromSound);
        return water + 0.2f + ends * std::min(beach * 1.4f, back) + ends * beach * s.top * dune;
    }
    case IsleKind::Bluff: {
        // Dolomite: a cliff on the escarpment side, a long slope the other way.
        const float ramp = f.lateral > 0.0f ? 14.0f : 40.0f + f.halfWidth * 0.5f;
        const float plateau = smooth(0.0f, ramp, d);
        return water + 0.4f + s.top * plateau * (0.75f + 0.5f * fbm(p / 200.0f, seed, 3)) +
               6.0f * fbm(p / 70.0f, seed + 1u, 3) * smooth(0.0f, 50.0f, d);
    }
    default: {
        const float rise = smooth(0.0f, 6.0f + f.halfWidth * 0.2f, d);
        return water + s.top * rise * (0.65f + 0.7f * ridged(p / 45.0f, seed, 3));
    }
    }
}

float Island::lakeDistance(glm::vec2 p) const
{
    if (m_inland)
        return 1e4f;
    float d = polygonDistance(m_lake, p);
    // A ragged far shore (the city's shore is the one from the map).
    d += (fbm(p / 420.0f, uint32_t(m_seed) + 9, 3) - 0.5f) * 160.0f * smooth(2600.0f, 3400.0f, p.x);
    const float pen = -polygonDistance(m_peninsula, p); // positive inside the campus
    return std::max(d, pen);
}

float Island::shoreDistance(glm::vec2 p) const
{
    return std::max(std::min(mainlandDistance(p), lakeDistance(p)), isleField(p).d);
}

bool Island::inLake(glm::vec2 p) const { return lakeDistance(p) < 0.0f && isleField(p).d < 0.0f; }

float Island::flatAmount(const FlatArea& a, glm::vec2 p) const
{
    const auto seed = uint32_t(m_seed);
    if (a.radius > 0.0f) {
        // A town: a ragged round patch, the hills easing back in over a
        // margin that comes and goes round it.
        if (std::abs(p.x - a.centre.x) > a.radius * 1.9f + a.margin * 1.5f ||
            std::abs(p.y - a.centre.y) > a.radius * 1.9f + a.margin * 1.5f)
            return 0.0f;
        const glm::vec2 warp(fbm(p / 520.0f, seed + 91, 3) - 0.5f, fbm(p / 520.0f, seed + 92, 3) - 0.5f);
        // (A valley town: an ellipse along the floor, the same ground as the circle.)
        const glm::vec2 r = p + warp * (a.radius * 0.45f * std::sqrt(a.across)) - a.centre;
        const float stretch = 1.0f / std::sqrt(a.across);
        const glm::vec2 local(glm::dot(r, a.along) / stretch, (r.x * -a.along.y + r.y * a.along.x) * stretch);
        const float d = (glm::length(local) - a.radius) / (glm::length(local) > a.radius ? stretch : 1.0f);
        const float margin = a.margin * (0.55f + 0.9f * fbm(p / 800.0f, seed + 93, 2));
        return 1.0f - smooth(0.0f, margin, d);
    }
    // The city (and the plant's yard): its streets fill the rectangle; the
    // country round it comes back in over a margin that wanders, so the
    // hills' foot is never a ruled line.
    const glm::vec2 d = glm::max(glm::max(a.min - p, p - a.max), glm::vec2(0.0f));
    const float margin = a.margin * (0.5f + 1.0f * fbm(p / 900.0f, seed + 94, 3));
    return 1.0f - smooth(0.0f, margin, glm::length(d));
}

float Island::flatness(glm::vec2 p) const
{
    float f = 0.0f;
    for (const FlatArea& a : m_flat)
        if (!a.isleOnly)
            f = std::max(f, flatAmount(a, p));
    return f;
}

float Island::isleFlatness(glm::vec2 p) const
{
    float f = 0.0f;
    for (const FlatArea& a : m_flat)
        if (a.isleOnly)
            f = std::max(f, flatAmount(a, p));
    return f;
}

float Island::valleyPull(glm::vec2 p, float* floorOut) const
{
    const auto seed = uint32_t(m_seed);
    float pull = 0.0f, floorH = 0.0f;
    for (const Valley& v : m_valleys) {
        if (p.x < v.lo.x || p.y < v.lo.y || p.x > v.hi.x || p.y > v.hi.y)
            continue;
        // Wobble the course so the valley's sides never run dead straight.
        const glm::vec2 q = p + glm::vec2(fbm(p / 640.0f, seed + 95, 3) - 0.5f, fbm(p / 640.0f, seed + 96, 3) - 0.5f) * 220.0f;
        float d = 1e30f, s = 0.0f;
        for (size_t i = 0; i + 1 < v.path.size(); ++i) {
            float t;
            const float di = segmentDistance(q, v.path[i], v.path[i + 1], &t);
            if (di < d) {
                d = di;
                s = glm::mix(v.s[i], v.s[i + 1], t);
            }
        }
        // The floor: the town's width at the town, narrowing up to the head
        // and opening out a little toward the mouth.
        float half, fl;
        if (s < v.townS) {
            const float u = s / std::max(v.townS, 1.0f);
            half = glm::mix(70.0f, v.radius * 1.1f, smooth(0.0f, 1.0f, u));
            fl = v.rise * std::pow(1.0f - u, 1.4f);
        } else {
            const float u = (s - v.townS) / std::max(v.length - v.townS, 1.0f);
            half = glm::mix(v.radius * 1.1f, 260.0f, smooth(0.0f, 1.0f, u));
            fl = 0.0f;
        }
        const float wall = 520.0f * (0.6f + 0.8f * fbm(q / 760.0f, seed + 97, 2));
        // Up at the head the valley closes into the mountainside (a bowl);
        // at the mouth it has met the low country.
        const float ends = smooth(0.0f, std::min(500.0f, v.townS * 0.4f), s) * (1.0f - smooth(v.length - 200.0f, v.length + 400.0f, s));
        const float k = (1.0f - smooth(half, half + wall, d)) * ends;
        if (k > pull) {
            pull = k;
            floorH = fl;
        }
    }
    if (floorOut)
        *floorOut = floorH;
    return pull;
}

float Island::ridgeAmount(glm::vec2 p) const
{
    return smooth(2600.0f, 400.0f, polylineDistance(m_ridge, p));
}

float Island::mountainAmount(glm::vec2 p) const
{
    if (m_inland)
        return 0.0f;
    // Down on a valley floor it is low country, whatever stands round it.
    return ridgeAmount(p) * (1.0f - 0.85f * valleyPull(p, nullptr));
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
    const float h = carveStreams(p, carveTarns(p, baseHeight(p)));
    // The airport's pad is fill laid over everything: streams run under it
    // in culverts (they fade out over its last 60 m).
    const float out = airportPadDistance(p.x, p.y);
    float g = out < 60.0f ? glm::mix(h, 0.6f, smooth(60.0f, 0.0f, std::max(out, 0.0f))) : h;
    // Off each runway end, the approach: out to 3 km the ground stays under a surface rising
    // 1 in 50 from the pad, in a fan widening 15% a side from 150 m (ICAO's shape). Higher
    // ground is eased down into it over 250 m either side, so a ridge becomes a low saddle,
    // never a cut. (A Solstice on its way into 27R clipped a 14 m ridge 400 m short.)
    for (const AirportRunwayLine& r : kAirportRunways)
        for (int end = 0; end < 2; ++end) {
            const float d = end ? p.x - r.x1 : r.x0 - p.x; // out past that threshold
            if (d <= 0.0f || d > 3300.0f)
                continue;
            const float halfW = 150.0f + 0.15f * d, side = std::abs(p.y - r.z);
            const float w = smooth(halfW + 250.0f, halfW, side) * smooth(3300.0f, 3000.0f, d);
            const float surface = 0.6f + 0.02f * d;
            if (w > 0.0f && g > surface)
                g -= w * (g - surface);
        }
    return g;
}

float Island::cliffHeight(glm::vec2 p, float* rockyOut) const
{
    if (m_inland)
        return 0.0f;
    // Rocky coasts: sea cliffs where the Ironbacks meet the ocean (coming and
    // going with the headlands, coves between), low clay bluffs along the
    // north shore. Never in a town. (Callers keep it off the lake's shore.)
    const auto seed = uint32_t(m_seed);
    const float ocean = mainlandDistance(p);
    float cliffTop = 0.0f, rocky = 0.0f;
    if (std::abs(ocean) < 700.0f) {
        const float flat = flatness(p);
        const float m = mountainAmount(p);
        const float pick = fbm(p / 1300.0f, seed + 61, 3);
        rocky = smooth(0.06f, 0.25f, m) * smooth(0.38f, 0.55f, pick);
        const float bluff = smooth(-7400.0f, -7900.0f, p.y) * smooth(0.42f, 0.6f, pick) * (1.0f - rocky);
        cliffTop = (rocky * (16.0f + 44.0f * fbm(p / 300.0f, seed + 62, 3)) + bluff * (7.0f + 9.0f * fbm(p / 400.0f, seed + 63, 2))) *
                   (1.0f - flat);
        rocky = std::max(rocky, bluff * 0.5f) * (1.0f - flat);
    }
    if (rockyOut)
        *rockyOut = rocky;
    return cliffTop;
}

float Island::saltMarshWeight(const IsleField& isle, bool oceanSide, float ocean, float flat) const
{
    if (isle.index >= 0 && islandshape::isles()[size_t(isle.index)].kind == IsleKind::Barrier && isle.d > -1300.0f && oceanSide &&
        ocean > 0.0f)
        return smooth(280.0f, 50.0f, ocean) * (1.0f - flat);
    return 0.0f;
}

float Island::saltMarsh(glm::vec2 p) const
{
    if (m_inland)
        return 0.0f;
    const float ocean = mainlandDistance(p), lake = lakeDistance(p);
    if (ocean <= 0.0f)
        return 0.0f;
    return saltMarshWeight(isleField(p), ocean < lake, ocean, flatness(p));
}

// ---------------------------------------------------------------------------
// The Neverglades (map milestone 8)
//
// A sheet of shallow water creeping south through sawgrass from the lake's
// shore to Loose Change Bay, as in the real Everglades' "river of grass":
// the ground lies within a few tens of centimetres of the water, so most of
// it is wet prairie with standing water; long sloughs run with the flow;
// hardwood tree islands stand a metre up, teardrop-shaped with their round
// heads upstream and tails trailing down (the flow shapes them); cypress
// domes sit in shallow hollows; and where it meets the bay a fringe of
// mangrove breaks up into hundreds of small islets.

namespace {

// The Neverglades' outline (world metres, 20 km world): the low south-east,
// east of the Cedar River, south of the airport, down to the coast.
const std::vector<glm::vec2>& gladesOutline()
{
    static const std::vector<glm::vec2> outline = {
        // North edge: in from the south-west coast below Redwater, past
        // Cedar Falls (which stands dry, the glades all round it), across the
        // Cedar River, along the airport's south
        // embankment; then out round the coast and the toe back west.
        {-7300, 4800}, {-6300, 4700}, {-5200, 4950}, {-4300, 5420}, {-3600, 5450}, {-2600, 5250}, {-1600, 4960}, {-600, 4880}, {250, 4850}, {750, 4950},   {1700, 5060},  {2700, 5060},  {3350, 5050}, {3700, 4850}, {4050, 4550},
        {4550, 4300},  {5000, 4250},  {5600, 4900},  {4500, 6500},  {2700, 8300},  {1200, 9300}, {250, 9100},
        // Round the south-west lobe the outline stands well out to sea: the
        // Thousand-ish Islands, a maze of mangrove keys strung out south-west
        // off the lobe's shore.
        {-700, 9200},  {-1800, 9300}, {-2800, 9700}, {-4000, 10000}, {-6000, 10050}, {-8200, 9950},
        {-9950, 8600}, {-9950, 5500}, {-8800, 4750},
    };
    return outline;
}
// How much p lies in the Thousand-ish Islands' waters (0..1): off the
// south-west lobe's shore, south of the Redwater coast.
float thousandIslands(glm::vec2 p)
{
    return smooth(-4400.0f, -5600.0f, p.x + 0.35f * (p.y - 8000.0f)) * smooth(4900.0f, 6100.0f, p.y);
}
const glm::vec2 kToeLanding{472.0f, 7692.0f}; // world: the Overseize Highway's start (old 472,6450 grown)
const glm::vec2 kGladesFlow = glm::normalize(glm::vec2(0.35f, 1.0f)); // the water's slow way south
const glm::vec2 kGladesFlowLo{-9990.0f, 3600.0f}, kGladesFlowHi{6000.0f, 10100.0f};

float hash01(int x, int y, uint32_t seed)
{
    uint32_t n = uint32_t(x) * 0x8da6b343u ^ uint32_t(y) * 0xd8163841u ^ seed * 0xcb1ab31fu;
    n = (n ^ (n >> 13)) * 0x5bd1e995u;
    n ^= n >> 15;
    return float(n >> 8) * (1.0f / 16777216.0f);
}

} // namespace

// How far p lies inside the glades' outline (metres, negative outside). The
// outline wanders (no ruled edge where the swamp gives out).
float Island::gladesInside(glm::vec2 p) const
{
    return -polygonDistance(gladesOutline(), p) + 260.0f * (fbm(p / 650.0f, uint32_t(m_seed) + 230u, 3) - 0.5f);
}

Island::Glades Island::gladesAt(glm::vec2 p, float ocean, float flat, float* height) const
{
    Glades g;
    if (p.x < kGladesFlowLo.x || p.y < kGladesFlowLo.y || p.x > kGladesFlowHi.x || p.y > kGladesFlowHi.y)
        return g;
    const auto seed = uint32_t(m_seed) + 200u;
    const float inside = gladesInside(p);
    if (inside <= 0.0f)
        return g;
    const float water = kWaterLevel;
    // Off the coast only a band of islets and mud banks (not out to the keys'
    // channels, nor Deadbolt's harbour on Master Key).
    // Off the south-west lobe the islands reach much further out: 3 km.
    const float keysZone = thousandIslands(p);
    const float reach = glm::mix(1100.0f, 2300.0f + 1400.0f * fbm(p / 1700.0f, uint32_t(m_seed) + 214u, 2), keysZone);
    const float offshore = ocean < 0.0f ? smooth(reach, reach * 0.32f, -ocean) * smooth(800.0f, 1300.0f, glm::distance(p, {5050.0f, 5000.0f})) : 1.0f;
    // (Out at sea the shelf fades over a wider band, so it has no edge.)
    // The toe's tip stays a dry hammock: the Overseize Highway (Route 101)
    // leaves the Coast Highway there for the Lost Keys.
    const float toe = smooth(420.0f, 220.0f, glm::distance(p, kToeLanding));
    g.wet = smooth(0.0f, ocean < 0.0f ? 1200.0f : 380.0f, inside) * offshore * (1.0f - flat) * (1.0f - toe);
    if (g.wet <= 0.0f)
        return g;
    // Along the flow / across it.
    const glm::vec2 across(kGladesFlow.y, -kGladesFlow.x);
    const float u = glm::dot(p, kGladesFlow), v = glm::dot(p, across);
    float h;
    if (ocean < 0.0f) {
        // The bay: knee-deep mud banks, and mangrove islets thick near the shore.
        float n = fbm(p / 210.0f, seed + 10, 3);
        float edge = 0.6f + 0.1f * smooth(0.0f, 900.0f, -ocean);
        if (keysZone > 0.0f) {
            // The Thousand-ish Islands: long keys strung out south-west (the
            // old oyster bars the mangroves grew on run with the ebb), thinning
            // out to sea, with open passes between the strings.
            const glm::vec2 kd = glm::normalize(glm::vec2(-0.62f, 1.0f)), kx(kd.y, -kd.x);
            const glm::vec2 q{glm::dot(p, kd), glm::dot(p, kx)};
            const float strung = fbm(glm::vec2(q.x / 380.0f, q.y / 95.0f), seed + 12, 3);
            const float passes = smooth(0.25f, 0.4f, fbm(glm::vec2(q.x / 1400.0f, q.y / 600.0f), seed + 13, 2));
            n = glm::mix(n, strung * (0.75f + 0.25f * passes) + 0.06f, keysZone);
            edge = glm::mix(edge, 0.56f + 0.1f * smooth(300.0f, 2800.0f, -ocean), keysZone);
        }
        const IsleField isle = isleField(p);
        const float islet = smooth(edge, edge + 0.04f, n) * smooth(-250.0f, -400.0f, isle.d); // channels kept open by the keys
        h = glm::mix(water - 0.6f - 1.5f * smooth(0.0f, 1000.0f, -ocean) - 0.5f * fbm(p / 90.0f, seed + 11, 2), water + 0.35f, islet);
        g.mangrove = islet;
    } else {
        // Wet prairie: sawgrass on ground just above or just under the water.
        const float prairie = water + 0.06f + 0.34f * (fbm(p / 110.0f, seed + 1, 3) - 0.5f) + 0.08f * fbm(p / 25.0f, seed + 2, 2);
        // Sloughs: long, slow channels with the flow.
        const float s = fbm(glm::vec2(u / 1500.0f, v / 230.0f), seed + 3, 3);
        g.slough = smooth(0.045f, 0.012f, std::abs(s - 0.5f)) * smooth(0.0f, 200.0f, inside);
        h = glm::mix(prairie, water - 0.5f - 0.7f * fbm(p / 70.0f, seed + 4, 2), g.slough);
        // Tree islands: teardrops along the flow, heads upstream.
        const float cell = 300.0f;
        const int cu = int(std::floor(u / cell)), cv = int(std::floor(v / cell));
        for (int i = -1; i <= 1; ++i)
            for (int j = -1; j <= 1; ++j) {
                const int a = cu + i, b = cv + j;
                if (hash01(a, b, seed + 20) > 0.55f)
                    continue;
                const float len = 90.0f + 200.0f * hash01(a, b, seed + 21);
                const float cu0 = (float(a) + 0.2f + 0.6f * hash01(a, b, seed + 22)) * cell;
                const float cv0 = (float(b) + 0.2f + 0.6f * hash01(a, b, seed + 23)) * cell;
                const float du = (u - cu0) / len, dv = (v - cv0) / (len * 0.3f);
                float r;
                if (du < 0.0f)
                    r = std::sqrt((du / 0.3f) * (du / 0.3f) + dv * dv); // the round head
                else if (du < 1.0f)
                    r = std::abs(dv) / std::max(std::pow(1.0f - du, 0.8f), 0.05f); // the tail, thinning downstream
                else
                    r = 9.0f;
                const float t = smooth(1.0f, 0.55f, r + 0.15f * fbm(p / 18.0f, seed + 24, 2));
                if (t > g.hammock) {
                    g.hammock = t;
                }
            }
        if (g.hammock > 0.0f) {
            const float top = water + 0.7f + 0.8f * fbm(p / 40.0f, seed + 25, 2);
            h = glm::mix(h, top, g.hammock * (1.0f - g.slough) * (1.0f - g.slough));
        }
        // Cypress domes: round hollows a little wetter than the prairie round them.
        {
            const float cell2 = 230.0f;
            const int ca = int(std::floor(p.x / cell2)), cb = int(std::floor(p.y / cell2));
            for (int i = -1; i <= 1; ++i)
                for (int j = -1; j <= 1; ++j) {
                    const int a = ca + i, b = cb + j;
                    if (hash01(a, b, seed + 30) > 0.3f)
                        continue;
                    const glm::vec2 c((float(a) + 0.25f + 0.5f * hash01(a, b, seed + 31)) * cell2, (float(b) + 0.25f + 0.5f * hash01(a, b, seed + 32)) * cell2);
                    const float rad = 30.0f + 45.0f * hash01(a, b, seed + 33);
                    const float k = 1.0f - glm::distance(p, c) / rad;
                    if (k > g.cypress)
                        g.cypress = k;
                }
            g.cypress = std::max(g.cypress, 0.0f) * (1.0f - g.hammock);
            if (g.cypress > 0.0f)
                h = std::min(h, glm::mix(h, water - 0.25f, smooth(0.0f, 0.5f, g.cypress)));
        }
        // The mangrove coast: within a few hundred metres of the bay, cut by tidal creeks.
        g.mangrove = smooth(550.0f, 150.0f, ocean);
        if (g.mangrove > 0.0f) {
            const float n = std::abs(fbm(p / 140.0f, seed + 40, 3) - 0.5f);
            const float creek = smooth(0.04f, 0.008f, n);
            h = glm::mix(h, water + 0.25f - 1.4f * creek, g.mangrove * (1.0f - g.hammock) * (1.0f - g.slough)); // sloughs run on out to the bay
        }
    }
    if (height)
        *height = h;
    return g;
}

Island::Glades Island::glades(glm::vec2 p) const
{
    Glades g = gladesAt(p, mainlandDistance(p), flatness(p), nullptr);
    // The airport's fill is dry ground (grass and pavement), not swamp; its
    // embankments ease back into the sawgrass.
    const float dry = 1.0f - airportPad(p);
    if (dry < 1.0f) {
        g.wet *= dry;
        g.slough *= dry;
        g.hammock *= dry;
        g.cypress *= dry;
        g.mangrove *= dry;
    }
    return g;
}

float Island::airportPad(glm::vec2 p) const
{
    return smooth(160.0f, 0.0f, airportPadDistance(p.x, p.y));
}

float Island::baseHeight(glm::vec2 p) const
{
    const auto seed = uint32_t(m_seed);
    const float ocean = mainlandDistance(p), lake = lakeDistance(p);
    const float shore = std::min(ocean, lake); // islands come after
    const float flat = flatness(p);
    const float m = ridgeAmount(p);
    const bool oceanSide = ocean < lake;
    float rocky = 0.0f;
    const float cliffTop = oceanSide ? cliffHeight(p, &rocky) : 0.0f;
    float h;
    if (shore < 0.0f) {
        // Under water: shelving gently, then deep (fast off a rocky coast).
        const float depth = std::min(-shore * 0.045f * (1.0f + 3.0f * rocky), 9.0f + 12.0f * rocky) +
                            std::max(0.0f, -shore - 400.0f) * 0.02f;
        h = kWaterLevel - 0.15f - std::min(depth, 45.0f);
    } else {
        // A beach up from the waterline to street level, then the land.
        h = kWaterLevel + (0.0f - kWaterLevel) * smooth(0.0f, 45.0f * (1.0f - 0.8f * rocky), shore);
        const float hills = 22.0f * fbm(p / 1700.0f, seed + 1, 4) + 7.0f * fbm(p / 380.0f, seed + 2, 3);
        float peaks = 0.0f;
        if (m > 0.0f) {
            peaks = m * m * (250.0f + 560.0f * ridged(p / 1500.0f, seed + 3, 5)) + m * 45.0f * fbm(p / 260.0f, seed + 4, 3);
        }
        const float coastEase = smooth(30.0f, 500.0f + 500.0f * m, shore);
        float rise = (hills + peaks) * coastEase;
        // A mountain town's valley: the floor runs in from the low country,
        // the slopes either side fall to it steep at the top and easing out
        // at the foot (a river-cut, glacier-rounded valley, not a pit).
        float floorH = 0.0f;
        const float pull = valleyPull(p, &floorH);
        if (pull > 0.0f) {
            const float floorRise = floorH + 5.0f * fbm(p / 300.0f, seed + 98, 2) * (1.0f - flat);
            const float outside = std::pow(1.0f - pull, 1.7f);
            // (a little of the land's own roll stays on the floor)
            const float target = floorRise + (rise - floorRise) * std::max(outside, 0.1f);
            const float e = std::max(12.0f - std::abs(rise - target), 0.0f) / 12.0f;
            rise = std::min(rise, target) - e * e * 3.0f;
        }
        h += rise * (1.0f - flat);
        // The cliff face: up from the water in a few metres, the land behind it.
        h += cliffTop * smooth(2.0f, 18.0f, ocean) * (1.0f - 0.75f * coastEase);
    }
    // Islands: their own ground, and their shallows lift the seabed round them.
    const IsleField isle = isleField(p);
    // Salt marsh: the mainland's low shore behind the barrier islands, cut
    // by meandering tidal creeks.
    {
        const float w = saltMarshWeight(isle, oceanSide, ocean, flat);
        if (w > 0.0f) {
            const float n = std::abs(fbm(p / 120.0f, seed + 64, 3) - 0.5f);
            const float creek = smooth(0.035f, 0.005f, n);
            const float marsh = kWaterLevel + 0.35f + 0.25f * fbm(p / 60.0f, seed + 65, 2) - 1.6f * creek;
            h = glm::mix(h, std::min(h, marsh), w);
        }
    }
    // The Neverglades: the land laid down to the water's level, the bay off it
    // shoaled to mud banks and mangrove islets.
    {
        // The country runs down to it in a long, gentle slope (the swamp
        // never meets the hills in a bank): up to 1.1 km out from its edge
        // the ground is eased down toward the water's level.
        if (ocean > 0.0f && h > kWaterLevel + 1.0f && p.x > kGladesFlowLo.x && p.y > kGladesFlowLo.y &&
            p.x < kGladesFlowHi.x && p.y < kGladesFlowHi.y) {
            // (the higher the ground, the further out it starts: about a 1 in
            // 12 fall at most, even off the foot of the range)
            const float reach = std::clamp(h * 12.0f, 1100.0f, 2600.0f);
            const float approach = smooth(-reach, 380.0f, gladesInside(p));
            if (approach > 0.0f)
                h = glm::mix(h, kWaterLevel + 1.0f + 0.6f * fbm(p / 240.0f, seed + 231, 2), approach);
        }
        float gh = h;
        const Glades g = gladesAt(p, ocean, flat, &gh);
        if (g.wet > 0.0f)
            h = glm::mix(h, gh, smooth(0.0f, 0.6f, g.wet)); // fully glades well before the middle
    }
    // The airport's fill pad: graded flat a little over the street level of
    // the country round it, its edges eased out in grassed embankments.
    {
        const float pad = airportPad(p);
        if (pad > 0.0f && ocean > 0.0f)
            h = glm::mix(h, 0.6f, pad);
    }
    // Every island within reach lifts the ground (a key's flats run on past
    // a neighbouring sandbar).
    for (size_t i = 0; i < m_isleBoxes.size(); ++i) {
        const glm::vec4& b = m_isleBoxes[i];
        if (p.x < b.x || p.y < b.y || p.x > b.z || p.y > b.w)
            continue;
        const IsleField f = int(i) == isle.index ? isle : isleFieldOf(int(i), p);
        if (f.d > -kIsleReach)
            h = std::max(h, isleHeight(f, p));
    }
    // Island towns: the town's ground graded to street level, the shore
    // round it left as it was (beach, mangrove or bluff foot).
    if (isle.index >= 0 && isle.d > 0.0f) {
        const float town = isleFlatness(p);
        if (town > 0.0f)
            h = glm::mix(h, 0.0f, town * smooth(14.0f, 60.0f, isle.d));
    }
    // Rivers cut through everything. Past the flood plain (a few hundred
    // metres, wider here, narrower there) the valley's sides steepen
    // gradually: no crease where the plain meets the hills.
    const auto valleySide = [&](float out, glm::vec2 q) {
        const float plain = 600.0f * (0.6f + 0.8f * fbm(q / 1100.0f, seed + 99, 2));
        const float e = std::max(0.0f, out - plain);
        return 0.6f * e * e / (e + 260.0f);
    };
    for (const River& r : m_rivers) {
        const float d = polylineDistance(r.points, p);
        if (r.walled) {
            if (d < r.halfWidth + 2.0f)
                h = std::min(h, glm::mix(-5.0f, 0.0f, smooth(r.halfWidth - 2.0f, r.halfWidth + 2.0f, d)));
        } else {
            const float bed = d < r.halfWidth ? kWaterLevel - 0.3f - 3.0f * (1.0f - (d / r.halfWidth) * (d / r.halfWidth))
                                              : kWaterLevel + 0.4f + (d - r.halfWidth) * 0.09f + valleySide(d - r.halfWidth, p); // a valley, not a plain
            // A soft minimum: where the plain meets the hills the ground
            // rounds over instead of creasing along a line.
            const float k = 9.0f, b2 = bed + 1.2f * fbm(p / 140.0f, seed + 100, 2) * smooth(0.0f, 30.0f, d - r.halfWidth);
            const float e = std::max(k - std::abs(h - b2), 0.0f) / k;
            const float rounded = std::min(h, b2) - e * e * k * 0.25f * (1.0f - flat);
            // Off the channel the rounding never sinks dry land under the
            // water (low country by a river, such as the glades' edge).
            h = d > r.halfWidth ? std::max(rounded, std::min(h, kWaterLevel + 0.3f)) : rounded;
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
    glm::vec2 g = (p - m_origin) / kCell;
    if (m_inland && !std::isnan(g.x + g.y)) // past the map the land goes on as its edge
        g = glm::clamp(g, glm::vec2(0.0f), glm::vec2(float(m_n) - 1.01f));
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
