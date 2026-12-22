#include "Grass.h"
#include "destruction/Craters.h"
#include "trees/Coast.h"
#include "trees/TreeField.h"
#include "GroundMeshes.h"
#include "Random.h"
#include "Surfaces.h"
#include "coast/CoastFeatures.h"
#include "roads/RoadNetwork.h"
#include "wild/WildCountry.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <unordered_map>

namespace sandbox {

using redline::Material;
using redline::MeshBuilder;
using redline::Vertex;

namespace {

constexpr float kPi = 3.14159265f;

// ---- The grass atlas ----------------------------------------------------------------
//
// 1024 x 1024, four 512 x 512 cells, the blades rooted along the bottom edge:
//   0 (top left)     a thick tuft of green grass, some tips gone straw
//   1 (top right)    dry summer grass and seed heads, tan and straw
//   2 (bottom left)  green grass with orange wildflowers
//   3 (bottom right) tall weeds: yellow and white flower heads, thistle stems
constexpr int kAtlas = 1024;
constexpr int kCell = kAtlas / 2;

struct Canvas {
    std::vector<float> cover, r, g, b, nx, ny;
    Canvas() : cover(size_t(kAtlas) * kAtlas, 0.0f), r(cover.size()), g(cover.size()), b(cover.size()), nx(cover.size()), ny(cover.size()) {}

    void put(int x, int y, float a, glm::vec3 c, glm::vec2 n)
    {
        if (x < 0 || y < 0 || x >= kAtlas || y >= kAtlas || a <= 0.0f)
            return;
        const size_t i = size_t(y) * kAtlas + size_t(x);
        r[i] = r[i] * (1.0f - a) + c.r * a;
        g[i] = g[i] * (1.0f - a) + c.g * a;
        b[i] = b[i] * (1.0f - a) + c.b * a;
        nx[i] = nx[i] * (1.0f - a) + n.x * a;
        ny[i] = ny[i] * (1.0f - a) + n.y * a;
        cover[i] = std::max(cover[i], a);
    }
};

struct CellBox {
    glm::ivec2 lo, hi;
};

CellBox cellBox(glm::ivec2 cell) { return {cell * kCell + 2, cell * kCell + kCell - 3}; }

// One blade: rooted at `root`, `height` pixels tall, leaning and curving
// over (bend > 0 curves right), `width` at the base tapering to a point.
// The colour runs from `foot` to `tip`; the blade is folded along its middle.
void blade(Canvas& cv, const CellBox& box, glm::vec2 root, float height, float lean, float bend, float width,
           glm::vec3 foot, glm::vec3 tip)
{
    const int steps = std::max(8, int(height / 0.8f));
    glm::vec2 prev = root;
    for (int s = 0; s <= steps; ++s) {
        const float t = float(s) / float(steps);
        // Up the picture is -y. The blade arcs: lean grows with height.
        const glm::vec2 c = root + glm::vec2(lean * t + bend * t * t, -height * t);
        const glm::vec2 dir = s == 0 ? glm::vec2(0, -1) : glm::normalize(c - prev + glm::vec2(1e-5f, 0.0f));
        prev = c;
        const glm::vec2 side(-dir.y, dir.x);
        const float w = width * std::pow(1.0f - t, 0.75f) * 0.5f + 0.35f;
        const glm::vec3 col = glm::mix(foot, tip, std::pow(t, 1.3f));
        const int x0 = std::max(box.lo.x, int(c.x - w - 1)), x1 = std::min(box.hi.x, int(c.x + w + 1));
        const int y0 = std::max(box.lo.y, int(c.y - w - 1)), y1 = std::min(box.hi.y, int(c.y + w + 1));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const glm::vec2 d = glm::vec2(float(x) + 0.5f, float(y) + 0.5f) - c;
                const float dist = glm::length(d);
                const float a = std::clamp(w - dist + 0.5f, 0.0f, 1.0f);
                if (a <= 0.0f)
                    continue;
                const float across = std::clamp(glm::dot(d, side) / std::max(w, 0.5f), -1.0f, 1.0f);
                glm::vec3 cc = col * (1.0f - 0.12f * std::abs(across));
                if (std::abs(across) < 0.2f && w > 1.2f)
                    cc *= 1.1f; // the pale crease down the middle
                cv.put(x, y, a, cc, side * (across * 0.55f));
            }
    }
}

// A small round thing: a flower, a seed head, a bud. Shaded like a dome.
void dot(Canvas& cv, const CellBox& box, glm::vec2 c, float radius, glm::vec3 color)
{
    const int x0 = std::max(box.lo.x, int(c.x - radius - 1)), x1 = std::min(box.hi.x, int(c.x + radius + 1));
    const int y0 = std::max(box.lo.y, int(c.y - radius - 1)), y1 = std::min(box.hi.y, int(c.y + radius + 1));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const glm::vec2 d = (glm::vec2(float(x) + 0.5f, float(y) + 0.5f) - c) / std::max(radius, 0.5f);
            const float r2 = glm::dot(d, d);
            const float a = std::clamp((1.0f - std::sqrt(r2)) * radius + 0.5f, 0.0f, 1.0f);
            if (a <= 0.0f)
                continue;
            cv.put(x, y, a, color * (1.05f - 0.25f * r2), d * 0.6f);
        }
}

// A flower of `petals` petals around a darker middle.
void flower(Canvas& cv, const CellBox& box, Random& rng, glm::vec2 c, float radius, glm::vec3 petal, glm::vec3 middle,
            int petals)
{
    const float spin = rng.range(0.0f, 2.0f * kPi);
    for (int k = 0; k < petals; ++k) {
        const float a = spin + 2.0f * kPi * float(k) / float(petals);
        const glm::vec2 d(std::cos(a), std::sin(a) * 0.75f); // seen a little from the side
        dot(cv, box, c + d * radius * 0.55f, radius * 0.5f, petal * rng.range(0.85f, 1.1f));
    }
    dot(cv, box, c, radius * 0.32f, middle);
}

// A tuft of blades across the bottom of a cell.
void tuft(Canvas& cv, glm::ivec2 cell, Random& rng, int count, float minH, float maxH, glm::vec3 base, glm::vec3 dry,
          float dryChance)
{
    const CellBox box = cellBox(cell);
    const float x0 = float(box.lo.x), x1 = float(box.hi.x), ground = float(box.hi.y);
    for (int i = 0; i < count; ++i) {
        // More blades near the middle; the tallest in the middle too.
        const float u = (rng.unit() + rng.unit()) * 0.5f;
        const float x = x0 + 14.0f + (x1 - x0 - 28.0f) * u;
        const float mid = 1.0f - std::abs(u - 0.5f) * 1.4f;
        const float h = rng.range(minH, maxH) * (0.55f + 0.45f * mid);
        const float lean = (u - 0.5f) * rng.range(40.0f, 160.0f) + rng.range(-25.0f, 25.0f);
        const float bend = rng.range(-1.0f, 1.0f) * h * 0.18f + (u - 0.5f) * h * 0.25f;
        const float shade = rng.range(0.55f, 1.15f);
        glm::vec3 foot = base * 0.6f * shade;
        glm::vec3 tip = base * shade * glm::vec3(rng.range(0.9f, 1.1f), 1.0f, rng.range(0.8f, 1.1f));
        if (rng.chance(dryChance))
            tip = dry * rng.range(0.8f, 1.15f);
        blade(cv, box, {x, ground + 4.0f}, h, lean, bend, rng.range(5.0f, 9.0f), foot, tip);
    }
}

void drawAtlas(Canvas& cv)
{
    const glm::vec3 green(0.12f, 0.25f, 0.045f), meadow(0.19f, 0.27f, 0.06f);
    const glm::vec3 straw(0.5f, 0.4f, 0.18f), tan(0.36f, 0.27f, 0.11f);
    {
        // 0: lush green tuft.
        Random rng(101);
        tuft(cv, {0, 0}, rng, 240, 170.0f, 470.0f, green, straw, 0.12f);
    }
    {
        // 1: dry grass with seed heads on thin stems.
        Random rng(202);
        const CellBox box = cellBox({1, 0});
        tuft(cv, {1, 0}, rng, 120, 140.0f, 420.0f, tan * 1.2f, straw, 0.6f);
        for (int i = 0; i < 16; ++i) {
            const float x = rng.range(float(box.lo.x) + 60.0f, float(box.hi.x) - 60.0f);
            const float h = rng.range(330.0f, 490.0f);
            const float lean = rng.range(-50.0f, 50.0f);
            blade(cv, box, {x, float(box.hi.y) + 4.0f}, h, lean, rng.range(-20.0f, 20.0f), 3.0f, tan, straw);
            const glm::vec2 top(x + lean + 0.0f, float(box.hi.y) - h);
            for (int k = 0; k < 9; ++k) // an oat-like head: grains hanging off the top
                dot(cv, box, top + glm::vec2(rng.range(-7.0f, 7.0f), float(k) * 6.0f), rng.range(2.5f, 4.0f), straw * rng.range(0.9f, 1.25f));
        }
        for (int i = 0; i < 60; ++i)
            tuft(cv, {1, 0}, rng, 1, 120.0f, 260.0f, meadow, straw, 0.3f);
    }
    {
        // 2: green grass with orange wildflowers on taller stems.
        Random rng(303);
        const CellBox box = cellBox({0, 1});
        tuft(cv, {0, 1}, rng, 140, 120.0f, 380.0f, meadow, straw, 0.15f);
        const glm::vec3 orange(0.85f, 0.26f, 0.03f), deep(0.7f, 0.15f, 0.02f), eye(0.25f, 0.12f, 0.03f);
        for (int i = 0; i < 13; ++i) {
            const float x = rng.range(float(box.lo.x) + 50.0f, float(box.hi.x) - 50.0f);
            const float h = rng.range(220.0f, 460.0f);
            const float lean = rng.range(-60.0f, 60.0f);
            blade(cv, box, {x, float(box.hi.y) + 4.0f}, h, lean, rng.range(-15.0f, 15.0f), 3.5f, green * 0.6f, green);
            const glm::vec2 top(x + lean, float(box.hi.y) - h);
            // A few leaves on the stem.
            for (int k = 0; k < 2; ++k) {
                const float t = rng.range(0.25f, 0.6f);
                const glm::vec2 at(x + lean * t, float(box.hi.y) - h * t);
                blade(cv, box, at, rng.range(40.0f, 70.0f), rng.chance(0.5f) ? 45.0f : -45.0f, 0.0f, 7.0f, green * 0.8f, green);
            }
            flower(cv, box, rng, top, rng.range(17.0f, 26.0f), rng.chance(0.5f) ? orange : deep, eye, rng.range(5, 7));
            if (rng.chance(0.5f))
                flower(cv, box, rng, top + glm::vec2(rng.range(-22.0f, 22.0f), rng.range(12.0f, 30.0f)), rng.range(11.0f, 16.0f), orange, eye, 5);
        }
        // Low flowers caught in the grass.
        for (int i = 0; i < 10; ++i)
            flower(cv, box, rng, {rng.range(float(box.lo.x) + 40.0f, float(box.hi.x) - 40.0f), rng.range(float(box.hi.y) - 200.0f, float(box.hi.y) - 60.0f)},
                   rng.range(9.0f, 14.0f), orange, eye, 5);
    }
    {
        // 3: tall weeds: yellow flower heads, white lace caps, a thistle or two.
        Random rng(404);
        const CellBox box = cellBox({1, 1});
        tuft(cv, {1, 1}, rng, 90, 100.0f, 300.0f, meadow * 0.9f, straw, 0.35f);
        const glm::vec3 stem(0.12f, 0.17f, 0.05f), yellow(0.85f, 0.6f, 0.05f), white(0.8f, 0.8f, 0.72f), purple(0.42f, 0.12f, 0.38f);
        for (int i = 0; i < 11; ++i) {
            const float x = rng.range(float(box.lo.x) + 50.0f, float(box.hi.x) - 50.0f);
            const float h = rng.range(300.0f, 495.0f);
            const float lean = rng.range(-40.0f, 40.0f);
            blade(cv, box, {x, float(box.hi.y) + 4.0f}, h, lean, rng.range(-10.0f, 10.0f), 4.5f, stem * 0.7f, stem);
            const glm::vec2 top(x + lean, float(box.hi.y) - h);
            for (int k = 0; k < 3; ++k) {
                const float t = rng.range(0.2f, 0.7f);
                blade(cv, box, {x + lean * t, float(box.hi.y) - h * t}, rng.range(50.0f, 90.0f), rng.chance(0.5f) ? 55.0f : -55.0f, 0.0f, 9.0f,
                      stem * 0.8f, stem * 1.1f);
            }
            const int kind = i % 3;
            if (kind == 0) { // goldenrod-like: a loose spray of small yellow heads
                for (int k = 0; k < 22; ++k)
                    dot(cv, box, top + glm::vec2(rng.range(-26.0f, 26.0f), rng.range(0.0f, 55.0f)), rng.range(3.0f, 5.5f), yellow * rng.range(0.8f, 1.1f));
            } else if (kind == 1) { // a flat white cap of tiny flowers
                for (int k = 0; k < 40; ++k) {
                    const float a = rng.range(0.0f, 2.0f * kPi), rr = 26.0f * std::sqrt(rng.unit());
                    dot(cv, box, top + glm::vec2(std::cos(a) * rr, std::sin(a) * rr * 0.35f), rng.range(2.5f, 4.0f), white * rng.range(0.85f, 1.1f));
                }
            } else { // thistle
                dot(cv, box, top + glm::vec2(0.0f, 8.0f), 9.0f, stem * 1.3f);
                for (int k = 0; k < 14; ++k)
                    blade(cv, box, top, rng.range(10.0f, 18.0f), rng.range(-14.0f, 14.0f), 0.0f, 2.5f, purple, purple * 1.3f);
            }
        }
    }
}

// The canvas started black: pull what isn't covered toward each cell's own
// average colour, so the filtered edges of the cut-outs don't go dark.
void fillGaps(Canvas& cv)
{
    for (int cy = 0; cy < 2; ++cy)
        for (int cx = 0; cx < 2; ++cx) {
            double sr = 0, sg = 0, sb = 0, w = 0;
            for (int y = cy * kCell; y < (cy + 1) * kCell; ++y)
                for (int x = cx * kCell; x < (cx + 1) * kCell; ++x) {
                    const size_t i = size_t(y) * kAtlas + size_t(x);
                    sr += cv.r[i] * cv.cover[i];
                    sg += cv.g[i] * cv.cover[i];
                    sb += cv.b[i] * cv.cover[i];
                    w += cv.cover[i];
                }
            if (w <= 0.0)
                continue;
            const glm::vec3 avg(float(sr / w), float(sg / w), float(sb / w));
            for (int y = cy * kCell; y < (cy + 1) * kCell; ++y)
                for (int x = cx * kCell; x < (cx + 1) * kCell; ++x) {
                    const size_t i = size_t(y) * kAtlas + size_t(x);
                    const float a = cv.cover[i];
                    if (a >= 1.0f)
                        continue;
                    cv.r[i] += avg.r * (1.0f - a);
                    cv.g[i] += avg.g * (1.0f - a);
                    cv.b[i] += avg.b * (1.0f - a);
                }
        }
}

std::shared_ptr<std::vector<uint8_t>> toBytes(const Canvas& cv, int which)
{
    auto out = std::make_shared<std::vector<uint8_t>>(size_t(kAtlas) * kAtlas * 4);
    auto srgb = [](float l) { return uint8_t(std::lround(std::clamp(std::pow(std::clamp(l, 0.0f, 1.0f), 1.0f / 2.2f), 0.0f, 1.0f) * 255.0f)); };
    auto unorm = [](float v) { return uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    for (size_t i = 0; i < cv.cover.size(); ++i) {
        uint8_t* p = &(*out)[i * 4];
        if (which == 0) {
            p[0] = srgb(cv.r[i]);
            p[1] = srgb(cv.g[i]);
            p[2] = srgb(cv.b[i]);
        } else if (which == 1) {
            const glm::vec3 n = glm::normalize(glm::vec3(cv.nx[i], -cv.ny[i], 1.0f));
            p[0] = unorm(n.x * 0.5f + 0.5f);
            p[1] = unorm(n.y * 0.5f + 0.5f);
            p[2] = unorm(n.z * 0.5f + 0.5f);
        } else { // R = outline (cut out below 0.5), G = roughness
            p[0] = unorm(cv.cover[i] > 0.5f ? 1.0f : cv.cover[i]);
            p[1] = unorm(0.7f);
            p[2] = 0;
        }
        p[3] = 255;
    }
    return out;
}

// ---- Where grass grows ------------------------------------------------------------

// Height of a terrain patch (lo..hi split nx by nz, as terrainPatch triangulates it) at p.
float patchHeight(const World& w, glm::vec2 lo, glm::vec2 hi, int nx, int nz, glm::vec2 p,
                  std::unordered_map<uint64_t, float>& memo)
{
    const glm::vec2 cell = (hi - lo) / glm::vec2(float(nx), float(nz));
    const glm::vec2 f = (p - lo) / cell;
    const int i = std::clamp(int(std::floor(f.x)), 0, nx - 1), j = std::clamp(int(std::floor(f.y)), 0, nz - 1);
    const float fx = std::clamp(f.x - float(i), 0.0f, 1.0f), fz = std::clamp(f.y - float(j), 0.0f, 1.0f);
    auto at = [&](int a, int b) {
        const glm::vec2 q = glm::mix(lo, hi, glm::vec2(float(a) / float(nx), float(b) / float(nz)));
        const uint64_t key = (uint64_t(uint32_t(int32_t(std::lround(q.x * 4.0f)))) << 32) | uint32_t(int32_t(std::lround(q.y * 4.0f)));
        auto it = memo.find(key);
        if (it != memo.end())
            return it->second;
        const float h = groundAt(w, q);
        memo.emplace(key, h);
        return h;
    };
    const float h00 = at(i, j), h11 = at(i + 1, j + 1);
    if (fz > fx) {
        const float h01 = at(i, j + 1);
        return h00 + (h11 - h01) * fx + (h01 - h00) * fz;
    }
    const float h10 = at(i + 1, j);
    return h00 + (h10 - h00) * fx + (h11 - h10) * fz;
}

// Smooth value noise, 0..1, about one bump per unit.
float valueNoise(glm::vec2 p, uint64_t seed)
{
    const glm::vec2 i = glm::floor(p), f = p - i;
    auto h = [&](float x, float z) { return float(hashOf(seed, int64_t(x), int64_t(z)) >> 40) / 16777216.0f; };
    const glm::vec2 u = f * f * (3.0f - 2.0f * f);
    return glm::mix(glm::mix(h(i.x, i.y), h(i.x + 1, i.y), u.x), glm::mix(h(i.x, i.y + 1), h(i.x + 1, i.y + 1), u.x), u.y);
}

float fbm(glm::vec2 p, uint64_t seed)
{
    return valueNoise(p, seed) * 0.65f + valueNoise(p * 2.7f + 13.1f, seed + 1) * 0.35f;
}

float smooth(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float amountAt(const World& w, glm::vec2 p, float& height, std::unordered_map<uint64_t, float>& memo)
{
    height = 0.0f;
    const float pitch = w.pitch(), rw = w.roadWidth();
    const int bx = w.blockX(p.x), bz = w.blockZ(p.y);
    const int n = w.blocksPerSide();
    if (bx < 1 || bz < 1 || bx >= n || bz >= n)
        return 0.0f;
    if (w.blockKind(bx, bz) != BlockKind::Rural)
        return 0.0f;
    const glm::vec2 c = w.origin() + glm::vec2(float(bx), float(bz)) * pitch;
    const glm::vec2 local = p - c;
    glm::vec2 lo, hi;
    if (local.x < rw || local.y < rw) {
        // On a strip between blocks: grass only where no road runs and the
        // block across the strip is country too.
        RoadKind kind;
        if (local.x < rw && local.y < rw) {
            kind = w.intersectionKind(bx, bz);
            lo = c;
            hi = c + glm::vec2(rw);
            if (w.blockKind(bx - 1, bz - 1) != BlockKind::Rural || w.blockKind(bx - 1, bz) != BlockKind::Rural ||
                w.blockKind(bx, bz - 1) != BlockKind::Rural)
                return 0.0f;
        } else if (local.y < rw) {
            kind = w.roadX(bx, bz);
            lo = c + glm::vec2(rw, 0.0f);
            hi = c + glm::vec2(pitch, rw);
            if (w.blockKind(bx, bz - 1) != BlockKind::Rural)
                return 0.0f;
        } else {
            kind = w.roadZ(bx, bz);
            lo = c + glm::vec2(0.0f, rw);
            hi = c + glm::vec2(rw, pitch);
            if (w.blockKind(bx - 1, bz) != BlockKind::Rural)
                return 0.0f;
        }
        if (kind != RoadKind::None)
            return 0.0f;
    } else {
        lo = c + glm::vec2(rw);
        hi = c + glm::vec2(pitch);
    }
    for (const LandmarkPlacement& l : w.landmarks())
        if (p.x > l.min.x - 2.0f && p.y > l.min.y - 2.0f && p.x < l.max.x + 2.0f && p.y < l.max.y + 2.0f)
            return 0.0f;
    if (w.roads().onCorridor(p, 0.5f))
        return 0.0f; // under an expressway or highway
    if (w.coast().clearing(p))
        return 0.0f; // round a lighthouse or a pier
    const Island& isl = w.island();
    const RiverInfo river = isl.river(p);
    if (river.walled && river.distance < river.halfWidth + 30.0f)
        return 0.0f; // the paved riverwalks
    const glm::vec2 size = hi - lo;
    const int nx = std::max(1, int(std::round(size.x / 8.0f))), nz = std::max(1, int(std::round(size.y / 8.0f)));
    height = patchHeight(w, lo, hi, nx, nz, p, memo);
    if (height < 0.9f || height > 560.0f)
        return 0.0f; // the water's edge and the bare tops
    // Not on beaches and river sand (as the terrain shader paints them) or rock.
    float sand = 0.0f;
    if (height < 2.5f) {
        const float shore = isl.shoreDistance(p);
        if (shore < 70.0f)
            sand = smooth(1.6f, 0.2f, height) * smooth(70.0f, 25.0f, shore);
        else if (!river.walled && river.distance < river.halfWidth + 14.0f)
            sand = smooth(1.2f, 0.0f, height) * 0.85f;
    }
    if (height < 14.0f && isl.shoreDistance(p) < 200.0f) {
        // The sea's dunes grow beachgrass (the undergrowth's), not meadow.
        const trees::CoastZone z = trees::coastAt(w, p, height, false).zone;
        if (z == trees::CoastZone::Beach || z == trees::CoastZone::Foredune || z == trees::CoastZone::Marsh)
            sand = 1.0f;
        else if (z == trees::CoastZone::BackDune)
            sand = std::max(sand, 0.3f);
    }
    const float steep = glm::length(isl.slopeAt(p));
    const float rock = smooth(0.5f, 0.95f, steep) + isl.mountainAmount(p) * smooth(280.0f, 470.0f, height) * 0.7f;
    float amount = (1.0f - smooth(0.15f, 0.45f, sand)) * (1.0f - smooth(0.25f, 0.6f, rock));
    if (amount <= 0.02f)
        return 0.0f;
    if (isl.inlandWater(p))
        return 0.0f;
    const wild::WildCountry& wc = wild::wildCountry(w);
    const float trail = wc.trailDistance(p);
    if (trail < 1.4f)
        return 0.0f;
    amount *= smooth(1.4f, 3.0f, trail);
    if (wc.nearPoi(p, 1.5f))
        return 0.0f;
    // Deep in the woods it's shadier: thinner grass.
    amount *= 1.0f - 0.55f * wild::forestCover(w, p);
    return amount;
}

} // namespace

redline::TextureLayerDesc grassAtlas()
{
    Canvas cv;
    drawAtlas(cv);
    fillGaps(cv);
    redline::TextureLayerDesc d;
    d.name = "grass_atlas";
    d.pixelsWidth = d.pixelsHeight = kAtlas;
    d.albedoPixels = toBytes(cv, 0);
    d.normalPixels = toBytes(cv, 1);
    d.armPixels = toBytes(cv, 2);
    d.tileMetres = 1.0f;
    d.normalStrength = 0.7f;
    d.flatColor = {0.2f, 0.3f, 0.1f};
    d.flatRoughness = 0.7f;
    return d;
}

float grassAmount(const World& world, glm::vec2 p, float& groundHeight)
{
    std::unordered_map<uint64_t, float> memo;
    return amountAt(world, p, groundHeight, memo);
}

void grassTuft(MeshBuilder& mb, glm::vec3 base, uint64_t seed, int pic, float height, int cards)
{
    const int layer = surfaces().grassCards;
    if (layer < 0)
        return;
    Random rng(seed);
    const float mat = float(Material::Leaves), lay = float(layer);
    const float width = height * rng.range(1.6f, 2.2f);
    const glm::vec2 cuv0(float(pic % 2) * 0.5f + 0.002f, float(pic / 2) * 0.5f + 0.002f);
    const glm::vec2 cuv1 = cuv0 + glm::vec2(0.496f);
    // A touch of colour variety; darker at the roots (less sky down there).
    const glm::vec3 tint = glm::vec3(rng.range(0.85f, 1.1f), rng.range(0.9f, 1.08f), rng.range(0.8f, 1.05f));
    const float spin = rng.range(0.0f, kPi);
    for (int k = 0; k < cards; ++k) {
        const float a = spin + kPi * float(k) / float(cards);
        const glm::vec3 right = glm::vec3(std::cos(a), 0.0f, std::sin(a)) * (width * 0.5f);
        const glm::vec3 face(-std::sin(a), 0.0f, std::cos(a));
        const glm::vec3 lean = glm::vec3(rng.range(-0.12f, 0.12f), 0.0f, rng.range(-0.12f, 0.12f)) * height;
        // Normals lean up, so the meadow lights like the ground under it.
        const glm::vec3 nb = glm::normalize(glm::vec3(0, 1, 0) + face * 0.25f);
        const glm::vec3 nt = glm::normalize(glm::vec3(0, 1, 0) + face * 0.5f);
        const glm::vec3 foot = tint * 0.75f, top = tint * 1.15f;
        uint32_t idx[4];
        idx[0] = mb.vertex(Vertex{base - right, nb, foot, mat, {cuv0.x, cuv1.y}, lay});
        idx[1] = mb.vertex(Vertex{base + right, nb, foot, mat, {cuv1.x, cuv1.y}, lay});
        idx[2] = mb.vertex(Vertex{base + right + lean + glm::vec3(0, height, 0), nt, top, mat, {cuv1.x, cuv0.y}, lay});
        idx[3] = mb.vertex(Vertex{base - right + lean + glm::vec3(0, height, 0), nt, top, mat, {cuv0.x, cuv0.y}, lay});
        mb.addTriangle(idx[0], idx[1], idx[2]);
        mb.addTriangle(idx[0], idx[2], idx[3]);
        mb.addTriangle(idx[0], idx[2], idx[1]);
        mb.addTriangle(idx[0], idx[3], idx[2]);
    }
}

// Scatter rules (Unreal 5.9 study U5, after vvslov's environment references):
// weeds come up where real ones do in a city, in the joint between kerb and
// gutter and in the cracks just inside the kerb, thickest where nobody tends
// the streets (industrial yards, old neighbourhoods; downtown hardly at all)
// and on the shaded north-facing side of each block, clumped by a slow noise
// along the kerb. Small: 6-30 cm tufts, mostly green, some weeds, some dry.
void kerbWeeds(MeshBuilder& mb, const World& w, glm::vec2 lo, float cell, int cx, int cz)
{
    const float pitch = w.pitch(), rw = w.roadWidth(), block = w.settings().blockSize;
    const float kerb = w.settings().kerbHeight;
    const glm::vec2 mid = lo + cell * 0.5f;
    const int bx = w.blockX(mid.x), bz = w.blockZ(mid.y);
    const int n = w.blocksPerSide();
    if (bx < 1 || bz < 1 || bx >= n - 1 || bz >= n - 1 || w.blockKind(bx, bz) != BlockKind::Urban)
        return;
    float neglect = 0.2f;
    if (const District* d = w.districtAt(mid))
        switch (d->kind) {
        case DistrictKind::Downtown: neglect = 0.03f; break;
        case DistrictKind::Midrise: neglect = 0.1f; break;
        case DistrictKind::Neighbour: neglect = 0.22f; break;
        case DistrictKind::Bungalow: neglect = 0.18f; break;
        case DistrictKind::Industrial: neglect = 0.42f; break;
        }
    const glm::vec2 b0 = w.origin() + glm::vec2(float(bx), float(bz)) * pitch + rw; // the block's corner inside its roads
    const glm::vec2 b1 = b0 + block;
    struct Edge { glm::vec2 a, dir, out; bool street; float shade; };
    // out: toward the road. The block's low-Z edge faces north (-Z): its sidewalk sits in the block's shadow.
    const Edge edges[4] = {
        {{b0.x, b0.y}, {1, 0}, {0, -1}, w.roadX(bx, bz) == RoadKind::Street, 1.6f},
        {{b0.x, b1.y}, {1, 0}, {0, 1}, w.roadX(bx, bz + 1) == RoadKind::Street, 0.7f},
        {{b0.x, b0.y}, {0, 1}, {-1, 0}, w.roadZ(bx, bz) == RoadKind::Street, 1.0f},
        {{b1.x, b0.y}, {0, 1}, {1, 0}, w.roadZ(bx + 1, bz) == RoadKind::Street, 1.0f},
    };
    for (int e = 0; e < 4; ++e) {
        const Edge& E = edges[e];
        if (!E.street)
            continue;
        // The stretch of this edge inside the cell.
        const glm::vec2 hi = lo + cell;
        const float along0 = E.dir.x > 0.5f ? std::max(lo.x, b0.x) - b0.x : std::max(lo.y, b0.y) - b0.y;
        const float along1 = E.dir.x > 0.5f ? std::min(hi.x, b1.x) - b0.x : std::min(hi.y, b1.y) - b0.y;
        const glm::vec2 line = E.a;
        const float across = E.dir.x > 0.5f ? line.y : line.x;
        if (along1 <= along0 || across < (E.dir.x > 0.5f ? lo.y : lo.x) - 0.5f || across >= (E.dir.x > 0.5f ? hi.y : hi.x) + 0.5f)
            continue;
        const int steps = int((along1 - along0) / 0.35f);
        for (int k = 0; k < steps; ++k) {
            Random rng(hashOf(0x7eedULL, cx, cz, e, k));
            const float t = along0 + (float(k) + rng.unit()) * 0.35f;
            const glm::vec2 onLine = E.a + E.dir * t;
            const float clump = smooth(0.45f, 0.75f, fbm(onLine / 6.0f, 7101));
            if (!rng.chance(neglect * E.shade * (0.45f + 1.6f * clump)))
                continue;
            // Gutter side (road level) or the crack just inside the kerb (sidewalk level).
            const bool gutter = rng.chance(0.55f);
            const glm::vec2 p = onLine + E.out * (gutter ? rng.range(0.02f, 0.09f) : -rng.range(0.05f, 0.25f));
            const float ground = w.groundHeight(p) + (gutter ? 0.0f : kerb);
            const float roll = rng.unit();
            const int pic = roll < 0.25f ? 3 : roll < 0.4f ? 1 : 0;
            const float height = rng.range(0.06f, 0.18f) * (pic == 3 ? 1.7f : 1.0f) * (0.7f + 0.6f * clump);
            grassTuft(mb, {p.x, ground - 0.01f, p.y}, rng.next(), pic, height, 2);
        }
    }
}

redline::MeshData grassCell(const World& w, int cx, int cz, bool sparse)
{
    // Cells are seeded by their number in the 15 km world (Random.h legacyBlock).
    constexpr int kLegacyCellShift = int(kLegacyBlockShift * 78.0f / GrassField::kCell);
    MeshBuilder mb;
    if (surfaces().grassCards < 0)
        return std::move(mb.data());
    const float cell = GrassField::kCell;
    const glm::vec2 lo = w.origin() + glm::vec2(float(cx), float(cz)) * cell;
    std::unordered_map<uint64_t, float> memo;
    // Blast craters: bare dirt in and round the hole until the grass comes back.
    std::vector<GroundCrater> craters;
    if (w.anyCraters())
        if (const auto all = w.craters())
            for (const GroundCrater& c : *all)
                if (c.soil && glm::length(c.centre - (lo + glm::vec2(cell * 0.5f))) < cell + destruction::craterReach(c))
                    craters.push_back(c);
    // Patches of the meadow: flowers in drifts, dry grass on the sunny rises.
    const float spacing = sparse ? 0.9f : 0.42f;
    const int per = int(cell / spacing);
    for (int j = 0; j < per; ++j)
        for (int i = 0; i < per; ++i) {
            Random rng(hashOf(0x6a55ULL, cx - kLegacyCellShift, cz - kLegacyCellShift, i, j));
            const glm::vec2 p = lo + (glm::vec2(float(i), float(j)) + glm::vec2(rng.unit(), rng.unit())) * spacing;
            float h = 0.0f;
            float amount = amountAt(w, p, h, memo);
            for (const GroundCrater& c : craters) {
                const float d = glm::length(p - c.centre);
                if (d > destruction::craterReach(c))
                    continue;
                if (c.stage != GroundCrater::Stage::Patched && d < c.radius * 1.35f)
                    amount = 0.0f;
                h -= destruction::craterDrop(c, p);
            }
            if (amount <= 0.0f || !rng.chance(std::min(1.0f, amount * 1.15f)))
                continue;
            // Which picture: drifts of flowers and dry patches, by position.
            const float flowers = fbm(p / 22.0f, 7001), weeds = fbm(p / 17.0f, 7002), dryness = fbm(p / 40.0f, 7003);
            int pic = 0;
            const float roll = rng.unit();
            if (roll < 0.3f * smooth(0.55f, 0.75f, flowers))
                pic = 2; // drifts of orange flowers
            else if (roll > 1.0f - 0.16f * smooth(0.6f, 0.8f, weeds))
                pic = 3; // clumps of tall weeds
            if (pic == 0 && rng.chance(0.1f + 0.45f * smooth(0.45f, 0.8f, dryness)))
                pic = 1; // dry, sun-bleached patches
            const float tall = (pic == 3 ? 1.25f : pic == 2 ? 0.95f : 0.8f) * rng.range(0.7f, 1.25f) * (0.55f + 0.45f * amount);
            const float height = tall * (sparse ? 0.75f : 0.62f);
            grassTuft(mb, {p.x, h - 0.04f, p.y}, rng.next(), pic, height, sparse ? 2 : 3);
        }
    if (!sparse) // city weeds are small: only near the camera
        kerbWeeds(mb, w, lo, cell, cx, cz);
    return std::move(mb.data());
}

void GrassField::update(const World& world, const glm::vec3& view, int budget)
{
    const glm::vec2 o = world.origin();
    const int vx = int(std::floor((view.x - o.x) / kCell)), vz = int(std::floor((view.z - o.y) / kCell));
    const int reach = int(std::ceil(kRange / kCell)) + 1;
    // A crater changed the ground: grow it all again.
    if (world.craterVersion() != m_craterVersion) {
        m_craterVersion = world.craterVersion();
        m_cells.clear();
    }
    // Forget cells well behind, and ones whose density no longer fits.
    for (auto it = m_cells.begin(); it != m_cells.end();) {
        const glm::vec2 c = o + (glm::vec2(float(it->first.first), float(it->first.second)) + 0.5f) * kCell;
        const float d = glm::length(c - glm::vec2(view.x, view.z));
        const bool wantSparse = d > kDenseRange + kCell * 0.5f;
        if (d > kRange + kCell * 2.5f || (it->second.sparse && !wantSparse && d < kDenseRange - kCell))
            it = m_cells.erase(it);
        else
            ++it;
    }
    // Build the missing ones, nearest first.
    std::vector<std::pair<float, std::pair<int, int>>> missing;
    for (int z = vz - reach; z <= vz + reach; ++z)
        for (int x = vx - reach; x <= vx + reach; ++x) {
            const glm::vec2 c = o + (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
            const float d = glm::length(c - glm::vec2(view.x, view.z));
            if (d > kRange + kCell * 0.75f || m_cells.count({x, z}))
                continue;
            missing.push_back({d, {x, z}});
        }
    std::sort(missing.begin(), missing.end());
    for (size_t k = 0; k < missing.size() && int(k) < budget; ++k) {
        const auto key = missing[k].second;
        const bool sparse = missing[k].first > kDenseRange + kCell * 0.5f;
        Cell cell;
        cell.sparse = sparse;
        redline::MeshData data = grassCell(world, key.first, key.second, sparse);
        if (!data.indices.empty())
            cell.mesh = std::make_unique<redline::Mesh>(data);
        m_cells.emplace(key, std::move(cell));
    }
}

void GrassField::draw(std::vector<redline::MeshInstance>& instances, const glm::vec3& view, float time,
                      const glm::vec3* forcedWind) const
{
    // One wind sample per 32 m (four cells): the shaders roll the gusts across.
    std::map<std::pair<int, int>, glm::vec3> winds;
    for (const auto& [key, cell] : m_cells) {
        if (!cell.mesh)
            continue;
        const redline::Bounds& b = cell.mesh->bounds();
        const glm::vec3 c = (b.min + b.max) * 0.5f;
        if (glm::length(glm::vec2(c.x - view.x, c.z - view.z)) > kRange + kCell)
            continue;
        const std::pair<int, int> coarse{int(std::floor(c.x / 32.0f)), int(std::floor(c.z / 32.0f))};
        auto found = winds.find(coarse);
        if (found == winds.end())
            found = winds.emplace(coarse, trees::localWindAt({c.x, c.y + 1.0f, c.z}, time, forcedWind)).first;
        const glm::vec3& w = found->second;
        instances.push_back({cell.mesh.get(), glm::mat3(1.0f), glm::vec3(0.0f), glm::vec4(w.x, w.z, w.y, 128.0f + 1024.0f)});
    }
}

} // namespace sandbox
