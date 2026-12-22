#include "map/MapGeometry.h"
#include <unordered_map>

#include "../roads/RoadNetwork.h"
#include "../states/StateGround.h"
#include "../Streets.h"
#include "../wild/WildCountry.h"

#include <algorithm>
#include <glm/glm.hpp>
#include <cmath>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <thread>

namespace sandbox::map {

namespace {

// Samples f on an (n + 1) x (n + 1) grid of points `cell` metres apart, on several threads.
std::vector<float> sample(glm::vec2 origin, float cell, int n, const std::function<float(glm::vec2)>& f)
{
    const int m = n + 1;
    std::vector<float> out(size_t(m) * size_t(m));
    const unsigned threads = std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; ++t)
        pool.emplace_back([&, t] {
            for (int j = int(t); j < m; j += int(threads))
                for (int i = 0; i < m; ++i)
                    out[size_t(j) * size_t(m) + size_t(i)] = f(origin + glm::vec2(float(i), float(j)) * cell);
        });
    for (std::thread& th : pool)
        th.join();
    return out;
}

// Marching squares: the shape where the field is above zero, cell by cell.
// Whole rows of inside cells become one long quad; edge cells get the exact
// cut (a triangle, quad or pentagon: always convex), so the shapes come out
// smooth and the vertex count stays low.
ContourLevel contour(const std::vector<float>& v, glm::vec2 origin, float cell, int n)
{
    ContourLevel lv;
    lv.cell = cell;
    lv.n = n;
    lv.rowStart.reserve(size_t(n) + 1);
    const int m = n + 1;
    auto at = [&](int i, int j) { return v[size_t(j) * size_t(m) + size_t(i)]; };
    auto pos = [&](int i, int j) { return origin + glm::vec2(float(i), float(j)) * cell; };
    auto add = [&](const glm::vec2* p, int count) {
        ContourLevel::Poly poly{uint32_t(lv.verts.size()), uint16_t(count), 1e30f, -1e30f};
        for (int k = 0; k < count; ++k) {
            lv.verts.push_back(p[k]);
            poly.minX = std::min(poly.minX, p[k].x);
            poly.maxX = std::max(poly.maxX, p[k].x);
        }
        lv.polys.push_back(poly);
    };
    for (int j = 0; j < n; ++j) {
        lv.rowStart.push_back(uint32_t(lv.polys.size()));
        int runStart = -1;
        auto flush = [&](int end) {
            if (runStart < 0)
                return;
            const glm::vec2 q[4] = {pos(runStart, j), pos(end, j), pos(end, j + 1), pos(runStart, j + 1)};
            add(q, 4);
            runStart = -1;
        };
        for (int i = 0; i < n; ++i) {
            const float c[4] = {at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)};
            const glm::vec2 p[4] = {pos(i, j), pos(i + 1, j), pos(i + 1, j + 1), pos(i, j + 1)};
            const bool in[4] = {c[0] > 0.0f, c[1] > 0.0f, c[2] > 0.0f, c[3] > 0.0f};
            const int count = int(in[0]) + int(in[1]) + int(in[2]) + int(in[3]);
            if (count == 4) {
                if (runStart < 0)
                    runStart = i;
                continue;
            }
            flush(i);
            if (count == 0)
                continue;
            auto cross = [&](int a, int b) {
                const float t = c[a] / (c[a] - c[b]);
                return p[a] + (p[b] - p[a]) * std::clamp(t, 0.0f, 1.0f);
            };
            if (count == 2 && in[0] == in[2]) {
                // A saddle: two separate corners.
                for (int k = 0; k < 4; ++k)
                    if (in[k]) {
                        const glm::vec2 t[3] = {p[k], cross(k, (k + 1) % 4), cross(k, (k + 3) % 4)};
                        add(t, 3);
                    }
                continue;
            }
            glm::vec2 poly[8];
            int np = 0;
            for (int k = 0; k < 4; ++k) {
                const int k1 = (k + 1) % 4;
                if (in[k])
                    poly[np++] = p[k];
                if (in[k] != in[k1])
                    poly[np++] = cross(k, k1);
            }
            add(poly, np);
        }
        flush(n);
    }
    lv.rowStart.push_back(uint32_t(lv.polys.size()));
    return lv;
}

ContourLayer layer(glm::vec2 origin, float size, std::initializer_list<float> cells,
                   const std::function<float(glm::vec2)>& f)
{
    ContourLayer out;
    for (float cell : cells) {
        const int n = int(std::ceil(size / cell));
        out.levels.push_back(contour(sample(origin, cell, n, f), origin, cell, n));
    }
    return out;
}

struct LineColour {
    const char* prefix;
    float r, g, b;
};
const LineColour kElColours[] = {
    {"The Ring", 0.80f, 0.80f, 0.82f}, {"Crimson", 0.88f, 0.23f, 0.24f}, {"Blue", 0.18f, 0.55f, 0.89f},
    {"Green", 0.23f, 0.65f, 0.33f},    {"Brown", 0.63f, 0.44f, 0.23f},  {"Orange", 0.94f, 0.54f, 0.14f},
    {"Pink", 0.90f, 0.50f, 0.71f},
};


// County borders: each county's share of a 100 m grid (blurred, so the lines
// come out smooth), its edge traced with marching squares. The state ends
// 1.6 km out from its shores: the line loops round islands and keys.
std::vector<MapGeometry::CountyLines> countyLines(const World& world, glm::vec2 origin, float size)
{
    const float cell = 100.0f;
    const int n = int(std::ceil(size / cell));
    const int m = n + 1;
    const Island& island = world.island();
    const std::vector<float> land = sample(origin, cell, n, [&](glm::vec2 p) { return island.heightAt(p) > kWaterLevel + 0.1f ? 1.0f : 0.0f; });
    // Distance to land in cells (two-pass chamfer).
    std::vector<float> dist(size_t(m) * size_t(m), 1e9f);
    for (size_t i = 0; i < dist.size(); ++i)
        if (land[i] > 0.5f)
            dist[i] = 0.0f;
    auto D = [&](int i, int j) -> float& { return dist[size_t(j) * size_t(m) + size_t(i)]; };
    for (int j = 0; j < m; ++j)
        for (int i = 0; i < m; ++i) {
            float& d = D(i, j);
            if (i > 0) d = std::min(d, D(i - 1, j) + 1.0f);
            if (j > 0) d = std::min(d, D(i, j - 1) + 1.0f);
            if (i > 0 && j > 0) d = std::min(d, D(i - 1, j - 1) + 1.414f);
            if (i + 1 < m && j > 0) d = std::min(d, D(i + 1, j - 1) + 1.414f);
        }
    for (int j = m - 1; j >= 0; --j)
        for (int i = m - 1; i >= 0; --i) {
            float& d = D(i, j);
            if (i + 1 < m) d = std::min(d, D(i + 1, j) + 1.0f);
            if (j + 1 < m) d = std::min(d, D(i, j + 1) + 1.0f);
            if (i + 1 < m && j + 1 < m) d = std::min(d, D(i + 1, j + 1) + 1.414f);
            if (i > 0 && j + 1 < m) d = std::min(d, D(i - 1, j + 1) + 1.414f);
        }
    const float reach = 1600.0f / cell;
    const std::vector<float> county = sample(origin, cell, n, [&](glm::vec2 p) { return float(world.countyAt(p)); });
    std::vector<int> id(size_t(m) * size_t(m));
    for (size_t i = 0; i < id.size(); ++i)
        id[i] = dist[i] <= reach ? int(county[i]) : -1;

    std::vector<MapGeometry::CountyLines> out;
    std::vector<float> f(size_t(m) * size_t(m));
    for (size_t k = 0; k < world.counties().size(); ++k) {
        MapGeometry::CountyLines lines;
        lines.name = world.counties()[k].name;
        for (int j = 0; j < m; ++j)
            for (int i = 0; i < m; ++i) {
                float sum = 0.0f, w = 0.0f;
                for (int b = -2; b <= 2; ++b)
                    for (int a = -2; a <= 2; ++a) {
                        const int x = i + a, y = j + b;
                        if (x < 0 || y < 0 || x >= m || y >= m)
                            continue;
                        const float wt = 1.0f / (1.0f + float(a * a + b * b));
                        sum += wt * (id[size_t(y) * size_t(m) + size_t(x)] == int(k) ? 1.0f : 0.0f);
                        w += wt;
                    }
                f[size_t(j) * size_t(m) + size_t(i)] = sum / w - 0.5f;
            }
        auto at = [&](int i, int j) { return f[size_t(j) * size_t(m) + size_t(i)]; };
        auto pos = [&](int i, int j) { return origin + glm::vec2(float(i), float(j)) * cell; };
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i) {
                const float c[4] = {at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)};
                const glm::vec2 p[4] = {pos(i, j), pos(i + 1, j), pos(i + 1, j + 1), pos(i, j + 1)};
                glm::vec2 cuts[4];
                int nc = 0;
                for (int e = 0; e < 4; ++e) {
                    const int e1 = (e + 1) % 4;
                    if ((c[e] > 0.0f) != (c[e1] > 0.0f)) {
                        const float t = c[e] / (c[e] - c[e1]);
                        cuts[nc++] = p[e] + (p[e1] - p[e]) * std::clamp(t, 0.0f, 1.0f);
                    }
                }
                for (int q = 0; q + 1 < nc; q += 2) {
                    // County lines are drawn on the land only: out at sea they read as roads.
                    if (world.island().shoreDistance((cuts[q] + cuts[q + 1]) * 0.5f) < -40.0f)
                        continue;
                    lines.segments.push_back(cuts[q]);
                    lines.segments.push_back(cuts[q + 1]);
                    lines.min = glm::min(lines.min, glm::min(cuts[q], cuts[q + 1]));
                    lines.max = glm::max(lines.max, glm::max(cuts[q], cuts[q + 1]));
                }
            }
        // Drop specks: little closed loops (a lone rock, a scrap of the blur)
        // read as stray rings on the map. Segments join where they share an end.
        {
            const size_t ns = lines.segments.size() / 2;
            std::vector<size_t> parent(ns);
            for (size_t i = 0; i < ns; ++i)
                parent[i] = i;
            std::function<size_t(size_t)> root = [&](size_t i) { return parent[i] == i ? i : parent[i] = root(parent[i]); };
            std::unordered_map<int64_t, size_t> ends;
            auto keyOf = [](glm::vec2 p) { return (int64_t(std::lround(p.x * 4.0f)) << 32) ^ int64_t(uint32_t(std::lround(p.y * 4.0f))); };
            for (size_t i = 0; i < ns; ++i)
                for (int e = 0; e < 2; ++e) {
                    auto [it, fresh] = ends.emplace(keyOf(lines.segments[i * 2 + size_t(e)]), i);
                    if (!fresh)
                        parent[root(i)] = root(it->second);
                }
            std::unordered_map<size_t, float> length;
            for (size_t i = 0; i < ns; ++i)
                length[root(i)] += glm::distance(lines.segments[i * 2], lines.segments[i * 2 + 1]);
            std::vector<glm::vec2> kept;
            lines.min = glm::vec2(1e30f);
            lines.max = glm::vec2(-1e30f);
            for (size_t i = 0; i < ns; ++i)
                if (length[root(i)] >= 3000.0f) {
                    kept.push_back(lines.segments[i * 2]);
                    kept.push_back(lines.segments[i * 2 + 1]);
                    lines.min = glm::min(lines.min, glm::min(kept[kept.size() - 2], kept.back()));
                    lines.max = glm::max(lines.max, glm::max(kept[kept.size() - 2], kept.back()));
                }
            lines.segments = std::move(kept);
        }
        out.push_back(std::move(lines));
    }
    return out;
}

} // namespace

MapGeometry::MapGeometry(const World& world)
{
    const Island& island = world.island();
    const glm::vec2 origin = world.origin();
    const float size = world.sizeMetres();
    m_min = origin;
    m_max = origin + glm::vec2(size);

    // Land and water: a little above sea level counts as land; mountain lakes are water.
    m_land = layer(origin, size, {16.0f, 48.0f, 144.0f}, [&](glm::vec2 p) {
        float h = island.heightAt(p) - (kWaterLevel + 0.1f);
        if (h > 0.0f && island.inlandWater(p))
            return -1.0f;
        if (h <= 0.0f && world.roads().dryBelowSea(p))
            h = 0.5f; // a city trench, dug below the lake's level
        return h;
    });
    m_sand = layer(origin, size, {16.0f, 48.0f, 144.0f}, [&](glm::vec2 p) {
        const float h = island.heightAt(p) - kWaterLevel;
        if (h <= 0.1f || island.inlandWater(p) || world.roads().dryBelowSea(p))
            return -1.0f;
        const int bx = world.blockX(p.x), bz = world.blockZ(p.y);
        if (world.isUrban(bx, bz))
            return -1.0f;
        return 1.6f - h; // the first metre and a half above the water
    });
    m_forest = layer(origin, size, {48.0f, 144.0f}, [&](glm::vec2 p) {
        if (island.heightAt(p) < kWaterLevel + 0.1f && !world.roads().dryBelowSea(p))
            return -1.0f;
        return wild::forestCover(world, p) - 0.5f;
    });
    const float bands[kHeightBands] = {70.0f, 190.0f, 330.0f, 520.0f};
    for (float b : bands)
        m_heights.push_back(layer(origin, size, {48.0f, 144.0f}, [&, b](glm::vec2 p) { return island.heightAt(p) - b; }));

    // City blocks and parks (rows of same-kind blocks merged).
    const int nb = world.blocksPerSide();
    for (int bz = 0; bz < nb; ++bz) {
        int start = -1;
        BlockKind kind = BlockKind::Rural;
        auto flush = [&](int end) {
            if (start < 0)
                return;
            const glm::vec2 a = world.blockMin(start, bz);
            const glm::vec2 b = world.blockMin(end - 1, bz) + glm::vec2(world.settings().blockSize);
            m_blocks.push_back({a, b, kind});
            start = -1;
        };
        for (int bx = 0; bx < nb; ++bx) {
            const BlockKind k = world.blockKind(bx, bz);
            const bool shown = k == BlockKind::Urban || k == BlockKind::Park || k == BlockKind::Landmark ||
                               k == BlockKind::Shore;
            // Blocks are separated by roads: merge only where the road between is missing.
            if (start >= 0 && !(shown && k == kind && !world.roadAlongZ(bx, bz)))
                flush(bx);
            if (shown && start < 0) {
                start = bx;
                kind = k;
            }
        }
        flush(nb);
    }

    // Roads: runs of the same kind and class along each grid line, junction to junction.
    const roads::RoadNetwork& net = world.roads();
    for (int lz = 0; lz <= nb; ++lz) {
        int start = -1;
        RoadKind kind = RoadKind::None;
        roads::StreetClass cls = roads::StreetClass::None;
        for (int bx = 0; bx <= nb; ++bx) {
            const RoadKind k = bx < nb ? world.roadX(bx, lz) : RoadKind::None;
            const roads::StreetClass c = k != RoadKind::None ? net.classX(bx, lz) : roads::StreetClass::None;
            if (start >= 0 && (k != kind || c != cls)) {
                m_roads.push_back({streets::junctionCentre(world, start, lz), streets::junctionCentre(world, bx, lz), kind, cls});
                start = -1;
            }
            if (k != RoadKind::None && start < 0) {
                start = bx;
                kind = k;
                cls = c;
            }
        }
    }
    for (int lx = 0; lx <= nb; ++lx) {
        int start = -1;
        RoadKind kind = RoadKind::None;
        roads::StreetClass cls = roads::StreetClass::None;
        for (int bz = 0; bz <= nb; ++bz) {
            const RoadKind k = bz < nb ? world.roadZ(lx, bz) : RoadKind::None;
            const roads::StreetClass c = k != RoadKind::None ? net.classZ(lx, bz) : roads::StreetClass::None;
            if (start >= 0 && (k != kind || c != cls)) {
                m_roads.push_back({streets::junctionCentre(world, lx, start), streets::junctionCentre(world, lx, bz), kind, cls});
                start = -1;
            }
            if (k != RoadKind::None && start < 0) {
                start = bz;
                kind = k;
                cls = c;
            }
        }
    }

    // Rivers and streams.
    for (const Island::River& r : island.rivers())
        m_rivers.push_back({r.points, r.halfWidth});
    for (const Island::Stream& s : island.streams())
        m_rivers.push_back({s.points, s.halfWidth});

    // The El.
    for (const ElLine& line : world.springfield() ? std::vector<ElLine>{} : shytown::elLines()) {
        ElPath path;
        path.name = line.name;
        path.r = path.g = path.b = 0.7f;
        for (const LineColour& c : kElColours)
            if (std::strncmp(line.name, c.prefix, std::strlen(c.prefix)) == 0) {
                path.r = c.r;
                path.g = c.g;
                path.b = c.b;
            }
        for (const glm::vec2& p : line.path)
            path.points.push_back(shytown::toWorld(p, origin));
        m_el.push_back(std::move(path));
    }

    // Names: counties at the middle of their land, towns, Shy Town's
    // districts, the lake, the mountains and the mountain lakes.
    {
        const int nc = int(world.counties().size());
        std::vector<glm::dvec2> sum(size_t(nc), glm::dvec2(0.0));
        std::vector<int> count(size_t(nc), 0);
        glm::dvec2 lakeSum(0.0), mountSum(0.0);
        int lakeN = 0, mountN = 0;
        const float step = 240.0f;
        for (float z = origin.y; z < origin.y + size; z += step)
            for (float x = origin.x; x < origin.x + size; x += step) {
                const glm::vec2 p(x, z);
                if (island.inLake(p)) {
                    lakeSum += glm::dvec2(p);
                    ++lakeN;
                    continue;
                }
                if (island.heightAt(p) < kWaterLevel + 0.1f)
                    continue;
                if (island.mountainAmount(p) > 0.55f) {
                    mountSum += glm::dvec2(p);
                    ++mountN;
                }
                const int c = world.countyAt(p);
                if (c >= 0 && c < nc) {
                    sum[size_t(c)] += glm::dvec2(p);
                    ++count[size_t(c)];
                }
            }
        for (int c = 0; c < nc; ++c)
            if (count[size_t(c)] > 0) {
                std::string name = world.counties()[size_t(c)].name;
                if (name.find("County") == std::string::npos)
                    name += " County";
                m_labels.push_back({name, glm::vec2(sum[size_t(c)] / double(count[size_t(c)])), 0});
            }
        if (lakeN > 0)
            m_labels.push_back({"Lake Kaskaw", glm::vec2(lakeSum / double(lakeN)), 3});
        if (mountN > 0)
            m_labels.push_back({"Ironback Mountains", glm::vec2(mountSum / double(mountN)), 3});
    }
    for (const Settlement& s : world.settlements())
        m_labels.push_back({s.name, s.centre, 1});
    for (const District& d : world.districts()) {
        glm::vec2 c(0.0f);
        for (const glm::vec2& p : d.poly)
            c += p;
        c /= float(std::max<size_t>(d.poly.size(), 1));
        if (d.density < 0.225f && world.springfield())
            continue; // the outskirts are all round the town: no one place for a name
        m_labels.push_back({d.name, world.springfield() ? world.settlements().front().centre + c * world.pitch() : shytown::toWorld(c, origin), 2});
    }
    for (const Island::Tarn& t : island.tarns())
        if (!t.name.empty())
            m_labels.push_back({t.name, t.centre, 4});
    m_counties = countyLines(world, origin, size);
    {
        const float cell = 100.0f;
        m_landN = int(std::ceil(size / cell));
        std::vector<float> raw = sample(origin, cell, m_landN, [&](glm::vec2 p) { return island.heightAt(p) > kWaterLevel + 0.1f ? 1.0f : 0.0f; });
        const int m = m_landN + 1;
        m_landMask.assign(raw.size(), 0.0f);
        m_landMin = glm::vec2(1e30f);
        m_landMax = glm::vec2(-1e30f);
        for (int j = 0; j < m; ++j)
            for (int i = 0; i < m; ++i) {
                float sum = 0.0f;
                for (int dj = -1; dj <= 1; ++dj)
                    for (int di = -1; di <= 1; ++di)
                        sum += raw[size_t(std::clamp(j + dj, 0, m - 1)) * size_t(m) + size_t(std::clamp(i + di, 0, m - 1))];
                m_landMask[size_t(j) * size_t(m) + size_t(i)] = std::min(1.0f, sum / 9.0f * 1.6f);
                if (raw[size_t(j) * size_t(m) + size_t(i)] > 0.5f) {
                    const glm::vec2 p = origin + glm::vec2(float(i), float(j)) * cell;
                    m_landMin = glm::min(m_landMin, p);
                    m_landMax = glm::max(m_landMax, p);
                }
            }
    }
}

} // namespace sandbox::map

namespace sandbox::map {

float MapGeometry::landAt(glm::vec2 p) const
{
    if (m_landN <= 0)
        return 1.0f;
    const int m = m_landN + 1;
    const glm::vec2 g = (p - m_min) / 100.0f;
    const int i = std::clamp(int(std::floor(g.x)), 0, m - 2), j = std::clamp(int(std::floor(g.y)), 0, m - 2);
    const float fx = std::clamp(g.x - float(i), 0.0f, 1.0f), fy = std::clamp(g.y - float(j), 0.0f, 1.0f);
    auto at = [&](int a, int b) { return m_landMask[size_t(b) * size_t(m) + size_t(a)]; };
    const float top = at(i, j) + (at(i + 1, j) - at(i, j)) * fx;
    const float bot = at(i, j + 1) + (at(i + 1, j + 1) - at(i, j + 1)) * fx;
    return top + (bot - top) * fy;
}

MapGeometry::MapGeometry(std::shared_ptr<const states::StateGround> ground, uint64_t seed, glm::vec2 origin, float size)
    : m_min(origin), m_max(origin + glm::vec2(size)), m_light(true)
{
    // The coast's shape only (no height grid): the ground is sampled straight, once, on one coarse grid.
    const Island shape(Island::OfState{}, seed, origin, size, ground, {}, false);
    constexpr float kCell = 144.0f;
    const int n = int(std::ceil(size / kCell));
    const std::vector<float> h = sample(origin, kCell, n, [&](glm::vec2 p) {
        return ground->height(p, shape.mainlandDistance(p));
    });
    auto above = [&](float level) {
        std::vector<float> v(h.size());
        for (size_t i = 0; i < h.size(); ++i)
            v[i] = h[i] - level;
        ContourLayer out;
        out.levels.push_back(contour(v, origin, kCell, n));
        return out;
    };
    m_land = above(kWaterLevel + 0.1f);
    m_landMin = glm::vec2(1e30f);
    m_landMax = glm::vec2(-1e30f);
    for (int j = 0; j <= n; ++j)
        for (int i = 0; i <= n; ++i)
            if (h[size_t(j) * size_t(n + 1) + size_t(i)] > kWaterLevel + 0.1f) {
                const glm::vec2 p = origin + glm::vec2(float(i), float(j)) * kCell;
                m_landMin = glm::min(m_landMin, p);
                m_landMax = glm::max(m_landMax, p);
            }
    // Woods: the built state's cover isn't known yet; most lowland and hill country is wooded.
    {
        std::vector<float> v(h.size());
        for (size_t i = 0; i < h.size(); ++i)
            v[i] = std::min(h[i] - 4.0f, 300.0f - h[i]);
        m_forest.levels.push_back(contour(v, origin, kCell, n));
    }
    const float bands[kHeightBands] = {70.0f, 190.0f, 330.0f, 520.0f};
    for (float b : bands)
        m_heights.push_back(above(b));
    std::vector<std::pair<glm::vec2, float>> taken; // (settled the same way as World::foundState)
    for (const states::StatePlace& p : ground->places()) {
        glm::vec2 at = p.centre;
        if (p.radius > 0.0f) {
            at = World::settleTown(*ground, shape, p.centre, p.radius, taken);
            taken.push_back({at, p.radius});
        }
        if (p.isCity)
            taken.push_back({at, World::kCityRoom});
        m_labels.push_back({p.name, at, 1});
    }
}

} // namespace sandbox::map
