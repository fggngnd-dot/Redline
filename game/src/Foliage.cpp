#include "Foliage.h"
#include "Random.h"
#include "Surfaces.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <glm/glm.hpp>
#include <memory>
#include <vector>

namespace sandbox {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;
using redline::Vertex;

namespace {

constexpr float kPi = 3.14159265f;

// ---- The leaf atlas ---------------------------------------------------------------
//
// 1024 x 1024, four 512 x 512 cells:
//   0 (top left)     broad leaves, fresh green (lindens, maples)
//   1 (top right)    broad leaves, darker and glossier (oaks)
//   2 (bottom left)  a spray of pine needles on a twig
//   3 (bottom right) small dense leaves (bushes, hedges)
// Colour (sRGB), a normal map (each leaf tilted its own way and folded along
// its midrib), and the ARM map, whose red channel is the outline: 1 on a
// leaf or twig, 0 in the gaps (Material::Leaves cuts those out).
constexpr int kAtlas = 1024;
constexpr int kCell = kAtlas / 2;

struct Canvas {
    std::vector<float> cover, r, g, b, nx, ny;
    Canvas() : cover(kAtlas * kAtlas, 0.0f), r(cover.size()), g(cover.size()), b(cover.size()), nx(cover.size()), ny(cover.size()) {}

    // Paints over what is there (later leaves lie on top).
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

// One leaf from `stem` pointing along `dir`: pointed oval, a pale midrib,
// folded slightly (the normal tips away from the midrib on each side).
void leaf(Canvas& cv, glm::vec2 stem, glm::vec2 dir, float length, float width, glm::vec3 color, glm::vec2 tilt,
          glm::ivec2 cellMin, glm::ivec2 cellMax)
{
    dir = glm::normalize(dir);
    const glm::vec2 side(-dir.y, dir.x);
    const float reach = std::max(length, width) + 2.0f;
    const int x0 = std::max(cellMin.x, int(stem.x - reach)), x1 = std::min(cellMax.x, int(stem.x + reach));
    const int y0 = std::max(cellMin.y, int(stem.y - reach)), y1 = std::min(cellMax.y, int(stem.y + reach));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const glm::vec2 d = glm::vec2(float(x) + 0.5f, float(y) + 0.5f) - stem;
            const float u = glm::dot(d, dir) / length;
            if (u <= 0.0f || u >= 1.0f)
                continue;
            const float v = glm::dot(d, side);
            const float half = 0.5f * width * std::pow(std::sin(kPi * std::pow(u, 0.8f)), 0.7f);
            const float edge = half - std::abs(v);
            if (edge <= -1.0f)
                continue;
            const float a = std::clamp(edge + 0.5f, 0.0f, 1.0f);
            const float across = half > 0.5f ? v / half : 0.0f; // -1 .. 1
            glm::vec3 c = color * (0.9f + 0.18f * u);             // lighter toward the tip
            if (std::abs(v) < 0.9f)
                c = glm::mix(c, color * 1.35f + glm::vec3(0.03f, 0.03f, 0.0f), 0.6f); // midrib
            // Side veins: faint diagonal stripes.
            const float vein = std::fmod(u * 7.0f + std::abs(across) * 1.4f, 1.0f);
            if (vein < 0.08f)
                c *= 1.08f;
            const glm::vec2 n = tilt + side * (across * 0.35f);
            cv.put(x, y, a, c, n);
        }
}

// A twig: a thick line from a to b.
void twig(Canvas& cv, glm::vec2 a, glm::vec2 b, float width, glm::vec3 color, glm::ivec2 cellMin, glm::ivec2 cellMax)
{
    const glm::vec2 ab = b - a;
    const float len2 = std::max(glm::dot(ab, ab), 1e-4f);
    const int x0 = std::max(cellMin.x, int(std::min(a.x, b.x) - width - 1)), x1 = std::min(cellMax.x, int(std::max(a.x, b.x) + width + 1));
    const int y0 = std::max(cellMin.y, int(std::min(a.y, b.y) - width - 1)), y1 = std::min(cellMax.y, int(std::max(a.y, b.y) + width + 1));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const glm::vec2 p(float(x) + 0.5f, float(y) + 0.5f);
            const float t = std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f);
            const float d = glm::length(p - (a + ab * t));
            const float w = width * (1.0f - 0.5f * t);
            const float alpha = std::clamp(w * 0.5f - d + 0.5f, 0.0f, 1.0f);
            cv.put(x, y, alpha, color, glm::vec2(0.0f));
        }
}

// A cluster of broad leaves on a branching twig, filling a ragged round shape.
void broadCluster(Canvas& cv, glm::ivec2 cell, uint64_t seed, glm::vec3 base, float leafLen, int count)
{
    Random rng(seed);
    const glm::ivec2 lo = cell * kCell + 4, hi = cell * kCell + kCell - 5;
    const glm::vec2 c = glm::vec2(cell * kCell) + glm::vec2(kCell * 0.5f);
    const glm::vec3 bark(0.24f, 0.19f, 0.13f);
    // Twigs fanning up from the bottom.
    const glm::vec2 root = c + glm::vec2(0.0f, kCell * 0.47f);
    std::vector<std::pair<glm::vec2, glm::vec2>> twigs;
    for (int i = 0; i < 6; ++i) {
        const float a = -kPi * 0.5f + rng.range(-1.0f, 1.0f);
        const glm::vec2 tip = c + glm::vec2(std::cos(a), std::sin(a)) * rng.range(0.25f, 0.42f) * float(kCell);
        twigs.push_back({root, tip});
        twig(cv, root, tip, rng.range(3.0f, 5.0f), bark, lo, hi);
    }
    const float R = kCell * 0.46f;
    for (int i = 0; i < count; ++i) {
        // Denser in the middle, ragged at the edge.
        const float ang = rng.range(0.0f, 2.0f * kPi);
        const float rad = R * std::pow(rng.unit(), 0.6f);
        const glm::vec2 p = c + glm::vec2(std::cos(ang), std::sin(ang)) * rad;
        // Pointing outward (and a little down: leaves hang).
        glm::vec2 dir = p - c + glm::vec2(rng.range(-30.0f, 30.0f), rng.range(-10.0f, 40.0f));
        if (glm::length(dir) < 1.0f)
            dir = {0.0f, 1.0f};
        const float shade = rng.range(0.72f, 1.12f);
        const glm::vec3 col = base * shade * glm::vec3(rng.range(0.92f, 1.08f), 1.0f, rng.range(0.85f, 1.1f));
        const glm::vec2 tilt(rng.range(-0.45f, 0.45f), rng.range(-0.45f, 0.45f));
        const float len = leafLen * rng.range(0.75f, 1.2f);
        leaf(cv, p - glm::normalize(dir) * len * 0.15f, dir, len, len * rng.range(0.5f, 0.62f), col, tilt, lo, hi);
    }
}

// A spray of pine needles: a twig up the middle with needles all along it.
void needleCluster(Canvas& cv, glm::ivec2 cell, uint64_t seed)
{
    Random rng(seed);
    const glm::ivec2 lo = cell * kCell + 4, hi = cell * kCell + kCell - 5;
    const glm::vec2 o = glm::vec2(cell * kCell);
    const glm::vec3 bark(0.28f, 0.2f, 0.13f);
    const glm::vec3 needle(0.12f, 0.24f, 0.1f);
    // Main twig from the bottom to near the top, side shoots off it.
    struct Shoot { glm::vec2 a, b; };
    std::vector<Shoot> shoots;
    shoots.push_back({o + glm::vec2(kCell * 0.5f, kCell * 0.98f), o + glm::vec2(kCell * 0.5f, kCell * 0.06f)});
    for (int i = 0; i < 7; ++i) {
        const float t = 0.2f + 0.1f * float(i);
        const glm::vec2 a = glm::mix(shoots[0].a, shoots[0].b, t);
        const float side = (i % 2 == 0) ? 1.0f : -1.0f;
        const glm::vec2 b = a + glm::vec2(side * rng.range(0.25f, 0.4f), -rng.range(0.15f, 0.3f)) * float(kCell) * (1.1f - t);
        shoots.push_back({a, b});
    }
    for (const Shoot& s : shoots) {
        twig(cv, s.a, s.b, 4.0f, bark, lo, hi);
        const glm::vec2 d = glm::normalize(s.b - s.a);
        const glm::vec2 side(-d.y, d.x);
        const float len = glm::length(s.b - s.a);
        const int n = int(len / 2.2f);
        for (int k = 0; k < n; ++k) {
            const float t = (float(k) + rng.unit()) / float(n);
            const glm::vec2 p = s.a + (s.b - s.a) * t;
            for (float sd : {-1.0f, 1.0f}) {
                const glm::vec2 dir = glm::normalize(side * sd + d * rng.range(0.4f, 1.0f));
                const float nl = rng.range(26.0f, 40.0f) * (1.0f - 0.35f * t);
                const glm::vec3 col = needle * rng.range(0.75f, 1.25f);
                leaf(cv, p, dir, nl, 3.2f, col, side * sd * 0.3f, lo, hi);
            }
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
        if (which == 0) { // colour (linear in the canvas -> sRGB)
            p[0] = srgb(cv.r[i]);
            p[1] = srgb(cv.g[i]);
            p[2] = srgb(cv.b[i]);
            p[3] = 255;
        } else if (which == 1) { // normal
            glm::vec3 n(cv.nx[i], -cv.ny[i], 1.0f);
            n = glm::normalize(n);
            p[0] = unorm(n.x * 0.5f + 0.5f);
            p[1] = unorm(n.y * 0.5f + 0.5f);
            p[2] = unorm(n.z * 0.5f + 0.5f);
            p[3] = 255;
        } else { // ARM: R = outline, G = roughness, B = metalness
            p[0] = unorm(cv.cover[i] > 0.5f ? 1.0f : cv.cover[i]);
            p[1] = unorm(0.62f);
            p[2] = 0;
            p[3] = 255;
        }
    }
    return out;
}

// Gaps take the average leaf colour of their cell, so the edges of the
// leaves don't pick up a dark fringe when the texture is filtered.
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
                    // The canvas started black: pull the part not covered toward the average.
                    cv.r[i] += avg.r * (1.0f - a);
                    cv.g[i] += avg.g * (1.0f - a);
                    cv.b[i] += avg.b * (1.0f - a);
                }
        }
}

// Corners of a cell in atlas UVs (with a small margin so filtering doesn't
// bleed in from the next cell).
struct CellUV { glm::vec2 lo, hi; };
CellUV cellUV(int cell)
{
    const glm::vec2 o(float(cell % 2) * 0.5f, float(cell / 2) * 0.5f);
    return {o + glm::vec2(0.006f), o + glm::vec2(0.494f)};
}

// ---- Building the trees ------------------------------------------------------------

struct Crown {
    glm::vec3 centre;
    glm::vec3 radii;
};

// One leaf card, both sides. Its normal is bent toward pointing out of the
// crown, so the whole crown shades as one soft, round mass while each card
// keeps its own leaves' detail.
void card(MeshBuilder& mb, const glm::vec3& centre, const glm::vec3& right, const glm::vec3& up, int cell,
          const glm::vec3& shadeNormal, const glm::vec3& color, int layer)
{
    const CellUV uv = cellUV(cell);
    const float mat = float(Material::Leaves);
    const float lay = float(layer);
    const glm::vec3 p[4] = {centre - right - up, centre + right - up, centre + right + up, centre - right + up};
    // v runs down the picture (twigs at the bottom of each cell are at high v).
    const glm::vec2 t[4] = {{uv.lo.x, uv.hi.y}, {uv.hi.x, uv.hi.y}, {uv.hi.x, uv.lo.y}, {uv.lo.x, uv.lo.y}};
    uint32_t idx[4];
    for (int i = 0; i < 4; ++i)
        idx[i] = mb.vertex(Vertex{p[i], shadeNormal, color, mat, t[i], lay});
    mb.addTriangle(idx[0], idx[1], idx[2]);
    mb.addTriangle(idx[0], idx[2], idx[3]);
    mb.addTriangle(idx[0], idx[2], idx[1]);
    mb.addTriangle(idx[0], idx[3], idx[2]);
}

// A card somewhere in a crown: facing roughly outward, at a random roll.
void crownCard(MeshBuilder& mb, Random& rng, const Crown& c, const glm::vec3& at, float size, int cell,
               const glm::vec3& tint, int layer)
{
    const glm::vec3 rel = (at - c.centre) / c.radii;
    const float depth = std::clamp(glm::length(rel), 0.0f, 1.0f); // 0 middle .. 1 surface
    glm::vec3 out = glm::length(rel) > 1e-3f ? glm::normalize(rel) : glm::vec3(0, 1, 0);
    glm::vec3 facing = glm::normalize(out + glm::vec3(rng.range(-0.8f, 0.8f), rng.range(-0.4f, 0.9f), rng.range(-0.8f, 0.8f)));
    glm::vec3 right = glm::cross(glm::vec3(0, 1, 0), facing);
    if (glm::length(right) < 1e-3f)
        right = {1, 0, 0};
    right = glm::normalize(right);
    glm::vec3 up = glm::cross(facing, right);
    const float roll = rng.range(-0.6f, 0.6f);
    const glm::vec3 r2 = right * std::cos(roll) + up * std::sin(roll);
    const glm::vec3 u2 = up * std::cos(roll) - right * std::sin(roll);
    const float h = size * 0.5f;
    // Inner and lower leaves get less sky: darker.
    const float sky = (0.55f + 0.45f * depth) * (0.78f + 0.22f * std::clamp(rel.y * 0.5f + 0.5f, 0.0f, 1.0f));
    const glm::vec3 shade = glm::normalize(glm::mix(facing, out, 0.7f));
    card(mb, at, r2 * h, u2 * h, cell, shade, tint * sky * rng.range(0.9f, 1.08f), layer);
}

void branch(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float r0, float r1, int sides, const glm::vec3& bend)
{
    const glm::vec3 mid = (a + b) * 0.5f + bend;
    const glm::vec3 d = glm::normalize(b - a);
    glm::vec3 sa = glm::cross(d, glm::vec3(0, 1, 0));
    if (glm::length(sa) < 1e-3f)
        sa = glm::cross(d, glm::vec3(1, 0, 0));
    sa = glm::normalize(sa);
    const glm::vec3 sb = glm::normalize(glm::cross(d, sa));
    const glm::vec3 c(1.0f);
    mb.loft({{a, r0, r0, c}, {mid, (r0 + r1) * 0.5f, (r0 + r1) * 0.5f, c}, {b, r1, r1, c}}, sa, sb, sides,
            Material::Plain, false, true);
}

// A twig: one straight, three-sided segment (no bend: half the triangles of branch()).
void twig(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float r0, float r1)
{
    const glm::vec3 d = glm::normalize(b - a);
    glm::vec3 sa = glm::cross(d, glm::vec3(0, 1, 0));
    if (glm::length(sa) < 1e-3f)
        sa = glm::cross(d, glm::vec3(1, 0, 0));
    sa = glm::normalize(sa);
    const glm::vec3 sb = glm::normalize(glm::cross(d, sa));
    const glm::vec3 c(1.0f);
    mb.loft({{a, r0, r0, c}, {b, r1, r1, c}}, sa, sb, 3, Material::Plain, false, true);
}

} // namespace

// ---- Spring S9: the blossom atlas ----------------------------------------------------
//
// Same layout as the leaf atlas, painted near-white so each tree's tint
// gives its colour (Callery pear and serviceberry white, crabapple pink,
// redbud magenta):
//   0 dense blossom: umbels of five-petalled flowers on short spurs
//   1 redbud: tiny pea-flowers crowded right along bare twigs
//   2 late bloom: thinner blossom among the first fresh leaves
//   3 dense blossom, another arrangement (so neighbours differ)

// One five-petalled flower facing the viewer at `c`, petals `r` px long.
void flower(Canvas& cv, glm::vec2 c, float r, float spin, glm::vec3 petal, glm::ivec2 lo, glm::ivec2 hi, Random& rng)
{
    for (int k = 0; k < 5; ++k) {
        const float a = spin + float(k) * (2.0f * kPi / 5.0f) + rng.range(-0.15f, 0.15f);
        const glm::vec2 dir(std::cos(a), std::sin(a));
        // A rounded petal: an oval from the centre out, the tip notched a little.
        const float len = r * rng.range(0.85f, 1.1f);
        const glm::vec3 col = petal * rng.range(0.9f, 1.04f);
        leaf(cv, c + dir * 0.5f, dir, len, len * 0.78f, col, dir * 0.45f, lo, hi);
    }
    // The heart: a green-yellow eye ringed with stamens (dark-tipped on pear).
    const int R = int(r * 0.32f) + 1;
    for (int y = -R; y <= R; ++y)
        for (int x = -R; x <= R; ++x) {
            const float d = std::sqrt(float(x * x + y * y));
            if (d > float(R))
                continue;
            cv.put(int(c.x) + x, int(c.y) + y, 1.0f, glm::vec3(0.55f, 0.6f, 0.25f), glm::vec2(0.0f));
        }
    for (int k = 0; k < 9; ++k) {
        const float a = float(k) * 0.698f + spin;
        const glm::vec2 q = c + glm::vec2(std::cos(a), std::sin(a)) * (r * 0.42f);
        if (q.x >= float(lo.x) && q.y >= float(lo.y) && q.x <= float(hi.x) && q.y <= float(hi.y))
            cv.put(int(q.x), int(q.y), 1.0f, glm::vec3(0.35f, 0.22f, 0.25f), glm::vec2(0.0f));
    }
}

void blossomCluster(Canvas& cv, glm::ivec2 cell, uint64_t seed, float flowerR, int umbels, int leaves, bool alongTwigs)
{
    Random rng(seed);
    const glm::ivec2 lo = cell * kCell + 4, hi = cell * kCell + kCell - 5;
    const glm::vec2 c = glm::vec2(cell * kCell) + glm::vec2(kCell * 0.5f);
    const glm::vec3 bark(0.2f, 0.15f, 0.12f);
    const glm::vec3 white(0.94f, 0.93f, 0.9f);
    const glm::vec3 fresh(0.2f, 0.34f, 0.08f);
    const glm::vec2 root = c + glm::vec2(0.0f, kCell * 0.47f);
    std::vector<std::pair<glm::vec2, glm::vec2>> twigs;
    for (int i = 0; i < 7; ++i) {
        const float a = -kPi * 0.5f + rng.range(-1.1f, 1.1f);
        const glm::vec2 tip = c + glm::vec2(std::cos(a), std::sin(a)) * rng.range(0.28f, 0.44f) * float(kCell);
        twigs.push_back({root, tip});
        twig(cv, root, tip, rng.range(2.5f, 4.5f), bark, lo, hi);
    }
    // A few fresh leaves, under the flowers.
    for (int i = 0; i < leaves; ++i) {
        const auto& t = twigs[size_t(rng.range(0, int(twigs.size()) - 1))];
        const glm::vec2 p = glm::mix(t.first, t.second, rng.range(0.4f, 1.0f));
        const glm::vec2 dir = glm::vec2(rng.range(-1.0f, 1.0f), rng.range(-1.0f, 0.4f));
        const float len = rng.range(22.0f, 34.0f);
        leaf(cv, p, glm::length(dir) > 0.1f ? dir : glm::vec2(0.0f, -1.0f), len, len * 0.55f, fresh * rng.range(0.8f, 1.2f),
             glm::vec2(rng.range(-0.4f, 0.4f), rng.range(-0.4f, 0.4f)), lo, hi);
    }
    if (alongTwigs) {
        // Redbud: the flowers burst straight from the old wood, in tight knots.
        for (const auto& t : twigs) {
            const float len = glm::length(t.second - t.first);
            const int n = int(len / (flowerR * 1.1f));
            for (int k = 0; k < n; ++k) {
                const glm::vec2 p = glm::mix(t.first, t.second, (float(k) + rng.unit()) / float(n)) +
                                    glm::vec2(rng.range(-1.0f, 1.0f), rng.range(-1.0f, 1.0f)) * flowerR * 0.6f;
                for (int f = 0; f < 3; ++f)
                    flower(cv, p + glm::vec2(rng.range(-1.0f, 1.0f), rng.range(-1.0f, 1.0f)) * flowerR * 0.9f, flowerR * rng.range(0.8f, 1.1f),
                           rng.range(0.0f, 6.28f), white, lo, hi, rng);
            }
        }
        return;
    }
    // Umbels: 4-7 flowers on short stalks from one spur, all over the crown's surface.
    const float R = kCell * 0.45f;
    for (int i = 0; i < umbels; ++i) {
        const float ang = rng.range(0.0f, 2.0f * kPi);
        const glm::vec2 spur = c + glm::vec2(std::cos(ang), std::sin(ang)) * R * std::pow(rng.unit(), 0.55f);
        const int n = rng.range(4, 7);
        for (int f = 0; f < n; ++f) {
            const float a = rng.range(0.0f, 2.0f * kPi);
            const glm::vec2 at = spur + glm::vec2(std::cos(a), std::sin(a)) * flowerR * rng.range(0.6f, 1.5f);
            twig(cv, spur, at, 1.2f, glm::vec3(0.3f, 0.36f, 0.18f), lo, hi);
            flower(cv, at, flowerR * rng.range(0.85f, 1.15f), rng.range(0.0f, 6.28f), white, lo, hi, rng);
        }
    }
}

redline::TextureLayerDesc blossomAtlas()
{
    Canvas cv;
    blossomCluster(cv, {0, 0}, 101, 13.0f, 95, 0, false);
    blossomCluster(cv, {1, 0}, 103, 6.0f, 0, 0, true);
    blossomCluster(cv, {0, 1}, 107, 12.0f, 42, 70, false);
    blossomCluster(cv, {1, 1}, 109, 11.0f, 120, 8, false);
    fillGaps(cv);
    redline::TextureLayerDesc d;
    d.name = "blossom_atlas";
    d.pixelsWidth = d.pixelsHeight = kAtlas;
    d.albedoPixels = toBytes(cv, 0);
    d.normalPixels = toBytes(cv, 1);
    d.armPixels = toBytes(cv, 2);
    d.tileMetres = 1.0f;
    d.normalStrength = 0.6f;
    d.flatColor = {0.85f, 0.84f, 0.82f};
    d.flatRoughness = 0.7f;
    return d;
}

redline::TextureLayerDesc leafAtlas()
{
    Canvas cv;
    broadCluster(cv, {0, 0}, 11, glm::vec3(0.10f, 0.22f, 0.045f), 46.0f, 260);
    broadCluster(cv, {1, 0}, 23, glm::vec3(0.065f, 0.15f, 0.04f), 52.0f, 230);
    needleCluster(cv, {0, 1}, 37);
    broadCluster(cv, {1, 1}, 41, glm::vec3(0.08f, 0.18f, 0.05f), 26.0f, 900);
    fillGaps(cv);
    redline::TextureLayerDesc d;
    d.name = "leaf_atlas";
    d.pixelsWidth = d.pixelsHeight = kAtlas;
    d.albedoPixels = toBytes(cv, 0);
    d.normalPixels = toBytes(cv, 1);
    d.armPixels = toBytes(cv, 2);
    d.tileMetres = 1.0f; // cards use the atlas's own UVs
    d.normalStrength = 0.8f;
    d.flatColor = {0.2f, 0.35f, 0.12f};
    d.flatRoughness = 0.6f;
    return d;
}

namespace {
std::atomic<int> g_streetTreeMonth{0};
} // namespace

void setStreetTreeMonth(int month) { g_streetTreeMonth.store(std::clamp(month, 0, 12)); }
int streetTreeMonth() { return g_streetTreeMonth.load(); }

int streetTreePhase(int m)
{
    // Shy Town's street trees (honey locust, linden, maples, elm, pear):
    // leaf-out late April, colour mid October, bare by late November.
    if (m <= 0) return 0;
    if (m == 12 || m <= 3) return 5;
    if (m == 4) return 1;
    if (m == 9) return 2;
    if (m == 10) return 3;
    if (m == 11) return 4;
    return 0;
}

namespace {
struct Blossom {
    float share = 0.0f;       // of the crown's cards that are flowers
    glm::vec3 tint{1.0f};
    int cell = 0;             // in the blossom atlas
};
Blossom blossomFor(uint64_t seed)
{
    Random r(seed ^ 0xB10550A1ull);
    const float kind = r.unit(), when = r.unit();
    Blossom b;
    if (kind < 0.18f) { // Callery pear
        b.tint = glm::vec3(1.02f, 1.0f, 0.96f);
        b.cell = when < 0.65f ? 0 : 2;
    } else if (kind < 0.30f) { // crabapple
        b.tint = when < 0.5f ? glm::vec3(1.05f, 0.62f, 0.75f) : glm::vec3(1.04f, 0.8f, 0.86f);
        b.cell = when < 0.6f ? 3 : 2;
    } else if (kind < 0.36f) { // redbud
        b.tint = glm::vec3(0.86f, 0.42f, 0.78f);
        b.cell = 1;
    } else if (kind < 0.41f) { // serviceberry
        b.tint = glm::vec3(1.0f, 0.99f, 0.95f);
        b.cell = 2;
    } else {
        return b;
    }
    // Full bloom, or going over (petals falling among the new leaves).
    b.share = b.cell == 2 ? 0.45f + 0.2f * when : 0.75f + 0.2f * when;
    return b;
}
} // namespace

void broadleafTree(MeshBuilder& mb, glm::vec3 base, uint64_t seed, float size, bool far, bool sparse)
{
    Random rng(seed);
    const int phase = streetTreePhase(g_streetTreeMonth.load());
    // This tree's own season: how much of its crown it has, and its colour
    // (a street's trees turn at their own pace and each to its own colour).
    Random seasonRng(seed ^ 0x5EA50Aull);
    const float own = seasonRng.unit();
    float leafShare = 1.0f;
    glm::vec3 seasonTint(1.0f);
    switch (phase) {
    case 1: leafShare = 0.55f + 0.4f * own; seasonTint = {1.25f, 1.25f, 0.9f}; break; // fresh, still filling out
    case 2: seasonTint = glm::mix(glm::vec3(1.0f), glm::vec3(1.6f, 1.2f, 0.6f), 0.3f + 0.5f * own); break;
    case 3: {
        const glm::vec3 gold{3.6f, 1.75f, 0.35f}, orange{3.6f, 1.25f, 0.3f}, red{3.4f, 0.55f, 0.35f}, turning{1.6f, 1.2f, 0.6f};
        seasonTint = own < 0.45f ? gold : own < 0.7f ? orange : own < 0.85f ? red : turning;
        leafShare = 0.8f + 0.2f * seasonRng.unit();
        break;
    }
    case 4: leafShare = 0.08f + 0.3f * own; seasonTint = {1.9f, 0.95f, 0.6f}; break; // the last brown leaves
    default: break;
    }
    const bool bare = phase == 5;
    const Surfaces& s = surfaces();
    // Spring S9: April's flowering street trees. About two in five of Shy
    // Town's planted trees bloom: Callery pear (a cloud of white before its
    // leaves), crabapple (pink), redbud (magenta right along its twigs) and
    // serviceberry (white, airy). Each blooms its own week: some full, some
    // going over among their new leaves.
    const Blossom bloom = phase == 1 ? blossomFor(seed) : Blossom{};
    if (bloom.share > 0.0f)
        leafShare = std::max(leafShare, bloom.share + 0.15f);
    const float clear = rng.range(2.3f, 3.1f) * size;       // bare trunk under the crown
    const float R = rng.range(2.5f, 3.4f) * size;           // crown radius
    const int cell = rng.chance(0.65f) ? 0 : 1;
    const glm::vec3 tint = glm::vec3(1.0f) * rng.range(0.9f, 1.15f) *
                           glm::vec3(rng.range(0.92f, 1.08f), 1.0f, rng.range(0.85f, 1.05f));
    Crown crown{base + glm::vec3(rng.range(-0.3f, 0.3f), clear + R * 0.8f, rng.range(-0.3f, 0.3f)),
                glm::vec3(R, R * rng.range(0.8f, 0.95f), R)};
    const float trunkR = 0.13f + 0.06f * size;

    mb.texture = s.bark;
    if (far) {
        mb.cylinder(base, trunkR, clear + R * 0.5f, glm::vec3(1.0f), Material::Plain, 5, false, false);
        if (bare) {
            // Seen from far off, a winter tree is its trunk and a grey haze of
            // limbs: a few thin limbs reaching up and out.
            const glm::vec3 top = base + glm::vec3(0, clear, 0);
            for (int i = 0; i < 5; ++i) {
                const float a = float(i) * 2.39996f + rng.unit();
                const glm::vec3 d = glm::normalize(glm::vec3(std::cos(a), 1.1f, std::sin(a)));
                branch(mb, top, top + d * R * 1.3f, trunkR * 0.45f, 0.02f, 3, glm::vec3(0.0f));
            }
            mb.texture = -1;
            return;
        }
        mb.texture = -1;
        const int cards = std::max(3, int(14.0f * leafShare + 0.5f));
        for (int i = 0; i < cards; ++i) {
            const float y = 1.0f - 2.0f * (float(i) + 0.5f) / float(cards);
            const float rr = std::sqrt(std::max(0.0f, 1.0f - y * y));
            const float a = float(i) * 2.39996f + rng.unit();
            const glm::vec3 dir(std::cos(a) * rr, y, std::sin(a) * rr);
            if (bloom.share > 0.0f && seasonRng.chance(bloom.share))
                crownCard(mb, rng, crown, crown.centre + dir * crown.radii * 0.62f, R * 1.05f, bloom.cell, bloom.tint, s.blossoms);
            else
                crownCard(mb, rng, crown, crown.centre + dir * crown.radii * 0.62f, R * 1.05f, cell, tint * seasonTint, s.leaves);
        }
        return;
    }

    // Trunk: flares at the foot, tapers, leans a little, and carries on up
    // into the crown as a leader.
    const glm::vec3 lean(rng.range(-0.15f, 0.15f), 0.0f, rng.range(-0.15f, 0.15f));
    const glm::vec3 top = base + glm::vec3(0, clear, 0) + lean;
    const glm::vec3 white(1.0f);
    mb.loft({{base - glm::vec3(0, 0.1f, 0), trunkR * 1.45f, trunkR * 1.45f, white},
             {base + glm::vec3(0, 0.35f, 0), trunkR * 1.05f, trunkR * 1.05f, white},
             {top, trunkR * 0.85f, trunkR * 0.85f, white},
             {crown.centre + glm::vec3(0, R * 0.55f, 0) + lean, 0.04f, 0.04f, white}},
            {1, 0, 0}, {0, 0, -1}, 8, Material::Plain, false, true);

    // Limbs out of the top of the trunk, each forking into branches; leaf
    // clusters at the branch ends and along the outer part of the limbs.
    std::vector<glm::vec3> tips;
    const int limbs = rng.range(5, 7);
    const float spin = rng.range(0.0f, 2.0f * kPi);
    for (int i = 0; i < limbs; ++i) {
        const float a = spin + 2.0f * kPi * (float(i) + rng.range(-0.25f, 0.25f)) / float(limbs);
        const float h = rng.range(0.0f, 0.75f) * R;
        const glm::vec3 from = top + glm::vec3(0, h * 0.6f, 0);
        const glm::vec3 dir = glm::normalize(glm::vec3(std::cos(a), rng.range(0.55f, 1.2f), std::sin(a)));
        const float len = R * rng.range(0.75f, 1.0f);
        const glm::vec3 to = from + dir * len;
        const float r0 = trunkR * rng.range(0.45f, 0.6f);
        branch(mb, from, to, r0, r0 * 0.3f, 6, glm::vec3(0, -0.12f * len, 0));
        tips.push_back(to);
        for (int k = 0; k < 2; ++k) {
            const glm::vec3 at = glm::mix(from, to, rng.range(0.4f, 0.75f));
            const float b = a + (k == 0 ? 1.0f : -1.0f) * rng.range(0.5f, 1.1f);
            const glm::vec3 d2 = glm::normalize(glm::vec3(std::cos(b), rng.range(0.2f, 0.9f), std::sin(b)));
            const glm::vec3 t2 = at + d2 * len * rng.range(0.35f, 0.55f);
            branch(mb, at, t2, r0 * 0.4f, r0 * 0.15f, 4, glm::vec3(0, -0.05f * len, 0));
            tips.push_back(t2);
        }
    }
    if (bare) {
        // Winter: no leaves, so the branching shows. Each branch end splits
        // into a spray of twigs reaching up and out (the fine, grey crown of a
        // bare street tree against the sky).
        for (const glm::vec3& t : tips) {
            const glm::vec3 out = glm::normalize(glm::vec3(t.x - crown.centre.x, std::max(t.y - crown.centre.y, 0.0f) + 0.6f * R,
                                                           t.z - crown.centre.z) + glm::vec3(0.0f, 0.01f, 0.0f));
            // (Twigs are single three-sided segments: a winter crown must cost
            // no more triangles than the leaf cards it replaces.)
            for (int k = 0; k < 3; ++k) {
                const glm::vec3 d = glm::normalize(out + glm::vec3(rng.range(-0.7f, 0.7f), rng.range(-0.1f, 0.8f), rng.range(-0.7f, 0.7f)));
                const float len = R * rng.range(0.25f, 0.45f);
                const glm::vec3 e = t + d * len;
                twig(mb, t, e, trunkR * 0.07f, 0.008f);
                if (k == 0) { // and a finer fork off it
                    const glm::vec3 d2 = glm::normalize(d + glm::vec3(rng.range(-0.6f, 0.6f), rng.range(0.0f, 0.5f), rng.range(-0.6f, 0.6f)));
                    const glm::vec3 m = glm::mix(t, e, 0.5f);
                    twig(mb, m, m + d2 * len * 0.55f, trunkR * 0.04f, 0.006f);
                }
            }
        }
        mb.texture = -1;
        return;
    }
    mb.texture = -1;

    const float cardSize = rng.range(1.05f, 1.35f) * std::sqrt(size);
    for (const glm::vec3& t : tips)
        for (int k = 0; k < 3; ++k) {
            const glm::vec3 at = t + glm::vec3(rng.range(-0.5f, 0.5f), rng.range(-0.3f, 0.5f), rng.range(-0.5f, 0.5f));
            if (leafShare < 1.0f && !seasonRng.chance(leafShare))
                continue;
            if (bloom.share > 0.0f && seasonRng.chance(bloom.share))
                crownCard(mb, rng, crown, at, cardSize, bloom.cell, bloom.tint, s.blossoms);
            else
                crownCard(mb, rng, crown, at, cardSize, cell, tint * seasonTint, s.leaves);
        }
    // Fill the rest of the crown's shell (most cards near the surface).
    const int fill = int((sparse ? 45.0f : 95.0f) * size * size);
    for (int i = 0; i < fill; ++i) {
        glm::vec3 d(rng.range(-1.0f, 1.0f), rng.range(-1.0f, 1.0f), rng.range(-1.0f, 1.0f));
        if (glm::length(d) > 1.0f || glm::length(d) < 0.05f) {
            --i;
            continue;
        }
        d = glm::normalize(d) * std::pow(rng.range(0.25f, 1.0f), 0.45f);
        if (d.y < -0.55f) // flatter underneath
            d.y *= 0.6f;
        if (leafShare < 1.0f && !seasonRng.chance(leafShare))
            continue;
        if (bloom.share > 0.0f && seasonRng.chance(bloom.share))
            crownCard(mb, rng, crown, crown.centre + d * crown.radii * 0.88f, cardSize, bloom.cell, bloom.tint, s.blossoms);
        else
            crownCard(mb, rng, crown, crown.centre + d * crown.radii * 0.88f, cardSize, cell, tint * seasonTint, s.leaves);
    }
}

void coniferTree(MeshBuilder& mb, glm::vec3 base, float height, uint64_t seed, bool far)
{
    Random rng(seed);
    const Surfaces& s = surfaces();
    const float R = height * rng.range(0.19f, 0.25f);
    const float trunkR = 0.08f + height * 0.012f;
    const glm::vec3 white(1.0f);
    const glm::vec3 tint = glm::vec3(1.0f) * rng.range(0.85f, 1.15f);
    mb.texture = s.pineBark;
    if (far) {
        mb.cylinder(base, trunkR, height * 0.4f, white, Material::Plain, 4, false, false);
        mb.texture = -1;
        // A few big sprays around a cone.
        const int tiers = 4;
        for (int t = 0; t < tiers; ++t) {
            const float y = height * (0.2f + 0.19f * float(t));
            const float rr = R * (1.0f - 0.22f * float(t));
            for (int k = 0; k < 4; ++k) {
                const float a = float(k) * kPi * 0.5f + float(t) * 0.7f;
                const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
                const glm::vec3 side(-out.z, 0.0f, out.x);
                const glm::vec3 c = base + glm::vec3(0, y, 0) + out * rr * 0.45f;
                const glm::vec3 shade = glm::normalize(out + glm::vec3(0, 0.6f, 0));
                card(mb, c, side * rr * 0.6f, (out * 0.55f - glm::vec3(0, 0.75f, 0)) * rr * 0.75f * -1.0f, 2, shade,
                     tint * (0.7f + 0.1f * float(t)), s.leaves);
            }
        }
        return;
    }
    mb.loft({{base - glm::vec3(0, 0.1f, 0), trunkR * 1.4f, trunkR * 1.4f, white},
             {base + glm::vec3(0, 0.4f, 0), trunkR, trunkR, white},
             {base + glm::vec3(0, height, 0), 0.02f, 0.02f, white}},
            {1, 0, 0}, {0, 0, -1}, 7, Material::Plain, false, true);

    // Whorls of branches, longest at the bottom, each one a slightly drooping
    // branch carrying needle sprays along its length.
    const float y0 = height * rng.range(0.12f, 0.2f);
    const float step = std::max(0.6f, height * 0.06f);
    int whorl = 0;
    for (float y = y0; y < height * 0.97f; y += step * rng.range(0.85f, 1.15f), ++whorl) {
        const float t = (y - y0) / (height - y0);
        const float len = R * std::pow(1.0f - t, 0.85f) + 0.35f;
        const int n = t > 0.8f ? 3 : rng.range(4, 6);
        const float spin = rng.range(0.0f, 2.0f * kPi);
        for (int k = 0; k < n; ++k) {
            const float a = spin + 2.0f * kPi * float(k) / float(n) + rng.range(-0.3f, 0.3f);
            const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
            const glm::vec3 side(-out.z, 0.0f, out.x);
            const glm::vec3 from = base + glm::vec3(0, y, 0);
            const float droop = rng.range(0.15f, 0.35f) * len * (1.0f - t * 0.6f);
            const glm::vec3 to = from + out * len + glm::vec3(0, -droop + 0.1f * len * t, 0);
            mb.texture = s.pineBark;
            if (len > 0.8f)
                branch(mb, from, to, trunkR * 0.3f, 0.01f, 3, glm::vec3(0, 0.08f * len, 0));
            mb.texture = -1;
            // Sprays: one lying along the branch, one across it (for volume).
            const glm::vec3 mid = (from + to) * 0.5f + glm::vec3(0, 0.05f * len, 0);
            const glm::vec3 along = (to - from) * 0.55f;
            const float w = std::max(0.35f, len * 0.42f);
            const glm::vec3 shadeN = glm::normalize(out * 0.8f + glm::vec3(0, 0.7f + t * 0.3f, 0));
            const glm::vec3 col = tint * (0.62f + 0.38f * std::clamp(0.3f + t, 0.0f, 1.0f)) * rng.range(0.9f, 1.1f);
            card(mb, mid, side * w * 0.5f, along, 2, shadeN, col, s.leaves);
            card(mb, mid + glm::vec3(0, 0.05f, 0), glm::vec3(0, w * 0.4f, 0), along * 0.9f, 2, shadeN, col * 0.92f, s.leaves);
        }
    }
    // The leader at the top.
    const glm::vec3 apex = base + glm::vec3(0, height, 0);
    card(mb, apex - glm::vec3(0, 0.45f, 0), glm::vec3(0.25f, 0, 0), glm::vec3(0, 0.55f, 0), 2, glm::vec3(0, 1, 0), tint * 0.95f, s.leaves);
    card(mb, apex - glm::vec3(0, 0.45f, 0), glm::vec3(0, 0, 0.25f), glm::vec3(0, 0.55f, 0), 2, glm::vec3(0, 1, 0), tint * 0.95f, s.leaves);
}

namespace {

// The crown's width at a height inside it (y: -1 bottom .. 1 top).
float crownWidthAt(const SpeciesLook& L, float y)
{
    return std::clamp(1.0f + L.crownFlare * y, 0.35f, 1.7f);
}

void trunkTexture(MeshBuilder& mb, const SpeciesLook& L)
{
    mb.texture = L.paleBark ? -1 : (L.pineBark ? surfaces().pineBark : surfaces().bark);
}

glm::vec3 barkColour(const SpeciesLook& L)
{
    return L.paleBark ? glm::vec3(0.86f, 0.85f, 0.80f) : L.barkTint;
}

// Birch: dark, horizontal marks on the white bark, and black wedges under the limbs.
void birchMarks(MeshBuilder& mb, Random& rng, glm::vec3 base, float radius, float height)
{
    const int marks = int(height * 2.2f);
    for (int i = 0; i < marks; ++i) {
        const float y = rng.range(0.2f, height);
        const float a = rng.range(0.0f, 6.2831853f);
        const float w = radius * rng.range(0.5f, 1.4f), h = rng.range(0.015f, 0.05f);
        const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
        const glm::vec3 side(-out.z, 0.0f, out.x);
        const glm::vec3 c = base + glm::vec3(0, y, 0) + out * (radius * (1.0f - 0.25f * y / height) + 0.004f);
        mb.quad(c - side * w - glm::vec3(0, h, 0), c + side * w - glm::vec3(0, h, 0), c + side * w + glm::vec3(0, h, 0),
                c - side * w + glm::vec3(0, h, 0), glm::vec3(0.08f, 0.07f, 0.06f), Material::Plain);
    }
}

glm::vec3 leafColour(const SpeciesLook& L, Random& rng)
{
    return glm::mix(L.leafTint, L.leafTint2, rng.unit()) * rng.range(0.9f, 1.1f);
}

// Red mangrove: stilt roots arching out of the trunk (and the low limbs)
// down into the mud all round, the tree standing on them over the water.
void propRoots(MeshBuilder& mb, Random& rng, glm::vec3 base, const SpeciesLook& L, float trunkR, float clear, int lod)
{
    const int n = lod == 0 ? L.propRoots : std::max(L.propRoots / 3, 3);
    trunkTexture(mb, L);
    for (int i = 0; i < n; ++i) {
        const float a = 6.2831853f * (float(i) + rng.range(-0.3f, 0.3f)) / float(n);
        const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
        const float y = rng.range(0.4f, std::max(0.6f, std::min(clear * 1.1f, 2.4f)));
        const glm::vec3 from = base + glm::vec3(0, y, 0) + out * trunkR * 0.7f;
        const float reach = rng.range(0.9f, 1.6f) * (0.8f + y * 0.6f);
        const glm::vec3 to = base + out * reach + glm::vec3(rng.range(-0.3f, 0.3f), -0.35f, rng.range(-0.3f, 0.3f));
        const float len = glm::length(to - from);
        const float r0 = std::max(0.025f, trunkR * rng.range(0.22f, 0.32f));
        branch(mb, from, to, r0, r0 * 0.8f, lod == 0 ? 5 : 3, out * len * 0.18f + glm::vec3(0, len * 0.28f, 0));
        // Older roots fork near the mud.
        if (lod == 0 && rng.chance(0.45f)) {
            const glm::vec3 at = glm::mix(from, to, 0.6f) + glm::vec3(0, len * 0.12f, 0);
            const float b = a + rng.range(-0.7f, 0.7f);
            const glm::vec3 to2 = base + glm::vec3(std::cos(b), 0.0f, std::sin(b)) * (reach + rng.range(0.3f, 0.9f)) + glm::vec3(0, -0.35f, 0);
            branch(mb, at, to2, r0 * 0.7f, r0 * 0.55f, 4, glm::vec3(0, glm::length(to2 - at) * 0.2f, 0));
        }
    }
    mb.texture = -1;
}

void broadleafSpecies(MeshBuilder& mb, glm::vec3 base, const SpeciesLook& L, uint64_t seed, int lod)
{
    Random rng(seed);
    const Surfaces& s = surfaces();
    const float H = L.height * rng.range(0.92f, 1.06f);
    const float clear = H * L.clearTrunk * rng.range(0.88f, 1.12f);
    const float Rv = std::max(0.8f, (H - clear) * 0.5f);
    const float R = H * L.crownWidth * rng.range(0.9f, 1.1f);
    const glm::vec3 lean(rng.range(-1.0f, 1.0f) * L.lean, 0.0f, rng.range(-1.0f, 1.0f) * L.lean);
    const Crown crown{base + lean + glm::vec3(0, clear + Rv, 0), glm::vec3(R, Rv, R)};
    const float trunkR = (0.10f + 0.016f * H) * L.trunkGirth;
    const glm::vec3 bark = barkColour(L);

    if (L.propRoots > 0) {
        Random roots(seed ^ 0x5007ULL);
        propRoots(mb, roots, base, L, trunkR, clear, lod);
    }
    if (lod >= 1) {
        trunkTexture(mb, L);
        mb.cylinder(base, trunkR, clear + Rv * 0.6f, bark, Material::Plain, 5, false, false);
        mb.texture = -1;
        if (L.bare) {
            // Bare far off: a few big limbs holding the crown's outline.
            trunkTexture(mb, L);
            for (int i = 0; i < 4; ++i) {
                const float a = float(i) * 1.5708f + rng.unit();
                const glm::vec3 from = base + lean * 0.5f + glm::vec3(0, clear, 0);
                const glm::vec3 to = crown.centre + glm::vec3(std::cos(a) * R * 0.8f, Rv * 0.5f, std::sin(a) * R * 0.8f);
                branch(mb, from, to, trunkR * 0.5f, trunkR * 0.15f, 4, glm::vec3(0));
            }
            mb.texture = -1;
            return;
        }
        // (A tree that has dropped most of its leaves keeps only its share of them.)
        const int cards = std::max(2, int((14.0f + 4.0f * L.density * std::min(R / 3.0f, 2.0f)) * L.leafShare + 0.5f));
        if (L.leafShare < 0.5f) { // the bare limbs show through what's left
            trunkTexture(mb, L);
            for (int i = 0; i < 4; ++i) {
                const float a = float(i) * 1.5708f + rng.unit();
                const glm::vec3 from = base + lean * 0.5f + glm::vec3(0, clear, 0);
                const glm::vec3 to = crown.centre + glm::vec3(std::cos(a) * R * 0.8f, Rv * 0.5f, std::sin(a) * R * 0.8f);
                branch(mb, from, to, trunkR * 0.5f, trunkR * 0.15f, 4, glm::vec3(0));
            }
            mb.texture = -1;
        }
        for (int i = 0; i < cards; ++i) {
            const float y = 1.0f - 2.0f * (float(i) + 0.5f) / float(cards);
            const float rr = std::sqrt(std::max(0.0f, 1.0f - y * y)) * crownWidthAt(L, y);
            const float a = float(i) * 2.39996f + rng.unit();
            const glm::vec3 dir(std::cos(a) * rr, y, std::sin(a) * rr);
            crownCard(mb, rng, crown, crown.centre + dir * crown.radii * 0.62f, std::max(R, Rv) * (L.leafShare < 0.5f ? 0.55f : 1.05f), L.leafCell,
                      leafColour(L, rng), s.leaves);
        }
        return;
    }

    // The trunk: flares at the foot and carries on up as a leader (strongly
    // for single-stemmed trees, a stub for trees that fork into big limbs).
    trunkTexture(mb, L);
    const glm::vec3 fork = base + lean * (clear / (clear + Rv)) + glm::vec3(0, clear, 0);
    const glm::vec3 top = crown.centre + glm::vec3(0, Rv * (0.2f + 0.75f * L.leader), 0);
    mb.loft({{base - glm::vec3(0, 0.1f, 0), trunkR * 1.5f, trunkR * 1.5f, bark},
             {base + glm::vec3(0, 0.4f, 0), trunkR * 1.05f, trunkR * 1.05f, bark},
             {fork, trunkR * 0.85f, trunkR * 0.85f, bark},
             {top, 0.03f + trunkR * 0.25f * (1.0f - L.leader), 0.03f, bark}},
            {1, 0, 0}, {0, 0, -1}, 8, Material::Plain, false, true);
    if (L.paleBark) {
        mb.texture = -1;
        birchMarks(mb, rng, base, trunkR, clear + Rv);
        trunkTexture(mb, L);
    }

    std::vector<glm::vec3> tips;
    const float spin = rng.range(0.0f, 6.2831853f);
    for (int i = 0; i < L.limbs; ++i) {
        const float a = spin + 6.2831853f * (float(i) + rng.range(-0.25f, 0.25f)) / float(L.limbs);
        // Single-stemmed trees: limbs all the way up the leader. Forking trees: from the fork.
        const float up = L.leader > 0.5f ? rng.range(0.0f, 1.0f) : rng.range(0.0f, 0.25f);
        const glm::vec3 from = glm::mix(fork, top, up * 0.85f);
        const float yIn = std::clamp((from.y - crown.centre.y) / Rv, -1.0f, 1.0f);
        const glm::vec3 dir = glm::normalize(glm::vec3(std::cos(a), L.limbRise * rng.range(0.7f, 1.3f), std::sin(a)));
        const float reach = R * crownWidthAt(L, std::min(yIn + 0.4f, 1.0f)) * rng.range(0.7f, 0.95f);
        const float len = reach / std::max(std::sqrt(dir.x * dir.x + dir.z * dir.z), 0.3f);
        glm::vec3 to = from + dir * len;
        to.y = std::min(to.y, crown.centre.y + Rv * 0.92f);
        const float r0 = trunkR * (L.leader > 0.5f ? rng.range(0.3f, 0.45f) : rng.range(0.5f, 0.65f));
        branch(mb, from, to, r0, r0 * 0.3f, 6, glm::vec3(0, -0.1f * len * (1.0f - L.limbRise * 0.4f), 0));
        tips.push_back(to);
        const int subs = L.bare ? 4 : 2;
        for (int k = 0; k < subs; ++k) {
            const glm::vec3 at = glm::mix(from, to, rng.range(0.35f, 0.8f));
            const float b = a + (k % 2 == 0 ? 1.0f : -1.0f) * rng.range(0.4f, 1.1f);
            const glm::vec3 d2 = glm::normalize(glm::vec3(std::cos(b), rng.range(0.1f, 0.9f) * L.limbRise + 0.1f, std::sin(b)));
            const glm::vec3 t2 = at + d2 * len * rng.range(0.3f, 0.5f);
            branch(mb, at, t2, r0 * 0.4f, r0 * 0.12f, 4, glm::vec3(0, -0.04f * len, 0));
            tips.push_back(t2);
        }
    }
    if (L.bare) {
        // Winter: a fine net of twigs at the ends instead of leaves.
        for (const glm::vec3& t : tips)
            for (int k = 0; k < 3; ++k) {
                const glm::vec3 d = glm::normalize(glm::vec3(rng.range(-1.0f, 1.0f), rng.range(0.2f, 1.0f), rng.range(-1.0f, 1.0f)));
                branch(mb, t, t + d * rng.range(0.6f, 1.4f), 0.025f, 0.006f, 3, glm::vec3(0));
            }
        mb.texture = -1;
        return;
    }
    mb.texture = -1;

    const float cardSize = L.cardSize * rng.range(0.9f, 1.12f) * std::sqrt(std::max(R, 1.0f) / 3.0f);
    for (const glm::vec3& t : tips)
        for (int k = 0; k < 3; ++k) {
            if (!rng.chance(L.leafShare))
                continue;
            crownCard(mb, rng, crown, t + glm::vec3(rng.range(-0.6f, 0.6f), rng.range(-0.3f, 0.5f), rng.range(-0.6f, 0.6f)),
                      cardSize, L.leafCell, leafColour(L, rng), s.leaves);
        }
    const int fill = int(95.0f * L.density * L.leafShare * (R / 3.0f) * (R / 3.0f) * std::clamp(Rv / R, 0.6f, 1.6f));
    for (int i = 0, tries = 0; i < fill && tries < fill * 4; ++tries) {
        glm::vec3 d(rng.range(-1.0f, 1.0f), rng.range(-1.0f, 1.0f), rng.range(-1.0f, 1.0f));
        if (glm::length(d) > 1.0f || glm::length(d) < 0.05f)
            continue;
        ++i;
        d = glm::normalize(d) * std::pow(rng.range(0.25f, 1.0f), 0.45f);
        if (d.y < -0.55f)
            d.y *= 0.6f; // flatter underneath
        const float w = crownWidthAt(L, d.y);
        crownCard(mb, rng, crown, crown.centre + glm::vec3(d.x * w, d.y, d.z * w) * crown.radii * 0.9f, cardSize, L.leafCell,
                  leafColour(L, rng), s.leaves);
    }
}

// How far a conifer's branches reach at a height (t: 0 bottom of the crown .. 1 the top).
float coniferReach(const SpeciesLook& L, float t)
{
    const float spire = std::pow(std::max(1.0f - t, 0.0f), 0.85f);
    const float round = std::pow(std::max(1.0f - t * t * t, 0.0f), 0.5f) * (0.75f + 0.25f * (1.0f - t));
    return glm::mix(spire, round, L.topRound);
}

void coniferSpecies(MeshBuilder& mb, glm::vec3 base, const SpeciesLook& L, uint64_t seed, int lod)
{
    Random rng(seed);
    const Surfaces& s = surfaces();
    const float H = L.height * rng.range(0.92f, 1.06f);
    const float R = H * L.coniferWidth * rng.range(0.88f, 1.12f);
    const float trunkR = (0.08f + H * 0.012f) * L.trunkGirth;
    const glm::vec3 bark = barkColour(L);
    const glm::vec3 needles = L.leafTint * L.sprayDark * rng.range(0.88f, 1.12f);
    const float y0 = std::max(H * rng.range(0.1f, 0.18f), H * L.coniferClear * rng.range(0.85f, 1.1f));

    if (lod == 2) {
        // Two or three jagged tiers: a spiky outline in a few dozen triangles.
        const int tiers = L.topRound > 0.5f ? 3 : 2;
        for (int t = 0; t < tiers; ++t) {
            const float u0 = float(t) / float(tiers), u1 = float(t + 1) / float(tiers);
            const float ya = y0 + (H - y0) * u0 * 0.85f, yb = y0 + (H - y0) * std::min(u1 + 0.25f, 1.0f);
            const float rr = R * coniferReach(L, u0) * rng.range(0.9f, 1.05f);
            // Untextured: the leaf atlas's needle green times the species' tint.
            const glm::vec3 col = glm::vec3(0.13f, 0.23f, 0.12f) * needles * (0.8f + 0.2f * u0);
            const uint32_t apex = mb.vertex({base + glm::vec3(0, yb, 0), {0, 1, 0}, col, float(Material::Foliage)});
            const int n = 7;
            uint32_t first = 0;
            for (int i = 0; i < n; ++i) {
                const float a = 6.2831853f * float(i) / float(n) + float(t) * 0.4f;
                const glm::vec3 radial(std::cos(a), 0.0f, std::sin(a));
                const uint32_t v = mb.vertex({base + radial * rr * rng.range(0.85f, 1.1f) + glm::vec3(0, ya - rr * L.droop * 0.5f, 0),
                                              glm::normalize(radial + glm::vec3(0, 0.7f, 0)), col * 0.8f, float(Material::Foliage)});
                if (i == 0)
                    first = v;
                else
                    mb.addTriangle(apex, v, v - 1);
            }
            mb.addTriangle(apex, first, first + uint32_t(n - 1));
        }
        return;
    }

    trunkTexture(mb, L);
    if (lod == 1) {
        mb.cylinder(base, trunkR, H * 0.45f, bark, Material::Plain, 4, false, false);
        mb.texture = -1;
        const int tiers = 5;
        for (int t = 0; t < tiers; ++t) {
            const float u = (float(t) + 0.3f) / float(tiers);
            const float y = y0 + (H - y0) * u * 0.92f;
            const float rr = std::max(R * coniferReach(L, u), 0.4f);
            for (int k = 0; k < 4; ++k) {
                const float a = float(k) * 1.5708f + float(t) * 0.7f;
                const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
                const glm::vec3 side(-out.z, 0.0f, out.x);
                const glm::vec3 c = base + glm::vec3(0, y - rr * L.droop * 0.4f, 0) + out * rr * 0.45f;
                const glm::vec3 shade = glm::normalize(out + glm::vec3(0, 0.6f, 0));
                card(mb, c, side * rr * 0.62f, (glm::vec3(0, 0.75f, 0) - out * 0.55f) * rr * 0.75f, L.leafCell, shade,
                     needles * (0.72f + 0.12f * u), s.leaves);
            }
        }
        return;
    }

    mb.loft({{base - glm::vec3(0, 0.1f, 0), trunkR * 1.4f, trunkR * 1.4f, bark},
             {base + glm::vec3(0, 0.4f, 0), trunkR, trunkR, bark},
             {base + glm::vec3(0, H, 0), 0.02f, 0.02f, bark}},
            {1, 0, 0}, {0, 0, -1}, 7, Material::Plain, false, true);
    const float step = std::max(0.45f, H * L.whorlGap);
    for (float y = y0; y < H * 0.97f; y += step * rng.range(0.85f, 1.15f)) {
        const float t = (y - y0) / (H - y0);
        if (t > 0.1f && t < 0.85f && rng.chance(L.tierSkip))
            continue; // white pine: open gaps between its tiers
        const float len = R * coniferReach(L, t) + 0.3f;
        const int n = t > 0.8f ? 3 : rng.range(4, 6);
        const float spin = rng.range(0.0f, 6.2831853f);
        for (int k = 0; k < n; ++k) {
            const float a = spin + 6.2831853f * float(k) / float(n) + rng.range(-0.3f, 0.3f);
            const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
            const glm::vec3 side(-out.z, 0.0f, out.x);
            const glm::vec3 from = base + glm::vec3(0, y, 0);
            const float droop = rng.range(0.6f, 1.4f) * L.droop * len * (1.0f - t * 0.6f);
            const glm::vec3 to = from + out * len + glm::vec3(0, -droop + 0.1f * len * t, 0);
            trunkTexture(mb, L);
            if (len > 0.8f)
                branch(mb, from, to, trunkR * 0.3f, 0.01f, 3, glm::vec3(0, 0.08f * len, 0));
            mb.texture = -1;
            // Sprays along the branch: one lying flat, one across it, and on
            // long branches a second pair further out (fuller, less skeletal).
            const glm::vec3 shadeN = glm::normalize(out * 0.8f + glm::vec3(0, 0.7f + t * 0.3f, 0));
            const glm::vec3 col = needles * (0.62f + 0.38f * std::clamp(0.3f + t, 0.0f, 1.0f)) * rng.range(0.9f, 1.1f);
            const int sprays = len > 2.2f ? 2 : 1;
            for (int q = 0; q < sprays; ++q) {
                const float f0 = sprays == 1 ? 0.5f : (q == 0 ? 0.35f : 0.75f);
                const glm::vec3 mid = glm::mix(from, to, f0) + glm::vec3(0, 0.05f * len, 0);
                const glm::vec3 along = (to - from) * (0.6f / float(sprays));
                const float w = std::max(0.35f, len * L.sprayWidth);
                card(mb, mid, side * w * 0.5f, along, L.leafCell, shadeN, col, s.leaves);
                card(mb, mid + glm::vec3(0, 0.05f, 0), glm::vec3(0, w * 0.4f, 0), along * 0.9f, L.leafCell, shadeN, col * 0.92f, s.leaves);
            }
        }
    }
    const glm::vec3 apex = base + glm::vec3(0, H, 0);
    card(mb, apex - glm::vec3(0, 0.45f, 0), glm::vec3(0.25f, 0, 0), glm::vec3(0, 0.55f, 0), L.leafCell, glm::vec3(0, 1, 0), needles * 0.95f, s.leaves);
    card(mb, apex - glm::vec3(0, 0.45f, 0), glm::vec3(0, 0, 0.25f), glm::vec3(0, 0.55f, 0), L.leafCell, glm::vec3(0, 1, 0), needles * 0.95f, s.leaves);
}

} // namespace

void speciesTree(MeshBuilder& mb, glm::vec3 base, const SpeciesLook& look, uint64_t seed, int lod)
{
    const size_t first = mb.data().vertices.size();
    if (look.conifer)
        coniferSpecies(mb, base, look, seed, lod);
    else
        broadleafSpecies(mb, base, look, seed, lod);
    mb.texture = -1;
    if (look.windswept > 0.0f) {
        // Salt pruning: the spray kills the buds on the windward side, so the
        // crown grows away from the sea (+x here) in a wedge, its top sheared
        // down toward the wind and the trunk bowed to the lee.
        auto& vs = mb.data().vertices;
        float top = 0.5f;
        for (size_t i = first; i < vs.size(); ++i)
            top = std::max(top, vs[i].position.y - base.y);
        const float w = look.windswept;
        for (size_t i = first; i < vs.size(); ++i) {
            glm::vec3 q = vs[i].position - base;
            const float t = std::clamp(q.y / top, 0.0f, 1.0f);
            const float cut = w * 0.75f * glm::smoothstep(0.1f, 0.9f, t);
            if (q.x < 0.0f)
                q.x *= 1.0f - cut; // windward branches stay short
            q.x += w * top * 0.3f * std::pow(t, 1.5f);
            q.z *= 1.0f - 0.25f * w * t;
            const float shear = std::max(q.y - top * 0.5f, 0.0f) * w * 0.45f; // the top cut down
            q.y -= shear * glm::clamp(0.6f - q.x / std::max(top * 0.5f, 0.5f) * 0.4f, 0.2f, 1.0f);
            vs[i].position = base + q;
            if (q.x < 0.0f)
                vs[i].normal = glm::normalize(vs[i].normal + glm::vec3(-0.3f * w, 0.4f * w, 0.0f));
        }
        auto& d = mb.data();
        d.bounds = {};
        for (const auto& v : vs)
            d.bounds.include(v.position);
    }
}

void bush(MeshBuilder& mb, glm::vec3 base, float radius, uint64_t seed, glm::vec3 tint)
{
    Random rng(seed);
    const Crown c{base + glm::vec3(0, radius * 0.75f, 0), glm::vec3(radius, radius * 0.8f, radius)};
    const int n = int(24.0f * radius * radius) + 6;
    for (int i = 0; i < n; ++i) {
        glm::vec3 d(rng.range(-1.0f, 1.0f), rng.range(-0.6f, 1.0f), rng.range(-1.0f, 1.0f));
        if (glm::length(d) > 1.0f) {
            --i;
            continue;
        }
        crownCard(mb, rng, c, c.centre + d * c.radii * 0.85f, rng.range(0.6f, 0.9f), 3, tint, surfaces().leaves);
    }
}

void leafMass(MeshBuilder& mb, glm::vec3 base, glm::vec3 radii, uint64_t seed, int cell, float cardSize, glm::vec3 tint,
              float density)
{
    Random rng(seed);
    const Crown c{base + glm::vec3(0, radii.y, 0), radii};
    const int n = std::max(4, int(density * 4.19f * radii.x * radii.y * radii.z));
    for (int i = 0, tries = 0; i < n && tries < n * 4; ++tries) {
        const glm::vec3 d(rng.range(-1.0f, 1.0f), rng.range(-0.7f, 1.0f), rng.range(-1.0f, 1.0f));
        if (glm::length(d) > 1.0f)
            continue;
        ++i;
        crownCard(mb, rng, c, c.centre + d * c.radii * 0.88f, cardSize * rng.range(0.8f, 1.15f), cell,
                  tint * rng.range(0.88f, 1.1f), surfaces().leaves);
    }
}

void leafCard(MeshBuilder& mb, const glm::vec3& centre, const glm::vec3& right, const glm::vec3& up, int cell,
              const glm::vec3& shadeNormal, const glm::vec3& color)
{
    card(mb, centre, right, up, cell, shadeNormal, color, surfaces().leaves);
}

} // namespace sandbox
