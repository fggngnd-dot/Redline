#include "trees/Rocks.h"
#include "trees/Fields.h"

#include "GroundMeshes.h"
#include "Island.h"
#include <cstdio>
#include <cstdlib>
#include "Random.h"
#include "Surfaces.h"
#include "World.h"
#include "coast/CoastFeatures.h"
#include "roads/RoadNetwork.h"
#include "trees/TreeSpots.h"
#include "wild/WildCountry.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <glm/glm.hpp>

namespace sandbox::trees {

using redline::Material;
using redline::MeshData;
using redline::Vertex;

namespace {

constexpr float kTau = 6.2831853f;

float smoothUnit(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Smooth 3D value noise (-0.5..0.5) and a few octaves of it, for weathering.
float hash3(int x, int y, int z, uint32_t seed)
{
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(z) * 2147483647u + seed * 974634541u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float(h ^ (h >> 16)) * (1.0f / 4294967296.0f) - 0.5f;
}

float noise3(glm::vec3 p, uint32_t seed)
{
    const glm::vec3 f = glm::floor(p);
    const glm::vec3 t = p - f;
    const glm::vec3 u = t * t * (3.0f - 2.0f * t);
    const int x = int(f.x), y = int(f.y), z = int(f.z);
    auto lerp = [](float a, float b, float k) { return a + (b - a) * k; };
    const float x00 = lerp(hash3(x, y, z, seed), hash3(x + 1, y, z, seed), u.x);
    const float x10 = lerp(hash3(x, y + 1, z, seed), hash3(x + 1, y + 1, z, seed), u.x);
    const float x01 = lerp(hash3(x, y, z + 1, seed), hash3(x + 1, y, z + 1, seed), u.x);
    const float x11 = lerp(hash3(x, y + 1, z + 1, seed), hash3(x + 1, y + 1, z + 1, seed), u.x);
    return lerp(lerp(x00, x10, u.y), lerp(x01, x11, u.y), u.z);
}

float fbm(glm::vec3 p, uint32_t seed)
{
    return noise3(p, seed) + 0.5f * noise3(p * 2.03f, seed + 1) + 0.25f * noise3(p * 4.1f, seed + 2);
}

// A unit ball of triangles: an icosahedron split `levels` times.
void icosphere(int levels, std::vector<glm::vec3>& pts, std::vector<uint32_t>& tris)
{
    const float t = (1.0f + std::sqrt(5.0f)) * 0.5f;
    pts = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t},
           {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
    for (glm::vec3& p : pts)
        p = glm::normalize(p);
    tris = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
            3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
    for (int l = 0; l < levels; ++l) {
        std::map<std::pair<uint32_t, uint32_t>, uint32_t> mids;
        auto mid = [&](uint32_t a, uint32_t b) {
            const auto k = std::minmax(a, b);
            const auto it = mids.find(k);
            if (it != mids.end())
                return it->second;
            pts.push_back(glm::normalize(pts[a] + pts[b]));
            const auto i = uint32_t(pts.size() - 1);
            mids.emplace(k, i);
            return i;
        };
        std::vector<uint32_t> next;
        next.reserve(tris.size() * 4);
        for (size_t i = 0; i < tris.size(); i += 3) {
            const uint32_t a = tris[i], b = tris[i + 1], c = tris[i + 2];
            const uint32_t ab = mid(a, b), bc = mid(b, c), ca = mid(c, a);
            next.insert(next.end(), {a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca});
        }
        tris.swap(next);
    }
}

int subdivisions(RockKind kind, int lod)
{
    // The last column is the collision shape: coarse, but the same rock.
    static const int table[kRockKinds][kRockLods + 1] = {{3, 2, 1, 1}, {3, 2, 1, 1}, {4, 3, 2, 1}, {2, 1, 0, 0}, {4, 3, 2, 1}};
    return table[int(kind)][std::clamp(lod, 0, kRockLods)];
}

// The three kinds of stone in the Ironbacks and on the plains.
glm::vec3 stoneTint(int variant)
{
    switch (variant % 3) {
    case 0: return {1.0f, 1.0f, 1.0f};      // grey granite (erratics dragged in by the ice)
    case 1: return {1.1f, 0.98f, 0.84f};    // warm sandstone
    default: return {0.78f, 0.79f, 0.82f};  // dark shale
    }
}

uint64_t blockKey(int bx, int bz) { return (uint64_t(uint32_t(bx)) << 32) | uint32_t(bz); }

float blockDistance(glm::vec2 lo, glm::vec2 hi, glm::vec2 p)
{
    return glm::length(p - glm::clamp(p, lo, hi));
}

// The library meshes as plain data (collision uses them from worker threads).
const MeshData& rockData(RockKind kind, int variant, int lod)
{
    static const std::vector<MeshData> all = [] {
        std::vector<MeshData> v;
        v.reserve(size_t(kRockKinds * kRockVariants * (kRockLods + 1)));
        for (int k = 0; k < kRockKinds; ++k)
            for (int var = 0; var < kRockVariants; ++var)
                for (int l = 0; l <= kRockLods; ++l)
                    v.push_back(buildRock(RockKind(k), var, l));
        return v;
    }();
    return all[size_t((int(kind) * kRockVariants + variant) * (kRockLods + 1) + lod)];
}

} // namespace

MeshData buildRock(RockKind kind, int variant, int lod)
{
    // Every draw below is the same for each level of detail, so the three
    // levels are one rock seen finer or coarser.
    Random rng(hashOf(uint64_t(0x0c4a65u), int(kind), variant));
    glm::vec3 radii;
    int planes = 0;
    bool layered = false;
    switch (kind) {
    case RockKind::Boulder:
        radii = {0.5f, rng.range(0.33f, 0.45f), rng.range(0.4f, 0.5f)};
        planes = rng.range(8, 12);
        break;
    case RockKind::Slab:
        radii = {0.5f, rng.range(0.13f, 0.2f), rng.range(0.36f, 0.48f)};
        planes = rng.range(4, 6);
        layered = true;
        break;
    case RockKind::Crag:
        radii = {0.5f, rng.range(0.5f, 0.72f), rng.range(0.42f, 0.5f)}; // blocky, about as tall as wide
        planes = rng.range(11, 15);
        layered = true;
        break;
    case RockKind::Shelf:
        radii = {0.5f, rng.range(0.085f, 0.12f), rng.range(0.4f, 0.5f)}; // a broad bed, a tenth as thick
        planes = rng.range(6, 9);
        layered = true;
        break;
    default:
        radii = {0.5f, rng.range(0.25f, 0.4f), rng.range(0.35f, 0.5f)};
        planes = rng.range(5, 7);
        break;
    }
    struct Cut {
        glm::vec3 n;
        float d;
    };
    std::vector<Cut> cuts;
    for (int i = 0; i < planes; ++i) {
        glm::vec3 n;
        const float a = rng.range(0.0f, kTau);
        // Crags break mostly into upright faces (joints), with a few sloping tops.
        const float up = kind == RockKind::Shelf ? rng.range(-0.15f, 0.15f) // broken off round its edge, flat top and bottom
                       : kind == RockKind::Crag ? (i < 2 ? rng.range(0.5f, 0.9f) : rng.range(-0.25f, 0.3f)) : rng.range(-0.6f, 0.9f);
        n = glm::normalize(glm::vec3(std::cos(a) * std::sqrt(1.0f - up * up), up, std::sin(a) * std::sqrt(1.0f - up * up)));
        const float reach = glm::length(radii * n); // how far the ellipsoid reaches that way
        cuts.push_back({n, reach * rng.range(0.5f, 0.8f)});
    }
    const float layer = rng.range(0.07f, 0.14f) * (kind == RockKind::Crag ? 1.6f : 1.0f);
    const glm::vec3 dip = glm::normalize(glm::vec3(rng.range(-0.25f, 0.25f), 1.0f, rng.range(-0.25f, 0.25f)));
    const uint32_t seed = uint32_t(rng.next());
    const float bumps = kind == RockKind::Scree ? 0.05f : 0.035f;

    std::vector<glm::vec3> pts;
    std::vector<uint32_t> tris;
    icosphere(subdivisions(kind, lod), pts, tris);
    for (glm::vec3& p : pts) {
        const glm::vec3 dir = p;
        glm::vec3 q = dir * radii;
        for (const Cut& c : cuts) { // fracture faces: flat and sharp-edged
            const float t = glm::dot(q, c.n) - c.d;
            if (t > 0.0f)
                q -= c.n * t;
        }
        if (layered) {
            // Bedding planes: each layer weathers back a little differently, the
            // soft partings between them more, so the sides step in ledges.
            const float s = glm::dot(q, dip) / layer;
            const float band = std::floor(s);
            const float parting = smoothUnit(0.78f, 1.0f, s - band);
            const float k = 1.0f - 0.06f * (hash3(int(band), variant, int(kind), 77u) + 0.5f) - 0.07f * parting;
            q.x *= k;
            q.z *= k;
        }
        q += dir * (fbm(q * 5.0f, seed) * bumps + noise3(q * 17.0f, seed + 9) * 0.012f);
        p = q;
    }
    float lo = 1e9f, hi = -1e9f;
    for (const glm::vec3& p : pts) {
        lo = std::min(lo, p.y);
        hi = std::max(hi, p.y);
    }
    const float sink = lo + (hi - lo) * 0.22f; // a fifth of it in the ground
    std::vector<glm::vec3> normals(pts.size(), glm::vec3(0.0f));
    for (size_t i = 0; i < tris.size(); i += 3) {
        const glm::vec3 a = pts[tris[i]], b = pts[tris[i + 1]], c = pts[tris[i + 2]];
        const glm::vec3 n = glm::cross(b - a, c - a); // area-weighted
        normals[tris[i]] += n;
        normals[tris[i + 1]] += n;
        normals[tris[i + 2]] += n;
    }
    MeshData d;
    d.vertices.reserve(pts.size());
    const glm::vec3 tint = stoneTint(variant);
    const float layerId = float(surfaces().rock);
    for (size_t i = 0; i < pts.size(); ++i) {
        const glm::vec3 p = pts[i] - glm::vec3(0.0f, sink, 0.0f);
        // Darker where it meets the ground (soil splash, damp, shade).
        const float foot = 0.55f + 0.45f * smoothUnit(-0.05f, 0.3f * (hi - lo), p.y);
        Vertex v;
        v.position = p;
        v.normal = glm::normalize(normals[i] + glm::vec3(0.0f, 1e-6f, 0.0f));
        v.color = tint * foot;
        v.material = float(Material::Rock);
        v.uv = {0.0f, 0.0f};
        v.layer = layerId;
        d.vertices.push_back(v);
        d.bounds.include(p); // culling goes by these
    }
    // icosphere winds counter-clockwise seen from outside
    d.indices = tris;
    return d;
}

glm::mat3 rockFrame(const RockSpot& s)
{
    const glm::vec3 up = glm::normalize(glm::vec3(s.lean.x, 1.0f, s.lean.y));
    const glm::vec3 x0(std::cos(s.yaw), 0.0f, -std::sin(s.yaw));
    const glm::vec3 x = glm::normalize(x0 - up * glm::dot(x0, up));
    return glm::mat3(x * s.size, up * s.size, glm::cross(x, up) * s.size);
}

void wildRockSpots(const World& w, const BlockPlan& b, std::vector<RockSpot>& out)
{
    out.clear();
    // River blocks (the channel and its natural banks) get only their gravel bars.
    const bool riverBlock = b.kind == BlockKind::River;
    if (b.kind != BlockKind::Rural && !riverBlock)
        return;
    const wild::WildCountry& wild = wild::wildCountry(w);
    const glm::vec2 ground = riverBlock ? glm::vec2(b.x0, b.z0) : wildGroundMin(w, b), top{b.x1, b.z1};
    const glm::vec2 mid = (ground + top) * 0.5f;
    const float mountain = w.island().mountainAmount(mid);
    const float cover = wild::forestCover(w, mid);
    std::vector<TreeSpot> trees;
    wildTreeSpots(w, b, trees);
    Random rng(hashOf(b.seed, 120));
    auto slopeAt = [&](glm::vec2 p) {
        const float e = 1.0f;
        return glm::vec2(groundAt(w, p + glm::vec2(e, 0)) - groundAt(w, p - glm::vec2(e, 0)),
                         groundAt(w, p + glm::vec2(0, e)) - groundAt(w, p - glm::vec2(0, e))) /
               (2.0f * e);
    };
    // Room for a rock of radius r at p?
    auto fits = [&](glm::vec2 p, float r, float& h, bool strict) {
        if (p.x < ground.x + 0.5f || p.y < ground.y + 0.5f || p.x > top.x - 0.5f || p.y > top.y - 0.5f)
            return false;
        h = groundAt(w, p);
        if (h < 0.8f || h > 760.0f || w.island().inlandWater(p) || w.coast().clearing(p))
            return false;
        if (farmland(w).fieldAt(p).valid())
            return false; // picked off the fields (rock piles wait at their edges)
        if (w.roads().onCorridor(p, r + 3.0f) || wild.nearPoi(p, r + 2.0f) || (strict && wild.trailDistance(p) < r + 1.5f))
            return false;
        for (const TreeSpot& t : trees) {
            const float clear = r * 0.75f + t.trunkRadius + 0.3f;
            if (std::abs(t.base.x - p.x) < clear && std::abs(t.base.z - p.y) < clear &&
                glm::length(glm::vec2(t.base.x, t.base.z) - p) < clear)
                return false;
        }
        return true;
    };
    auto mossOn = [&](glm::vec2 p) {
        // Thick on stones in the damp woods, thin up on the bare tops.
        return std::clamp(cover * 1.1f * (1.0f - mountain * 0.4f) + noise3(glm::vec3(p.x, 0.0f, p.y) * 0.05f, 31u) * 0.6f, 0.0f, 1.0f);
    };
    auto add = [&](RockKind kind, glm::vec2 p, float h, float size, glm::vec2 lean, float yaw) {
        RockSpot s;
        s.kind = kind;
        s.variant = uint8_t(rng.next() % uint32_t(kRockVariants));
        s.size = size;
        s.yaw = yaw;
        s.lean = lean;
        s.moss = mossOn(p) * (kind == RockKind::Scree ? 0.3f : 1.0f);
        // On a slope the downhill side would float: settle it by the drop across it.
        const float drop = glm::length(slopeAt(p)) * size * 0.35f;
        s.base = {p.x, h - drop, p.y};
        out.push_back(s);
        return s;
    };
    glm::vec2 p;
    float h = 0.0f;
    auto somewhere = [&]() {
        return glm::vec2(rng.range(ground.x + 0.5f, top.x - 0.5f), rng.range(ground.y + 0.5f, top.y - 0.5f));
    };
    // Boulders: a few anywhere (the odd big erratic out on the plains), many up the mountains.
    const int boulders = riverBlock ? 0 : rng.range(0, 3) + int(mountain * 11.0f) + int(cover * 2.0f);
    for (int i = 0; i < boulders; ++i) {
        p = somewhere();
        const bool erratic = mountain < 0.1f && rng.chance(0.07f);
        const float size = erratic ? rng.range(1.8f, 3.4f) : rng.range(0.45f, 1.1f + mountain * 1.6f);
        if (fits(p, size * 0.5f, h, true) && glm::length(slopeAt(p)) < 1.1f)
            add(RockKind::Boulder, p, h, size, glm::vec2(rng.range(-0.15f, 0.15f), rng.range(-0.15f, 0.15f)), rng.range(0.0f, kTau));
    }
    // Cobbles and gravel washed out: on the river's low banks and bars, out
    // into its shallows, and down the floors of the erosion gullies.
    {
        const Island& isl = w.island();
        const RiverInfo rv = isl.river(mid);
        const bool riverside = !rv.walled && rv.distance < rv.halfWidth + 110.0f;
        float gullies = 0.0f;
        for (int k = 0; k < 9; ++k)
            gullies = std::max(gullies, isl.gullyDepth(glm::mix(ground, top, glm::vec2(0.15f + 0.35f * float(k % 3), 0.15f + 0.35f * float(k / 3)))));
        auto washFits = [&](glm::vec2 q, float r, float& hq) {
            hq = groundAt(w, q);
            if (hq < kWaterLevel - 0.6f || w.roads().onCorridor(q, r + 2.0f) || w.coast().clearing(q) || farmland(w).fieldAt(q).valid() ||
                wild.trailDistance(q) < r + 1.0f || wild.nearPoi(q, r + 1.5f))
                return false;
            for (const TreeSpot& t : trees)
                if (glm::length(glm::vec2(t.base.x, t.base.z) - q) < r + t.trunkRadius + 0.2f)
                    return false;
            return true;
        };
        if (riverside)
            for (int i = 0; i < (riverBlock ? 520 : 200); ++i) {
                p = somewhere();
                const RiverInfo r = isl.river(p);
                const float off = r.distance - r.halfWidth;
                if (r.walled || off < -3.0f || off > 7.0f)
                    continue;
                // Bars of it in patches (the inside of the bends, behind snags), not an even strip.
                if (noise3(glm::vec3(p.x, 0.0f, p.y) * 0.03f, 57u) < 0.05f)
                    continue;
                const float size = rng.chance(0.08f) ? rng.range(0.5f, 1.0f) : rng.range(0.07f, 0.3f);
                if (washFits(p, size, h) && h < kWaterLevel + 1.4f)
                    add(size > 0.45f ? RockKind::Boulder : RockKind::Scree, p, h, size, glm::vec2(rng.range(-0.1f, 0.1f), rng.range(-0.1f, 0.1f)),
                        rng.range(0.0f, kTau));
            }
        if (gullies > 0.8f)
            for (int i = 0; i < 160; ++i) {
                p = somewhere();
                if (isl.gullyDepth(p) < 0.9f)
                    continue;
                const float size = rng.range(0.1f, 0.4f) + (rng.chance(0.1f) ? 0.5f : 0.0f);
                if (washFits(p, size, h))
                    add(RockKind::Scree, p, h, size, slopeAt(p) * -0.6f, rng.range(0.0f, kTau));
            }
    }
    if (riverBlock || mountain < 0.15f)
        return;
    // Slabs lying with the hillside.
    const int slabs = int(mountain * 9.0f);
    for (int i = 0; i < slabs; ++i) {
        p = somewhere();
        const float size = rng.range(1.2f, 3.6f);
        const glm::vec2 g = slopeAt(p);
        const float s = glm::length(g);
        if (s > 0.2f && s < 1.0f && fits(p, size * 0.5f, h, true))
            add(RockKind::Slab, p, h, size, -g * 0.9f, rng.range(0.0f, kTau));
    }
    // Crags where the mountainside is steep: side by side along the steep
    // ground they make the cliff bands, each facing down the slope.
    std::vector<RockSpot> crags;
    if (mountain > 0.25f) {
        for (float z = ground.y + 4.0f; z < top.y - 2.0f; z += 8.0f)
            for (float x = ground.x + 4.0f; x < top.x - 2.0f; x += 8.0f) {
                p = {x + rng.range(-3.0f, 3.0f), z + rng.range(-3.0f, 3.0f)};
                const glm::vec2 g = slopeAt(p);
                const float s = glm::length(g);
                // Harder beds stand out as bands of cliff along the contours,
                // with grassy benches between; the steepest ground is bare rock.
                const float hh = groundAt(w, p);
                const float bed = 0.5f + 0.5f * std::sin(hh / 11.0f + noise3(glm::vec3(p.x, 0.0f, p.y) * 0.012f, 41u) * 9.0f);
                const float want = smoothUnit(0.65f, 1.05f, s) * std::max(smoothUnit(0.3f, 0.65f, bed), smoothUnit(1.2f, 1.6f, s));
                if (s < 0.65f || !rng.chance(want * 0.4f)) // accents: the cliff faces carry the rest
                    continue;
                const float size = rng.range(4.5f, 7.0f) + std::min(s - 0.65f, 1.0f) * rng.range(3.0f, 7.0f);
                if (!fits(p, size * 0.3f, h, false))
                    continue;
                const glm::vec2 down = -g / s;
                const float yaw = std::atan2(down.x, -down.y) + rng.range(-0.3f, 0.3f);
                // Leaning back into the hill, half way to its slope: the
                // outcrop comes out of the mountainside instead of standing on it.
                crags.push_back(add(RockKind::Crag, p, h - size * 0.18f, size, -g * 0.5f, yaw));
            }
    }
    // Rock shelters: here and there along a cliff band a harder bed juts out
    // over the softer rock that has weathered back beneath it, a roof you can
    // shelter under (the Ironbacks' sandstone over shale).
    // Placed on the steepest ground (45 degrees and more), half sunk into the
    // hill: its back is buried, its front sticks out over the slope falling
    // away beneath it, leaving a low cave-like hollow under the lip.
    for (int i = 0; i < 10 && mountain > 0.25f; ++i) {
        p = somewhere();
        const glm::vec2 g = slopeAt(p);
        const float s = glm::length(g);
        if (s < 1.0f || !rng.chance(0.45f))
            continue;
        const float size = rng.range(7.0f, 15.0f);
        const glm::vec2 down = -g / s;
        if (!fits(p, size * 0.3f, h, false))
            continue;
        // The ground under the lip must really fall away (not a ledge at the foot of a dip).
        if (h - groundAt(w, p + down * size * 0.5f) < size * 0.35f)
            continue;
        RockSpot sh;
        sh.kind = RockKind::Shelf;
        sh.variant = uint8_t(rng.next() % uint32_t(kRockVariants));
        sh.size = size;
        sh.yaw = std::atan2(down.x, -down.y) + rng.range(-0.2f, 0.2f);
        sh.lean = -down * 0.06f; // tipped a touch back into the hill, as the beds dip
        sh.moss = mossOn(p) * 0.7f;
        sh.base = {p.x, h - size * 0.04f, p.y};
        out.push_back(sh);
        crags.push_back(sh);
    }
    // Scree: the broken stone that has fallen off the crags, lying below them,
    // and a scatter over the steeper slopes.
    for (const RockSpot& c : crags) {
        const glm::vec2 cp(c.base.x, c.base.z);
        const glm::vec2 g = slopeAt(cp);
        const glm::vec2 down = glm::length(g) > 0.01f ? -glm::normalize(g) : glm::vec2(0.0f, 1.0f);
        const int n = rng.range(5, 11);
        for (int k = 0; k < n; ++k) {
            const glm::vec2 side(-down.y, down.x);
            p = cp + down * rng.range(c.size * 0.6f, c.size * 2.6f) + side * rng.range(-c.size, c.size);
            const float size = rng.range(0.15f, 0.65f);
            if (fits(p, size, h, true))
                add(RockKind::Scree, p, h, size, slopeAt(p) * -0.7f, rng.range(0.0f, kTau));
        }
    }
    const int scatter = int(mountain * 22.0f);
    for (int i = 0; i < scatter; ++i) {
        p = somewhere();
        const float size = rng.range(0.12f, 0.45f);
        const float s = glm::length(slopeAt(p));
        if (s > 0.35f && fits(p, size, h, true))
            add(RockKind::Scree, p, h, size, slopeAt(p) * -0.7f, rng.range(0.0f, kTau));
    }
}

namespace {

// How far the cliff skin stands out from the terrain at world point q (metres).
float cliffRelief(glm::vec3 q)
{
    // Bedding: level beds ~2.5-4 m thick, each harder top jutting out over a
    // softer parting below it.
    const float bedPos = q.y / 3.1f + noise3(q * 0.018f, 51u) * 2.2f;
    const float f = bedPos - std::floor(bedPos);
    const float hard = hash3(int(std::floor(bedPos)), 0, 0, 53u) + 0.5f; // some beds stand out more
    const float ledge = (1.0f - f) * (1.0f - f) * (0.6f + 1.1f * hard);
    // Vertical gullies and buttresses where water and frost cut down the face.
    const float ridge = 1.0f - std::abs(noise3(glm::vec3(q.x * 0.16f, q.y * 0.035f, q.z * 0.16f), 57u) * 2.0f);
    const float rough = fbm(q * 0.7f, 59u) * 0.35f + noise3(q * 2.3f, 61u) * 0.12f;
    return 0.35f + ledge + 1.4f * ridge * ridge + rough;
}

} // namespace

MeshData cliffFaces(const World& w, const BlockPlan& b, float step, glm::vec3& origin)
{
    MeshData d;
    if (b.kind != BlockKind::Rural)
        return d;
    const glm::vec2 lo = glm::floor(wildGroundMin(w, b) / step) * step, hi{b.x1, b.z1};
    const int nx = int(std::ceil((hi.x - lo.x) / step)), nz = int(std::ceil((hi.y - lo.y) / step));
    if (nx <= 0 || nz <= 0)
        return d;
    const wild::WildCountry& wild = wild::wildCountry(w);
    origin = {lo.x, groundAt(w, (lo + hi) * 0.5f), lo.y};
    struct Node {
        glm::vec3 p;
        float weight;
    };
    std::vector<Node> nodes(size_t(nx + 1) * size_t(nz + 1));
    bool any = false;
    const float e = 1.0f;
    for (int j = 0; j <= nz; ++j)
        for (int i = 0; i <= nx; ++i) {
            const glm::vec2 p = lo + glm::vec2(float(i), float(j)) * step;
            const float h = groundAt(w, p);
            const glm::vec2 g((groundAt(w, p + glm::vec2(e, 0)) - groundAt(w, p - glm::vec2(e, 0))) / (2.0f * e),
                              (groundAt(w, p + glm::vec2(0, e)) - groundAt(w, p - glm::vec2(0, e))) / (2.0f * e));
            const float slope = glm::length(g);
            float weight = smoothUnit(0.72f, 1.0f, slope);
            if (weight > 0.0f && (h < 1.0f || w.roads().onCorridor(p, 3.0f) || wild.trailDistance(p) < 2.0f))
                weight = 0.0f; // never over a road, a trail or the shore line
            const glm::vec3 n = glm::normalize(glm::vec3(-g.x, 1.0f, -g.y));
            const glm::vec3 q(p.x, h, p.y);
            // Out from the ground by the relief, tucked under it at the edges.
            const float out = weight > 0.0f ? glm::mix(-0.8f, cliffRelief(q), weight) : -0.8f;
            nodes[size_t(j) * size_t(nx + 1) + size_t(i)] = {q + n * out - origin, weight};
            any |= weight > 0.0f;
        }
    if (!any)
        return d;
    std::vector<int32_t> remap(nodes.size(), -1);
    const float layer = float(surfaces().rock);
    auto vertexOf = [&](int i, int j) {
        const size_t k = size_t(j) * size_t(nx + 1) + size_t(i);
        if (remap[k] >= 0)
            return uint32_t(remap[k]);
        // Normal of the skin itself (its ledges and gullies), from its neighbours.
        auto at = [&](int a, int c) {
            a = std::clamp(a, 0, nx);
            c = std::clamp(c, 0, nz);
            return nodes[size_t(c) * size_t(nx + 1) + size_t(a)].p;
        };
        const glm::vec3 dx = at(i + 1, j) - at(i - 1, j), dz = at(i, j + 1) - at(i, j - 1);
        Vertex v;
        v.position = nodes[k].p;
        v.normal = glm::normalize(glm::cross(dz, dx));
        // Darker in the cut-back partings, paler on the jutting beds and the dry tops.
        const glm::vec3 world = nodes[k].p + origin;
        const float bedPos = world.y / 3.1f + noise3(world * 0.018f, 51u) * 2.2f;
        const float f = bedPos - std::floor(bedPos);
        const float shade = 0.72f + 0.28f * smoothUnit(0.0f, 0.35f, 1.0f - f) + 0.08f * (hash3(int(std::floor(bedPos)), 1, 0, 63u));
        v.color = stoneTint(int(std::floor(bedPos)) & 1 ? 1 : 0) * shade;
        v.material = float(Material::Rock);
        v.uv = {0.0f, 0.0f};
        v.layer = layer;
        remap[k] = int32_t(d.vertices.size());
        d.vertices.push_back(v);
        d.bounds.include(v.position);
        return uint32_t(remap[k]);
    };
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            const size_t a = size_t(j) * size_t(nx + 1) + size_t(i);
            const size_t b2 = a + 1, c = a + size_t(nx + 1), dd = c + 1;
            if (nodes[a].weight <= 0.0f && nodes[b2].weight <= 0.0f && nodes[c].weight <= 0.0f && nodes[dd].weight <= 0.0f)
                continue;
            const uint32_t va = vertexOf(i, j), vb = vertexOf(i + 1, j), vc = vertexOf(i, j + 1), vd = vertexOf(i + 1, j + 1);
            // Counter-clockwise seen from above (+y), like the terrain.
            d.indices.insert(d.indices.end(), {va, vc, vd, va, vd, vb});
        }
    return d;
}

void appendRockCollision(redline::MeshBuilder& mb, const World& world, const BlockPlan& block)
{
    std::vector<RockSpot> spots;
    wildRockSpots(world, block, spots);
    for (const RockSpot& s : spots) {
        if (s.kind == RockKind::Scree && s.size < 0.5f)
            continue; // you step over pebbles
        const MeshData& d = rockData(s.kind, s.variant, kRockLods); // the collision shape
        const glm::mat3 m = rockFrame(s);
        const auto first = uint32_t(mb.vertexCount());
        for (const Vertex& v : d.vertices) {
            Vertex o = v;
            o.position = s.base + m * v.position;
            o.normal = glm::normalize(m * v.normal);
            mb.vertex(o);
        }
        auto& idx = mb.data().indices;
        for (uint32_t i : d.indices)
            idx.push_back(first + i);
    }
    glm::vec3 origin(0.0f);
    const MeshData cliff = cliffFaces(world, block, 4.0f, origin);
    const auto first = uint32_t(mb.vertexCount());
    for (const Vertex& v : cliff.vertices) {
        Vertex o = v;
        o.position += origin;
        mb.vertex(o);
    }
    for (uint32_t i : cliff.indices)
        mb.data().indices.push_back(first + i);
}

void RockField::buildLibrary()
{
    for (int k = 0; k < kRockKinds; ++k)
        for (int v = 0; v < kRockVariants; ++v)
            for (int l = 0; l < kRockLods; ++l)
                m_rocks[size_t((k * kRockVariants + v) * kRockLods + l)] =
                    std::shared_ptr<redline::Mesh>(new redline::Mesh(rockData(RockKind(k), v, l)));
    m_built = true;
}

void RockField::update(const World& world, const glm::vec3& view, int budget)
{
    if (!m_built)
        buildLibrary();
    const glm::vec2 v(view.x, view.z);
    // Crags and cliffs are seen from afar (along the ground, as before); the
    // boulders and scree count the camera's height too, so from a plane the
    // ones below aren't worked out or listed.
    m_lift = std::max(0.0f, view.y - world.groundHeight(v) - 30.0f);
    const float reach = kCragRange + 40.0f;
    const float nearReach = kBoulderRange + 40.0f;
    if (m_flat.size() > 50000)
        m_flat.clear();
    const float pitch = world.pitch();
    const int last = world.blocksPerSide() - 1;
    const int bx0 = std::max(world.blockX(v.x - reach), 0), bx1 = std::min(world.blockX(v.x + reach), last);
    const int bz0 = std::max(world.blockZ(v.y - reach), 0), bz1 = std::min(world.blockZ(v.y + reach), last);
    std::vector<std::pair<float, std::pair<int, int>>> missing;
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            const glm::vec2 lo = world.blockMin(bx, bz) - glm::vec2(world.roadWidth());
            const float d = blockDistance(lo, lo + glm::vec2(pitch), v);
            if (d > reach || m_blocks.count(blockKey(bx, bz)))
                continue;
            // Out past the boulders only the mountains' crags show.
            if (slant(d) > nearReach) {
                const uint64_t k = blockKey(bx, bz);
                auto f = m_flat.find(k); // (remembered: the noise isn't asked again every frame)
                if (f == m_flat.end())
                    f = m_flat.emplace(k, world.island().mountainAmount(lo + glm::vec2(pitch * 0.5f)) < 0.2f).first;
                if (f->second)
                    continue;
            }
            missing.push_back({d, {bx, bz}});
        }
    std::sort(missing.begin(), missing.end());
    int work = 0;
    for (const auto& m : missing) {
        if (work++ >= budget)
            break;
        const BlockPlan plan = world.planBlock(m.second.first, m.second.second);
        Block b;
        b.lo = wildGroundMin(world, plan);
        b.hi = {plan.x1, plan.z1};
        wildRockSpots(world, plan, b.spots);
        for (const RockSpot& s : b.spots)
            b.mountain |= s.kind == RockKind::Crag || s.kind == RockKind::Shelf;
        b.mountain |= world.island().mountainAmount((b.lo + b.hi) * 0.5f) > 0.2f;
        b.bx = m.second.first;
        b.bz = m.second.second;
        m_blocks.emplace(blockKey(m.second.first, m.second.second), std::move(b));
    }
    // Cliff faces, nearest first: fine ones close by, coarse ones further out.
    std::vector<std::pair<float, Block*>> wants;
    for (auto& [k, b] : m_blocks) {
        const float d = blockDistance(b.lo, b.hi, v);
        const int level = d < kCliffFineRange ? 0 : 1;
        if (level == 1 && d > kCragRange)
            continue;
        if (!b.cliffTried[level])
            wants.push_back({d, &b});
        if (d > kCliffFineRange + 120.0f && b.cliff[0]) {
            b.cliff[0].reset(); // let the fine one go
            b.cliffTried[0] = false;
        }
    }
    std::sort(wants.begin(), wants.end(), [](const auto& a, const auto& c) { return a.first < c.first; });
    int cliffWork = 0;
    for (auto& [d, b] : wants) {
        if (cliffWork++ >= std::max(budget / 2, 1) && budget < 1000)
            break;
        const int level = d < kCliffFineRange ? 0 : 1;
        b->cliffTried[level] = true;
        const MeshData md = cliffFaces(world, world.planBlock(b->bx, b->bz), level == 0 ? 2.0f : 4.0f, b->cliffOrigin[level]);
        if (!md.indices.empty())
            b->cliff[level] = std::shared_ptr<redline::Mesh>(new redline::Mesh(md));
    }
    for (auto it = m_blocks.begin(); it != m_blocks.end();) {
        const float d = blockDistance(it->second.lo, it->second.hi, v);
        if (d > reach + 150.0f || (slant(d) > nearReach + 150.0f && !it->second.mountain))
            it = m_blocks.erase(it);
        else
            ++it;
    }
}

void RockField::draw(const glm::vec3& view, std::vector<redline::MeshInstance>& instances) const
{
    m_stats = {};
    m_stats.blocks = m_blocks.size();
    if (!m_built)
        return;
    const glm::vec2 v(view.x, view.z);
    for (const auto& [k, b] : m_blocks) {
        m_stats.rocks += b.spots.size();
        const float bd = blockDistance(b.lo, b.hi, v);
        if (bd > kCragRange || (!b.mountain && slant(bd) > kBoulderRange))
            continue;
        // The cliff faces: the fine skin up close, the coarse one beyond (or
        // while the fine one is still being built).
        {
            const int level = bd < kCliffFineRange && b.cliff[0] ? 0 : 1;
            if (b.cliff[level]) {
                redline::MeshInstance mi{b.cliff[level].get(), glm::mat3(1.0f), b.cliffOrigin[level], glm::vec4(0.25f, 0.0f, 0.0f, 0.0f)};
                instances.push_back(mi);
                ++m_stats.cliffs;
            }
        }
        for (const RockSpot& s : b.spots) {
            const float d = s.kind == RockKind::Crag ? glm::length(glm::vec2(s.base.x, s.base.z) - v)
                                                     : slant(glm::length(glm::vec2(s.base.x, s.base.z) - v));
            float range = kCragRange;
            if (s.kind == RockKind::Scree)
                range = std::min(kScreeRange * (0.6f + s.size), kScreeRange);
            else if (s.kind != RockKind::Crag && s.kind != RockKind::Shelf)
                range = std::min(kBoulderRange, 90.0f + s.size * 110.0f);
            if (d > range)
                continue;
            // Finer up close, coarser far off: by how big it looks.
            const int lod = d < 20.0f + 25.0f * s.size ? 0 : (d < 60.0f + 90.0f * s.size ? 1 : 2);
            const auto& mesh = m_rocks[size_t((int(s.kind) * kRockVariants + s.variant) * kRockLods + lod)];
            if (!mesh)
                continue;
            redline::MeshInstance mi{mesh.get(), rockFrame(s), s.base, glm::vec4(s.moss, 0.0f, 0.0f, 0.0f)};
            const float band = std::min(kFadeBand, range * 0.3f);
            if (d > range - band)
                mi.fade = -std::clamp((d - (range - band)) / band, 0.0f, 0.999f);
            instances.push_back(mi);
            ++m_stats.drawn;
            m_stats.crags += s.kind == RockKind::Crag || s.kind == RockKind::Shelf;
        }
    }
}

} // namespace sandbox::trees
