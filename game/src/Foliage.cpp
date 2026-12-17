#include "Foliage.h"
#include "Random.h"
#include "Surfaces.h"

#include <algorithm>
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

} // namespace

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

void broadleafTree(MeshBuilder& mb, glm::vec3 base, uint64_t seed, float size, bool far, bool sparse)
{
    Random rng(seed);
    const Surfaces& s = surfaces();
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
        mb.texture = -1;
        const int cards = 14;
        for (int i = 0; i < cards; ++i) {
            const float y = 1.0f - 2.0f * (float(i) + 0.5f) / float(cards);
            const float rr = std::sqrt(std::max(0.0f, 1.0f - y * y));
            const float a = float(i) * 2.39996f + rng.unit();
            const glm::vec3 dir(std::cos(a) * rr, y, std::sin(a) * rr);
            crownCard(mb, rng, crown, crown.centre + dir * crown.radii * 0.62f, R * 1.05f, cell, tint, s.leaves);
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
    mb.texture = -1;

    const float cardSize = rng.range(1.05f, 1.35f) * std::sqrt(size);
    for (const glm::vec3& t : tips)
        for (int k = 0; k < 3; ++k)
            crownCard(mb, rng, crown, t + glm::vec3(rng.range(-0.5f, 0.5f), rng.range(-0.3f, 0.5f), rng.range(-0.5f, 0.5f)),
                      cardSize, cell, tint, s.leaves);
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
        crownCard(mb, rng, crown, crown.centre + d * crown.radii * 0.88f, cardSize, cell, tint, s.leaves);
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

void bush(MeshBuilder& mb, glm::vec3 base, float radius, uint64_t seed)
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
        crownCard(mb, rng, c, c.centre + d * c.radii * 0.85f, rng.range(0.6f, 0.9f), 3, glm::vec3(1.0f), surfaces().leaves);
    }
}

} // namespace sandbox
