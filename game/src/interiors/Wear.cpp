#include "interiors/Wear.h"

#include "interiors/Clutter.h"
#include "interiors/Furnish.h"
#include "interiors/InteriorPieces.h"
#include "interiors/Portals.h"
#include "Random.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <memory>
#include <queue>
#include <vector>

using redline::Material;

namespace sandbox::interiors {

namespace {

constexpr int kAtlas = 1024;
constexpr int kCells = 4;
constexpr int kCell = kAtlas / kCells;

enum Cell {
    WaterRing = 0, // a ceiling leak's tide rings
    Damp = 1,      // rising damp: dark wet band, a wavy tide line, salt bloom
    Scuffs = 2,    // shoe and furniture scuffs low on a wall
    HandGrime = 3, // greasy hand marks by a door frame or switch
    Crack = 4,     // a settlement crack, from a corner upward
    Peel = 5,      // paint lifting off old plaster
    Mould = 6,     // black mould speckle
    SootBand = 7,  // black from the top, down to a ragged smoke line
    SootPlume = 8, // the V a fire leaves up the wall behind what burned
    CharFloor = 9, // charred boards, cracked into blocks
    PathWear = 10, // the worn path of feet
    Stain = 11,    // a spill dried into the floor or carpet
    Grease = 12,   // cooking splatter behind the stove
    Nicotine = 13, // a smoker's yellowed ceiling
    SootFrame = 14,// soot all round a clean rectangle (where something stood)
    SootPatch = 15,// soot, soft-edged, to tile
};

float hash2(int x, int y, uint32_t seed)
{
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffffu) / 16777215.0f;
}

float noise(float x, float y, uint32_t seed)
{
    const int xi = int(std::floor(x)), yi = int(std::floor(y));
    const float fx = x - float(xi), fy = y - float(yi);
    const float ux = fx * fx * (3.0f - 2.0f * fx), uy = fy * fy * (3.0f - 2.0f * fy);
    const float a = hash2(xi, yi, seed), b = hash2(xi + 1, yi, seed);
    const float c = hash2(xi, yi + 1, seed), d = hash2(xi + 1, yi + 1, seed);
    return (a + (b - a) * ux) + ((c + (d - c) * ux) - (a + (b - a) * ux)) * uy;
}

float fbm(float x, float y, uint32_t seed)
{
    float s = 0.0f, amp = 0.5f;
    for (int o = 0; o < 4; ++o) {
        s += noise(x, y, seed + uint32_t(o) * 101u) * amp;
        x *= 2.03f;
        y *= 2.03f;
        amp *= 0.5f;
    }
    return s / 0.94f; // 0..1
}

float smooth(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

struct Canvas {
    std::vector<float> r, g, b, cover, rough, height;
    Canvas()
        : r(size_t(kAtlas) * kAtlas, 0.0f), g(r.size(), 0.0f), b(r.size(), 0.0f), cover(r.size(), 0.0f),
          rough(r.size(), 0.85f), height(r.size(), 0.0f)
    {
    }
    void put(int x, int y, float a, glm::vec3 c, float roughness, float dh = 0.0f)
    {
        if (x < 0 || y < 0 || x >= kAtlas || y >= kAtlas || a <= 0.0f)
            return;
        a = std::min(a, 1.0f);
        const size_t i = size_t(y) * kAtlas + size_t(x);
        r[i] += (c.r - r[i]) * a;
        g[i] += (c.g - g[i]) * a;
        b[i] += (c.b - b[i]) * a;
        rough[i] += (roughness - rough[i]) * a;
        cover[i] = cover[i] + (1.0f - cover[i]) * a;
        height[i] += dh * a;
    }
};

// Runs `f(u, v)` (0..1 across the cell, v down) over every pixel of a cell, a border kept clear.
template <class F>
void each(int cell, F f)
{
    const int x0 = (cell % kCells) * kCell, y0 = (cell / kCells) * kCell;
    for (int y = 2; y < kCell - 2; ++y)
        for (int x = 2; x < kCell - 2; ++x)
            f(x0 + x, y0 + y, (float(x) + 0.5f) / kCell, (float(y) + 0.5f) / kCell);
}

// Fades to nothing at the cell's edges (so cards never show a hard border).
float border(float u, float v, float w = 0.08f)
{
    return smooth(0.0f, w, u) * smooth(0.0f, w, 1.0f - u) * smooth(0.0f, w, v) * smooth(0.0f, w, 1.0f - v);
}

void line(Canvas& cv, int cell, std::vector<glm::vec2> pts, float width, glm::vec3 c, float a, float dh)
{
    const int x0 = (cell % kCells) * kCell, y0 = (cell / kCells) * kCell;
    for (glm::vec2& p : pts)
        p = glm::vec2(float(x0), float(y0)) + p * float(kCell);
    for (size_t s = 0; s + 1 < pts.size(); ++s) {
        const glm::vec2 pa = pts[s], pb = pts[s + 1], ab = pb - pa;
        const float len2 = std::max(glm::dot(ab, ab), 1e-4f);
        const glm::vec2 lo = glm::min(pa, pb) - glm::vec2(width + 3.0f), hi = glm::max(pa, pb) + glm::vec2(width + 3.0f);
        for (int y = std::max(y0 + 2, int(lo.y)); y <= std::min(y0 + kCell - 3, int(hi.y)); ++y)
            for (int x = std::max(x0 + 2, int(lo.x)); x <= std::min(x0 + kCell - 3, int(hi.x)); ++x) {
                const glm::vec2 p{float(x), float(y)};
                const float t = std::clamp(glm::dot(p - pa, ab) / len2, 0.0f, 1.0f);
                const float d = glm::length(p - (pa + ab * t));
                const float k = std::clamp((width * 0.5f + 0.8f - d) / 1.6f, 0.0f, 1.0f);
                const size_t i = size_t(y) * kAtlas + size_t(x);
                if (k > 0.0f && a * k > cv.cover[i] * 0.98f)
                    cv.put(x, y, a * k, c, 0.9f, dh);
            }
    }
}

void crack(Canvas& cv, Random& rng, glm::vec2 at, float heading, int depth, float width)
{
    std::vector<glm::vec2> pts{at};
    for (int i = 0; i < 9 + depth * 3; ++i) {
        heading += rng.range(-0.45f, 0.45f);
        at += glm::vec2(std::cos(heading), std::sin(heading)) * rng.range(0.025f, 0.05f);
        pts.push_back(at);
    }
    line(cv, Crack, pts, width, glm::vec3(0.05f, 0.045f, 0.04f), 0.9f, -1.0f);
    if (depth > 0)
        for (size_t i = 3; i + 2 < pts.size(); i += 3)
            if (rng.chance(0.5f))
                crack(cv, rng, pts[i], heading + rng.range(-1.1f, 1.1f), depth - 1, width * 0.6f);
}

void paint(Canvas& cv)
{
    Random rng(0x7EA4);
    const glm::vec3 soot(0.012f, 0.011f, 0.01f);
    // Water rings: pale brown spread, darker tide lines where each leak dried.
    each(WaterRing, [&](int x, int y, float u, float v) {
        const glm::vec2 d(u - 0.5f, v - 0.5f);
        const float n = fbm(u * 5.0f, v * 5.0f, 3u);
        const float r = glm::length(d) * 2.0f + (n - 0.5f) * 0.45f;
        if (r >= 1.0f)
            return;
        const float rings = std::pow(std::abs(std::sin(r * 9.0f + n * 3.0f)), 18.0f) * smooth(0.2f, 0.7f, r);
        const float edge = smooth(1.0f, 0.86f, r);
        cv.put(x, y, 0.22f * edge + 0.45f * rings * edge + 0.35f * smooth(0.95f, 0.88f, r) * smooth(0.8f, 0.9f, r),
               glm::vec3(0.36f, 0.25f, 0.13f), 0.85f);
    });
    // Rising damp: wet and dark at the bottom, a wavy brown tide line, white salt above it.
    each(Damp, [&](int x, int y, float u, float v) {
        const float top = 0.38f + 0.12f * fbm(u * 4.0f, 0.5f, 7u) + 0.04f * std::sin(u * 21.0f);
        const float fade = smooth(0.0f, 0.1f, u) * smooth(1.0f, 0.9f, u);
        if (v > top) {
            const float wet = smooth(top, top + 0.25f, v) * (0.55f + 0.35f * fbm(u * 9.0f, v * 9.0f, 9u));
            cv.put(x, y, wet * 0.7f * fade, glm::vec3(0.11f, 0.095f, 0.075f), 0.6f);
        }
        const float tide = std::exp(-std::pow((v - top) / 0.012f, 2.0f));
        cv.put(x, y, tide * 0.7f * fade, glm::vec3(0.3f, 0.2f, 0.1f), 0.85f);
        const float salt = smooth(0.72f, 0.95f, fbm(u * 40.0f, v * 40.0f, 13u)) * std::exp(-std::pow((v - top + 0.04f) / 0.05f, 2.0f));
        cv.put(x, y, salt * 0.8f * fade, glm::vec3(0.75f, 0.74f, 0.7f), 0.95f, 0.4f);
    });
    // Scuffs: short dark streaks, mostly level.
    for (int i = 0; i < 26; ++i) {
        const glm::vec2 a(rng.range(0.1f, 0.85f), rng.range(0.35f, 0.92f));
        const glm::vec2 b = a + glm::vec2(rng.range(0.03f, 0.14f), rng.range(-0.02f, 0.02f));
        line(cv, Scuffs, {a, (a + b) * 0.5f + glm::vec2(0.0f, rng.range(-0.006f, 0.006f)), b}, rng.range(1.0f, 3.5f),
             glm::vec3(0.06f, 0.055f, 0.05f), rng.range(0.25f, 0.6f), 0.0f);
    }
    // Hand grime: a soft greasy smudge, darkest where hands land most.
    each(HandGrime, [&](int x, int y, float u, float v) {
        const float d = std::pow((u - 0.5f) / 0.32f, 2.0f) + std::pow((v - 0.5f) / 0.45f, 2.0f);
        const float n = fbm(u * 7.0f, v * 7.0f, 21u);
        const float a = smooth(1.0f, 0.2f, d + (n - 0.5f) * 0.8f) * (0.25f + 0.25f * n);
        cv.put(x, y, a, glm::vec3(0.16f, 0.13f, 0.1f), 0.55f);
    });
    // A crack: from the bottom-left corner up and to the right, branching.
    crack(cv, rng, glm::vec2(0.06f, 0.94f), -0.8f, 2, 2.6f);
    // Peeling paint: lifted flakes, the old plaster showing, a dark edge under each.
    each(Peel, [&](int x, int y, float u, float v) {
        const float n = fbm(u * 6.0f, v * 6.0f, 31u) * border(u, v, 0.15f);
        if (n > 0.52f) {
            const float k = smooth(0.52f, 0.56f, n);
            cv.put(x, y, k, glm::vec3(0.5f, 0.45f, 0.36f), 0.95f, -0.6f);
        } else if (n > 0.47f) {
            cv.put(x, y, smooth(0.47f, 0.52f, n) * 0.6f, glm::vec3(0.08f, 0.07f, 0.06f), 0.9f, 0.8f);
        }
    });
    // Mould: clusters of black-green specks.
    each(Mould, [&](int x, int y, float u, float v) {
        const float cluster = smooth(0.45f, 0.75f, fbm(u * 3.0f, v * 3.0f, 41u)) * border(u, v, 0.2f);
        const float speck = smooth(0.55f, 0.8f, fbm(u * 60.0f, v * 60.0f, 43u));
        cv.put(x, y, cluster * (0.35f + 0.65f * speck), glm::vec3(0.025f, 0.03f, 0.02f), 0.9f);
    });
    // Soot band: solid black from the top, thinning to a ragged smoke line near the bottom.
    each(SootBand, [&](int x, int y, float u, float v) {
        const float n = fbm(u * 5.0f, v * 2.0f, 51u);
        const float edge = 0.72f + 0.16f * n;
        const float a = smooth(edge + 0.1f, edge - 0.12f, v);
        const float streak = 0.85f + 0.15f * fbm(u * 30.0f, v * 3.0f, 53u);
        cv.put(x, y, a * streak, soot, 0.95f);
    });
    // The V plume up the wall behind what burned first.
    each(SootPlume, [&](int x, int y, float u, float v) {
        const float n = fbm(u * 6.0f, v * 6.0f, 61u);
        const float half = 0.06f + 0.42f * (1.0f - v) + (n - 0.5f) * 0.12f;
        const float a = smooth(half + 0.06f, half - 0.04f, std::abs(u - 0.5f)) * smooth(1.0f, 0.9f, v);
        cv.put(x, y, a * (0.8f + 0.2f * n), soot, 0.97f);
        // White "clean burn" right in the plume's root, where the paint burned off.
        const float clean = smooth(0.12f, 0.0f, std::abs(u - 0.5f) - (1.0f - v) * 0.1f) * smooth(0.6f, 0.85f, v);
        cv.put(x, y, clean * 0.55f, glm::vec3(0.42f, 0.4f, 0.37f), 0.95f);
    });
    // Charred boards: black blocks (alligatoring) with light cracks between.
    each(CharFloor, [&](int x, int y, float u, float v) {
        const float d = glm::length(glm::vec2(u - 0.5f, v - 0.5f)) * 2.0f + (fbm(u * 4.0f, v * 4.0f, 71u) - 0.5f) * 0.5f;
        if (d >= 1.0f)
            return;
        const float a = smooth(1.0f, 0.75f, d);
        const float gx = u * 14.0f + fbm(u * 8.0f, v * 8.0f, 73u) * 1.5f, gy = v * 9.0f + fbm(v * 8.0f, u * 8.0f, 75u) * 1.5f;
        const float fx = std::abs(gx - std::round(gx)), fy = std::abs(gy - std::round(gy));
        const float seam = smooth(0.08f, 0.02f, std::min(fx, fy));
        cv.put(x, y, a, glm::mix(glm::vec3(0.02f, 0.016f, 0.012f), glm::vec3(0.006f), seam), 0.98f, (1.0f - seam) * 1.2f);
    });
    // The worn path: dull, a little paler, along the cell.
    each(PathWear, [&](int x, int y, float u, float v) {
        const float a = smooth(0.5f, 0.15f, std::abs(u - 0.5f) + (fbm(u * 3.0f, v * 6.0f, 81u) - 0.5f) * 0.2f) * border(u, v, 0.15f);
        cv.put(x, y, a * 0.3f, glm::vec3(0.42f, 0.38f, 0.32f), 1.0f);
    });
    // A dried spill.
    each(Stain, [&](int x, int y, float u, float v) {
        const float r = glm::length(glm::vec2(u - 0.5f, v - 0.5f)) * 2.0f + (fbm(u * 5.0f, v * 5.0f, 91u) - 0.5f) * 0.6f;
        if (r >= 1.0f)
            return;
        cv.put(x, y, smooth(1.0f, 0.7f, r) * 0.45f + std::exp(-std::pow((r - 0.85f) / 0.04f, 2.0f)) * 0.3f,
               glm::vec3(0.12f, 0.08f, 0.05f), 0.7f);
    });
    // Grease: a brown haze, thickest low and centred, with spatter.
    each(Grease, [&](int x, int y, float u, float v) {
        const float haze = smooth(0.55f, 0.0f, std::abs(u - 0.5f)) * smooth(0.0f, 0.7f, v) * border(u, v, 0.15f);
        const float spot = smooth(0.78f, 0.86f, fbm(u * 50.0f, v * 50.0f, 101u)) * haze;
        cv.put(x, y, haze * 0.25f + spot * 0.6f, glm::vec3(0.28f, 0.16f, 0.05f), 0.45f);
    });
    // Nicotine: a broad yellow-brown haze.
    each(Nicotine, [&](int x, int y, float u, float v) {
        const float a = border(u, v, 0.35f) * (0.4f + 0.3f * fbm(u * 3.0f, v * 3.0f, 111u));
        cv.put(x, y, a * 0.5f, glm::vec3(0.55f, 0.42f, 0.16f), 0.85f);
    });
    // Soot round a clean rectangle: what stood there kept the floor clean.
    each(SootFrame, [&](int x, int y, float u, float v) {
        const float inside = smooth(0.2f, 0.26f, std::min(std::min(u, 1.0f - u), std::min(v, 1.0f - v)));
        const float n = fbm(u * 6.0f, v * 6.0f, 121u);
        cv.put(x, y, (1.0f - inside * (0.9f - 0.15f * n)) * border(u, v, 0.06f) * (0.8f + 0.2f * n), soot, 0.97f);
    });
    each(SootPatch, [&](int x, int y, float u, float v) {
        const float n = fbm(u * 5.0f, v * 5.0f, 131u);
        cv.put(x, y, border(u, v, 0.2f) * (0.72f + 0.28f * n), soot, 0.97f);
    });
}

std::shared_ptr<std::vector<uint8_t>> bytes(const Canvas& cv, int which)
{
    auto out = std::make_shared<std::vector<uint8_t>>(size_t(kAtlas) * kAtlas * 4);
    auto srgb = [](float l) { return uint8_t(std::lround(std::pow(std::clamp(l, 0.0f, 1.0f), 1.0f / 2.2f) * 255.0f)); };
    auto unorm = [](float v) { return uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    for (int y = 0; y < kAtlas; ++y)
        for (int x = 0; x < kAtlas; ++x) {
            const size_t i = size_t(y) * kAtlas + size_t(x);
            uint8_t* p = &(*out)[i * 4];
            if (which == 0) {
                p[0] = srgb(cv.r[i]);
                p[1] = srgb(cv.g[i]);
                p[2] = srgb(cv.b[i]);
            } else if (which == 1) {
                auto h = [&](int xx, int yy) {
                    xx = std::clamp(xx, (x / kCell) * kCell, (x / kCell) * kCell + kCell - 1);
                    yy = std::clamp(yy, (y / kCell) * kCell, (y / kCell) * kCell + kCell - 1);
                    return cv.height[size_t(yy) * kAtlas + size_t(xx)];
                };
                glm::vec3 n(-(h(x + 1, y) - h(x - 1, y)) * 0.35f, (h(x, y + 1) - h(x, y - 1)) * 0.35f, 1.0f);
                n = glm::normalize(n);
                p[0] = unorm(n.x * 0.5f + 0.5f);
                p[1] = unorm(n.y * 0.5f + 0.5f);
                p[2] = unorm(n.z * 0.5f + 0.5f);
            } else {
                p[0] = unorm(cv.cover[i]);
                p[1] = unorm(cv.rough[i]);
                p[2] = 0;
            }
            p[3] = 255;
        }
    return out;
}

// ---- Placing cards ----

struct Cards {
    redline::MeshData& out;
    const PlacedPlan& pp;
    int layer;
    Rect room{}; // the room being marked (inside its walls): cards are kept within it

    // A card centred at `c` (world) spanning `x` and `y` (world half-extent vectors), facing `n`.
    // Image top at +y; `flip` mirrors it across.
    void card(const glm::vec3& c, const glm::vec3& x, const glm::vec3& y, const glm::vec3& n, int cell, bool flip = false)
    {
        const float inset = 2.0f / kAtlas;
        float u0 = float(cell % kCells) / kCells + inset, u1 = float(cell % kCells + 1) / kCells - inset;
        const float v0 = float(cell / kCells) / kCells + inset, v1 = float(cell / kCells + 1) / kCells - inset;
        if (flip)
            std::swap(u0, u1);
        const glm::vec3 corners[4] = {c - x - y, c + x - y, c + x + y, c - x + y};
        const glm::vec2 uvs[4] = {{u0, v1}, {u1, v1}, {u1, v0}, {u0, v0}};
        const uint32_t base = uint32_t(out.vertices.size());
        for (int k = 0; k < 4; ++k) {
            redline::Vertex v{};
            v.position = corners[k];
            v.normal = n;
            // Soot and char a good deal darker again (vertex colour multiplies the atlas): carbon black
            // takes almost no light, where the atlas can only go as dark as its compression allows.
            const bool carbon = cell == SootBand || cell == SootPlume || cell == SootPatch || cell == SootFrame || cell == CharFloor;
            v.color = glm::vec3(carbon ? 0.45f : 1.0f);
            v.material = float(Material::Decal);
            v.uv = uvs[k];
            v.layer = float(layer);
            out.vertices.push_back(v);
        }
        if (glm::dot(glm::cross(corners[1] - corners[0], corners[3] - corners[0]), n) > 0.0f)
            out.indices.insert(out.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        else
            out.indices.insert(out.indices.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
    }

    // On side `side` of a room's inside rect: centred `t` along it, `y` above the floor's finished
    // floor, `w` x `h`, turned `turn` radians in the wall's plane.
    void wall(const Rect& in, int floor, int side, float t, float y, float w, float h, int cell, bool flip = false, float turn = 0.0f)
    {
        const FloorPlan& p = pp.plan;
        const Frame& fr = pp.frame;
        const bool alongU = side <= 1;
        const float off = 0.012f;
        const float line = side == 0 ? in.v0 + off : side == 1 ? in.v1 - off : side == 2 ? in.u0 + off : in.u1 - off;
        const glm::vec3 c = alongU ? fr.P(t, line, p.floorY(floor) + y) : fr.P(line, t, p.floorY(floor) + y);
        const glm::vec3 n = side == 0 ? fr.dir(0, 1) : side == 1 ? fr.dir(0, -1) : side == 2 ? fr.dir(1, 0) : fr.dir(-1, 0);
        const glm::vec3 along = alongU ? fr.dir(1, 0) : fr.dir(0, 1), up(0, 1, 0);
        if (turn == 0.0f) {
            // Keep it on this wall: no further than the room's corners, the floor and the ceiling.
            const float a0 = alongU ? in.u0 : in.v0, a1 = alongU ? in.u1 : in.v1;
            const float lo = std::max(t - w * 0.5f, a0 + 0.01f), hi = std::min(t + w * 0.5f, a1 - 0.01f);
            const float b = std::max(y - h * 0.5f, 0.005f), top = std::min(y + h * 0.5f, p.ceilingY(floor) - p.floorY(floor) - 0.005f);
            if (hi - lo < 0.05f || top - b < 0.05f)
                return;
            const glm::vec3 c2 = alongU ? fr.P((lo + hi) * 0.5f, line, p.floorY(floor) + (b + top) * 0.5f)
                                        : fr.P(line, (lo + hi) * 0.5f, p.floorY(floor) + (b + top) * 0.5f);
            card(c2, along * ((hi - lo) * 0.5f), up * ((top - b) * 0.5f), n, cell, flip);
            return;
        }
        const float cs = std::cos(turn), sn = std::sin(turn);
        card(c, (along * cs + up * sn) * (w * 0.5f), (up * cs - along * sn) * (h * 0.5f), n, cell, flip);
    }
    int flats = 0;
    // Flat on the floor (or under the ceiling): centred (u, v), `w` along u, `d` along v.
    void flat(int floor, glm::vec2 at, float w, float d, int cell, bool ceiling, bool flip = false, bool turn = false)
    {
        const FloorPlan& p = pp.plan;
        const Frame& fr = pp.frame;
        // Each card a hair higher than the last, so two that overlap never fight for the same depth.
        const float lift = 0.006f + 0.0016f * float(flats++ % 8);
        const float y = ceiling ? p.ceilingY(floor) - 0.002f - lift : p.floorY(floor) + lift;
        if (turn)
            std::swap(w, d);
        // Clipped to the room (a card past its walls would show in the next room or outside).
        const float u0 = std::max(at.x - w * 0.5f, room.u0 + 0.01f), u1 = std::min(at.x + w * 0.5f, room.u1 - 0.01f);
        const float v0 = std::max(at.y - d * 0.5f, room.v0 + 0.01f), v1 = std::min(at.y + d * 0.5f, room.v1 - 0.01f);
        if (u1 - u0 < 0.05f || v1 - v0 < 0.05f)
            return;
        const glm::vec3 c = fr.P((u0 + u1) * 0.5f, (v0 + v1) * 0.5f, y);
        glm::vec3 x = fr.dir((u1 - u0) * 0.5f, 0.0f), z = fr.dir(0.0f, (v1 - v0) * 0.5f);
        if (turn)
            std::swap(x, z);
        card(c, x, z, glm::vec3(0.0f, ceiling ? -1.0f : 1.0f, 0.0f), cell, flip);
    }
};

// The solid stretches of a wall side between its openings (t ranges, plan metres).
std::vector<std::pair<float, float>> solidSpans(const FloorPlan& p, int room, int side, const Rect& in)
{
    const bool alongU = side <= 1;
    const float a0 = alongU ? in.u0 : in.v0, a1 = alongU ? in.u1 : in.v1;
    std::vector<std::pair<float, float>> spans;
    float from = a0;
    for (const WallOpening& o : wallOpenings(p, room, side)) {
        if (o.t0 - from > 0.25f)
            spans.push_back({from, o.t0});
        from = std::max(from, o.t1);
    }
    if (a1 - from > 0.25f)
        spans.push_back({from, a1});
    return spans;
}

bool outsideSide(const FloorPlan& p, const Rect& r, int side)
{
    const float e = 0.03f;
    switch (side) {
    case 0: return r.v0 < e;
    case 1: return r.v1 > p.shell.D - e;
    case 2: return r.u0 < e;
    default: return r.u1 > p.shell.W - e;
    }
}

// Room-to-room hops from `from` (through doors and stairs), -1 where it can't reach.
std::vector<int> hops(const FloorPlan& p, int from)
{
    const auto g = roomGraph(p);
    std::vector<int> d(p.rooms.size(), -1);
    std::queue<int> q;
    d[size_t(from)] = 0;
    q.push(from);
    while (!q.empty()) {
        const int r = q.front();
        q.pop();
        for (const RoomLink& l : g[size_t(r)])
            if (l.to >= 0 && d[size_t(l.to)] < 0) {
                d[size_t(l.to)] = d[size_t(r)] + 1;
                q.push(l.to);
            }
    }
    return d;
}

} // namespace

redline::TextureLayerDesc wearAtlas()
{
    Canvas cv;
    paint(cv);
    redline::TextureLayerDesc d;
    d.name = "interior_wear_atlas";
    d.pixelsWidth = d.pixelsHeight = kAtlas;
    d.albedoPixels = bytes(cv, 0);
    d.normalPixels = bytes(cv, 1);
    d.armPixels = bytes(cv, 2);
    d.tileMetres = 1.0f;
    return d;
}

int fireOrigin(const FloorPlan& p)
{
    if (!p.condition.burnt)
        return -1;
    std::vector<int> candidates;
    for (size_t i = 0; i < p.rooms.size(); ++i)
        if (habitable(p.rooms[i].kind) && p.rooms[i].floor < p.floors)
            candidates.push_back(int(i));
    if (candidates.empty())
        return -1;
    return candidates[size_t(hashOf(p.seed, 0xF14E) % candidates.size())];
}

void addWear(redline::MeshData& out, const PlacedPlan& pp, int layer)
{
    if (layer < 0 || !pp.valid())
        return;
    const FloorPlan& p = pp.plan;
    Cards cards{out, pp, layer};
    const int origin = fireOrigin(p);
    const std::vector<int> fromFire = origin >= 0 ? hops(p, origin) : std::vector<int>{};
    const std::vector<Piece> lived = origin >= 0 ? furnishLived(p, pp.lotSeed) : std::vector<Piece>{};
    for (size_t ri = 0; ri < p.rooms.size(); ++ri) {
        const Room& room = p.rooms[ri];
        if (room.floor >= p.floors || room.kind == RoomKind::LiftShaft || room.kind == RoomKind::LightCourt)
            continue;
        const Rect in = innerRect(p, room.r);
        cards.room = in;
        const float storey = p.ceilingY(room.floor) - p.floorY(room.floor);
        const Condition c = unitCondition(p, room.unit);
        Random rng(hashOf(pp.lotSeed, 0x3EA2, ri));
        if (origin >= 0) {
            // ---- Burnt: the fire's pattern ----
            const Room& o = p.rooms[size_t(origin)];
            const int h = fromFire[ri] < 0 ? 6 : fromFire[ri];
            float smokeLine; // above this floor, black
            if (room.floor == o.floor)
                smokeLine = 0.8f + 0.42f * float(h);
            else if (room.floor > o.floor)
                smokeLine = 1.0f + 0.22f * float(h) + 0.15f * float(room.floor - o.floor - 1);
            else
                smokeLine = storey - 0.55f + 0.1f * float(o.floor - room.floor); // below the fire: only the ceiling
            smokeLine = std::min(smokeLine, storey - 0.3f);
            for (int side = 0; side < 4; ++side)
                for (const auto& [t0, t1] : solidSpans(p, int(ri), side, in)) {
                    const float len = t1 - t0;
                    const int n = std::max(1, int(std::ceil(len / 1.7f)));
                    const float w = len / float(n);
                    const float bottom = smokeLine - 0.35f * rng.range(0.8f, 1.2f);
                    for (int k = 0; k < n; ++k)
                        cards.wall(in, room.floor, side, t0 + w * (float(k) + 0.5f), (bottom + storey) * 0.5f, w + 0.12f,
                                   storey - bottom, SootBand, rng.chance(0.5f));
                }
            // The ceiling: black (thinner below the fire's floor).
            const float tile = 1.5f;
            for (float u = in.u0 + tile * 0.4f; u < in.u1; u += tile * 0.8f)
                for (float v = in.v0 + tile * 0.4f; v < in.v1; v += tile * 0.8f)
                    if (room.floor >= o.floor || rng.chance(0.6f))
                        cards.flat(room.floor, {u, v}, tile, tile, SootPatch, true, rng.chance(0.5f), rng.chance(0.5f));
            // The floor: soot settled everywhere but where things stood (on the fire's floor and above).
            if (room.floor >= o.floor) {
                std::vector<Rect> stood;
                for (const Piece& pc : lived)
                    if (pc.room == int(ri) && pc.fixture == Fixture::None) {
                        const Rect r = pc.rect();
                        stood.push_back(r);
                        // The clean outline, soot all round it.
                        const glm::vec2 m = r.centre();
                        cards.flat(room.floor, m, r.width() / 0.56f, r.depth() / 0.56f, SootFrame, false, rng.chance(0.5f));
                    }
                for (float u = in.u0 + 0.6f; u < in.u1; u += 1.1f)
                    for (float v = in.v0 + 0.6f; v < in.v1; v += 1.1f) {
                        bool under = false;
                        for (const Rect& r : stood)
                            under = under || r.contains({u, v}, 0.55f);
                        if (!under && rng.chance(0.85f))
                            cards.flat(room.floor, {u, v}, 1.5f, 1.5f, SootPatch, false, rng.chance(0.5f), rng.chance(0.5f));
                    }
            }
            if (room.floor < o.floor) {
                // Below the fire: the firefighters' water came through. Tide rings on the
                // ceiling, damp down the walls from the top.
                const int rings = rng.range(1, 3);
                for (int k = 0; k < rings; ++k) {
                    const float s = rng.range(0.9f, 2.0f);
                    cards.flat(room.floor, {rng.range(in.u0, in.u1), rng.range(in.v0, in.v1)}, s, s, WaterRing, true, rng.chance(0.5f));
                }
                for (int side = 0; side < 4; ++side)
                    for (const auto& [t0, t1] : solidSpans(p, int(ri), side, in))
                        if (rng.chance(0.5f)) {
                            const float w = std::min(t1 - t0, rng.range(0.8f, 1.8f));
                            cards.wall(in, room.floor, side, rng.range(t0 + w * 0.5f, t1 - w * 0.5f + 1e-3f), storey * 0.55f, w, storey * 0.9f,
                                       Damp, rng.chance(0.5f), 3.14159f); // upside down: running down from the ceiling
                        }
            }
            if (int(ri) == origin) {
                // Where it started: the biggest thing in the room burned first.
                const Piece* first = nullptr;
                for (const Piece& pc : lived)
                    if (pc.room == int(ri) && pc.fixture == Fixture::None && (!first || pc.size.x * pc.size.y > first->size.x * first->size.y))
                        first = &pc;
                glm::vec2 at = in.centre();
                int side = 0;
                float along = in.centre().x;
                if (first) {
                    at = first->at;
                    side = first->facing; // 0 faces +v: its back's to the v0 wall, and so on
                    along = side <= 1 ? first->at.x : first->at.y;
                }
                const float width = first ? first->size.x + 0.9f : 1.6f;
                cards.wall(in, room.floor, side, along, storey * 0.5f, width * 1.6f, storey, SootPlume);
                cards.flat(room.floor, at, (first ? first->size.x : 1.2f) * 1.7f, (first ? first->size.y : 1.2f) * 1.9f,
                           CharFloor, false, false, side >= 2);
            }
            continue;
        }
        // ---- Lived in: the marks of everyday life, more of them the dirtier it is ----
        const float g = c.grime;
        if (c.vacant && c.upkeep != Upkeep::Derelict)
            continue; // between tenants: painted out, nothing to see
        const bool wet = room.kind == RoomKind::Bath || room.kind == RoomKind::Washroom;
        for (int side = 0; side < 4; ++side) {
            const auto ops = wallOpenings(p, int(ri), side);
            const auto spans = solidSpans(p, int(ri), side, in);
            // Hand marks and scuffs by every door.
            for (const WallOpening& o : ops) {
                if (o.window)
                    continue;
                if (g > 0.25f && rng.chance(0.3f + g)) {
                    const bool left = rng.chance(0.5f);
                    const float t = left ? o.t0 - 0.18f : o.t1 + 0.18f;
                    for (const auto& [s0, s1] : spans)
                        if (t > s0 + 0.12f && t < s1 - 0.12f)
                            cards.wall(in, room.floor, side, t, 1.15f, 0.36f, 0.55f, HandGrime, left);
                }
                // A crack running up from the corner of the door head (where walls settle).
                if (c.upkeep <= Upkeep::Rundown && rng.chance(0.45f) && o.y1 + 0.6f < storey) {
                    const bool right = rng.chance(0.5f);
                    const float size = rng.range(0.5f, 0.9f);
                    const float t = right ? o.t1 + size * 0.3f : o.t0 - size * 0.3f;
                    cards.wall(in, room.floor, side, t, o.y1 + size * 0.42f, size, size, Crack, !right);
                }
            }
            for (const auto& [s0, s1] : spans) {
                const float len = s1 - s0;
                if (g > 0.15f && rng.chance(0.25f + g * 0.8f)) {
                    const float w = std::min(len, rng.range(0.7f, 1.4f));
                    cards.wall(in, room.floor, side, rng.range(s0 + w * 0.5f, s1 - w * 0.5f + 1e-3f), 0.3f, w, 0.5f, Scuffs, rng.chance(0.5f));
                }
                // Rising damp along the bottom of outside walls, worst on the ground floor.
                if (outsideSide(p, room.r, side) && room.floor == 0 && g > 0.45f && rng.chance(0.25f + g * 0.6f)) {
                    const int n = std::max(1, int(len / 1.6f));
                    const float w = len / float(n);
                    const float hgt = rng.range(0.6f, 0.4f + g);
                    for (int k = 0; k < n; ++k)
                        cards.wall(in, room.floor, side, s0 + w * (float(k) + 0.5f), hgt * 0.5f, w + 0.1f, hgt, Damp, rng.chance(0.5f));
                }
                if (c.upkeep <= Upkeep::Rundown && rng.chance(0.15f + g * 0.3f) && len > 0.8f) {
                    const float w = rng.range(0.5f, 1.1f);
                    cards.wall(in, room.floor, side, rng.range(s0 + 0.4f, s1 - 0.4f), rng.range(1.2f, storey - 0.5f), w, w * 0.8f, Peel,
                               rng.chance(0.5f));
                }
                if ((wet || c.upkeep == Upkeep::Derelict) && g > 0.5f && rng.chance(0.4f) && len > 0.7f)
                    cards.wall(in, room.floor, side, rng.range(s0 + 0.35f, s1 - 0.35f), storey - 0.35f, 0.7f, 0.6f, Mould,
                               rng.chance(0.5f));
            }
        }
        // The ceiling: leaks (the top floor's roof most of all), mould over the bath, a smoker's haze.
        const bool top = room.floor == p.floors - 1;
        const int leaks = int(g * 2.5f * rng.unit() + (top && g > 0.35f ? rng.range(0.0f, 1.5f) : 0.0f));
        for (int k = 0; k < leaks; ++k) {
            const float s = rng.range(0.6f, 1.6f);
            cards.flat(room.floor, {rng.range(in.u0 + s * 0.5f, std::max(in.u0 + s * 0.5f, in.u1 - s * 0.5f)),
                                    rng.range(in.v0 + s * 0.5f, std::max(in.v0 + s * 0.5f, in.v1 - s * 0.5f))},
                       s, s * rng.range(0.8f, 1.2f), WaterRing, true, rng.chance(0.5f));
        }
        if (wet && g > 0.45f)
            cards.flat(room.floor, {in.u0 + 0.45f, in.v0 + 0.45f}, 0.9f, 0.9f, Mould, true, rng.chance(0.5f));
        const Household hh = householdFor(p, room.unit);
        if (hh.smoker && (room.kind == RoomKind::Living || room.kind == RoomKind::Kitchen || room.kind == RoomKind::Bedroom))
            cards.flat(room.floor, in.centre(), in.width() * 0.9f, in.depth() * 0.9f, Nicotine, true);
        // Floors: the worn path down a hall, spills in living rooms and kitchens.
        if ((room.kind == RoomKind::Hall || room.kind == RoomKind::Corridor) && g > 0.2f) {
            const bool alongU = in.width() > in.depth();
            const float len = alongU ? in.width() : in.depth();
            cards.flat(room.floor, in.centre(), alongU ? len : std::min(in.width(), 0.9f), alongU ? std::min(in.depth(), 0.9f) : len,
                       PathWear, false, false, alongU);
        }
        if ((room.kind == RoomKind::Living || room.kind == RoomKind::Kitchen || room.kind == RoomKind::Bedroom ||
             room.kind == RoomKind::Dining || room.kind == RoomKind::Loft) &&
            g > 0.3f) {
            const int n = int(g * 3.0f * rng.unit());
            for (int k = 0; k < n; ++k) {
                const float s = rng.range(0.25f, 0.7f);
                cards.flat(room.floor, {rng.range(in.u0 + 0.4f, std::max(in.u0 + 0.4f, in.u1 - 0.4f)), rng.range(in.v0 + 0.4f, std::max(in.v0 + 0.4f, in.v1 - 0.4f))},
                           s, s, Stain, false, rng.chance(0.5f));
            }
        }
    }
    // Grease up the wall behind each stove (the kitchen run's middle), if they cook and don't scrub.
    if (origin < 0)
        for (const Piece& pc : furnishPlan(p, pp.lotSeed)) {
            if (pc.fixture != Fixture::KitchenRun || pc.room < 0)
                continue;
            const Room& room = p.rooms[size_t(pc.room)];
            const Condition c = unitCondition(p, room.unit);
            const Household hh = householdFor(p, room.unit);
            if (c.vacant || c.grime < 0.3f || !hh.cook)
                continue;
            const Rect in = innerRect(p, room.r);
            cards.room = in;
            const int side = pc.facing; // its back to this wall
            const float along = side <= 1 ? pc.at.x : pc.at.y;
            cards.wall(in, room.floor, side, along, 1.25f, 0.9f, 0.7f, Grease);
        }
}

} // namespace sandbox::interiors
