#include "Decals.h"

#include "Random.h"
#include "Surfaces.h"
#include "World.h"

#include <algorithm>
#include <glm/glm.hpp>
#include <cmath>
#include <memory>
#include <vector>

using redline::Material;

namespace sandbox {

namespace {

constexpr int kAtlas = 1024;          // pixels
constexpr int kCells = 4;             // cells per side
constexpr int kCell = kAtlas / kCells; // 256 pixels

enum Cell {
    OilStain = 0,
    OilDrips = 1,
    Crack = 2,
    AlligatorCrack = 3,
    SkidMarks = 4,
    TarSeal = 5,
    Patch = 6,
    PuddleRing = 7,
    Gum = 8,
    Spill = 9,
    Litter = 10,
    CigaretteEnds = 11,
    TagA = 12,
    TagB = 13,
    PaintSplash = 14,
    RustStreak = 15,
};

float hash2(int x, int y, uint32_t seed)
{
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffffu) / 16777215.0f;
}

float valueNoise(float x, float y, uint32_t seed)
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
        s += valueNoise(x, y, seed + uint32_t(o) * 101u) * amp;
        x *= 2.03f;
        y *= 2.03f;
        amp *= 0.5f;
    }
    return s; // about 0..0.94
}

// Linear colour, how much shows, roughness and a little height (relief).
struct Canvas {
    std::vector<float> r, g, b, cover, rough, height;
    Canvas()
        : r(size_t(kAtlas) * kAtlas, 0.0f), g(r.size(), 0.0f), b(r.size(), 0.0f), cover(r.size(), 0.0f),
          rough(r.size(), 0.8f), height(r.size(), 0.0f)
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

struct CellBox {
    int x0, y0;
    glm::vec2 at(float u, float v) const { return {float(x0) + u * kCell, float(y0) + v * kCell}; }
};
CellBox cellBox(int cell) { return {(cell % kCells) * kCell, (cell / kCells) * kCell}; }

// A soft, ragged blob: `radius` in pixels, edge broken up by noise.
void blob(Canvas& cv, const CellBox& cb, glm::vec2 c, float radius, float ragged, glm::vec3 colour, float alpha,
          float rough, uint32_t seed, float dh = 0.0f, float softness = 0.35f)
{
    const int reach = int(radius * (1.0f + ragged) + 3.0f);
    const int xa = std::max(cb.x0 + 2, int(c.x) - reach), xb = std::min(cb.x0 + kCell - 3, int(c.x) + reach);
    const int ya = std::max(cb.y0 + 2, int(c.y) - reach), yb = std::min(cb.y0 + kCell - 3, int(c.y) + reach);
    for (int y = ya; y <= yb; ++y)
        for (int x = xa; x <= xb; ++x) {
            const float dx = float(x) - c.x, dy = float(y) - c.y;
            const float n = fbm(float(x) * 0.045f, float(y) * 0.045f, seed);
            const float d = std::sqrt(dx * dx + dy * dy) / radius - (n - 0.45f) * ragged * 2.0f;
            if (d >= 1.0f)
                continue;
            const float edge = std::clamp((1.0f - d) / softness, 0.0f, 1.0f);
            cv.put(x, y, alpha * edge * edge * (3.0f - 2.0f * edge), colour, rough, dh);
        }
}

// A stroke along a polyline, `width` pixels, with soft (sprayed) edges.
void stroke(Canvas& cv, const CellBox& cb, const std::vector<glm::vec2>& pts, float width, glm::vec3 colour,
            float alpha, float rough, float dh = 0.0f, float soft = 1.2f)
{
    for (size_t s = 0; s + 1 < pts.size(); ++s) {
        const glm::vec2 a = pts[s], b = pts[s + 1];
        const glm::vec2 lo = glm::min(a, b) - glm::vec2(width + soft + 2.0f), hi = glm::max(a, b) + glm::vec2(width + soft + 2.0f);
        const glm::vec2 ab = b - a;
        const float len2 = std::max(glm::dot(ab, ab), 1e-4f);
        for (int y = std::max(cb.y0 + 2, int(lo.y)); y <= std::min(cb.y0 + kCell - 3, int(hi.y)); ++y)
            for (int x = std::max(cb.x0 + 2, int(lo.x)); x <= std::min(cb.x0 + kCell - 3, int(hi.x)); ++x) {
                const glm::vec2 p{float(x), float(y)};
                const float t = std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f);
                const float d = glm::length(p - (a + ab * t));
                const float k = std::clamp((width * 0.5f + soft - d) / (2.0f * soft), 0.0f, 1.0f);
                if (k > 0.0f) {
                    // Only the strongest coverage of overlapping segments counts.
                    const size_t i = size_t(y) * kAtlas + size_t(x);
                    const float want = alpha * k;
                    if (want > cv.cover[i] * 0.98f || colour != glm::vec3(cv.r[i], cv.g[i], cv.b[i]))
                        cv.put(x, y, want, colour, rough, dh);
                }
            }
    }
}

// A wandering line from `start`: cracks, tar seams.
std::vector<glm::vec2> wander(Random& rng, glm::vec2 start, float heading, int steps, float stepLen, float wobble)
{
    std::vector<glm::vec2> pts{start};
    glm::vec2 p = start;
    for (int i = 0; i < steps; ++i) {
        heading += rng.range(-wobble, wobble);
        p += glm::vec2(std::cos(heading), std::sin(heading)) * stepLen;
        pts.push_back(p);
    }
    return pts;
}

void paintCrack(Canvas& cv, const CellBox& cb, Random& rng, glm::vec2 start, float heading, int depth, float width)
{
    const auto pts = wander(rng, start, heading, 6 + depth * 2, rng.range(9.0f, 15.0f), 0.55f);
    stroke(cv, cb, pts, width, glm::vec3(0.018f, 0.018f, 0.017f), 0.95f, 0.9f, -1.0f, 0.6f);
    if (depth <= 0)
        return;
    for (size_t i = 2; i + 1 < pts.size(); i += 3)
        if (rng.chance(0.55f))
            paintCrack(cv, cb, rng, pts[i], heading + rng.range(-1.4f, 1.4f), depth - 1, width * 0.65f);
}

void paintCells(Canvas& cv)
{
    Random rng(0x5eed0dec);
    // Oil stain: dark, glossy, built from overlapping blobs.
    {
        const CellBox cb = cellBox(OilStain);
        for (int i = 0; i < 6; ++i)
            blob(cv, cb, cb.at(0.5f + rng.range(-0.15f, 0.15f), 0.5f + rng.range(-0.15f, 0.15f)), rng.range(30.0f, 70.0f),
                 0.5f, glm::vec3(0.012f, 0.011f, 0.01f), rng.range(0.35f, 0.6f), 0.12f, 11u + uint32_t(i));
        blob(cv, cb, cb.at(0.5f, 0.5f), 38.0f, 0.4f, glm::vec3(0.006f), 0.6f, 0.08f, 17u);
    }
    // Oil drips: a trail of drops leading to a small pool.
    {
        const CellBox cb = cellBox(OilDrips);
        glm::vec2 p = cb.at(0.2f, 0.85f);
        for (int i = 0; i < 14; ++i) {
            blob(cv, cb, p, rng.range(4.0f, 10.0f), 0.3f, glm::vec3(0.01f), rng.range(0.5f, 0.8f), 0.12f, 31u + uint32_t(i));
            p += glm::vec2(rng.range(4.0f, 14.0f), -rng.range(6.0f, 14.0f));
        }
        blob(cv, cb, cb.at(0.68f, 0.3f), 44.0f, 0.45f, glm::vec3(0.01f), 0.7f, 0.1f, 47u);
    }
    // Cracks: a few branching lines.
    {
        const CellBox cb = cellBox(Crack);
        paintCrack(cv, cb, rng, cb.at(0.08f, 0.5f), 0.0f, 2, 3.2f);
        paintCrack(cv, cb, rng, cb.at(0.5f, 0.1f), 1.6f, 1, 2.4f);
    }
    // Alligator cracking: a net of cells, worst in the middle.
    {
        const CellBox cb = cellBox(AlligatorCrack);
        const int n = 7;
        glm::vec2 pts[n + 1][n + 1];
        for (int j = 0; j <= n; ++j)
            for (int i = 0; i <= n; ++i)
                pts[j][i] = cb.at((float(i) + rng.range(-0.3f, 0.3f)) / float(n), (float(j) + rng.range(-0.3f, 0.3f)) / float(n));
        const glm::vec2 mid = cb.at(0.5f, 0.5f);
        for (int j = 0; j <= n; ++j)
            for (int i = 0; i <= n; ++i) {
                const float w = 1.0f - glm::length(pts[j][i] - mid) / (kCell * 0.5f);
                if (w <= 0.1f)
                    continue;
                if (i < n && rng.chance(w))
                    stroke(cv, cb, {pts[j][i], (pts[j][i] + pts[j][i + 1]) * 0.5f + glm::vec2(rng.range(-4.0f, 4.0f)), pts[j][i + 1]},
                           2.0f + 1.5f * w, glm::vec3(0.02f), 0.9f, 0.9f, -1.0f, 0.6f);
                if (j < n && rng.chance(w))
                    stroke(cv, cb, {pts[j][i], (pts[j][i] + pts[j + 1][i]) * 0.5f + glm::vec2(rng.range(-4.0f, 4.0f)), pts[j + 1][i]},
                           2.0f + 1.5f * w, glm::vec3(0.02f), 0.9f, 0.9f, -1.0f, 0.6f);
            }
    }
    // Skid marks: two rubber streaks running the cell's length (v), fading at the ends.
    {
        const CellBox cb = cellBox(SkidMarks);
        for (int side = 0; side < 2; ++side) {
            const float u = side == 0 ? 0.3f : 0.7f;
            float drift = 0.0f;
            for (int y = cb.y0 + 4; y < cb.y0 + kCell - 4; ++y) {
                const float v = float(y - cb.y0) / kCell;
                drift += std::sin(v * 7.0f + float(side)) * 0.05f;
                const float fade = std::sin(v * 3.14159f) * (0.5f + 0.5f * fbm(v * 9.0f, float(side) * 3.0f, 71u));
                for (int x = 0; x < 26; ++x) {
                    const float across = (float(x) - 13.0f) / 13.0f;
                    const float streak = 0.6f + 0.4f * valueNoise(float(x) * 1.3f, 0.0f, 73u + uint32_t(side));
                    cv.put(cb.x0 + int(u * kCell + drift) + x - 13, y, std::min(fade * streak * (1.0f - across * across) * 1.5f, 0.95f),
                           glm::vec3(0.008f), 0.45f);
                }
            }
        }
    }
    // Tar seal: glossy black snakes over sealed cracks.
    {
        const CellBox cb = cellBox(TarSeal);
        for (int i = 0; i < 3; ++i) {
            const auto pts = wander(rng, cb.at(0.05f, 0.25f + 0.25f * float(i)), rng.range(-0.3f, 0.3f), 16, 15.0f, 0.35f);
            stroke(cv, cb, pts, rng.range(6.0f, 10.0f), glm::vec3(0.006f), 0.95f, 0.22f, 1.0f, 1.0f);
        }
    }
    // A patched hole: newer, darker asphalt with ragged edges and its own grain.
    {
        const CellBox cb = cellBox(Patch);
        for (int y = cb.y0 + 6; y < cb.y0 + kCell - 6; ++y)
            for (int x = cb.x0 + 6; x < cb.x0 + kCell - 6; ++x) {
                const float u = float(x - cb.x0) / kCell - 0.5f, v = float(y - cb.y0) / kCell - 0.5f;
                const float edge = 0.42f - std::max(std::abs(u), std::abs(v)) + (fbm(float(x) * 0.05f, float(y) * 0.05f, 91u) - 0.45f) * 0.08f;
                if (edge <= 0.0f)
                    continue;
                const float grain = 0.75f + 0.5f * hash2(x, y, 93u);
                cv.put(x, y, std::min(edge * 40.0f, 0.92f), glm::vec3(0.035f, 0.035f, 0.036f) * grain, 0.85f, 0.4f);
            }
    }
    // A dried puddle: a pale tide ring, the inside a little lighter.
    {
        const CellBox cb = cellBox(PuddleRing);
        const glm::vec2 c = cb.at(0.5f, 0.5f);
        for (int y = cb.y0 + 2; y < cb.y0 + kCell - 2; ++y)
            for (int x = cb.x0 + 2; x < cb.x0 + kCell - 2; ++x) {
                const float d = glm::length(glm::vec2(float(x), float(y)) - c) / (kCell * 0.42f) -
                                (fbm(float(x) * 0.02f, float(y) * 0.02f, 101u) - 0.45f) * 0.6f;
                if (d >= 1.0f)
                    continue;
                const float ring = std::exp(-std::pow((d - 0.94f) * 18.0f, 2.0f));
                cv.put(x, y, 0.12f + 0.45f * ring, glm::vec3(0.2f, 0.19f, 0.16f), 0.75f);
            }
    }
    // Chewing gum: flattened dark dots.
    {
        const CellBox cb = cellBox(Gum);
        for (int i = 0; i < 46; ++i)
            blob(cv, cb, cb.at(rng.range(0.06f, 0.94f), rng.range(0.06f, 0.94f)), rng.range(2.5f, 6.5f), 0.15f,
                 glm::vec3(0.05f, 0.048f, 0.045f) * rng.range(0.6f, 1.4f), 0.9f, 0.6f, 111u + uint32_t(i), 0.5f, 0.5f);
    }
    // A spilled drink: a brown splash with droplets.
    {
        const CellBox cb = cellBox(Spill);
        const glm::vec3 brown(0.07f, 0.04f, 0.018f);
        blob(cv, cb, cb.at(0.48f, 0.52f), 60.0f, 0.6f, brown, 0.55f, 0.5f, 121u);
        for (int i = 0; i < 18; ++i) {
            const float a = rng.range(0.0f, 6.28f), r = rng.range(70.0f, 115.0f);
            blob(cv, cb, cb.at(0.48f, 0.52f) + glm::vec2(std::cos(a), std::sin(a)) * r, rng.range(2.0f, 6.0f), 0.2f, brown,
                 0.6f, 0.5f, 131u + uint32_t(i));
        }
    }
    // Litter: fallen leaves and scraps of paper.
    {
        const CellBox cb = cellBox(Litter);
        for (int i = 0; i < 34; ++i) {
            const glm::vec2 c = cb.at(rng.range(0.1f, 0.9f), rng.range(0.1f, 0.9f));
            const float ang = rng.range(0.0f, 3.14159f);
            const glm::vec2 d(std::cos(ang), std::sin(ang));
            const bool paper = rng.chance(0.18f);
            const glm::vec3 col = paper ? glm::vec3(0.7f, 0.68f, 0.62f)
                                        : glm::mix(glm::vec3(0.28f, 0.11f, 0.02f), glm::vec3(0.45f, 0.3f, 0.05f), rng.unit());
            const float len = paper ? rng.range(8.0f, 14.0f) : rng.range(7.0f, 13.0f);
            const float wid = paper ? len * 0.7f : len * 0.45f;
            for (int y = -16; y <= 16; ++y)
                for (int x = -16; x <= 16; ++x) {
                    const glm::vec2 p{float(x), float(y)};
                    const float a = glm::dot(p, d) / len, b = glm::dot(p, glm::vec2(-d.y, d.x)) / wid;
                    const float inside = paper ? std::max(std::abs(a), std::abs(b)) : a * a + b * b;
                    if (inside < 1.0f)
                        cv.put(int(c.x) + x, int(c.y) + y, 0.95f, col * (0.85f + 0.3f * hash2(x, y, uint32_t(i))), 0.8f, 0.6f);
                }
        }
    }
    // Cigarette ends and ash.
    {
        const CellBox cb = cellBox(CigaretteEnds);
        for (int i = 0; i < 14; ++i) {
            const glm::vec2 c = cb.at(rng.range(0.1f, 0.9f), rng.range(0.1f, 0.9f));
            const float ang = rng.range(0.0f, 6.28f);
            const glm::vec2 d(std::cos(ang), std::sin(ang));
            stroke(cv, cb, {c, c + d * 9.0f}, 4.0f, glm::vec3(0.75f, 0.72f, 0.66f), 0.95f, 0.8f, 0.5f, 0.5f);
            stroke(cv, cb, {c + d * 9.0f, c + d * 14.0f}, 4.0f, glm::vec3(0.55f, 0.32f, 0.12f), 0.95f, 0.8f, 0.5f, 0.5f);
            blob(cv, cb, c - d * 3.0f, 3.0f, 0.4f, glm::vec3(0.12f), 0.5f, 0.9f, 141u + uint32_t(i));
        }
    }
    // Two spray-painted tags: made-up letterforms in one go of the can, outlined.
    for (int t = 0; t < 2; ++t) {
        const CellBox cb = cellBox(t == 0 ? TagA : TagB);
        const glm::vec3 fill = t == 0 ? glm::vec3(0.75f, 0.06f, 0.35f) : glm::vec3(0.05f, 0.45f, 0.85f);
        const glm::vec3 outline = t == 0 ? glm::vec3(0.02f) : glm::vec3(0.9f, 0.9f, 0.85f);
        std::vector<std::vector<glm::vec2>> glyphs;
        float x = 0.12f;
        for (int g = 0; g < 4; ++g) {
            std::vector<glm::vec2> pts;
            const int n = rng.range(3, 6);
            for (int k = 0; k < n; ++k)
                pts.push_back(cb.at(x + rng.range(0.0f, 0.16f), 0.5f + rng.range(-0.18f, 0.18f) + (k % 2 ? 0.08f : -0.08f)));
            glyphs.push_back(pts);
            x += 0.19f;
        }
        const float w = t == 0 ? 9.0f : 15.0f;
        for (const auto& pts : glyphs)
            stroke(cv, cb, pts, w + 6.0f, outline, 0.95f, 0.5f, 0.0f, 1.8f);
        for (const auto& pts : glyphs)
            stroke(cv, cb, pts, w, fill, 0.95f, 0.5f, 0.0f, 1.8f);
        // An underline swoosh and a few drips.
        stroke(cv, cb, {cb.at(0.1f, 0.78f), cb.at(0.5f, 0.74f), cb.at(0.9f, 0.7f)}, 4.0f, fill, 0.9f, 0.5f, 0.0f, 1.5f);
        for (int k = 0; k < 4; ++k) {
            const glm::vec2 top = cb.at(rng.range(0.15f, 0.85f), 0.6f);
            stroke(cv, cb, {top, top + glm::vec2(0.0f, rng.range(12.0f, 40.0f))}, 2.5f, fill, 0.85f, 0.5f, 0.0f, 0.8f);
        }
    }
    // Spilt road paint: a pale splash.
    {
        const CellBox cb = cellBox(PaintSplash);
        blob(cv, cb, cb.at(0.5f, 0.5f), 55.0f, 0.9f, glm::vec3(0.75f, 0.7f, 0.45f), 0.7f, 0.5f, 151u, 0.3f);
    }
    // A rust streak running down (for walls).
    {
        const CellBox cb = cellBox(RustStreak);
        for (int y = cb.y0 + 4; y < cb.y0 + kCell - 4; ++y)
            for (int x = cb.x0 + 4; x < cb.x0 + kCell - 4; ++x) {
                const float u = float(x - cb.x0) / kCell - 0.5f, v = float(y - cb.y0) / kCell;
                const float width = 0.12f + 0.1f * v;
                const float streaks = fbm(u * 40.0f, v * 3.0f, 161u);
                const float a = std::max(0.0f, 1.0f - std::abs(u) / width) * (1.0f - v) * streaks;
                cv.put(x, y, a * 0.9f, glm::vec3(0.22f, 0.09f, 0.03f), 0.7f);
            }
    }
}

std::shared_ptr<std::vector<uint8_t>> toBytes(const Canvas& cv, int which)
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
                // Relief from the height (within the cell, so cells don't bleed).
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
            } else { // ARM: R = how much shows, G = roughness
                p[0] = unorm(cv.cover[i]);
                p[1] = unorm(cv.rough[i]);
                p[2] = 0;
            }
            p[3] = 255;
        }
    return out;
}

// A decal card flat on the ground: centre, size (metres, x across, z along
// `yaw`'s direction), and the atlas cell it shows.
void groundDecal(redline::MeshData& out, int layer, glm::vec3 c, glm::vec2 size, float yaw, int cell)
{
    const glm::vec3 along(std::sin(yaw), 0.0f, std::cos(yaw)), across(along.z, 0.0f, -along.x);
    const float inset = 2.0f / kAtlas;
    const float u0 = float(cell % kCells) / kCells + inset, u1 = float(cell % kCells + 1) / kCells - inset;
    const float v0 = float(cell / kCells) / kCells + inset, v1 = float(cell / kCells + 1) / kCells - inset;
    const glm::vec3 a = across * (size.x * 0.5f), b = along * (size.y * 0.5f);
    const glm::vec3 corners[4] = {c - a - b, c + a - b, c + a + b, c - a + b};
    const glm::vec2 uvs[4] = {{u0, v1}, {u1, v1}, {u1, v0}, {u0, v0}};
    const uint32_t base = uint32_t(out.vertices.size());
    for (int k = 0; k < 4; ++k) {
        redline::Vertex v{};
        v.position = corners[k];
        v.normal = {0.0f, 1.0f, 0.0f};
        v.color = glm::vec3(1.0f);
        v.material = float(Material::Decal);
        v.uv = uvs[k];
        v.layer = float(layer);
        out.vertices.push_back(v);
    }
    // Facing up whichever way `across` x `along` turns.
    const bool up = glm::dot(glm::cross(corners[1] - corners[0], corners[3] - corners[0]), glm::vec3(0, 1, 0)) > 0.0f;
    if (up)
        out.indices.insert(out.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    else
        out.indices.insert(out.indices.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
}

} // namespace

redline::TextureLayerDesc decalAtlas()
{
    Canvas cv;
    paintCells(cv);
    redline::TextureLayerDesc d;
    d.name = "decal_atlas";
    d.pixelsWidth = d.pixelsHeight = kAtlas;
    d.albedoPixels = toBytes(cv, 0);
    d.normalPixels = toBytes(cv, 1);
    d.armPixels = toBytes(cv, 2);
    d.tileMetres = 1.0f; // cards use the atlas's own UVs
    return d;
}

void decalsForBlock(const World& world, int bx, int bz, redline::MeshData& out)
{
    const int layer = surfaces().decals;
    if (layer < 0)
        return;
    const WorldSettings& s = world.settings();
    const BlockPlan b = world.planBlock(bx, bz);
    if (b.kind != BlockKind::Urban && b.kind != BlockKind::Park)
        return;
    const float rw = world.roadWidth(), pitch = world.pitch();
    const float cx = world.origin().x + float(bx) * pitch, cz = world.origin().y + float(bz) * pitch;
    const float roadY = 0.015f;
    Random rng(hashOf(s.seed, 91, legacyBlock(bx), legacyBlock(bz)));
    const float wear = 0.5f + b.density * 0.8f; // busier blocks, more marks
    // The past (0 = today): dirt streets and plank sidewalks before 1880 take no
    // asphalt marks; tar-sealed cracks (1960s road crews), spray tags (1960s+)
    // and gum blots (mass-sold chewing gum, about 1900 on) wait for their years.
    const bool past = s.year != 0;
    const bool dirt = past && s.year < 1880;
    const bool tarSeal = !past || s.year >= 1960, tags = !past || s.year >= 1965, gumBlots = !past || s.year >= 1900;

    // The streets on the block's low sides: along X (z in [cz, cz + rw]) and along Z.
    for (int dirIdx = 0; dirIdx < 2; ++dirIdx) {
        const bool alongX = dirIdx == 0;
        if ((alongX ? world.roadX(bx, bz) : world.roadZ(bx, bz)) != RoadKind::Street)
            continue;
        const float yaw = alongX ? 1.5707963f : 0.0f; // the road's direction
        auto at = [&](float along, float acrossFromCentre) {
            return alongX ? glm::vec3(cx + rw + along, roadY, cz + rw * 0.5f + acrossFromCentre)
                          : glm::vec3(cx + rw * 0.5f + acrossFromCentre, roadY, cz + rw + along);
        };
        const float len = pitch - rw;
        if (dirt) { // a dirt street: only rain standing in the ruts
            if (rng.chance(0.45f)) {
                const float sz = rng.range(1.5f, 3.2f);
                groundDecal(out, layer, at(rng.range(3.0f, len - 3.0f), (rng.chance(0.5f) ? -1.0f : 1.0f) * rng.range(1.0f, 6.0f)),
                            {sz, sz * 1.4f}, rng.range(0.0f, 6.28f), PuddleRing);
            }
            continue;
        }
        // Oil where cars stand: mid-lane, mostly near each end (the lights).
        const int stains = int(rng.range(2.0f, 6.0f) * wear);
        for (int i = 0; i < stains; ++i) {
            const float lane = (rng.chance(0.5f) ? -1.0f : 1.0f) * (rng.chance(0.5f) ? 1.75f : 5.25f);
            const float along = rng.chance(0.65f) ? (rng.chance(0.5f) ? rng.range(2.0f, 10.0f) : len - rng.range(2.0f, 10.0f))
                                                  : rng.range(4.0f, len - 4.0f);
            const float sz = rng.range(0.8f, 1.8f);
            groundDecal(out, layer, at(along, lane + rng.range(-0.3f, 0.3f)), {sz, sz * rng.range(0.8f, 1.3f)},
                        rng.range(0.0f, 6.28f), rng.chance(0.75f) ? OilStain : OilDrips);
        }
        // Cracks, sealed seams, patches, the odd skid and puddle ring.
        const int cracks = rng.range(1, 3);
        for (int i = 0; i < cracks; ++i) {
            const float sz = rng.range(1.6f, 3.4f);
            groundDecal(out, layer, at(rng.range(3.0f, len - 3.0f), rng.range(-6.0f, 6.0f)), {sz, sz},
                        rng.range(0.0f, 6.28f), rng.chance(0.65f) ? Crack : AlligatorCrack);
        }
        if (rng.chance(0.55f) && tarSeal)
            groundDecal(out, layer, at(rng.range(6.0f, len - 6.0f), rng.range(-5.5f, 5.5f)), {rng.range(1.5f, 3.0f), rng.range(4.0f, 8.0f)},
                        yaw + rng.range(-0.25f, 0.25f), TarSeal);
        if (rng.chance(0.35f)) {
            const float w = rng.range(1.4f, 3.0f);
            groundDecal(out, layer, at(rng.range(5.0f, len - 5.0f), rng.range(-5.0f, 5.0f)), {w, w * rng.range(0.8f, 1.6f)},
                        yaw, Patch);
        }
        if (rng.chance(0.12f * wear))
            groundDecal(out, layer, at(rng.range(10.0f, len - 10.0f), (rng.chance(0.5f) ? -1.0f : 1.0f) * rng.range(1.0f, 5.0f)),
                        {1.9f, rng.range(7.0f, 12.0f)}, yaw + rng.range(-0.12f, 0.12f), SkidMarks);
        if (rng.chance(0.3f)) {
            const float sz = rng.range(1.5f, 3.2f);
            groundDecal(out, layer, at(rng.range(3.0f, len - 3.0f), (rng.chance(0.5f) ? -1.0f : 1.0f) * rng.range(5.5f, 6.6f)),
                        {sz, sz * 1.4f}, rng.range(0.0f, 6.28f), PuddleRing);
        }
        if (rng.chance(0.08f))
            groundDecal(out, layer, at(rng.range(3.0f, len - 3.0f), rng.range(-6.0f, 6.0f)), {1.2f, 1.2f},
                        rng.range(0.0f, 6.28f), PaintSplash);
    }
    // The junction at the block's low corner: oil and cracks where everyone turns.
    if (world.intersectionKind(bx, bz) == RoadKind::Street && !dirt) {
        const int n = rng.range(1, 4);
        for (int i = 0; i < n; ++i) {
            const float sz = rng.range(0.9f, 2.4f);
            groundDecal(out, layer, {cx + rng.range(1.5f, rw - 1.5f), roadY, cz + rng.range(1.5f, rw - 1.5f)}, {sz, sz},
                        rng.range(0.0f, 6.28f), rng.chance(0.6f) ? OilStain : Crack);
        }
    }

    // Sidewalks: the 4 m band inside the block's edge.
    if (b.kind != BlockKind::Urban)
        return;
    const float k = s.kerbHeight + 0.012f, sw = s.sidewalkWidth;
    struct Edge {
        glm::vec3 start, dir, in;
        float length;
    };
    const Edge edges[] = {
        {{b.x0, k, b.z0}, {1, 0, 0}, {0, 0, 1}, b.x1 - b.x0},
        {{b.x1, k, b.z1}, {-1, 0, 0}, {0, 0, -1}, b.x1 - b.x0},
        {{b.x0, k, b.z1}, {0, 0, -1}, {1, 0, 0}, b.z1 - b.z0},
        {{b.x1, k, b.z0}, {0, 0, 1}, {-1, 0, 0}, b.z1 - b.z0},
    };
    for (const Edge& e : edges) {
        const float yaw = std::atan2(e.dir.x, e.dir.z);
        auto at = [&](float along, float in) { return e.start + e.dir * along + e.in * in; };
        const int gum = gumBlots && !dirt ? int(rng.range(1.0f, 4.0f) * wear) : 0;
        for (int i = 0; i < gum; ++i)
            groundDecal(out, layer, at(rng.range(2.0f, e.length - 2.0f), rng.range(0.8f, sw - 0.8f)), {1.4f, 1.4f},
                        rng.range(0.0f, 6.28f), Gum);
        if (rng.chance(0.5f * wear))
            groundDecal(out, layer, at(rng.range(2.0f, e.length - 2.0f), rng.range(0.8f, sw - 0.8f)), {1.1f, 1.1f},
                        rng.range(0.0f, 6.28f), Spill);
        if (rng.chance(0.6f))
            groundDecal(out, layer, at(rng.range(1.0f, e.length - 1.0f), rng.range(0.3f, 0.9f)), {1.2f, 1.2f},
                        rng.range(0.0f, 6.28f), Litter); // blown against the kerb
        if (rng.chance(0.55f))
            groundDecal(out, layer, at(rng.range(1.5f, e.length - 1.5f), sw - rng.range(0.4f, 1.2f)), {0.7f, 0.7f},
                        rng.range(0.0f, 6.28f), CigaretteEnds); // by the doors
        if (rng.chance(0.25f) && !dirt) { // planks split, they don't crack
            const float sz = rng.range(1.0f, 2.0f);
            groundDecal(out, layer, at(rng.range(2.0f, e.length - 2.0f), rng.range(1.0f, sw - 1.0f)), {sz, sz},
                        rng.range(0.0f, 6.28f), Crack);
        }
        if (b.style == DistrictKind::Industrial && tags && rng.chance(0.25f))
            groundDecal(out, layer, at(rng.range(3.0f, e.length - 3.0f), rng.range(1.2f, sw - 1.2f)), {1.6f, 1.6f},
                        yaw + rng.range(-0.4f, 0.4f), rng.chance(0.5f) ? TagA : TagB);
    }
}

} // namespace sandbox
