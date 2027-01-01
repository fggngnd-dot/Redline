#include "coast/CoastFeatures.h"
#include "coast/GladesFeatures.h"

#include "Island.h"
#include "Surfaces.h"
#include "World.h"
#include "roads/RoadNetwork.h"

#include "IslandShape.h"
#include "Random.h"
#include "ShyTown.h"

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::coast {

using redline::Material;
using redline::MeshBuilder;
using redline::Vertex;

namespace {

float hash1(float x, float y, uint32_t seed)
{
    uint32_t n = uint32_t(int32_t(std::floor(x))) * 0x27d4eb2du ^ uint32_t(int32_t(std::floor(y))) * 0x165667b1u ^
                 seed * 0x9e3779b9u;
    n = (n ^ (n >> 15)) * 0x2c1b3c6du;
    n = (n ^ (n >> 12)) * 0x297a2d39u;
    n ^= n >> 15;
    return float(n >> 8) * (1.0f / 16777216.0f);
}

// Smooth value noise in [0, 1].
float noise(float x, float y, uint32_t seed)
{
    const float ix = std::floor(x), iy = std::floor(y), fx = x - ix, fy = y - iy;
    const float ux = fx * fx * (3.0f - 2.0f * fx), uy = fy * fy * (3.0f - 2.0f * fy);
    const float a = hash1(ix, iy, seed), b = hash1(ix + 1, iy, seed), c = hash1(ix, iy + 1, seed), d = hash1(ix + 1, iy + 1, seed);
    return glm::mix(glm::mix(a, b, ux), glm::mix(c, d, ux), uy);
}

float smooth01(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Toward the sea from a shore point: down the slope of the shore distance.
glm::vec2 seawardAt(const Island& isl, glm::vec2 p, bool mainlandOnly)
{
    const float e = 6.0f;
    auto f = [&](glm::vec2 q) { return mainlandOnly ? isl.mainlandDistance(q) : isl.shoreDistance(q); };
    glm::vec2 g(f(p + glm::vec2(e, 0)) - f(p - glm::vec2(e, 0)), f(p + glm::vec2(0, e)) - f(p - glm::vec2(0, e)));
    if (glm::length(g) < 1e-4f)
        return {1, 0};
    return -glm::normalize(g);
}

// A natural rock vertex (the terrain's rock texture, fully rocky).
Vertex rockVertex(glm::vec3 p, glm::vec3 n, float shade = 1.0f)
{
    const Surfaces& sf = surfaces();
    Vertex v;
    v.position = p;
    v.normal = n;
    v.color = {0.0f, 0.15f * shade, 0.0f};
    v.material = float(Material::Terrain);
    v.uv = {float(std::max(sf.rock, 0) + 256 * std::max(sf.sand, 0)), 1.3f}; // > 1: no grass creeps in at the shader's ragged edge
    v.layer = float(sf.grass);
    return v;
}

// Turns everything added after `first` into natural rock.
void makeRock(MeshBuilder& mb, size_t first)
{
    const Surfaces& sf = surfaces();
    for (size_t i = first; i < mb.data().vertices.size(); ++i) {
        Vertex& v = mb.data().vertices[i];
        v.color = {0.0f, 0.1f, 0.0f};
        v.material = float(Material::Terrain);
        v.uv = {float(std::max(sf.rock, 0) + 256 * std::max(sf.sand, 0)), 1.3f}; // > 1: no grass creeps in at the shader's ragged edge
        v.layer = float(sf.grass);
    }
}

void paintLayer(MeshBuilder& mb, size_t first, int layer)
{
    for (size_t i = first; i < mb.data().vertices.size(); ++i)
        mb.data().vertices[i].layer = float(layer);
}

// The rock face's bays and buttresses: how far it stands out from the
// waterline, `along` metres down the coast (the ground is shaped to match).
float baysPush(float along)
{
    return 7.0f * (noise(along / 45.0f, 0.5f, 70) - 0.5f) + 3.5f * (noise(along / 14.0f, 0.3f, 71) - 0.5f);
}

} // namespace

Coast::Coast(const World& world)
{
    if (world.island().inland())
        return;
    traceWalls(world);
    placeFeatures(world);
    placeBeaches(world);
    placeGladesFeatures(world, m_features);
    // No rock face across a pier's landing: split the walls there.
    std::vector<CliffWall> kept;
    for (const CliffWall& w : m_walls) {
        CliffWall part;
        auto flush = [&] {
            if (part.points.size() >= 3)
                kept.push_back(part);
            part = CliffWall{};
        };
        for (size_t i = 0; i < w.points.size(); ++i) {
            bool nearPier = false;
            for (const Feature& f : m_features)
                if (f.kind == FeatureKind::Pier && glm::distance(f.at, w.points[i]) < 40.0f)
                    nearPier = true;
            if (nearPier) {
                flush();
                continue;
            }
            part.points.push_back(w.points[i]);
            part.out.push_back(w.out[i]);
            part.top.push_back(w.top[i]);
            part.bottom.push_back(w.bottom[i]);
        }
        flush();
    }
    m_walls = std::move(kept);
    index(world);
}

bool Coast::clearing(glm::vec2 p) const
{
    // Kaskaw International: mown grass and pavement inside the fence, a
    // cleared safety belt outside it (no trees, rocks or tall grass).
    if (World::airportAt(p, 60.0f))
        return true;
    const int bx = int(std::floor((p.x - m_origin.x) / m_pitch)), bz = int(std::floor((p.y - m_origin.y) / m_pitch));
    const auto it = m_clearByBlock.find(bz * m_n + bx);
    if (it == m_clearByBlock.end())
        return false;
    for (int i : it->second) {
        const Clear& c = m_clear[size_t(i)];
        const glm::vec2 ab = c.b - c.a;
        const float t = glm::dot(ab, ab) > 0.0f ? std::clamp(glm::dot(p - c.a, ab) / glm::dot(ab, ab), 0.0f, 1.0f) : 0.0f;
        if (glm::distance(p, c.a + ab * t) < c.r)
            return true;
    }
    return false;
}

const Feature* Coast::find(const std::string& name) const
{
    for (const Feature& f : m_features)
        if (f.name == name)
            return &f;
    return nullptr;
}

// ---------------------------------------------------------------------------
// Cliff faces

void Coast::traceWalls(const World& world)
{
    const Island& isl = world.island();
    constexpr float kStep = 5.0f;     // between columns
    constexpr float kMinCliff = 9.0f; // lower than this, the ground's own slope will do

    // Walk the shore in from the sea along one axis and collect the cliff columns.
    auto trace = [&](bool alongY, float from, float to, float marchFrom, float marchTo) {
        CliffWall wall;
        auto flush = [&] {
            if (wall.points.size() >= 3)
                m_walls.push_back(wall);
            wall = CliffWall{};
        };
        const float dir = marchTo > marchFrom ? 1.0f : -1.0f;
        for (float a = from; a <= to; a += kStep) {
            auto at = [&](float m) { return alongY ? glm::vec2(m, a) : glm::vec2(a, m); };
            float m = marchFrom;
            bool found = false;
            for (; (marchTo - m) * dir > 0.0f; m += 6.0f * dir) {
                const glm::vec2 p = at(m);
                if (isl.isleAt(p, 30.0f) >= 0)
                    continue;
                if (isl.mainlandDistance(p) >= 0.0f) {
                    found = true;
                    break;
                }
            }
            if (!found) {
                flush();
                continue;
            }
            // Pin the waterline down (the outline's distance crosses zero there).
            float lo = m - 6.0f * dir, hi = m;
            for (int k = 0; k < 10; ++k) {
                const float mid = (lo + hi) * 0.5f;
                (isl.mainlandDistance(at(mid)) >= 0.0f ? hi : lo) = mid;
            }
            const glm::vec2 p = at(hi);
            const float cliff = isl.cliffHeight(p);
            // (46 m: the ground behind a face is raised to its top for 38 m, and a road must not be buried)
            if (cliff < kMinCliff || isl.inLake(p) || world.roads().onCorridor(p, 46.0f)) {
                flush();
                continue;
            }
            const glm::vec2 out = seawardAt(isl, p, true);
            float top = 0.0f;
            for (float d = 6.0f; d <= 26.0f; d += 5.0f)
                top = std::max(top, isl.heightAt(p - out * d));
            if (top < kWaterLevel + kMinCliff) {
                flush();
                continue;
            }
            if (!wall.points.empty() && glm::distance(wall.points.back(), p) > kStep * 3.0f)
                flush();
            wall.points.push_back(p);
            wall.out.push_back(out);
            wall.top.push_back(top);
            wall.bottom.push_back(kWaterLevel - 5.0f);
        }
        flush();
    };
    // The Ironback coast, walked in from the west.
    trace(true, -8000.0f, 6000.0f, world.origin().x + 30.0f, -3500.0f);
    // The north shore's bluffs, walked in from the north.
    trace(false, -4900.0f, 1000.0f, world.origin().y + 30.0f, -6500.0f);

    // Sea stacks and bluff islands: follow the waterline round each one
    // (marching squares on the ground, 4 m cells) and keep the tall stretches.
    const auto& isles = isl.isles();
    for (size_t id = 0; id < isles.size(); ++id) {
        const IsleSpec& sp = isles[id];
        if (sp.kind != IsleKind::Rock && sp.kind != IsleKind::Bluff)
            continue;
        glm::vec2 lo(1e9f), hi(-1e9f);
        for (size_t k = 0; k < sp.spine.size(); ++k) {
            lo = glm::min(lo, sp.spine[k] - glm::vec2(sp.halfWidth[k] + 160.0f));
            hi = glm::max(hi, sp.spine[k] + glm::vec2(sp.halfWidth[k] + 160.0f));
        }
        constexpr float kCell = 4.0f;
        const int nx = int((hi.x - lo.x) / kCell) + 1, nz = int((hi.y - lo.y) / kCell) + 1;
        std::vector<float> g(size_t(nx) * size_t(nz));
        for (int z = 0; z < nz; ++z)
            for (int x = 0; x < nx; ++x) {
                const glm::vec2 p = lo + glm::vec2(float(x), float(z)) * kCell;
                g[size_t(z) * size_t(nx) + size_t(x)] = isl.isleAt(p, 40.0f) == int(id) ? isl.heightAt(p) - kWaterLevel : -1.0f;
            }
        auto at = [&](int x, int z) { return g[size_t(z) * size_t(nx) + size_t(x)]; };
        // One crossing per cell edge: a point on the waterline. Segments join
        // the crossings in each cell; chain them into lines.
        std::vector<std::pair<glm::vec2, glm::vec2>> segs;
        for (int z = 0; z + 1 < nz; ++z)
            for (int x = 0; x + 1 < nx; ++x) {
                const float v[4] = {at(x, z), at(x + 1, z), at(x + 1, z + 1), at(x, z + 1)};
                const glm::vec2 c[4] = {lo + glm::vec2(float(x), float(z)) * kCell, lo + glm::vec2(float(x + 1), float(z)) * kCell,
                                        lo + glm::vec2(float(x + 1), float(z + 1)) * kCell, lo + glm::vec2(float(x), float(z + 1)) * kCell};
                glm::vec2 cross[4];
                int n = 0;
                for (int e = 0; e < 4; ++e) {
                    const float a = v[e], b = v[(e + 1) % 4];
                    if ((a > 0.0f) != (b > 0.0f))
                        cross[n++] = glm::mix(c[e], c[(e + 1) % 4], a / (a - b));
                }
                if (n == 2)
                    segs.push_back({cross[0], cross[1]});
                else if (n == 4) {
                    segs.push_back({cross[0], cross[1]});
                    segs.push_back({cross[2], cross[3]});
                }
            }
        auto keyOf = [&](glm::vec2 p) { return int64_t(std::lround(p.x * 8.0f)) * 1000003LL + int64_t(std::lround(p.y * 8.0f)); };
        std::unordered_map<int64_t, std::vector<size_t>> ends;
        for (size_t k = 0; k < segs.size(); ++k) {
            ends[keyOf(segs[k].first)].push_back(k);
            ends[keyOf(segs[k].second)].push_back(k);
        }
        std::vector<bool> used(segs.size(), false);
        for (size_t s0 = 0; s0 < segs.size(); ++s0) {
            if (used[s0])
                continue;
            used[s0] = true;
            std::vector<glm::vec2> line{segs[s0].first, segs[s0].second};
            // Grow from the back end until the chain closes or stops.
            for (;;) {
                bool grew = false;
                for (size_t k : ends[keyOf(line.back())])
                    if (!used[k]) {
                        used[k] = true;
                        line.push_back(keyOf(segs[k].first) == keyOf(line.back()) ? segs[k].second : segs[k].first);
                        grew = true;
                        break;
                    }
                if (!grew)
                    break;
            }
            if (line.size() < 6)
                continue;
            // Resample every 5 m and keep the tall stretches as walls.
            CliffWall wall;
            auto flush = [&] {
                if (wall.points.size() >= 3)
                    m_walls.push_back(wall);
                wall = CliffWall{};
            };
            float carry = 0.0f;
            for (size_t k = 0; k + 1 < line.size(); ++k) {
                const glm::vec2 a = line[k], b = line[k + 1];
                const float len = glm::distance(a, b);
                for (float t = carry; t < len; t += kStep) {
                    const glm::vec2 p = glm::mix(a, b, t / len);
                    // Downhill is out to sea.
                    const float e = 4.0f;
                    glm::vec2 grad(isl.heightAt(p + glm::vec2(e, 0)) - isl.heightAt(p - glm::vec2(e, 0)),
                                   isl.heightAt(p + glm::vec2(0, e)) - isl.heightAt(p - glm::vec2(0, e)));
                    if (glm::length(grad) < 1e-4f) {
                        flush();
                        continue;
                    }
                    const glm::vec2 out = -glm::normalize(grad);
                    float top = 0.0f;
                    for (float d = 6.0f; d <= 26.0f; d += 5.0f)
                        top = std::max(top, isl.heightAt(p - out * d));
                    if (top < kWaterLevel + 6.0f || world.roads().onCorridor(p, 20.0f)) {
                        flush();
                        continue;
                    }
                    wall.points.push_back(p);
                    wall.out.push_back(out);
                    wall.top.push_back(top);
                    wall.bottom.push_back(kWaterLevel - 5.0f);
                }
                carry = std::fmod(carry - len, kStep);
                if (carry < 0.0f)
                    carry += kStep;
            }
            flush();
        }
    }
}

// ---------------------------------------------------------------------------
// Lighthouses, piers, arches, the cave

void Coast::placeFeatures(const World& world)
{
    const Island& isl = world.island();

    // The land point nearest `want` whose shore distance lies in [lo, hi]
    // (on island `isle`, or on the mainland when isle < 0), clear of roads.
    auto snap = [&](glm::vec2 want, float lo, float hi, int isle, float reach, glm::vec2* out, float minH, float maxH) {
        float best = 1e9f;
        for (float z = -reach; z <= reach; z += 4.0f)
            for (float x = -reach; x <= reach; x += 4.0f) {
                const glm::vec2 p = want + glm::vec2(x, z);
                const float d2 = x * x + z * z;
                if (d2 >= best)
                    continue;
                const float s = isl.shoreDistance(p);
                if (s < lo || s > hi)
                    continue;
                const float h = isl.heightAt(p);
                if (h < minH || h > maxH)
                    continue;
                if (isl.isleAt(p) != isle || isl.inLake(p) || world.roads().onCorridor(p, 12.0f))
                    continue;
                best = d2;
                *out = p;
            }
        return best < 1e9f;
    };
    auto isleIndex = [&](const char* name) {
        const auto& all = isl.isles();
        for (size_t i = 0; i < all.size(); ++i)
            if (all[i].name == name)
                return int(i);
        return -1;
    };

    struct LightSpec {
        const char* name;
        glm::vec2 want;
        const char* isle;
        float lo, hi, tower;
    };
    const LightSpec lights[] = {
        {"Gull Rock Light", {4150, -3900}, "Gull Rock", 4.0f, 60.0f, 20.0f},
        {"Hat-Trick Inlet Light", {7130, 40}, "Hat-Trick Island", 30.0f, 140.0f, 30.0f},
        {"Wrenfield Point Light", {-4950, -6350}, nullptr, 30.0f, 80.0f, 26.0f},
        {"Master Key Light", {5900, 4480}, "Master Key", 25.0f, 90.0f, 28.0f},
        {"Snack Island Light", {1470, -7180}, "Snack Island", 15.0f, 60.0f, 16.0f},
    };
    for (const LightSpec& l : lights) {
        glm::vec2 p;
        const int isle = l.isle ? isleIndex(l.isle) : -1;
        if (!snap(shytown::growState(l.want), l.lo, l.hi, isle, 500.0f, &p, kWaterLevel + 2.0f, 1e9f))
            continue;
        Feature f;
        f.kind = FeatureKind::Lighthouse;
        f.name = l.name;
        f.at = p;
        f.seaward = seawardAt(isl, p, false);
        f.ground = isl.heightAt(p);
        f.size = l.tower;
        m_features.push_back(f);
    }

    struct PierSpec {
        const char* name;
        glm::vec2 want;
        const char* isle;
        float length;
    };
    const PierSpec piers[] = {
        {"Snack Island Ferry Pier", {1240, -6950}, "Snack Island", 70.0f},
        {"Master Key Pier", {5000, 5010}, "Master Key", 90.0f},
        {"Eager Beaver Harbor Pier", {3700, -2800}, "Eager Beaver Island", 80.0f},
        {"Confluence Point Fishing Pier", {-700, 6850}, nullptr, 110.0f},
        // The mainland ends of the island ferries (roads::RoadNetwork::ferries()).
        {"Snackinaw Landing Ferry Dock", {850, -6530}, nullptr, 80.0f},
        {"Beaver Landing Ferry Dock", {5030, -2780}, nullptr, 80.0f},
    };
    for (const PierSpec& s : piers) {
        glm::vec2 p;
        const int isle = s.isle ? isleIndex(s.isle) : -1;
        if (!snap(shytown::growState(s.want), 2.0f, 16.0f, isle, 400.0f, &p, kWaterLevel + 0.15f, kWaterLevel + 3.0f))
            continue;
        const glm::vec2 sea = seawardAt(isl, p, false);
        // Long enough to reach water deep enough to tie up a boat (shallow
        // key flats need a long walk out), clear of any other land.
        float length = s.length;
        while (length < 260.0f && isl.heightAt(p + sea * length) > kWaterLevel - 1.5f)
            length += 10.0f;
        if (length >= 260.0f)
            continue;
        Feature f;
        f.kind = FeatureKind::Pier;
        f.name = s.name;
        f.at = p;
        f.seaward = sea;
        f.ground = isl.heightAt(p);
        f.size = length;
        m_features.push_back(f);
    }

    // Sea arches: off the tallest headland in a stretch of the Ironback
    // coast, and off Eager Beaver Island's escarpment.
    auto tallest = [&](float yLo, float yHi, glm::vec2* p, glm::vec2* out, float* top) {
        float best = 0.0f;
        for (const CliffWall& w : m_walls)
            for (size_t i = 0; i < w.points.size(); ++i)
                if (w.points[i].y >= yLo && w.points[i].y <= yHi && w.points[i].x < -4000.0f && w.top[i] > best) {
                    best = w.top[i];
                    *p = w.points[i];
                    *out = w.out[i];
                    *top = w.top[i];
                }
        return best > 0.0f;
    };
    {
        glm::vec2 p, out;
        float top;
        if (tallest(-3400.0f, -1800.0f, &p, &out, &top)) {
            Feature f;
            f.kind = FeatureKind::SeaArch;
            f.name = "The Keyhole";
            f.at = p + out * 55.0f;
            f.seaward = out;
            f.ground = isl.heightAt(f.at);
            f.size = std::clamp(top * 0.55f, 16.0f, 26.0f);
            m_features.push_back(f);
        }
    }
    {
        const int beaver = isleIndex("Eager Beaver Island");
        if (beaver >= 0) {
            const IsleSpec& s = isl.isles()[size_t(beaver)];
            const glm::vec2 sea = glm::normalize(s.seaward);
            glm::vec2 p = s.spine[1];
            for (int k = 0; k < 200 && isl.isleAt(p) == beaver; ++k)
                p += sea * 4.0f;
            Feature f;
            f.kind = FeatureKind::SeaArch;
            f.name = "Beaver's Gate";
            f.at = p + sea * 40.0f;
            f.seaward = sea;
            f.ground = isl.heightAt(f.at);
            f.size = 15.0f;
            m_features.push_back(f);
        }
    }
    // The sea cave: in the tallest cliff of the southern Ironback coast.
    {
        glm::vec2 p, out;
        float top;
        if (tallest(-1200.0f, 4000.0f, &p, &out, &top) && top > kWaterLevel + 24.0f) {
            Feature f;
            f.kind = FeatureKind::SeaCave;
            f.name = "Smuggler's Mouth";
            f.at = p;
            f.seaward = out;
            f.ground = top;
            f.size = 48.0f;
            m_features.push_back(f);
            // No rock face across the cave's mouth below its roof.
            for (CliffWall& w : m_walls)
                for (size_t i = 0; i < w.points.size(); ++i)
                    if (glm::distance(w.points[i], p) < 9.0f)
                        w.bottom[i] = kWaterLevel + 9.5f;
        }
    }
}

// ---------------------------------------------------------------------------
// Beaches

void Coast::placeBeaches(const World& world)
{
    const Island& isl = world.island();
    // Is p inside a town block (where the houses stand)?
    auto inTownBlock = [&](glm::vec2 p) {
        const int n = world.blocksPerSide();
        const int bx = world.blockX(p.x), bz = world.blockZ(p.y);
        if (bx < 0 || bz < 0 || bx >= n || bz >= n || !world.settlementAt(p))
            return false;
        const BlockPlan b = world.planBlock(bx, bz);
        return (b.kind == BlockKind::Urban || b.kind == BlockKind::Park) && p.x > b.x0 - 8.0f && p.x < b.x1 + 8.0f &&
               p.y > b.z0 - 8.0f && p.y < b.z1 + 8.0f;
    };
    // From a point inland, walk out to the waterline.
    auto waterline = [&](glm::vec2 from, glm::vec2 sea, float reach, glm::vec2* out) {
        for (float d = 0.0f; d < reach; d += 2.0f)
            if (isl.heightAt(from + sea * d) < kWaterLevel + 0.15f) {
                *out = from + sea * d;
                return true;
            }
        return false;
    };
    auto add = [&](FeatureKind k, std::string name, glm::vec2 at, glm::vec2 sea, float size) {
        Feature f;
        f.kind = k;
        f.name = std::move(name);
        f.at = at;
        f.seaward = sea;
        f.ground = isl.heightAt(at);
        f.size = size;
        m_features.push_back(f);
    };

    const auto& isles = isl.isles();
    for (size_t id = 0; id < isles.size(); ++id) {
        const IsleSpec& sp = isles[id];
        if (sp.kind != IsleKind::Barrier || sp.spine.size() < 2 || sp.group != "The Outer Blanks")
            continue;
        // Walk the spine, every 160 m.
        float along = 0.0f;
        int k = 0;
        for (size_t i = 0; i + 1 < sp.spine.size(); ++i) {
            const glm::vec2 a = sp.spine[i], b = sp.spine[i + 1];
            const float len = glm::distance(a, b);
            const glm::vec2 t = (b - a) / len;
            glm::vec2 sea(-t.y, t.x);
            if (glm::dot(sea, sp.seaward) < 0.0f)
                sea = -sea;
            for (float u = std::fmod(along, 160.0f); u < len; u += 160.0f, ++k) {
                const glm::vec2 spine = a + t * u;
                glm::vec2 w;
                if (isl.isleAt(spine) != int(id) || !waterline(spine, sea, 400.0f, &w))
                    continue;
                const float width = glm::distance(spine, w);
                if (width < 50.0f)
                    continue; // too thin for a dune line
                const uint32_t h = uint32_t(hashOf(0xBEAC4u, int(id), k));
                const std::string where = sp.name + " " + std::to_string(k);
                const bool town = world.settlementAt(spine) != nullptr;
                // Sand fence along the dune foot, every stretch but where a walkover crosses.
                const bool walkover = k % 3 == 1 || (town && k % 3 != 0);
                if (!walkover && !inTownBlock(w - sea * 42.0f))
                    add(FeatureKind::SandFence, "sand fence, " + where, w - sea * 42.0f, sea, 120.0f);
                if (walkover) {
                    // From behind the dunes out to the top of the beach.
                    glm::vec2 from = w - sea * std::min(width - 10.0f, 95.0f);
                    for (int j = 0; j < 12 && inTownBlock(from); ++j)
                        from += sea * 4.0f;
                    const float length = glm::distance(from, w) - 22.0f;
                    if (length > 25.0f)
                        add(FeatureKind::DuneWalkover, "dune walkover, " + where, from, sea, length);
                }
                // Lifeguard stands on the town beaches and every 1.3 km or so elsewhere.
                if ((town && k % 2 == 0) || (!town && h % 8u == 0u)) {
                    const glm::vec2 at = w - sea * 16.0f;
                    if (!inTownBlock(at))
                        add(FeatureKind::LifeguardStand, "lifeguard stand, " + where, at, sea, 0.0f);
                }
                // Umbrellas: busy in front of a town, a family here and there elsewhere.
                if (town || h % 5u == 1u) {
                    const glm::vec2 at = w - sea * 26.0f + glm::vec2(-sea.y, sea.x) * 40.0f;
                    if (!inTownBlock(at))
                        add(FeatureKind::BeachUmbrellas, "umbrellas, " + where, at, sea, town ? 14.0f : 3.0f);
                }
            }
            along += len;
        }
    }

    // Deadbolt's beach on Master Key: the town's sandy south shore.
    if (const Settlement* town = [&]() -> const Settlement* {
            for (const Settlement& st : world.settlements())
                if (st.name == "Deadbolt")
                    return &st;
            return nullptr;
        }()) {
        for (int k = 0; k < 6; ++k) {
            const float a = 0.35f + 0.22f * float(k); // round the south-east side, facing the open sea
            const glm::vec2 dir(std::cos(a), std::sin(a));
            glm::vec2 w;
            if (!waterline(town->centre, dir, 900.0f, &w))
                continue;
            if (isl.isleAt(w - dir * 30.0f) < 0)
                continue;
            if (k % 2 == 0 && !inTownBlock(w - dir * 14.0f))
                add(FeatureKind::LifeguardStand, "lifeguard stand, Deadbolt " + std::to_string(k), w - dir * 14.0f, dir, 0.0f);
            if (!inTownBlock(w - dir * 24.0f))
                add(FeatureKind::BeachUmbrellas, "umbrellas, Deadbolt " + std::to_string(k), w - dir * 24.0f, dir, 10.0f);
        }
    }
}

void Coast::index(const World& world)
{
    const int n = world.blocksPerSide();
    auto add = [&](glm::vec2 p, int a, int b) {
        const int bx = std::clamp(world.blockX(p.x), 0, n - 1), bz = std::clamp(world.blockZ(p.y), 0, n - 1);
        m_byBlock[bz * n + bx].push_back({a, b});
    };
    for (size_t w = 0; w < m_walls.size(); ++w)
        for (size_t i = 0; i + 1 < m_walls[w].points.size(); ++i)
            add((m_walls[w].points[i] + m_walls[w].points[i + 1]) * 0.5f, int(w), int(i));
    // Each feature is built whole by the block it starts in (a walkover or a
    // fence may reach into the next: its triangles are in world space).
    for (size_t f = 0; f < m_features.size(); ++f)
        add(m_features[f].at, -1, int(f));
    m_origin = world.origin();
    m_pitch = world.pitch();
    m_n = n;
    for (const Feature& ft : m_features) {
        Clear c{ft.at, ft.at, 0.0f};
        switch (ft.kind) {
        case FeatureKind::Lighthouse: c.r = 24.0f; break;
        case FeatureKind::Pier: c.r = 12.0f; break;
        case FeatureKind::LifeguardStand: c.r = 6.0f; break;
        case FeatureKind::BeachUmbrellas: c.r = 14.0f; break;
        case FeatureKind::DuneWalkover: c.b = ft.at + ft.seaward * ft.size; c.r = 3.0f; break;
        case FeatureKind::AirboatDock: c.b = ft.at - ft.seaward * 10.0f; c.r = 12.0f; break;
        case FeatureKind::LookoutTower: c.r = 28.0f; break;
        case FeatureKind::Chickee: c.b = ft.at + ft.seaward * 9.0f * (ft.size - 1.0f); c.r = 5.0f; break;
        case FeatureKind::MissileSite: c.r = ft.size * 1.45f; break;
        default: continue;
        }
        const int id = int(m_clear.size());
        m_clear.push_back(c);
        const glm::vec2 lo = glm::min(c.a, c.b) - glm::vec2(c.r), hi = glm::max(c.a, c.b) + glm::vec2(c.r);
        for (int bz = world.blockZ(lo.y); bz <= world.blockZ(hi.y); ++bz)
            for (int bx = world.blockX(lo.x); bx <= world.blockX(hi.x); ++bx)
                m_clearByBlock[bz * n + bx].push_back(id);
    }
}

namespace {

constexpr float kCaveWidth = 11.0f, kCaveHeight = 9.0f;

} // namespace

void Coast::carve(Island& island) const
{
    // Glades landmarks standing on fill: a raised, level pad with a soft
    // embankment, like the hammock fills they were really built on.
    for (const Feature& f : m_features) {
        const float r = gladesFillRadius(f);
        if (r <= 0.0f)
            continue;
        const float level = f.kind == FeatureKind::MissileSite ? f.ground : kWaterLevel + 0.6f;
        const bool square = f.kind == FeatureKind::MissileSite;
        island.reshape(f.at - glm::vec2(r + 40.0f), f.at + glm::vec2(r + 40.0f), [&](glm::vec2 q, float h) {
            const glm::vec2 d = glm::abs(q - f.at);
            const float dist = square ? std::max(d.x, d.y) : glm::length(d);
            const float w = smooth01(r + 35.0f, r, dist);
            return w > 0.0f ? glm::mix(h, std::max(h, level), w) : h;
        });
    }
    // Make the ground meet each rock face: the cliff top runs right out to
    // it, and the beach in front of it is gone (the sea comes up to the rock).
    for (const CliffWall& w : m_walls) {
        glm::vec2 lo(1e9f), hi(-1e9f);
        for (const glm::vec2& p : w.points) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        lo -= glm::vec2(40.0f);
        hi += glm::vec2(40.0f);
        island.reshape(lo, hi, [&](glm::vec2 q, float h) {
            size_t best = 0;
            float bestD = 1e18f;
            for (size_t i = 0; i < w.points.size(); ++i) {
                const glm::vec2 d = q - w.points[i];
                const float d2 = glm::dot(d, d);
                if (d2 < bestD) {
                    bestD = d2;
                    best = i;
                }
            }
            if (bestD > 40.0f * 40.0f)
                return h;
            const glm::vec2 out = w.out[best];
            // Measured from the face's foot, bays and buttresses included.
            const float along = glm::dot(w.points[best], glm::vec2(-out.y, out.x));
            const float d = glm::dot(q - w.points[best], out) - baysPush(along);
            const float lateral = std::abs(glm::dot(q - w.points[best], glm::vec2(-out.y, out.x)));
            // Fade out past the wall's ends.
            const float ends = 1.0f - smooth01(4.0f, 14.0f, lateral);
            if (ends <= 0.0f)
                return h;
            // In front of the face, and up to 6 m behind its foot: under water.
            // Further back: the cliff top. The ground grid is 8 m, so the slope
            // between the two stays hidden behind the face, which leans back
            // and folds over at its lip to 7 m behind the foot.
            if (d >= -6.0f) {
                const float target = kWaterLevel - 2.5f - std::max(d, 0.0f) * 0.1f;
                return glm::mix(h, std::min(h, target), ends * (1.0f - smooth01(26.0f, 38.0f, d)));
            }
            const float target = w.top[best] - 0.6f;
            return glm::mix(h, std::max(h, target), ends * smooth01(-36.0f, -26.0f, d));
        });
    }
    for (const Feature& f : m_features) {
        if (f.kind != FeatureKind::SeaCave)
            continue;
        const glm::vec2 in = -f.seaward, side(-in.y, in.x);
        const glm::vec2 a = f.at + f.seaward * 10.0f, b = f.at + in * f.size;
        const glm::vec2 lo = glm::min(a, b) - glm::vec2(kCaveWidth + 10.0f), hi = glm::max(a, b) + glm::vec2(kCaveWidth + 10.0f);
        island.reshape(lo, hi, [&](glm::vec2 p, float h) {
            const glm::vec2 d = p - a;
            const float along = glm::dot(d, in), across = std::abs(glm::dot(d, side));
            const float len = glm::distance(a, b);
            if (along < 0.0f || along > len + 4.0f)
                return h;
            // A channel of water under the cliff: a pool at the back.
            const float floor = kWaterLevel - 3.5f + smooth01(len - 12.0f, len + 4.0f, along) * 2.5f;
            const float edge = smooth01(kCaveWidth * 0.5f, kCaveWidth * 0.5f + 7.0f, across);
            return std::min(h, glm::mix(floor, h, edge));
        });
    }
}

// ---------------------------------------------------------------------------
// Meshes

namespace {

// How far the rock face stands out from the waterline at height y, `along`
// metres down the coast: bays and buttresses tens of metres across, gullies,
// and strata that make ledges and overhangs every few metres.
float facePush(float along, float y, float t)
{
    float push = baysPush(along);
    push += 0.6f * (noise(along / 6.0f, y / 4.0f, 72) - 0.5f);
    // Strata: beds 3-6 m thick, each a little proud of the one below.
    const float bed = y / (4.0f + 2.0f * noise(along / 60.0f, 0.0f, 74)) + noise(along / 25.0f, 1.0f, 75) * 1.5f;
    const float f = bed - std::floor(bed);
    push += 1.8f * smooth01(0.0f, 0.3f, f) - 0.9f;
    // The face leans back toward the top, and the lip tucks into the ground.
    push -= t * t * 4.0f;
    return push;
}

void buildWallSegment(MeshBuilder& mb, const CliffWall& w, size_t i, bool far)
{
    constexpr int kMaxRows = 40;
    uint32_t idx[2][kMaxRows + 1];
    // Rows about 3 m apart, the same count on both sides of the segment.
    const float tallest = std::max(w.top[i] - w.bottom[i], w.top[i + 1] - w.bottom[i + 1]);
    const int rows = far ? 4 : std::clamp(int(tallest / 1.25f), 4, kMaxRows);
    for (int c = 0; c < 2; ++c) {
        const size_t k = i + size_t(c);
        const glm::vec2 p = w.points[k], out = w.out[k];
        const float y0 = w.bottom[k], y1 = w.top[k];
        const float along = glm::dot(p, glm::vec2(-out.y, out.x));
        for (int r = 0; r <= rows; ++r) {
            const float t = float(r) / float(rows);
            const float y = glm::mix(y0, y1, t);
            const float push = r == rows ? baysPush(along) - 7.5f : facePush(along, y, t);
            const glm::vec3 pos(p.x + out.x * push, y, p.y + out.y * push);
            idx[c][r] = mb.vertex(rockVertex(pos, glm::vec3(out.x, 0.0f, out.y)));
        }
    }
    // Wind the face toward the sea, whichever way the wall runs.
    const glm::vec2 run = w.points[i + 1] - w.points[i];
    const bool flip = run.y * w.out[i].x - run.x * w.out[i].y > 0.0f; // cross(run, up) . out < 0
    for (int r = 0; r < rows; ++r) {
        if (!flip) {
            mb.addTriangle(idx[0][r], idx[1][r], idx[1][r + 1]);
            mb.addTriangle(idx[0][r], idx[1][r + 1], idx[0][r + 1]);
        } else {
            mb.addTriangle(idx[0][r], idx[1][r + 1], idx[1][r]);
            mb.addTriangle(idx[0][r], idx[0][r + 1], idx[1][r + 1]);
        }
    }
    // Normals from the face itself, so ledges and overhangs catch the light.
    auto& vs = mb.data().vertices;
    for (int c = 0; c < 2; ++c)
        for (int r = 0; r <= rows; ++r) {
            const int r0 = std::max(r - 1, 0), r1 = std::min(r + 1, rows);
            const glm::vec3 up = vs[idx[c][r1]].position - vs[idx[c][r0]].position;
            const glm::vec3 across = vs[idx[1][r]].position - vs[idx[0][r]].position;
            glm::vec3 n = glm::cross(up, across);
            if (glm::length(n) > 1e-5f) {
                n = glm::normalize(n);
                const glm::vec2 out = w.out[i + size_t(c)];
                if (n.x * out.x + n.z * out.y < 0.0f)
                    n = -n;
                vs[idx[c][r]].normal = n;
            }
        }
    if (far)
        return;
    // Fallen blocks at the foot of the face, every so often.
    const glm::vec2 p = w.points[i], out = w.out[i];
    const float along = glm::dot(p, glm::vec2(-out.y, out.x));
    if (hash1(along * 0.2f, 3.0f, 76) < 0.45f && w.bottom[i] < kWaterLevel) {
        const size_t first = mb.vertexCount();
        const float r = 1.5f + 3.0f * hash1(along * 0.2f, 4.0f, 77);
        const float push = facePush(along, kWaterLevel, 0.0f) + r * 0.7f;
        mb.ellipsoid({p.x + out.x * push, kWaterLevel - r * 0.25f, p.y + out.y * push}, {r * 1.2f, r * 0.8f, r}, glm::vec3(1.0f),
                     Material::Plain, 9, 6);
        makeRock(mb, first);
    }
}

void buildLighthouse(MeshBuilder& mb, const World& world, const Feature& fIn, bool far)
{
    Feature f = fIn;
    f.ground = world.island().heightAt(f.at); // after the cliffs were shaped
    const Surfaces& sf = surfaces();
    const glm::vec3 base(f.at.x, f.ground - 0.5f, f.at.y);
    const glm::vec3 white(0.93f, 0.92f, 0.88f), red(0.72f, 0.1f, 0.08f), dark(0.12f, 0.13f, 0.14f);
    const float h = f.size;
    // The tower: stepped drums, tapering, a red band two thirds up.
    const int drums = far ? 3 : 8;
    for (int k = 0; k < drums; ++k) {
        const float t0 = float(k) / float(drums), t1 = float(k + 1) / float(drums);
        const float r = glm::mix(3.3f, 2.2f, (t0 + t1) * 0.5f);
        const bool band = t0 >= 0.55f && t0 < 0.8f;
        const size_t first = mb.vertexCount();
        mb.cylinder(base + glm::vec3(0, h * t0, 0), r, h * (t1 - t0) + 0.02f, band ? red : white, Material::Plain,
                    far ? 10 : 20, k == 0, false);
        paintLayer(mb, first, sf.plaster);
    }
    const glm::vec3 top = base + glm::vec3(0, h, 0);
    // Gallery, lantern room, dome.
    mb.cylinder(top, 3.2f, 0.4f, dark, Material::Metal, far ? 10 : 20);
    if (!far) {
        for (int k = 0; k < 16; ++k) { // the gallery's rail posts
            const float a = 6.2831853f * float(k) / 16.0f;
            mb.box(top + glm::vec3(std::cos(a) * 3.0f - 0.04f, 0.4f, std::sin(a) * 3.0f - 0.04f),
                   top + glm::vec3(std::cos(a) * 3.0f + 0.04f, 1.4f, std::sin(a) * 3.0f + 0.04f), dark, Material::Metal);
        }
        mb.cylinder(top + glm::vec3(0, 1.35f, 0), 3.05f, 0.08f, dark, Material::Metal, 20, false, false);
    }
    mb.cylinder(top + glm::vec3(0, 0.4f, 0), 1.7f, 2.6f, {0.75f, 0.85f, 0.9f}, Material::Glass, far ? 8 : 16, false, false);
    mb.cylinder(top + glm::vec3(0, 0.9f, 0), 0.7f, 1.4f, {1.0f, 0.95f, 0.75f}, Material::Emissive, 10);
    mb.ellipsoid(top + glm::vec3(0, 3.0f, 0), {1.9f, 1.3f, 1.9f}, red, Material::Metal, far ? 8 : 14, far ? 5 : 8);
    if (far)
        return;
    // The keeper's house beside it, on the landward side, and its door.
    const glm::vec2 land = -f.seaward, side(land.y, -land.x); // (side, up, land) is right-handed: no mirroring;
    const glm::vec2 c = f.at + land * 9.5f;
    const size_t first = mb.vertexCount();
    mb.box({-4.0f, 0.0f, -3.0f}, {4.0f, 4.2f, 3.0f}, white, Material::Plain, false);
    mb.box({-4.3f, 4.2f, -3.3f}, {4.3f, 4.6f, 3.3f}, red, Material::Plain); // eaves
    mb.box({-3.2f, 4.6f, -2.2f}, {3.2f, 6.0f, 2.2f}, red, Material::Plain); // roof
    mb.box({-0.6f, 0.0f, 3.0f}, {0.6f, 2.2f, 3.08f}, {0.3f, 0.2f, 0.15f}, Material::Plain);
    paintLayer(mb, first, sf.plaster);
    const glm::mat3 R(glm::vec3(side.x, 0, side.y), glm::vec3(0, 1, 0), glm::vec3(land.x, 0, land.y));
    mb.transformFrom(first, R, glm::vec3(c.x, f.ground - 0.3f, c.y));
}

void buildPier(MeshBuilder& mb, const World& world, const Feature& f, bool far)
{
    const Surfaces& sf = surfaces();
    const Island& isl = world.island();
    const glm::vec2 d = f.seaward, side(d.y, -d.x); // right-handed frame (side, up, d);
    const float deck = std::max(f.ground, kWaterLevel) + 1.4f;
    const float start = -6.0f, end = f.size;
    const glm::vec3 wood(0.55f, 0.42f, 0.3f), pile(0.3f, 0.24f, 0.18f);
    const float half = 1.8f;
    const size_t first = mb.vertexCount();
    auto P = [&](float a, float c, float y) { return glm::vec3(f.at.x + d.x * a + side.x * c, y, f.at.y + d.y * a + side.y * c); };
    // Deck in 6 m bays (so it can be built as boxes in the pier's own frame).
    const size_t frame = mb.vertexCount();
    for (float a = start; a < end; a += 6.0f) {
        const float a1 = std::min(a + 6.0f, end);
        mb.box({-half, deck - 0.3f, a}, {half, deck, a1}, wood, Material::Plain);
        if (far)
            continue;
        mb.box({-half - 0.1f, deck, a}, {-half + 0.05f, deck + 1.05f, a + 0.12f}, wood, Material::Plain); // rail posts
        mb.box({half - 0.05f, deck, a}, {half + 0.1f, deck + 1.05f, a + 0.12f}, wood, Material::Plain);
        mb.box({-half - 0.1f, deck + 0.95f, a}, {-half + 0.05f, deck + 1.05f, a1}, wood, Material::Plain); // rails
        mb.box({half - 0.05f, deck + 0.95f, a}, {half + 0.1f, deck + 1.05f, a1}, wood, Material::Plain);
    }
    // The T at the end, where boats tie up.
    mb.box({-7.0f, deck - 0.3f, end}, {7.0f, deck, end + 4.0f}, wood, Material::Plain);
    const glm::mat3 R(glm::vec3(side.x, 0, side.y), glm::vec3(0, 1, 0), glm::vec3(d.x, 0, d.y));
    mb.transformFrom(frame, R, glm::vec3(f.at.x, 0.0f, f.at.y));
    // Piles down to the bed.
    if (!far)
        for (float a = start + 3.0f; a <= end + 4.0f; a += 4.0f)
            for (float c : {-half + 0.2f, half - 0.2f}) {
                const glm::vec3 top = P(a, c, deck - 0.3f);
                const float bed = isl.heightAt({top.x, top.z}) - 0.8f;
                mb.cylinder({top.x, bed, top.z}, 0.16f, top.y - bed, pile, Material::Plain, 8, false, false);
            }
    paintLayer(mb, first, sf.wood);
}

// Smooth normals from the triangles added since (firstVertex, firstIndex).
void recomputeNormals(MeshBuilder& mb, size_t firstVertex, size_t firstIndex)
{
    auto& vs = mb.data().vertices;
    const auto& is = mb.data().indices;
    for (size_t i = firstVertex; i < vs.size(); ++i)
        vs[i].normal = glm::vec3(0.0f);
    for (size_t t = firstIndex; t + 2 < is.size(); t += 3) {
        const glm::vec3 n = glm::cross(vs[is[t + 1]].position - vs[is[t]].position, vs[is[t + 2]].position - vs[is[t]].position);
        for (int k = 0; k < 3; ++k)
            vs[is[t + size_t(k)]].normal += n;
    }
    for (size_t i = firstVertex; i < vs.size(); ++i)
        vs[i].normal = glm::length(vs[i].normal) > 1e-8f ? glm::normalize(vs[i].normal) : glm::vec3(0, 1, 0);
}

// A rock arch standing in the water: a thick, ragged band of stone bent
// over a hole the sea has worn through, its legs broadening into the sea bed.
// Built in the arch's own frame (x along the coast, y up, z out to sea).
void buildArch(MeshBuilder& mb, const Feature& f, bool far)
{
    struct Ring {
        glm::vec3 c;   // centre
        glm::vec3 n;   // in-plane direction across the band
        float ra, rb;  // across the band, and through it (seaward)
    };
    const float h = f.size, hole = h * 0.55f; // half width of the hole
    const float bed = std::min(f.ground, kWaterLevel - 2.0f) - 3.0f;
    std::vector<Ring> path;
    auto across = [&](float th) { return 4.0f + 5.0f * (1.0f - std::sin(th)); };
    auto through = [&](float th) { return 6.0f + 4.0f * (1.0f - std::sin(th)); };
    const int legRings = far ? 2 : 4, arcRings = far ? 8 : 20;
    // First leg: from the bed up to the waterline.
    for (int i = 0; i < legRings; ++i) {
        const float t = float(i) / float(legRings);
        const float ra = across(0.0f) * (1.35f - 0.35f * t);
        path.push_back({{-(hole + across(0.0f)), glm::mix(bed, kWaterLevel, t), 0.0f}, {1, 0, 0}, ra, through(0.0f) * (1.3f - 0.3f * t)});
    }
    for (int i = 0; i <= arcRings; ++i) {
        const float th = 3.14159265f * float(i) / float(arcRings);
        const float ra = across(th);
        const glm::vec3 c(-std::cos(th) * (hole + ra), kWaterLevel + std::sin(th) * (h * 0.85f + ra), 0.0f);
        path.push_back({c, glm::normalize(glm::vec3(-std::cos(th), std::sin(th), 0.0f)) * -1.0f, ra, through(th)});
    }
    for (int i = 1; i <= legRings; ++i) {
        const float t = float(i) / float(legRings);
        const float ra = across(0.0f) * (1.0f + 0.35f * t);
        path.push_back({{hole + across(0.0f), glm::mix(kWaterLevel, bed, t), 0.0f}, {-1, 0, 0}, ra, through(0.0f) * (1.0f + 0.3f * t)});
    }
    // The leg rings' "across" direction points away from the hole, like the arc's.
    path.front().n = path[1].n = {-1, 0, 0};
    for (int i = 0; i < legRings; ++i)
        path[size_t(i)].n = {-1, 0, 0};
    for (size_t i = path.size() - size_t(legRings); i < path.size(); ++i)
        path[i].n = {1, 0, 0};

    const int segs = far ? 7 : 16;
    const size_t first = mb.vertexCount(), firstIndex = mb.data().indices.size();
    std::vector<uint32_t> prev;
    for (size_t i = 0; i < path.size(); ++i) {
        const Ring& r = path[i];
        std::vector<uint32_t> ring;
        for (int k = 0; k <= segs; ++k) {
            const float a = 6.2831853f * float(k % segs) / float(segs);
            glm::vec3 p = r.c + std::cos(a) * r.ra * r.n + std::sin(a) * r.rb * glm::vec3(0, 0, 1);
            // Weathered: lumps, and bedding planes that cut across the whole arch.
            const float bump = (noise(p.x / 5.0f + p.z / 7.0f, p.y / 5.0f, 88) - 0.5f) * 0.45f +
                               (noise(p.x / 2.0f, p.y / 2.0f + p.z / 3.0f, 89) - 0.5f) * 0.2f;
            const float strata = 0.12f * std::sin(p.y * 1.4f + noise(p.x / 20.0f, 0.0f, 90) * 6.0f);
            p = r.c + (p - r.c) * (1.0f + bump + strata);
            ring.push_back(k == segs ? ring.front() : mb.vertex(rockVertex(p, glm::vec3(0, 1, 0))));
        }
        if (!prev.empty())
            for (int k = 0; k < segs; ++k) {
                mb.addTriangle(prev[size_t(k)], prev[size_t(k + 1)], ring[size_t(k + 1)]);
                mb.addTriangle(prev[size_t(k)], ring[size_t(k + 1)], ring[size_t(k)]);
            }
        prev = ring;
    }
    // Which way the triangles wind depends on the path's handedness: make
    // the first one face away from the band's centre line.
    {
        auto& vs = mb.data().vertices;
        auto& is = mb.data().indices;
        const glm::vec3 a = vs[is[firstIndex]].position, b = vs[is[firstIndex + 1]].position, c = vs[is[firstIndex + 2]].position;
        if (glm::dot(glm::cross(b - a, c - a), a - path[0].c) < 0.0f)
            for (size_t t = firstIndex; t + 2 < is.size(); t += 3)
                std::swap(is[t + 1], is[t + 2]);
    }
    recomputeNormals(mb, first, firstIndex);
    const glm::vec2 along(f.seaward.y, -f.seaward.x); // right-handed with up and seaward
    const glm::mat3 R(glm::vec3(along.x, 0, along.y), glm::vec3(0, 1, 0), glm::vec3(f.seaward.x, 0, f.seaward.y));
    mb.transformFrom(first, R, glm::vec3(f.at.x, 0.0f, f.at.y));
    makeRock(mb, first);
}

// The cave's roof: an arched vault over the carved channel, a cap of ground
// over it at the cliff top, the back wall, and rock round its mouth.
void buildCave(MeshBuilder& mb, const World& world, const Feature& f, bool far)
{
    const Surfaces& sf = surfaces();
    const glm::vec2 in = -f.seaward, side(-in.y, in.x);
    const float len = f.size;
    const int ringsAlong = far ? 4 : 12, segs = far ? 6 : 14;
    const float w = kCaveWidth * 0.5f + 1.5f;
    auto P = [&](float a, float c, float y) { return glm::vec3(f.at.x + in.x * a + side.x * c, y, f.at.y + in.y * a + side.y * c); };
    std::vector<uint32_t> prev;
    const size_t first = mb.vertexCount();
    for (int i = 0; i <= ringsAlong; ++i) {
        const float a = -2.0f + (len + 2.0f) * float(i) / float(ringsAlong);
        const float hgt = kCaveHeight * (1.0f - 0.45f * smooth01(len * 0.5f, len, a)) + 1.5f * noise(a / 6.0f, 1.0f, 91);
        std::vector<uint32_t> ring;
        for (int s = 0; s <= segs; ++s) {
            const float ang = 3.14159265f * float(s) / float(segs);
            const float wobble = 1.0f + 0.12f * (noise(a / 3.0f, float(s), 92) - 0.5f);
            const float c = std::cos(ang) * w * wobble;
            const float y = kWaterLevel - 2.0f + (std::sin(ang) * hgt + 2.0f) * wobble;
            const glm::vec3 n = glm::normalize(-(side.x * std::cos(ang)) * glm::vec3(1, 0, 0) * 0.0f +
                                               glm::vec3(-side.x * std::cos(ang), -std::sin(ang), -side.y * std::cos(ang)));
            ring.push_back(mb.vertex(rockVertex(P(a, c, y), n, 0.6f)));
        }
        if (!prev.empty())
            for (int s = 0; s < segs; ++s) { // seen from inside
                mb.addTriangle(prev[size_t(s)], ring[size_t(s)], prev[size_t(s + 1)]);
                mb.addTriangle(prev[size_t(s + 1)], ring[size_t(s)], ring[size_t(s + 1)]);
            }
        prev = ring;
    }
    // The back wall.
    {
        const glm::vec3 c = P(len, 0.0f, kWaterLevel + 2.0f);
        const uint32_t mid = mb.vertex(rockVertex(c, glm::vec3(f.seaward.x, 0, f.seaward.y), 0.5f));
        for (int s = 0; s < segs; ++s)
            mb.addTriangle(mid, prev[size_t(s + 1)], prev[size_t(s)]);
    }
    // Rock round the mouth above the opening, so the vault meets the face.
    const float mouthTop = f.ground;
    mb.quad(P(-2.0f, w + 2.0f, kWaterLevel + kCaveHeight + 0.5f), P(-2.0f, -w - 2.0f, kWaterLevel + kCaveHeight + 0.5f),
            P(-2.0f, -w - 2.0f, mouthTop), P(-2.0f, w + 2.0f, mouthTop), glm::vec3(1.0f), Material::Plain);
    makeRock(mb, first);
    // The cliff top over the vault (the channel was cut out of the ground).
    const Island& isl = world.island();
    const size_t cap = mb.vertexCount();
    const float wc = w + 7.0f;
    for (int i = 0; i < 4; ++i) {
        const float a0 = len * float(i) / 4.0f - 2.0f, a1 = len * float(i + 1) / 4.0f + 2.0f;
        auto g = [&](float a, float c) {
            const glm::vec3 q = P(a, c, 0.0f);
            const float behind = isl.heightAt(glm::vec2(q.x, q.z) + side * (c > 0 ? 9.0f : -9.0f));
            return P(a, c, std::max(behind, mouthTop - 2.0f) + 0.3f);
        };
        mb.quad(g(a0, -wc), g(a0, wc), g(a1, wc), g(a1, -wc), glm::vec3(1.0f), Material::Plain);
    }
    for (size_t i = cap; i < mb.data().vertices.size(); ++i) {
        Vertex& v = mb.data().vertices[i];
        v.material = float(Material::Terrain);
        v.color = {0.0f, 0.45f, 0.0f};
        v.uv = {float(std::max(sf.rock, 0) + 256 * std::max(sf.sand, 0)), 0.35f};
        v.layer = float(sf.grass);
        if (v.normal.y < 0.0f)
            v.normal = -v.normal;
    }
}


// A quad whose front faces `want` (whichever way round its corners came).
void face(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 want, glm::vec3 color, Material m)
{
    if (glm::dot(glm::cross(b - a, c - a), want) >= 0.0f)
        mb.quad(a, b, c, d, color, m);
    else
        mb.quad(a, d, c, b, color, m);
}

// The beach props are built in a frame of their own: x across the beach,
// y up, z out to sea (right-handed, so nothing is mirrored).
glm::mat3 beachFrame(glm::vec2 sea)
{
    const glm::vec2 side(sea.y, -sea.x);
    return glm::mat3(glm::vec3(side.x, 0, side.y), glm::vec3(0, 1, 0), glm::vec3(sea.x, 0, sea.y));
}

// A lifeguard stand: a hut on four posts, a ramp down the back, the
// rescue can on its hook and a flag flying.
void buildLifeguardStand(MeshBuilder& mb, const World& world, const Feature& f, bool far)
{
    const Surfaces& sf = surfaces();
    const float g = world.island().heightAt(f.at) - 0.3f;
    const glm::vec3 white(0.92f, 0.9f, 0.84f), red(0.78f, 0.12f, 0.1f), wood(0.56f, 0.44f, 0.31f), teal(0.2f, 0.55f, 0.58f);
    const size_t first = mb.vertexCount();
    const float deck = 2.3f;
    if (far) {
        mb.box({-1.2f, deck, -1.2f}, {1.2f, deck + 2.1f, 1.2f}, white, Material::Plain);
        mb.box({-1.3f, deck + 2.1f, -1.3f}, {1.3f, deck + 2.3f, 1.3f}, red, Material::Plain);
    } else {
        for (float x : {-1.05f, 1.05f})
            for (float z : {-1.05f, 1.05f})
                mb.box({x - 0.08f, 0.0f, z - 0.08f}, {x + 0.08f, deck, z + 0.08f}, white, Material::Plain);
        // Cross braces.
        mb.box({-1.05f, 0.9f, -1.1f}, {1.05f, 1.0f, -1.0f}, white, Material::Plain);
        mb.box({-1.05f, 0.9f, 1.0f}, {1.05f, 1.0f, 1.1f}, white, Material::Plain);
        // The deck, with a lip out front to stand on.
        mb.box({-1.3f, deck - 0.12f, -1.3f}, {1.3f, deck, 1.9f}, wood, Material::Plain);
        mb.box({-1.3f, deck, 1.8f}, {1.3f, deck + 0.9f, 1.9f}, white, Material::Plain); // front rail
        // The hut: back and side walls, a half wall at the front, windows in the sides.
        mb.box({-1.2f, deck, -1.2f}, {1.2f, deck + 2.0f, -1.1f}, teal, Material::Plain);
        for (float x : {-1.2f, 1.1f}) {
            mb.box({x, deck, -1.2f}, {x + 0.1f, deck + 0.9f, 1.2f}, teal, Material::Plain);
            mb.box({x, deck + 1.6f, -1.2f}, {x + 0.1f, deck + 2.0f, 1.2f}, teal, Material::Plain);
            mb.box({x, deck + 0.9f, -1.2f}, {x + 0.1f, deck + 1.6f, -0.9f}, teal, Material::Plain);
            mb.box({x, deck + 0.9f, 0.9f}, {x + 0.1f, deck + 1.6f, 1.2f}, teal, Material::Plain);
        }
        mb.box({-1.2f, deck, 1.1f}, {1.2f, deck + 0.9f, 1.2f}, teal, Material::Plain);
        // The roof: a shallow pitch, red, overhanging the front.
        const float r0 = deck + 2.0f;
        face(mb, {-1.45f, r0 + 0.35f, 0.0f}, {1.45f, r0 + 0.35f, 0.0f}, {1.45f, r0, 1.65f}, {-1.45f, r0, 1.65f}, {0, 1, 0.2f}, red,
             Material::Plain);
        face(mb, {-1.45f, r0 + 0.35f, 0.0f}, {1.45f, r0 + 0.35f, 0.0f}, {1.45f, r0, -1.5f}, {-1.45f, r0, -1.5f}, {0, 1, -0.2f}, red,
             Material::Plain);
        face(mb, {-1.45f, r0 + 0.25f, 0.0f}, {1.45f, r0 + 0.25f, 0.0f}, {1.45f, r0 - 0.1f, 1.65f}, {-1.45f, r0 - 0.1f, 1.65f},
             {0, -1, 0}, white, Material::Plain);
        face(mb, {-1.45f, r0 + 0.25f, 0.0f}, {1.45f, r0 + 0.25f, 0.0f}, {1.45f, r0 - 0.1f, -1.5f}, {-1.45f, r0 - 0.1f, -1.5f},
             {0, -1, 0}, white, Material::Plain);
        // A big red cross on the back wall, facing the beach behind.
        mb.box({-0.5f, deck + 0.9f, -1.27f}, {0.5f, deck + 1.15f, -1.2f}, red, Material::Plain);
        mb.box({-0.125f, deck + 0.53f, -1.27f}, {0.125f, deck + 1.52f, -1.2f}, red, Material::Plain);
        // The ramp down the back, with cleats.
        const glm::vec3 r1(-0.45f, deck - 0.05f, -1.3f), r2(0.45f, deck - 0.05f, -1.3f), r3(0.45f, 0.05f, -5.2f), r4(-0.45f, 0.05f, -5.2f);
        face(mb, r1, r2, r3, r4, {0, 1, 0}, wood, Material::Plain);
        face(mb, r1, r2, r3, r4, {0, -1, 0}, wood, Material::Plain);
        for (int k = 1; k < 9; ++k) {
            const float t = float(k) / 9.0f;
            const glm::vec3 c = glm::mix(glm::vec3(0.0f, deck - 0.05f, -1.3f), glm::vec3(0.0f, 0.05f, -5.2f), t);
            mb.box({-0.42f, c.y, c.z - 0.03f}, {0.42f, c.y + 0.04f, c.z + 0.03f}, wood, Material::Plain);
        }
        // The rescue can on its hook by the door, and the flag.
        mb.box({1.3f, deck + 0.55f, 1.45f}, {1.38f, deck + 1.35f, 1.7f}, {0.95f, 0.3f, 0.05f}, Material::Plain);
        mb.cylinder({-1.25f, deck, 1.75f}, 0.035f, 4.2f, white, Material::Metal, 6);
        mb.box({-1.25f, deck + 3.45f, 1.74f}, {-0.35f, deck + 4.05f, 1.76f}, red, Material::Plain);
    }
    paintLayer(mb, first, sf.plaster); // painted boards
    mb.transformFrom(first, beachFrame(f.seaward), glm::vec3(f.at.x, g, f.at.y));
}

// A boardwalk over the dunes on posts, following the sand a little above it,
// with handrails and steps down onto the beach.
void buildWalkover(MeshBuilder& mb, const World& world, const Feature& f, bool far)
{
    const Surfaces& sf = surfaces();
    const Island& isl = world.island();
    const glm::vec2 side(f.seaward.y, -f.seaward.x);
    const glm::vec3 deckCol(0.62f, 0.52f, 0.4f), post(0.45f, 0.36f, 0.27f);
    const float hw = 0.8f, step = 3.0f;
    const int n = std::max(2, int(f.size / step));
    std::vector<float> y(size_t(n) + 1);
    for (int i = 0; i <= n; ++i) {
        const glm::vec2 p = f.at + f.seaward * (f.size * float(i) / float(n));
        float h = -1e9f;
        for (float o : {-2.0f, 0.0f, 2.0f})
            h = std::max({h, isl.heightAt(p + f.seaward * o), isl.heightAt(p + side * (hw + 0.5f) + f.seaward * o),
                          isl.heightAt(p - side * (hw + 0.5f) + f.seaward * o)});
        y[size_t(i)] = h + 0.75f;
    }
    // No steeper than 1 in 8 (a ramp you can push a buggy up).
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 1; i <= n; ++i) {
            const float lim = f.size / float(n) * 0.125f;
            y[size_t(i)] = std::max(y[size_t(i)], y[size_t(i - 1)] - lim);
            y[size_t(n - i)] = std::max(y[size_t(n - i)], y[size_t(n - i + 1)] - lim);
        }
    const size_t first = mb.vertexCount();
    auto Z = [&](int i) { return f.size * float(i) / float(n); };
    for (int i = 0; i < n; ++i) {
        const float z0 = Z(i), z1 = Z(i + 1), y0 = y[size_t(i)], y1 = y[size_t(i + 1)];
        face(mb, {-hw, y0, z0}, {hw, y0, z0}, {hw, y1, z1}, {-hw, y1, z1}, {0, 1, 0}, deckCol, Material::Plain);
        face(mb, {-hw, y0 - 0.15f, z0}, {hw, y0 - 0.15f, z0}, {hw, y1 - 0.15f, z1}, {-hw, y1 - 0.15f, z1}, {0, -1, 0}, deckCol,
             Material::Plain);
        for (float x : {-hw, hw}) {
            face(mb, {x, y0 - 0.15f, z0}, {x, y0, z0}, {x, y1, z1}, {x, y1 - 0.15f, z1}, {x, 0, 0}, deckCol, Material::Plain);
            if (far)
                continue;
            // Handrail and posts.
            face(mb, {x, y0 + 0.95f, z0}, {x, y0 + 1.03f, z0}, {x, y1 + 1.03f, z1}, {x, y1 + 0.95f, z1}, {x, 0, 0}, post,
                 Material::Plain);
            face(mb, {x, y0 + 0.95f, z0}, {x, y0 + 1.03f, z0}, {x, y1 + 1.03f, z1}, {x, y1 + 0.95f, z1}, {-x, 0, 0}, post,
                 Material::Plain);
            const glm::vec2 q = f.at + f.seaward * z0 + side * x;
            const float ground = isl.heightAt(q) - 0.4f;
            mb.box({x - 0.06f, ground, z0 - 0.06f}, {x + 0.06f, y0 + 1.03f, z0 + 0.06f}, post, Material::Plain);
        }
        // Plank seams across the deck.
        if (!far)
            for (int k = 1; k < 10; ++k) {
                const float t = float(k) / 10.0f, z = glm::mix(z0, z1, t), yy = glm::mix(y0, y1, t) + 0.004f;
                face(mb, {-hw, yy, z - 0.012f}, {hw, yy, z - 0.012f}, {hw, yy, z + 0.012f}, {-hw, yy, z + 0.012f}, {0, 1, 0},
                     deckCol * 0.6f, Material::Plain);
            }
    }
    // Steps down at both ends.
    if (!far)
        for (int end = 0; end < 2; ++end) {
            const float z = end == 0 ? 0.0f : f.size, dir = end == 0 ? -1.0f : 1.0f, top = y[size_t(end == 0 ? 0 : n)];
            const float ground = isl.heightAt(f.at + f.seaward * (z + dir * 1.5f));
            const int steps = std::clamp(int((top - ground) / 0.18f), 0, 8);
            for (int k = 0; k < steps; ++k) {
                const float sy = top - 0.18f * float(k + 1), z0 = z + dir * 0.3f * float(k), z1 = z0 + dir * 0.3f;
                mb.box({-hw, sy - 0.05f, std::min(z0, z1)}, {hw, sy, std::max(z0, z1)}, deckCol, Material::Plain);
            }
        }
    paintLayer(mb, first, sf.wood);
    mb.transformFrom(first, beachFrame(f.seaward), glm::vec3(f.at.x, 0.0f, f.at.y));
}

// Slatted sand fence along the dune foot (half buried here and there).
void buildSandFence(MeshBuilder& mb, const World& world, const Feature& f, bool far)
{
    if (far)
        return;
    const Surfaces& sf = surfaces();
    const Island& isl = world.island();
    const glm::vec2 side(f.seaward.y, -f.seaward.x);
    const glm::vec3 slat(0.58f, 0.47f, 0.36f), wire(0.3f, 0.3f, 0.3f);
    const size_t first = mb.vertexCount();
    const float half = f.size * 0.5f;
    for (float x = -half; x < half; x += 0.3f) {
        // Slats lean a little and stand proud by different amounts.
        const glm::vec2 q = f.at + side * x + f.seaward * (std::sin(x * 0.07f) * 1.2f);
        const float g = isl.heightAt(q);
        const float buried = 0.25f + 0.35f * noise(x / 9.0f, 0.5f, 95);
        const float h = 1.2f - buried;
        const float z = std::sin(x * 0.07f) * 1.2f;
        const bool postHere = std::fmod(x + half, 3.0f) < 0.3f;
        const float w = postHere ? 0.06f : 0.02f;
        mb.box({x - w, g - 0.1f, z - (postHere ? 0.06f : 0.012f)}, {x + w, g + h + (postHere ? 0.15f : 0.0f), z + (postHere ? 0.06f : 0.012f)},
               postHere ? slat * 0.8f : slat * (0.85f + 0.3f * hash1(x * 10.0f, 1.0f, 96)), Material::Plain);
    }
    paintLayer(mb, first, sf.wood);
    // Built with heights in world terms already: only turn and place it.
    for (size_t i = first; i < mb.data().vertices.size(); ++i) {
        redline::Vertex& v = mb.data().vertices[i];
        const float yy = v.position.y;
        v.position = beachFrame(f.seaward) * glm::vec3(v.position.x, 0.0f, v.position.z) + glm::vec3(f.at.x, yy, f.at.y);
        v.normal = beachFrame(f.seaward) * v.normal;
    }
    (void)wire;
}

// Beach umbrellas in bright stripes, towels, folding chairs and coolers.
void buildUmbrellas(MeshBuilder& mb, const World& world, const Feature& f, bool far)
{
    const Surfaces& sf = surfaces();
    const Island& isl = world.island();
    const glm::vec2 side(f.seaward.y, -f.seaward.x);
    static const glm::vec3 kCloth[] = {{0.9f, 0.15f, 0.12f}, {0.1f, 0.35f, 0.75f}, {0.98f, 0.78f, 0.1f}, {0.1f, 0.6f, 0.45f},
                                       {0.95f, 0.45f, 0.65f}, {0.95f, 0.5f, 0.1f}, {0.35f, 0.2f, 0.6f}};
    const int count = int(f.size);
    uint32_t seed = uint32_t(hashOf(0x0BEAu, int(f.at.x), int(f.at.y)));
    auto rnd = [&]() {
        seed = seed * 1664525u + 1013904223u;
        return float(seed >> 8) / 16777216.0f;
    };
    for (int i = 0; i < count; ++i) {
        const glm::vec2 p = f.at + side * ((rnd() - 0.5f) * (count > 6 ? 90.0f : 20.0f)) + f.seaward * ((rnd() - 0.5f) * 14.0f);
        const float g = isl.heightAt(p);
        if (g < kWaterLevel + 0.4f)
            continue;
        const glm::vec3 base(p.x, g - 0.25f, p.y);
        const glm::vec3 a = kCloth[size_t(rnd() * 7.0f) % 7], b(0.97f, 0.96f, 0.92f);
        const float tilt = (rnd() - 0.5f) * 0.25f;
        const glm::vec3 up = glm::normalize(glm::vec3(f.seaward.x * tilt, 1.0f, f.seaward.y * tilt));
        const glm::vec3 top = base + up * 2.35f;
        size_t first = mb.vertexCount();
        // Canopy: eight panels, alternating colours, seen from above and below.
        const int segs = 8;
        const glm::vec3 ax = glm::normalize(glm::cross(up, glm::vec3(0, 0, 1))), az = glm::cross(ax, up);
        for (int k = 0; k < segs; ++k) {
            const float t0 = 6.2831853f * float(k) / float(segs), t1 = 6.2831853f * float(k + 1) / float(segs);
            const glm::vec3 e0 = top - up * 0.38f + (ax * std::cos(t0) + az * std::sin(t0)) * 1.15f;
            const glm::vec3 e1 = top - up * 0.38f + (ax * std::cos(t1) + az * std::sin(t1)) * 1.15f;
            const glm::vec3 c = (k % 2 == 0) ? a : b;
            const glm::vec3 n = glm::cross(e0 - top, e1 - top);
            if (glm::dot(n, up) >= 0.0f) {
                mb.triangle(top, e0, e1, c, Material::Plain);
                mb.triangle(top, e1, e0, c * 0.7f, Material::Plain);
            } else {
                mb.triangle(top, e1, e0, c, Material::Plain);
                mb.triangle(top, e0, e1, c * 0.7f, Material::Plain);
            }
        }
        paintLayer(mb, first, sf.cotton);
        if (far)
            continue;
        mb.cylinder(base, 0.022f, 2.35f, {0.85f, 0.85f, 0.85f}, Material::Metal, 6);
        // A towel or two in the shade, a chair, sometimes a cooler.
        first = mb.vertexCount();
        const float ang = rnd() * 6.28f;
        const glm::vec2 d(std::cos(ang), std::sin(ang)), dn(-d.y, d.x);
        for (int t = 0; t < 1 + int(rnd() * 2.0f); ++t) {
            const glm::vec2 c = p + d * (1.2f + 1.0f * float(t)) + dn * 0.4f;
            const float gy = isl.heightAt(c) + 0.015f;
            const glm::vec3 col = kCloth[size_t(rnd() * 7.0f) % 7];
            const glm::vec2 hx = d * 0.45f, hz = dn * 0.9f;
            face(mb, {c.x - hx.x - hz.x, gy, c.y - hx.y - hz.y}, {c.x + hx.x - hz.x, gy, c.y + hx.y - hz.y},
                 {c.x + hx.x + hz.x, gy, c.y + hx.y + hz.y}, {c.x - hx.x + hz.x, gy, c.y - hx.y + hz.y}, {0, 1, 0}, col, Material::Plain);
        }
        paintLayer(mb, first, sf.cotton);
        if (rnd() < 0.6f) { // a low beach chair facing the sea
            first = mb.vertexCount();
            const glm::vec3 col = kCloth[size_t(rnd() * 7.0f) % 7];
            const glm::vec2 c = p - d * 1.1f;
            const float gy = isl.heightAt(c);
            const size_t f0 = mb.vertexCount();
            face(mb, {-0.3f, 0.3f, 0.0f}, {0.3f, 0.3f, 0.0f}, {0.3f, 0.25f, 0.5f}, {-0.3f, 0.25f, 0.5f}, {0, 1, 0}, col, Material::Plain);
            face(mb, {-0.3f, 0.3f, 0.0f}, {0.3f, 0.3f, 0.0f}, {0.3f, 0.85f, -0.3f}, {-0.3f, 0.85f, -0.3f}, {0, 0.5f, 1}, col,
                 Material::Plain);
            for (float x : {-0.3f, 0.3f}) {
                mb.box({x - 0.015f, 0.0f, 0.42f}, {x + 0.015f, 0.27f, 0.46f}, {0.8f, 0.8f, 0.8f}, Material::Metal);
                mb.box({x - 0.015f, 0.0f, -0.32f}, {x + 0.015f, 0.85f, -0.28f}, {0.8f, 0.8f, 0.8f}, Material::Metal);
            }
            mb.transformFrom(f0, beachFrame(f.seaward), glm::vec3(c.x, gy - 0.05f, c.y));
            paintLayer(mb, first, sf.cotton);
        }
        if (rnd() < 0.35f) {
            const glm::vec2 c = p + dn * 1.3f;
            const float gy = isl.heightAt(c);
            mb.box({c.x - 0.3f, gy - 0.05f, c.y - 0.2f}, {c.x + 0.3f, gy + 0.32f, c.y + 0.2f}, rnd() < 0.5f ? glm::vec3(0.15f, 0.35f, 0.8f)
                                                                                                          : glm::vec3(0.85f, 0.1f, 0.1f),
                   Material::Plain);
            mb.box({c.x - 0.31f, gy + 0.32f, c.y - 0.21f}, {c.x + 0.31f, gy + 0.4f, c.y + 0.21f}, {0.95f, 0.95f, 0.95f}, Material::Plain);
        }
    }
}

} // namespace

void Coast::buildForBlock(MeshBuilder& mb, const World& world, int bx, int bz, bool far) const
{
    const auto it = m_byBlock.find(bz * world.blocksPerSide() + bx);
    if (it == m_byBlock.end())
        return;
    for (const auto& [a, b] : it->second) {
        if (a >= 0) {
            buildWallSegment(mb, m_walls[size_t(a)], size_t(b), far);
            continue;
        }
        const Feature& f = m_features[size_t(b)];
        switch (f.kind) {
        case FeatureKind::Lighthouse: buildLighthouse(mb, world, f, far); break;
        case FeatureKind::Pier: buildPier(mb, world, f, far); break;
        case FeatureKind::SeaArch: buildArch(mb, f, far); break;
        case FeatureKind::SeaCave: buildCave(mb, world, f, far); break;
        case FeatureKind::LifeguardStand: buildLifeguardStand(mb, world, f, far); break;
        case FeatureKind::DuneWalkover: buildWalkover(mb, world, f, far); break;
        case FeatureKind::SandFence: buildSandFence(mb, world, f, far); break;
        case FeatureKind::BeachUmbrellas: buildUmbrellas(mb, world, f, far); break;
        case FeatureKind::AirboatDock: buildAirboatDock(mb, world, f, far); break;
        case FeatureKind::LookoutTower: buildLookoutTower(mb, world, f, far); break;
        case FeatureKind::Chickee: buildChickee(mb, world, f, far); break;
        case FeatureKind::MissileSite: buildMissileSite(mb, world, f, far); break;
        }
    }
}

} // namespace sandbox::coast
