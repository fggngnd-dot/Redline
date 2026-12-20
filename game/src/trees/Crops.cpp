#include "trees/Crops.h"

#include "Foliage.h"
#include "GroundMeshes.h"
#include "Random.h"
#include "Surfaces.h"
#include "World.h"
#include "trees/TreeField.h"

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace sandbox::trees {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;
using redline::Vertex;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kTau = 6.2831853f;

int g_atlasLayer = -1;

// ---- The card atlas ---------------------------------------------------------------
//
// 1024 x 1024: eight cells of 256 x 512, the plants rooted along each cell's
// bottom edge (like the grass atlas):
//   0 wheat headed, green      1 wheat ripe, gold, heads nodding
//   2 young wheat leaves       3 wheat straw stubble and chopped straw
//   4 alfalfa, leafy           5 alfalfa in purple bloom
//   6 cut hay stubble          7 dormant alfalfa, low and brown-green
constexpr int kAtlas = 1024;
constexpr int kCellW = 256, kCellH = 512;
enum Card { WheatGreen, WheatGold, WheatYoung, WheatStraw, Alfalfa, AlfalfaBloom, HayStubble, HayDormant };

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

struct Box {
    glm::ivec2 lo, hi;
};
Box cellBox(int cell) { const glm::ivec2 o((cell % 4) * kCellW, (cell / 4) * kCellH); return {o + 2, o + glm::ivec2(kCellW, kCellH) - 3}; }

// A stroke from `a` curving through to `b` (bend sideways at its middle),
// `w0` wide at a, `w1` at b, coloured from ca to cb, rounded.
void stroke(Canvas& cv, const Box& box, glm::vec2 a, glm::vec2 b, float bend, float w0, float w1, glm::vec3 ca, glm::vec3 cb)
{
    const glm::vec2 d = b - a;
    const float len = glm::length(d);
    if (len < 0.5f)
        return;
    const glm::vec2 side = glm::vec2(-d.y, d.x) / len;
    const int steps = std::max(6, int(len / 0.7f));
    for (int s = 0; s <= steps; ++s) {
        const float t = float(s) / float(steps);
        const glm::vec2 c = a + d * t + side * (bend * 4.0f * t * (1.0f - t));
        const float w = glm::mix(w0, w1, t) * 0.5f + 0.3f;
        const glm::vec3 col = glm::mix(ca, cb, t);
        const int x0 = std::max(box.lo.x, int(c.x - w - 1)), x1 = std::min(box.hi.x, int(c.x + w + 1));
        const int y0 = std::max(box.lo.y, int(c.y - w - 1)), y1 = std::min(box.hi.y, int(c.y + w + 1));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const glm::vec2 q = glm::vec2(float(x) + 0.5f, float(y) + 0.5f) - c;
                const float dist = glm::length(q);
                const float al = std::clamp(w - dist + 0.5f, 0.0f, 1.0f);
                if (al <= 0.0f)
                    continue;
                const float across = std::clamp(glm::dot(q, side) / std::max(w, 0.5f), -1.0f, 1.0f);
                cv.put(x, y, al, col * (1.0f - 0.15f * std::abs(across)), side * (across * 0.6f));
            }
    }
}

// An oval: a grain, a leaflet, a floret. `along` its long axis.
void oval(Canvas& cv, const Box& box, glm::vec2 c, glm::vec2 along, float length, float width, glm::vec3 colour)
{
    along = glm::normalize(along);
    const glm::vec2 side(-along.y, along.x);
    const float r = std::max(length, width) + 1.0f;
    const int x0 = std::max(box.lo.x, int(c.x - r)), x1 = std::min(box.hi.x, int(c.x + r));
    const int y0 = std::max(box.lo.y, int(c.y - r)), y1 = std::min(box.hi.y, int(c.y + r));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const glm::vec2 q = glm::vec2(float(x) + 0.5f, float(y) + 0.5f) - c;
            const glm::vec2 e(glm::dot(q, along) / std::max(length, 0.5f), glm::dot(q, side) / std::max(width, 0.5f));
            const float r2 = glm::dot(e, e);
            const float al = std::clamp((1.0f - std::sqrt(r2)) * std::min(length, width) + 0.5f, 0.0f, 1.0f);
            if (al > 0.0f)
                cv.put(x, y, al, colour * (1.06f - 0.3f * r2), (along * e.x + side * e.y) * 0.55f);
        }
}

// A wheat head on its stalk's top: spikelets in two ranks up a zig-zag
// rachis, short awns, nodding over when ripe.
void wheatHead(Canvas& cv, const Box& box, glm::vec2 top, glm::vec2 dir, float length, glm::vec3 colour, Random& rng, bool awns)
{
    dir = glm::normalize(dir);
    const glm::vec2 side(-dir.y, dir.x);
    const int n = 9;
    for (int k = 0; k < n; ++k) {
        const float t = (float(k) + 0.5f) / float(n);
        const float s = (k % 2 == 0 ? 1.0f : -1.0f);
        const float taper = 1.0f - 0.45f * std::pow(std::abs(t - 0.45f) * 1.8f, 2.0f);
        const glm::vec2 c = top + dir * (length * t) + side * (s * 4.2f * taper);
        const glm::vec3 col = colour * rng.range(0.88f, 1.1f);
        oval(cv, box, c, dir + side * (s * 0.55f), 8.5f * taper, 5.2f * taper, col);
        if (awns && rng.chance(0.8f))
            stroke(cv, box, c, c + (dir * 1.1f + side * (s * 0.35f)) * rng.range(14.0f, 28.0f), 0.0f, 2.0f, 1.2f, col, col * 1.1f);
    }
}

// A stem from the cell's bottom: up `height` px, leaning `lean` px at the top.
glm::vec2 stem(Canvas& cv, const Box& box, float x, float height, float lean, float width, glm::vec3 foot, glm::vec3 top, float bend = 0.0f)
{
    const glm::vec2 a(x, float(box.hi.y) + 3.0f), b(x + lean, float(box.hi.y) - height);
    stroke(cv, box, a, b, bend, width, width * 0.7f, foot, top);
    return b;
}

// A grass-like leaf off a stem at `at`, arching out to one side.
void leaf(Canvas& cv, const Box& box, glm::vec2 at, float side, float length, float width, glm::vec3 base, glm::vec3 tip, Random& rng)
{
    const glm::vec2 out(side * rng.range(0.35f, 0.8f), -rng.range(0.5f, 0.95f));
    const glm::vec2 end = at + glm::normalize(out) * length + glm::vec2(0.0f, length * rng.range(0.1f, 0.45f));
    stroke(cv, box, at, end, -side * length * rng.range(0.05f, 0.15f), width, 0.6f, base, tip);
}

void drawCropAtlas(Canvas& cv)
{
    const glm::vec3 green(0.11f, 0.22f, 0.055f), blueGreen(0.09f, 0.2f, 0.07f), headGreen(0.2f, 0.27f, 0.09f);
    const glm::vec3 gold(0.56f, 0.45f, 0.24f), goldDark(0.4f, 0.31f, 0.16f), straw(0.62f, 0.54f, 0.36f);
    {
        // 0: headed wheat, still green: a crowd of stalks, leaves down low, heads up top.
        Random rng(31);
        const Box box = cellBox(WheatGreen);
        for (int i = 0; i < 48; ++i) {
            const float x = rng.range(float(box.lo.x) + 8.0f, float(box.hi.x) - 8.0f);
            const float h = rng.range(330.0f, 430.0f);
            const float lean = rng.range(-18.0f, 18.0f);
            const glm::vec3 shade = glm::vec3(rng.range(0.75f, 1.1f));
            const glm::vec2 top = stem(cv, box, x, h, lean, 5.0f, green * 0.55f * shade, headGreen * shade, rng.range(-6.0f, 6.0f));
            for (int l = 0; l < 2; ++l)
                leaf(cv, box, glm::vec2(x + lean * 0.3f, float(box.hi.y) - h * rng.range(0.25f, 0.6f)), rng.chance(0.5f) ? 1.0f : -1.0f,
                     rng.range(70.0f, 130.0f), 10.0f, blueGreen * shade, green * shade * 1.2f, rng);
            wheatHead(cv, box, top, glm::vec2(lean * 0.01f, -1.0f), rng.range(58.0f, 74.0f), headGreen * shade * 1.1f, rng, rng.chance(0.4f));
        }
    }
    {
        // 1: ripe wheat: gold stalks, leaves dried, heads heavy and nodding.
        Random rng(32);
        const Box box = cellBox(WheatGold);
        for (int i = 0; i < 48; ++i) {
            const float x = rng.range(float(box.lo.x) + 8.0f, float(box.hi.x) - 8.0f);
            const float h = rng.range(310.0f, 410.0f);
            const float lean = rng.range(-22.0f, 22.0f);
            const glm::vec3 shade = glm::vec3(rng.range(0.7f, 1.1f));
            const glm::vec2 top = stem(cv, box, x, h, lean, 4.6f, goldDark * 0.8f * shade, gold * shade, rng.range(-8.0f, 8.0f));
            if (rng.chance(0.6f))
                leaf(cv, box, glm::vec2(x + lean * 0.3f, float(box.hi.y) - h * rng.range(0.2f, 0.5f)), rng.chance(0.5f) ? 1.0f : -1.0f,
                     rng.range(60.0f, 100.0f), 8.0f, goldDark * shade, straw * shade, rng);
            const float nod = rng.range(0.2f, 0.9f) * (lean >= 0.0f ? 1.0f : -1.0f);
            wheatHead(cv, box, top, glm::vec2(nod, -1.0f + std::abs(nod) * 0.5f), rng.range(56.0f, 70.0f), gold * shade * 1.05f, rng,
                      rng.chance(0.4f));
        }
    }
    {
        // 2: young wheat: a thick sward of leaves (tillers in the fall, jointing in spring).
        Random rng(33);
        const Box box = cellBox(WheatYoung);
        for (int i = 0; i < 150; ++i) {
            const float x = rng.range(float(box.lo.x) + 10.0f, float(box.hi.x) - 10.0f);
            const glm::vec3 shade = glm::vec3(rng.range(0.6f, 1.15f));
            const float h = rng.range(220.0f, 470.0f);
            const float side = rng.range(-1.0f, 1.0f);
            stroke(cv, box, {x, float(box.hi.y) + 3.0f}, {x + side * h * 0.35f, float(box.hi.y) - h}, side * h * 0.12f, rng.range(10.0f, 14.0f), 1.2f,
                   blueGreen * 0.55f * shade, green * 1.15f * shade);
        }
    }
    {
        // 3: straw stubble: stiff cut stalks a hand or two high, chopped straw lying over.
        Random rng(34);
        const Box box = cellBox(WheatStraw);
        for (int i = 0; i < 170; ++i) {
            const float x = rng.range(float(box.lo.x) + 4.0f, float(box.hi.x) - 4.0f);
            const glm::vec3 shade = glm::vec3(rng.range(0.65f, 1.15f));
            const float h = rng.range(140.0f, 260.0f);
            stem(cv, box, x, h, rng.range(-14.0f, 14.0f), rng.range(4.0f, 5.5f), goldDark * shade, straw * shade);
        }
        for (int i = 0; i < 60; ++i) {
            const float x = rng.range(float(box.lo.x) + 10.0f, float(box.hi.x) - 10.0f), y = float(box.hi.y) - rng.range(0.0f, 50.0f);
            const float a = rng.range(-0.5f, 0.5f), l = rng.range(40.0f, 110.0f);
            stroke(cv, box, {x, y}, {x + std::cos(a) * l * (rng.chance(0.5f) ? 1.0f : -1.0f), y + std::sin(a) * l * 0.3f}, 0.0f, 3.5f, 3.0f,
                   straw * 0.9f, straw * rng.range(0.8f, 1.1f));
        }
        for (int i = 0; i < 10; ++i) // the odd green weed coming up through it
            stroke(cv, box, {rng.range(20.0f, 230.0f) + float(box.lo.x), float(box.hi.y) + 2.0f},
                   {rng.range(20.0f, 230.0f) + float(box.lo.x), float(box.hi.y) - rng.range(60.0f, 140.0f)}, rng.range(-10.0f, 10.0f), 6.0f, 1.0f,
                   green * 0.6f, green);
    }
    auto alfalfa = [&](int cell, bool bloom, uint64_t seed) {
        Random rng(seed);
        const Box box = cellBox(cell);
        const glm::vec3 leafC(0.1f, 0.24f, 0.06f), purple(0.36f, 0.22f, 0.56f);
        for (int i = 0; i < 70; ++i) {
            const float x = rng.range(float(box.lo.x) + 12.0f, float(box.hi.x) - 12.0f);
            const glm::vec3 shade = glm::vec3(rng.range(0.65f, 1.12f));
            const float h = rng.range(300.0f, 470.0f), lean = rng.range(-35.0f, 35.0f);
            const glm::vec2 foot(x, float(box.hi.y) + 3.0f);
            const glm::vec2 top = stem(cv, box, x, h, lean, 2.4f, leafC * 0.5f * shade, leafC * shade, rng.range(-10.0f, 10.0f));
            // Trifoliate leaves all the way up: three little ovals on a short stalk.
            for (int k = 0; k < 9; ++k) {
                const float t = rng.range(0.12f, 0.95f);
                const glm::vec2 at = glm::mix(foot, top, t);
                const float s = rng.chance(0.5f) ? 1.0f : -1.0f;
                const glm::vec2 tip = at + glm::vec2(s * rng.range(10.0f, 18.0f), -rng.range(4.0f, 12.0f));
                stroke(cv, box, at, tip, 0.0f, 1.4f, 1.2f, leafC * 0.7f * shade, leafC * shade);
                for (int f = 0; f < 3; ++f) {
                    const float ang = (float(f) - 1.0f) * 0.9f + (s > 0.0f ? 0.0f : kPi);
                    const glm::vec2 d(std::cos(ang) * s, -std::abs(std::sin(ang)) - 0.3f);
                    oval(cv, box, tip + glm::normalize(d) * 7.0f, d, 8.0f, 4.0f, leafC * shade * rng.range(0.9f, 1.2f));
                }
            }
            if (bloom)
                for (int f = 0; f < 8; ++f)
                    oval(cv, box, top + glm::vec2(rng.range(-9.0f, 9.0f), rng.range(-14.0f, 6.0f)), {0.0f, 1.0f}, 4.5f, 3.2f,
                         purple * rng.range(0.75f, 1.2f) * shade);
        }
    };
    alfalfa(Alfalfa, false, 35);
    alfalfa(AlfalfaBloom, true, 36);
    {
        // 6: cut hay: short pale stubble, a few leaves left, bits of hay over it.
        Random rng(37);
        const Box box = cellBox(HayStubble);
        const glm::vec3 cut(0.26f, 0.36f, 0.12f), hay(0.38f, 0.4f, 0.2f);
        for (int i = 0; i < 320; ++i) {
            const float x = rng.range(float(box.lo.x) + 4.0f, float(box.hi.x) - 4.0f);
            const glm::vec3 shade = glm::vec3(rng.range(0.65f, 1.15f));
            stem(cv, box, x, rng.range(90.0f, 200.0f), rng.range(-20.0f, 20.0f), 2.5f, green * 0.5f * shade, cut * shade);
        }
        for (int i = 0; i < 40; ++i) {
            const float x = rng.range(float(box.lo.x) + 10.0f, float(box.hi.x) - 10.0f), y = float(box.hi.y) - rng.range(0.0f, 60.0f);
            stroke(cv, box, {x, y}, {x + rng.range(-70.0f, 70.0f), y - rng.range(0.0f, 20.0f)}, rng.range(-6.0f, 6.0f), 3.0f, 2.0f, hay * 0.8f, hay);
        }
    }
    {
        // 7: dormant alfalfa: low crowns, last fall's stems brown, a little green at the foot.
        Random rng(38);
        const Box box = cellBox(HayDormant);
        const glm::vec3 brown(0.3f, 0.24f, 0.14f), olive(0.15f, 0.18f, 0.07f);
        for (int i = 0; i < 170; ++i) {
            const float x = rng.range(float(box.lo.x) + 6.0f, float(box.hi.x) - 6.0f);
            const glm::vec3 shade = glm::vec3(rng.range(0.6f, 1.15f));
            const float h = rng.range(80.0f, 300.0f);
            stem(cv, box, x, h, rng.range(-40.0f, 40.0f), 2.6f, olive * shade, (rng.chance(0.7f) ? brown : olive) * shade, rng.range(-12.0f, 12.0f));
        }
    }
}

void fillGaps(Canvas& cv)
{
    for (int c = 0; c < 8; ++c) {
        const glm::ivec2 o((c % 4) * kCellW, (c / 4) * kCellH);
        double sr = 0, sg = 0, sb = 0, w = 0;
        for (int y = o.y; y < o.y + kCellH; ++y)
            for (int x = o.x; x < o.x + kCellW; ++x) {
                const size_t i = size_t(y) * kAtlas + size_t(x);
                sr += cv.r[i] * cv.cover[i];
                sg += cv.g[i] * cv.cover[i];
                sb += cv.b[i] * cv.cover[i];
                w += cv.cover[i];
            }
        if (w <= 0.0)
            continue;
        const glm::vec3 avg(float(sr / w), float(sg / w), float(sb / w));
        for (int y = o.y; y < o.y + kCellH; ++y)
            for (int x = o.x; x < o.x + kCellW; ++x) {
                const size_t i = size_t(y) * kAtlas + size_t(x);
                const float a = cv.cover[i];
                if (a < 1.0f) {
                    cv.r[i] += avg.r * (1.0f - a);
                    cv.g[i] += avg.g * (1.0f - a);
                    cv.b[i] += avg.b * (1.0f - a);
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
            p[1] = unorm(0.72f);
            p[2] = 0;
        }
        p[3] = 255;
    }
    return out;
}

// ---- Building blocks ----------------------------------------------------------------

// Both windings of the last quad's two triangles (thin leaves seen from either side).
void bothSides(MeshBuilder& mb, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    mb.addTriangle(a, b, c);
    mb.addTriangle(a, c, d);
    mb.addTriangle(a, c, b);
    mb.addTriangle(a, d, c);
}

// An upright card of the crop atlas: foot centre `foot`, half-width `right`, `height` tall.
void card(MeshBuilder& mb, glm::vec3 foot, glm::vec3 right, float height, int cell, glm::vec3 tint, glm::vec3 lean = glm::vec3(0.0f))
{
    if (g_atlasLayer < 0)
        return;
    const float mat = float(Material::Leaves), lay = float(g_atlasLayer);
    const glm::vec2 uv0(float(cell % 4) * 0.25f + 0.002f, float(cell / 4) * 0.5f + 0.002f);
    const glm::vec2 uv1 = uv0 + glm::vec2(0.246f, 0.496f);
    const glm::vec3 face = glm::normalize(glm::cross(right, glm::vec3(0, 1, 0)) + glm::vec3(1e-4f));
    const glm::vec3 nb = glm::normalize(glm::vec3(0, 1, 0) + face * 0.3f), nt = glm::normalize(glm::vec3(0, 1, 0) + face * 0.55f);
    const glm::vec3 up(0.0f, height, 0.0f);
    const uint32_t a = mb.vertex(Vertex{foot - right, nb, tint * 0.72f, mat, {uv0.x, uv1.y}, lay});
    const uint32_t b = mb.vertex(Vertex{foot + right, nb, tint * 0.72f, mat, {uv1.x, uv1.y}, lay});
    const uint32_t c = mb.vertex(Vertex{foot + right + up + lean, nt, tint * 1.12f, mat, {uv1.x, uv0.y}, lay});
    const uint32_t d = mb.vertex(Vertex{foot - right + up + lean, nt, tint * 1.12f, mat, {uv0.x, uv0.y}, lay});
    bothSides(mb, a, b, c, d);
}

// A stalk: an n-sided tapering tube from `a` to `b`.
void tube(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float r0, float r1, int sides, glm::vec3 c0, glm::vec3 c1, Material mat = Material::Foliage)
{
    const glm::vec3 axis = glm::normalize(b - a);
    const glm::vec3 u = glm::normalize(glm::cross(axis, std::abs(axis.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0)));
    const glm::vec3 v = glm::cross(axis, u);
    const auto first = uint32_t(mb.vertexCount());
    for (int k = 0; k <= sides; ++k) {
        const float ang = kTau * float(k) / float(sides);
        const glm::vec3 n = u * std::cos(ang) + v * std::sin(ang);
        mb.vertex(Vertex{a + n * r0, n, c0, float(mat)});
        mb.vertex(Vertex{b + n * r1, n, c1, float(mat)});
    }
    for (int k = 0; k < sides; ++k) {
        const uint32_t i = first + uint32_t(k * 2);
        mb.addTriangle(i, i + 2, i + 3);
        mb.addTriangle(i, i + 3, i + 1);
    }
}

// A strap leaf: from `base` heading out along `out` (horizontal unit),
// rising at `rise` (radians up from horizontal), arching over and drooping
// by `droop`, `length` long, `width` at its widest. Both sides.
void strapLeaf(MeshBuilder& mb, glm::vec3 base, glm::vec3 out, float rise, float droop, float length, float width, glm::vec3 c0, glm::vec3 c1,
               int segments, float twist = 0.0f)
{
    const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), out));
    glm::vec3 p = base;
    std::vector<uint32_t> left, right;
    const float ds = length / float(segments);
    for (int s = 0; s <= segments; ++s) {
        const float t = float(s) / float(segments);
        const float ang = rise - droop * std::pow(t, 1.4f);
        const glm::vec3 dir = out * std::cos(ang) + glm::vec3(0, std::sin(ang), 0);
        // Narrow at the sheath, widest a third along, coming to a point.
        const float w = width * (t < 0.3f ? 0.55f + 1.5f * t : std::max(0.0f, 1.0f - std::pow((t - 0.3f) / 0.7f, 1.6f)));
        const glm::vec3 sd = side * std::cos(twist * t) + glm::vec3(0, std::sin(twist * t), 0);
        const glm::vec3 n = glm::normalize(glm::cross(sd, dir));
        const glm::vec3 col = glm::mix(c0, c1, t);
        left.push_back(mb.vertex(Vertex{p - sd * w, n, col, float(Material::Foliage)}));
        right.push_back(mb.vertex(Vertex{p + sd * w, n, col * 1.05f, float(Material::Foliage)}));
        p += dir * ds;
    }
    for (int s = 0; s < segments; ++s)
        bothSides(mb, left[size_t(s)], right[size_t(s)], right[size_t(s) + 1], left[size_t(s) + 1]);
}

// A thin strip (a stem, a tassel branch, a piece of straw), both sides.
void strip(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float width, glm::vec3 c0, glm::vec3 c1, Material mat = Material::Foliage)
{
    const glm::vec3 d = b - a;
    glm::vec3 side = glm::cross(d, glm::vec3(0.31f, 1.0f, 0.17f));
    if (glm::length(side) < 1e-5f)
        side = glm::vec3(1, 0, 0);
    side = glm::normalize(side) * (width * 0.5f);
    const glm::vec3 n = glm::normalize(glm::cross(side, d) + glm::vec3(0, 1e-4f, 0));
    const uint32_t i0 = mb.vertex(Vertex{a - side, n, c0, float(mat)}), i1 = mb.vertex(Vertex{a + side, n, c0, float(mat)});
    const uint32_t i2 = mb.vertex(Vertex{b + side * 0.7f, n, c1, float(mat)}), i3 = mb.vertex(Vertex{b - side * 0.7f, n, c1, float(mat)});
    bothSides(mb, i0, i1, i2, i3);
}

// A flat piece lying on the ground (a husk, a dead leaf, chaff).
void lying(MeshBuilder& mb, glm::vec3 c, float yaw, float length, float width, glm::vec3 colour, float tilt = 0.0f)
{
    const glm::vec3 a(std::cos(yaw), tilt, std::sin(yaw)), s(-std::sin(yaw), 0.0f, std::cos(yaw));
    const glm::vec3 p = c + glm::vec3(0, 0.015f, 0);
    const glm::vec3 n(0, 1, 0);
    const uint32_t i0 = mb.vertex(Vertex{p - a * (length * 0.5f) - s * (width * 0.5f), n, colour * 0.9f, float(Material::Foliage)});
    const uint32_t i1 = mb.vertex(Vertex{p + a * (length * 0.5f) - s * (width * 0.3f), n, colour, float(Material::Foliage)});
    const uint32_t i2 = mb.vertex(Vertex{p + a * (length * 0.5f) + s * (width * 0.3f), n, colour, float(Material::Foliage)});
    const uint32_t i3 = mb.vertex(Vertex{p - a * (length * 0.5f) + s * (width * 0.5f), n, colour * 1.08f, float(Material::Foliage)});
    bothSides(mb, i0, i1, i2, i3);
}

// ---- Corn -----------------------------------------------------------------------------

struct CornColours {
    glm::vec3 leaf, leafTip, stalk, low; // `low`: the lowest leaves (fired, brown once dented)
    glm::vec3 husk, tassel;
};

CornColours cornColours(CropLook look, Random& rng)
{
    const float v = rng.range(0.85f, 1.12f);
    CornColours c;
    c.leaf = glm::vec3(0.25f, 0.39f, 0.13f) * v;
    c.leafTip = glm::vec3(0.31f, 0.45f, 0.17f) * v;
    c.stalk = glm::vec3(0.36f, 0.45f, 0.2f) * v;
    c.low = c.leaf;
    c.husk = glm::vec3(0.38f, 0.48f, 0.24f) * v;
    c.tassel = glm::vec3(0.5f, 0.46f, 0.32f) * v;
    if (look == CropLook::CornTurning) {
        c.leaf = glm::vec3(0.36f, 0.4f, 0.22f) * v;
        c.leafTip = glm::vec3(0.6f, 0.52f, 0.38f) * v;
        c.low = glm::vec3(0.62f, 0.54f, 0.4f) * v;
        c.husk = glm::vec3(0.6f, 0.56f, 0.4f) * v;
        c.tassel = glm::vec3(0.55f, 0.47f, 0.36f) * v;
    } else if (look == CropLook::CornDry) {
        c.leaf = glm::vec3(0.62f, 0.54f, 0.4f) * v;
        c.leafTip = glm::vec3(0.7f, 0.62f, 0.48f) * v;
        c.stalk = glm::vec3(0.64f, 0.56f, 0.42f) * v;
        c.low = glm::vec3(0.55f, 0.47f, 0.35f) * v;
        c.husk = glm::vec3(0.72f, 0.64f, 0.5f) * v;
        c.tassel = glm::vec3(0.5f, 0.42f, 0.32f) * v;
    }
    return c;
}

// One corn plant at `foot`, `height` to the tassel's tip. Its leaves turn
// across the row (corn in rows sets its leaves to the gaps: the row runs along x).
void cornPlant(MeshBuilder& mb, glm::vec3 foot, float height, CropLook look, Random& rng, int lod)
{
    const CornColours col = cornColours(look, rng);
    const bool dry = look == CropLook::CornDry, turning = look == CropLook::CornTurning;
    const bool tassel = look == CropLook::CornTassel || turning || dry;
    int leaves = 4;
    float stalkTop = 0.0f, maxLeaf = 0.25f;
    switch (look) {
    case CropLook::CornSprout: leaves = 4, stalkTop = 0.04f, maxLeaf = 0.22f; break;
    case CropLook::CornKnee: leaves = 8, stalkTop = height * 0.45f, maxLeaf = 0.62f; break;
    case CropLook::CornTall: leaves = 12, stalkTop = height * 0.84f, maxLeaf = 0.92f; break;
    default: leaves = 13, stalkTop = height * 0.88f, maxLeaf = 0.95f; break;
    }
    if (lod > 0)
        leaves = std::max(3, leaves * 2 / 3);
    const int segs = lod == 0 ? 4 : 2;
    const float lean = rng.range(-0.03f, 0.03f);
    const glm::vec3 top = foot + glm::vec3(lean, stalkTop, rng.range(-0.02f, 0.02f));
    if (stalkTop > 0.1f)
        tube(mb, foot - glm::vec3(0, 0.05f, 0), top, lod == 0 ? 0.014f : 0.016f, 0.008f, lod == 0 ? 5 : 3, col.stalk * 0.8f, col.stalk);
    // Leaves: two ranks, alternating, roughly across the row.
    const float rank = (rng.chance(0.5f) ? 0.5f : -0.5f) * kPi + rng.range(-0.45f, 0.45f);
    for (int i = 0; i < leaves; ++i) {
        const float t = (float(i) + 0.5f) / float(leaves);
        const float y = stalkTop > 0.1f ? glm::mix(0.06f, stalkTop * 0.97f, std::pow(t, 0.9f)) : 0.02f;
        const float az = rank + (i % 2 == 0 ? 0.0f : kPi) + rng.range(-0.35f, 0.35f);
        const glm::vec3 out(std::cos(az), 0.0f, std::sin(az));
        // The middle leaves are the longest; the top ones short and upright.
        const float len = maxLeaf * (0.5f + 0.5f * std::sin(kPi * std::min(t * 1.15f, 1.0f))) * rng.range(0.85f, 1.1f);
        const float rise = glm::mix(0.95f, 1.3f, t) + rng.range(-0.12f, 0.12f);
        float droop = glm::mix(1.7f, 0.9f, t) * rng.range(0.85f, 1.15f);
        glm::vec3 c0 = col.leaf, c1 = col.leafTip;
        if ((turning || dry) && t < 0.35f) {
            c0 = col.low, c1 = col.low * 1.1f;
            droop *= 1.4f; // dead lower leaves hang
        }
        if (dry)
            droop *= 1.25f;
        const glm::vec3 at = glm::mix(foot, top, stalkTop > 0.1f ? y / stalkTop : 0.0f) + glm::vec3(0, stalkTop > 0.1f ? 0.0f : 0.01f, 0);
        strapLeaf(mb, at, out, rise, droop, len, look == CropLook::CornSprout ? 0.022f : 0.045f, c0, c1, segs, rng.range(-0.6f, 0.6f));
    }
    if (look == CropLook::CornSprout || look == CropLook::CornKnee)
        return;
    // The tassel: a short central spike and a spray of branches arching out
    // and down from the top of the stalk (before it's out, the top leaves
    // just close over it).
    const glm::vec3 tip = top + glm::vec3(rng.range(-0.03f, 0.03f), height - stalkTop, rng.range(-0.03f, 0.03f));
    if (tassel) {
        strip(mb, top, tip, 0.006f, col.stalk, col.tassel);
        const int branches = lod == 0 ? 10 : 5;
        for (int k = 0; k < branches; ++k) {
            const float a = rng.range(0.0f, kTau);
            const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
            const glm::vec3 from = glm::mix(top, tip, rng.range(0.0f, 0.3f));
            const float len = rng.range(0.14f, 0.26f);
            const glm::vec3 mid = from + out * (len * 0.55f) + glm::vec3(0, len * 0.35f, 0);
            const glm::vec3 to = from + out * len + glm::vec3(0, -len * rng.range(0.0f, 0.35f), 0);
            strip(mb, from, mid, 0.005f, col.tassel * 0.85f, col.tassel);
            if (lod == 0)
                strip(mb, mid, to, 0.004f, col.tassel, col.tassel * 1.05f);
        }
    }
    // The ear, a third of the way up: husked, on its shank, silks out the top.
    if (tassel && height > 1.8f) {
        const float ey = height * rng.range(0.38f, 0.46f);
        const float az = rank + kPi * 0.5f + rng.range(-0.5f, 0.5f);
        const glm::vec3 out(std::cos(az), 0.0f, std::sin(az));
        const glm::vec3 base = glm::mix(foot, top, ey / stalkTop);
        // Hanging down once it's dry, angled up before.
        const glm::vec3 dir = dry ? glm::normalize(out * 0.5f - glm::vec3(0, 0.85f, 0)) : glm::normalize(out * 0.45f + glm::vec3(0, 0.9f, 0));
        const glm::vec3 s = base + out * 0.03f;
        const glm::vec3 e = s + dir * 0.23f;
        tube(mb, s, e, 0.024f, 0.012f, lod == 0 ? 5 : 3, col.husk * 0.9f, col.husk);
        if (lod == 0 && !dry)
            strip(mb, e, e + dir * 0.06f + glm::vec3(0, -0.02f, 0), 0.02f, glm::vec3(0.6f, 0.45f, 0.28f), glm::vec3(0.5f, 0.36f, 0.22f));
    }
}

// ---- Soybeans --------------------------------------------------------------------------

void soyClump(MeshBuilder& mb, glm::vec3 foot, float height, CropLook look, Random& rng, int lod)
{
    const glm::vec3 stemC(0.36f, 0.46f, 0.2f), podC(0.55f, 0.45f, 0.32f), bareStem(0.52f, 0.44f, 0.32f);
    if (look == CropLook::SoySprout) {
        // The first paired leaves on a crooked little stem.
        const glm::vec3 top = foot + glm::vec3(rng.range(-0.01f, 0.01f), height, rng.range(-0.01f, 0.01f));
        strip(mb, foot, top, 0.006f, stemC * 0.8f, stemC);
        for (int k = 0; k < 2; ++k) {
            const float a = rng.range(0.0f, kTau);
            const glm::vec3 r(std::cos(a) * 0.035f, 0.0f, std::sin(a) * 0.035f);
            leafCard(mb, top + r * 0.8f + glm::vec3(0, 0.01f, 0), r, glm::vec3(-r.z, 0.012f, r.x), 0, {0, 1, 0},
                     glm::vec3(0.95f, 1.05f, 0.9f) * rng.range(0.85f, 1.1f));
        }
        return;
    }
    if (look == CropLook::SoyBare || look == CropLook::SoyStubble) {
        const bool stubble = look == CropLook::SoyStubble;
        const int stems = stubble ? 2 : (lod == 0 ? 4 : 2);
        for (int s = 0; s < stems; ++s) {
            const glm::vec3 top = foot + glm::vec3(rng.range(-0.07f, 0.07f), height * rng.range(0.75f, 1.0f), rng.range(-0.07f, 0.07f));
            strip(mb, foot, top, stubble ? 0.009f : 0.008f, bareStem * 0.8f, bareStem * rng.range(0.9f, 1.15f), Material::Plain);
            if (stubble)
                continue;
            // Fuzzy brown pods in clusters up the stem.
            const int pods = lod == 0 ? 10 : 4;
            for (int p = 0; p < pods; ++p) {
                const glm::vec3 at = glm::mix(foot, top, rng.range(0.2f, 0.98f));
                const float a = rng.range(0.0f, kTau);
                const glm::vec3 d(std::cos(a) * 0.045f, rng.range(-0.02f, 0.035f), std::sin(a) * 0.045f);
                strip(mb, at, at + d, 0.013f, podC * 0.85f, podC * rng.range(0.9f, 1.15f), Material::Plain);
            }
        }
        if (stubble) // chaff the combine threw out
            for (int c = 0; c < 2; ++c)
                lying(mb, foot + glm::vec3(rng.range(-0.3f, 0.3f), 0.0f, rng.range(-0.3f, 0.3f)), rng.range(0.0f, kTau), rng.range(0.04f, 0.1f),
                      0.03f, glm::vec3(0.7f, 0.62f, 0.5f) * rng.range(0.8f, 1.1f));
        return;
    }
    // Bushy: trifoliate leaves (one card a leaf) round a mound.
    const bool gold = look == CropLook::SoyYellow;
    const glm::vec3 tint = gold ? glm::vec3(2.5f, 1.3f, 1.45f) : glm::vec3(0.95f, 1.0f, 0.85f);
    const int stems = lod == 0 ? 3 : 2;
    for (int s = 0; s < stems; ++s) {
        const glm::vec3 top = foot + glm::vec3(rng.range(-0.08f, 0.08f), height * rng.range(0.7f, 0.95f), rng.range(-0.08f, 0.08f));
        strip(mb, foot, top, 0.008f, stemC * 0.7f, gold ? glm::vec3(0.6f, 0.54f, 0.3f) : stemC);
    }
    const int cards = look == CropLook::SoyBush ? (lod == 0 ? 7 : 4) : (lod == 0 ? 11 : 5);
    const float spread = look == CropLook::SoyBush ? 0.16f : 0.26f;
    for (int c = 0; c < cards; ++c) {
        const float a = rng.range(0.0f, kTau), r = std::sqrt(rng.unit()) * spread;
        const float y = height * (0.45f + 0.5f * (1.0f - r / spread)) * rng.range(0.8f, 1.05f);
        const glm::vec3 centre = foot + glm::vec3(std::cos(a) * r, y, std::sin(a) * r);
        const float size = (lod == 0 ? 0.062f : 0.09f) * rng.range(0.85f, 1.15f);
        const float b = rng.range(0.0f, kTau);
        const glm::vec3 right(std::cos(b) * size, rng.range(-0.02f, 0.02f), std::sin(b) * size);
        const glm::vec3 up = glm::normalize(glm::cross(right, glm::vec3(0, 1, 0))) * size + glm::vec3(0, size * rng.range(0.2f, 0.6f), 0);
        glm::vec3 t = tint * rng.range(0.82f, 1.12f);
        if (gold && rng.chance(0.25f))
            t = glm::mix(t, glm::vec3(0.95f, 1.0f, 0.85f), 0.45f); // a few leaves still green
        leafCard(mb, centre, right, up, 0, glm::normalize(glm::vec3(std::cos(a) * r, 0.6f, std::sin(a) * r)), t);
    }
}

// ---- Stubble ----------------------------------------------------------------------------

void cornStubble(MeshBuilder& mb, float rowLength, float rowWidth, Random& rng, int lod)
{
    const glm::vec3 stalk(0.6f, 0.54f, 0.43f), stover(0.56f, 0.51f, 0.41f), grey(0.5f, 0.48f, 0.44f);
    for (float x = rng.range(0.0f, 0.17f); x < rowLength; x += rng.range(0.15f, 0.2f)) {
        if (rng.chance(0.15f))
            continue; // snapped off at the ground
        const glm::vec3 foot(x, 0.0f, rng.range(-0.03f, 0.03f));
        const float h = rng.chance(0.15f) ? rng.range(0.4f, 0.65f) : rng.range(0.15f, 0.38f);
        const glm::vec3 lean(rng.range(-0.12f, 0.12f), 1.0f, rng.range(-0.12f, 0.12f));
        tube(mb, foot - glm::vec3(0, 0.03f, 0), foot + lean * h, 0.015f, 0.012f, lod == 0 ? 4 : 3, stalk * 0.8f, stalk * rng.range(0.9f, 1.15f), Material::Plain);
    }
    // The stover: leaves, husks and broken stalks the combine spread over the ground.
    const int bits = lod == 0 ? 34 : 14;
    for (int i = 0; i < bits; ++i) {
        const glm::vec3 c(rng.range(0.0f, rowLength), 0.0f, rng.range(-rowWidth * 0.5f, rowWidth * 0.5f));
        const float roll = rng.unit();
        if (roll < 0.12f) // a stalk piece lying flat
            tube(mb, c + glm::vec3(0, 0.012f, 0), c + glm::vec3(rng.range(-0.4f, 0.4f), 0.02f, rng.range(-0.15f, 0.15f)), 0.012f, 0.011f, 3,
                 stalk * 0.85f, stalk, Material::Plain);
        else if (roll < 0.15f && lod == 0) // a dropped ear
            tube(mb, c + glm::vec3(0, 0.02f, 0), c + glm::vec3(rng.range(-0.15f, 0.15f), 0.02f, rng.range(-0.15f, 0.15f)), 0.022f, 0.016f, 4,
                 glm::vec3(0.75f, 0.6f, 0.3f), glm::vec3(0.8f, 0.66f, 0.34f), Material::Plain);
        else
            lying(mb, c, rng.range(0.0f, kTau), rng.range(0.15f, 0.45f), rng.range(0.03f, 0.08f),
                  (rng.chance(0.3f) ? grey : stover) * rng.range(0.8f, 1.15f), rng.range(-0.08f, 0.08f));
    }
}

// Cards of a drilled crop: along each row, facing across it, plus a few
// turned ones so there are no gaps looking down the rows.
void drilled(MeshBuilder& mb, int rows, float spacing, float height, Card cell, Card other, float otherShare, glm::vec3 tint, Random& rng, int lod,
             float widthScale = 1.0f)
{
    const int along = lod == 0 ? 6 : 3;
    for (int r = 0; r < rows; ++r) {
        if (lod > 0 && (r % 2) == 1)
            continue;
        const float z = float(r) * spacing;
        for (int k = 0; k < along; ++k) {
            const float x = (float(k) + rng.range(0.25f, 0.75f)) * kPieceLength / float(along);
            const float half = (lod == 0 ? 0.3f : 0.42f) * widthScale * rng.range(0.85f, 1.15f);
            // Three ways round (like a grass tuft), so no view looks down a card's edge.
            const float yaw = float(k % 3) * 1.047f + rng.range(-0.2f, 0.2f);
            const glm::vec3 right(std::cos(yaw) * half, 0.0f, std::sin(yaw) * half);
            const Card c = rng.chance(otherShare) ? other : cell;
            const float h = height * rng.range(0.85f, 1.12f);
            card(mb, {x, -0.02f, z + rng.range(-0.04f, 0.04f)}, right, h, c, tint * rng.range(0.85f, 1.12f),
                 glm::vec3(rng.range(-0.06f, 0.06f), 0.0f, rng.range(-0.06f, 0.06f)) * h);
        }
        if (lod == 0)
            for (int k = 0; k < 2; ++k) {
                const float yaw = rng.range(0.7f, 1.2f) * (k == 0 ? 1.0f : -1.0f);
                const float half = 0.22f * widthScale;
                const glm::vec3 right(std::cos(yaw) * half, 0.0f, std::sin(yaw) * half);
                card(mb, {rng.range(0.2f, kPieceLength - 0.2f), -0.02f, z}, right, height * rng.range(0.8f, 1.05f), rng.chance(otherShare) ? other : cell,
                     tint * rng.range(0.85f, 1.1f));
            }
    }
}

// ---- Where the ground is drawn -------------------------------------------------------------

// The terrain mesh's own height at p (8 m cells per block or lane, split like
// terrainPatch), so the crops stand on the drawn ground, not the exact one.
float meshGround(const World& w, glm::vec2 p)
{
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = (p - w.origin()) / pitch;
    const glm::vec2 cell = glm::floor(rel);
    const glm::vec2 c = w.origin() + cell * pitch;
    const glm::vec2 local = p - c;
    glm::vec2 lo, hi;
    if (local.x >= rw && local.y >= rw)
        lo = c + glm::vec2(rw), hi = c + glm::vec2(pitch);
    else if (local.x >= rw)
        lo = c + glm::vec2(rw, 0.0f), hi = c + glm::vec2(pitch, rw);
    else if (local.y >= rw)
        lo = c + glm::vec2(0.0f, rw), hi = c + glm::vec2(rw, pitch);
    else
        lo = c, hi = c + glm::vec2(rw);
    const glm::vec2 size = hi - lo;
    const int nx = std::max(1, int(std::round(size.x / 8.0f))), nz = std::max(1, int(std::round(size.y / 8.0f)));
    const glm::vec2 step = size / glm::vec2(float(nx), float(nz));
    const glm::vec2 f = (p - lo) / step;
    const int i = std::clamp(int(std::floor(f.x)), 0, nx - 1), j = std::clamp(int(std::floor(f.y)), 0, nz - 1);
    const float fx = std::clamp(f.x - float(i), 0.0f, 1.0f), fz = std::clamp(f.y - float(j), 0.0f, 1.0f);
    auto at = [&](int a, int b) { return groundAt(w, lo + step * glm::vec2(float(a), float(b))); };
    const float h00 = at(i, j), h11 = at(i + 1, j + 1);
    if (fz > fx) {
        const float h01 = at(i, j + 1);
        return h00 + (h11 - h01) * fx + (h01 - h00) * fz;
    }
    const float h10 = at(i + 1, j);
    return h00 + (h10 - h00) * fx + (h11 - h10) * fz;
}

int spacingKey(Crop crop, float spacing)
{
    if (crop == Crop::Wheat || crop == Crop::Hay)
        return 2;
    return spacing < 0.5f ? 1 : 0;
}
float keySpacing(int key) { return key == 2 ? 0.19f : key == 1 ? 0.38f : 0.76f; }
int keyRows(int key) { return key == 2 ? 8 : key == 1 ? 2 : 1; }

// The height a look's piece is built to (instances scale it by grow).
float lookHeight(CropLook look)
{
    switch (look) {
    case CropLook::CornSprout: return 0.28f;
    case CropLook::CornKnee: return 1.2f;
    case CropLook::CornTall: return 2.3f;
    case CropLook::CornTassel:
    case CropLook::CornTurning:
    case CropLook::CornDry: return 2.6f;
    case CropLook::CornStubble: return 0.4f;
    case CropLook::SoySprout: return 0.16f;
    case CropLook::SoyBush: return 0.5f;
    case CropLook::SoyFull:
    case CropLook::SoyYellow: return 0.95f;
    case CropLook::SoyBare: return 0.85f;
    case CropLook::SoyStubble: return 0.12f;
    case CropLook::WheatShoots: return 0.14f;
    case CropLook::WheatJointing: return 0.8f;
    case CropLook::WheatHeaded:
    case CropLook::WheatTurning: return 0.95f;
    case CropLook::WheatRipe: return 0.9f;
    case CropLook::WheatStubble: return 0.3f;
    case CropLook::HayGrowing:
    case CropLook::HayBloom: return 0.8f;
    case CropLook::HaySwath:
    case CropLook::HayBales: return 0.2f;
    case CropLook::HayDormant: return 0.16f;
    default: return 0.0f;
    }
}

bool tallLook(CropLook l)
{
    switch (l) {
    case CropLook::CornKnee:
    case CropLook::CornTall:
    case CropLook::CornTassel:
    case CropLook::CornTurning:
    case CropLook::CornDry:
    case CropLook::SoyBush:
    case CropLook::SoyFull:
    case CropLook::SoyYellow:
    case CropLook::SoyBare:
    case CropLook::WheatJointing:
    case CropLook::WheatHeaded:
    case CropLook::WheatTurning:
    case CropLook::WheatRipe:
    case CropLook::HayGrowing:
    case CropLook::HayBloom: return true;
    default: return false;
    }
}

uint64_t tileKey(int x, int z) { return (uint64_t(uint32_t(x)) << 32) | uint32_t(z); }

float floorMod(float a, float b) { return a - b * std::floor(a / b); }

} // namespace

// ---------------------------------------------------------------------------

redline::TextureLayerDesc cropAtlas()
{
    Canvas cv;
    drawCropAtlas(cv);
    fillGaps(cv);
    redline::TextureLayerDesc d;
    d.name = "crop_atlas";
    d.pixelsWidth = d.pixelsHeight = kAtlas;
    d.albedoPixels = toBytes(cv, 0);
    d.normalPixels = toBytes(cv, 1);
    d.armPixels = toBytes(cv, 2);
    d.tileMetres = 1.0f;
    d.normalStrength = 0.7f;
    d.flatColor = {0.25f, 0.3f, 0.1f};
    d.flatRoughness = 0.72f;
    return d;
}

void setCropAtlasLayer(int layer) { g_atlasLayer = layer; }
int cropAtlasLayer() { return g_atlasLayer; }

int rowsPerPiece(Crop crop, float spacing) { return keyRows(spacingKey(crop, spacing)); }

MeshData buildCropPiece(CropLook look, float spacing, int rows, int variant, int lod)
{
    MeshBuilder mb;
    mb.texture = -1;
    Random rng(hashOf(0xC509, int(look), int(spacing * 100.0f), rows, variant, lod));
    const float H = lookHeight(look);
    switch (look) {
    case CropLook::CornSprout:
    case CropLook::CornKnee:
    case CropLook::CornTall:
    case CropLook::CornTassel:
    case CropLook::CornTurning:
    case CropLook::CornDry:
        // ~32,000 plants an acre: one every 17 cm down 30-inch rows.
        for (float x = rng.range(0.0f, 0.17f); x < kPieceLength; x += rng.range(0.14f, 0.2f)) {
            if (rng.chance(0.03f))
                continue; // a skip where a seed didn't come up
            cornPlant(mb, {x, 0.0f, rng.range(-0.035f, 0.035f)}, H * rng.range(0.9f, 1.07f), look, rng, lod);
        }
        break;
    case CropLook::CornStubble: cornStubble(mb, kPieceLength, spacing, rng, lod); break;
    case CropLook::SoySprout:
    case CropLook::SoyBush:
    case CropLook::SoyFull:
    case CropLook::SoyYellow:
    case CropLook::SoyBare:
    case CropLook::SoyStubble:
        for (int r = 0; r < rows; ++r) {
            const float step = (lod == 0 ? 0.12f : 0.22f) * (look == CropLook::SoySprout ? 0.6f : 1.0f) * (look == CropLook::SoyStubble ? 1.8f : 1.0f);
            for (float x = rng.range(0.0f, step); x < kPieceLength; x += step * rng.range(0.8f, 1.2f))
                soyClump(mb, {x, 0.0f, float(r) * spacing + rng.range(-0.03f, 0.03f)}, H * rng.range(0.85f, 1.1f), look, rng, lod);
        }
        break;
    case CropLook::WheatShoots: drilled(mb, rows, spacing, H, WheatYoung, WheatYoung, 0.0f, glm::vec3(0.9f, 1.0f, 0.9f), rng, lod, 0.7f); break;
    case CropLook::WheatJointing: drilled(mb, rows, spacing, H, WheatYoung, WheatGreen, 0.15f, glm::vec3(1.0f), rng, lod); break;
    case CropLook::WheatHeaded: drilled(mb, rows, spacing, H, WheatGreen, WheatYoung, 0.12f, glm::vec3(1.0f), rng, lod); break;
    case CropLook::WheatTurning: drilled(mb, rows, spacing, H, WheatGreen, WheatGold, 0.5f, glm::vec3(1.05f, 1.0f, 0.9f), rng, lod); break;
    case CropLook::WheatRipe: drilled(mb, rows, spacing, H, WheatGold, WheatGold, 0.0f, glm::vec3(1.0f), rng, lod); break;
    case CropLook::WheatStubble: drilled(mb, rows, spacing, H, WheatStraw, WheatStraw, 0.0f, glm::vec3(1.0f), rng, lod, 1.2f); break;
    case CropLook::HayGrowing: drilled(mb, rows, spacing, H, Alfalfa, Alfalfa, 0.0f, glm::vec3(1.0f), rng, lod, 1.1f); break;
    case CropLook::HayBloom: drilled(mb, rows, spacing, H, AlfalfaBloom, Alfalfa, 0.25f, glm::vec3(1.0f), rng, lod, 1.1f); break;
    case CropLook::HaySwath:
    case CropLook::HayBales: drilled(mb, rows, spacing, H, HayStubble, HayStubble, 0.0f, glm::vec3(1.0f), rng, lod, 1.2f); break;
    case CropLook::HayDormant: drilled(mb, rows, spacing, H, HayDormant, HayDormant, 0.0f, glm::vec3(1.0f), rng, lod, 1.1f); break;
    default: break;
    }
    return std::move(mb.data());
}

MeshData buildWindrow(int variant)
{
    // Cut alfalfa raked into a loaf ~1.2 m wide and a foot high, drying in the sun.
    MeshBuilder mb;
    Random rng(hashOf(0x3A1D, variant));
    const glm::vec3 hay(0.45f, 0.5f, 0.28f), dried(0.6f, 0.58f, 0.4f);
    for (int i = 0; i < 150; ++i) {
        const float x = rng.range(0.0f, kPieceLength), across = rng.range(-1.0f, 1.0f);
        const float y = 0.32f * std::sqrt(std::max(0.0f, 1.0f - across * across)) * rng.range(0.6f, 1.05f);
        const glm::vec3 c(x, y, across * 0.6f);
        const float yaw = rng.range(-0.6f, 0.6f) + (rng.chance(0.5f) ? 0.0f : kPi);
        lying(mb, c - glm::vec3(0, 0.015f, 0), yaw, rng.range(0.2f, 0.45f), rng.range(0.03f, 0.06f), glm::mix(hay, dried, rng.unit()) * rng.range(0.8f, 1.15f),
              rng.range(-0.25f, 0.25f));
    }
    return std::move(mb.data());
}

MeshData buildBale(int variant)
{
    // A round bale lying on its side, its axis along local z: net-wrapped
    // round the barrel, the end showing the rolled-up hay in rings.
    MeshBuilder mb;
    Random rng(hashOf(0xBA1E, variant));
    const float r = 0.75f * rng.range(0.95f, 1.05f), half = 0.6f;
    const int sides = 20;
    const glm::vec3 barrel = glm::vec3(0.5f, 0.48f, 0.36f) * rng.range(0.85f, 1.1f), end(0.5f, 0.47f, 0.32f);
    const glm::vec3 centre(0.0f, r - 0.04f, 0.0f);
    const auto first = uint32_t(mb.vertexCount());
    for (int k = 0; k <= sides; ++k) {
        const float a = kTau * float(k) / float(sides);
        const glm::vec3 n(std::cos(a), std::sin(a), 0.0f);
        // The bale settles: a little flat where it sits.
        const float sag = 1.0f - 0.06f * std::max(0.0f, -n.y);
        const glm::vec3 c = barrel * (0.9f + 0.15f * std::sin(a * 7.0f + float(variant)));
        mb.vertex(Vertex{centre + n * (r * sag) + glm::vec3(0, 0, -half), n, c, float(Material::Plain)});
        mb.vertex(Vertex{centre + n * (r * sag) + glm::vec3(0, 0, half), n, c, float(Material::Plain)});
    }
    for (int k = 0; k < sides; ++k) {
        const uint32_t i = first + uint32_t(k * 2);
        mb.addTriangle(i, i + 2, i + 3);
        mb.addTriangle(i, i + 3, i + 1);
    }
    // The two ends, in rings (the hay rolled up), bulging a little.
    for (float side : {-1.0f, 1.0f}) {
        const glm::vec3 n(0.0f, 0.0f, side);
        const int rings = 5;
        std::vector<uint32_t> prev;
        const uint32_t mid = mb.vertex(Vertex{centre + glm::vec3(0, 0, side * (half + 0.05f)), n, end * 0.7f, float(Material::Plain)});
        for (int g = 1; g <= rings; ++g) {
            const float rr = r * float(g) / float(rings);
            const glm::vec3 c = end * ((g % 2) ? 0.85f : 1.05f) * rng.range(0.92f, 1.08f);
            std::vector<uint32_t> ring;
            for (int k = 0; k <= sides; ++k) {
                const float a = kTau * float(k) / float(sides);
                const float bulge = 0.05f * (1.0f - (rr / r) * (rr / r));
                ring.push_back(mb.vertex(Vertex{centre + glm::vec3(std::cos(a) * rr, std::sin(a) * rr, side * (half + bulge)), n, c, float(Material::Plain)}));
            }
            for (int k = 0; k < sides; ++k) {
                if (g == 1) {
                    if (side > 0.0f)
                        mb.addTriangle(mid, ring[size_t(k)], ring[size_t(k) + 1]);
                    else
                        mb.addTriangle(mid, ring[size_t(k) + 1], ring[size_t(k)]);
                } else if (side > 0.0f) {
                    mb.addTriangle(prev[size_t(k)], ring[size_t(k)], ring[size_t(k) + 1]);
                    mb.addTriangle(prev[size_t(k)], ring[size_t(k) + 1], prev[size_t(k) + 1]);
                } else {
                    mb.addTriangle(prev[size_t(k)], ring[size_t(k) + 1], ring[size_t(k)]);
                    mb.addTriangle(prev[size_t(k)], prev[size_t(k) + 1], ring[size_t(k) + 1]);
                }
            }
            prev = std::move(ring);
        }
    }
    return std::move(mb.data());
}

MeshData buildCropSheet(const World& w, int bx, int bz, float day)
{
    MeshBuilder mb;
    mb.texture = -1;
    const Farmland& farms = farmland(w);
    const Field f = farms.fieldOfBlock(bx, bz);
    if (!f.valid())
        return std::move(mb.data());
    // The block, and the ploughed-through lanes (and corner) on its low sides.
    glm::vec2 lo = w.blockMin(bx, bz), hi = lo + glm::vec2(w.settings().blockSize);
    const float rw = w.roadWidth();
    const bool laneX = farms.laneInField(bx, bz, 1), laneZ = farms.laneInField(bx, bz, 0);
    if (laneX)
        lo.x -= rw;
    if (laneZ)
        lo.y -= rw;
    const glm::vec2 cellSize = f.cellMax - f.cellMin;
    const float acrossSize = f.alongX ? cellSize.y : cellSize.x;
    const float acrossMin = f.alongX ? f.cellMin.y : f.cellMin.x;
    const float a0 = f.alongX ? lo.y : lo.x, a1 = f.alongX ? hi.y : hi.x;
    const float t0 = f.alongX ? lo.x : lo.y, t1 = f.alongX ? hi.x : hi.y;
    auto world2 = [&](float along, float across) { return f.alongX ? glm::vec2(along, across) : glm::vec2(across, along); };
    auto inField = [&](glm::vec2 p) {
        const Field g = farms.fieldAt(p);
        return g.valid() && g.cellX == f.cellX && g.cellZ == f.cellZ;
    };
    const float mat = float(Material::Foliage);
    // Rows a crop shows from far off only while they're open (young corn and
    // soy: green stripes over brown soil); a closed canopy, a drilled crop or
    // stubble is one sheet in 4 m bands.
    const float midAcross = std::clamp(((a0 + a1) * 0.5f - acrossMin) / acrossSize, 0.0f, 1.0f);
    const CropState typical = cropState(f, day, midAcross);
    const bool sheet = f.rowSpacing < 0.3f || typical.cover >= 0.85f || typical.residue;
    const float band = sheet ? 4.0f : f.rowSpacing;
    const float firstBand = sheet ? a0 : acrossMin + f.rowPhase + std::ceil((a0 - acrossMin - f.rowPhase) / band) * band;
    const float pieceLen = 8.0f;
    float tallest = 0.0f;
    for (float a = firstBand; a < a1 - 0.01f; a += band) {
        const float across = std::clamp((a + band * 0.5f - acrossMin) / acrossSize, 0.0f, 1.0f);
        const CropState s = cropState(f, day, across);
        if (s.look == CropLook::Bare || s.height < 0.05f)
            continue;
        const float width = sheet ? band : std::max(0.12f, s.cover * band * 0.98f);
        const float lo1 = sheet ? a : a - width * 0.5f, hi1 = sheet ? std::min(a + band, a1) : a + width * 0.5f;
        if (lo1 < a0 - 0.01f)
            continue;
        // A sheet over stubble sits low and lets the soil show through (it's
        // the stubble's colour mixed with the soil's); a canopy at its top.
        const float hgt = s.residue ? std::min(s.height * 0.4f, 0.12f) : s.height * 0.97f;
        const glm::vec3 base = glm::pow(s.residue ? glm::mix(soilColour(), s.colour, s.cover) : s.colour, glm::vec3(1.0f / 2.2f)) * (s.residue ? 0.85f : 0.68f);
        tallest = std::max(tallest, hgt);
        for (float t = t0; t < t1 - 0.01f; t += pieceLen) {
            const float te = std::min(t + pieceLen, t1);
            const glm::vec2 c = world2((t + te) * 0.5f, (lo1 + hi1) * 0.5f);
            if (!inField(c))
                continue;
            // Patchy over the field (wet spots, soil differences), a little different band to band.
            Random rr(hashOf(f.seed, int(std::floor(a * 10.0f)), int(std::floor(t))));
            const float patch = 0.82f + 0.36f * float(hashOf(f.seed, int(std::floor(c.x / 40.0f)), int(std::floor(c.y / 40.0f))) >> 40) / 16777216.0f;
            const glm::vec3 colour = base * patch * rr.range(0.94f, 1.06f);
            glm::vec2 q[4] = {world2(t, lo1), world2(te, lo1), world2(te, hi1), world2(t, hi1)};
            glm::vec3 v[4];
            for (int k = 0; k < 4; ++k)
                v[k] = {q[k].x, meshGround(w, q[k]) + hgt, q[k].y};
            glm::vec3 n = glm::normalize(glm::cross(v[2] - v[0], v[1] - v[0]));
            if (n.y < 0.0f)
                std::swap(v[1], v[3]), n = -n;
            const uint32_t i0 = mb.vertex(Vertex{v[0], n, colour, mat}), i1 = mb.vertex(Vertex{v[1], n, colour * 1.03f, mat});
            const uint32_t i2 = mb.vertex(Vertex{v[2], n, colour * 0.97f, mat}), i3 = mb.vertex(Vertex{v[3], n, colour, mat});
            mb.addTriangle(i0, i2, i1);
            mb.addTriangle(i0, i3, i2);
        }
    }
    // The field's edge, where tall crop stands: a wall of leaves down to the ground.
    if (tallest > 0.35f) {
        const glm::vec3 c = glm::pow(typical.colour, glm::vec3(1.0f / 2.2f)) * 0.68f;
        for (int side = 0; side < 4; ++side) {
            const bool alongEdgeX = side < 2; // edges at z = lo.y / hi.y run along x
            const float fixed = side == 0 ? lo.y : side == 1 ? hi.y : side == 2 ? lo.x : hi.x;
            const glm::vec2 outward = side == 0 ? glm::vec2(0, -1) : side == 1 ? glm::vec2(0, 1) : side == 2 ? glm::vec2(-1, 0) : glm::vec2(1, 0);
            const float e0 = alongEdgeX ? lo.x : lo.y, e1 = alongEdgeX ? hi.x : hi.y;
            for (float e = e0; e < e1 - 0.01f; e += pieceLen) {
                const float ee = std::min(e + pieceLen, e1);
                const glm::vec2 m = alongEdgeX ? glm::vec2((e + ee) * 0.5f, fixed) : glm::vec2(fixed, (e + ee) * 0.5f);
                if (!inField(m - outward * 1.0f) || inField(m + outward * 1.5f))
                    continue; // not an edge of this field (or nothing growing there)
                const CropState s = cropState(f, day, std::clamp(((f.alongX ? m.y : m.x) - acrossMin) / acrossSize, 0.0f, 1.0f));
                if (s.residue || s.height < 0.35f)
                    continue;
                const glm::vec2 p0 = alongEdgeX ? glm::vec2(e, fixed) : glm::vec2(fixed, e), p1 = alongEdgeX ? glm::vec2(ee, fixed) : glm::vec2(fixed, ee);
                const float g0 = meshGround(w, p0), g1 = meshGround(w, p1), h = s.height * 0.97f;
                const glm::vec3 n = glm::normalize(glm::vec3(outward.x, 0.2f, outward.y));
                const uint32_t j0 = mb.vertex(Vertex{{p0.x, g0 - 0.05f, p0.y}, n, c * 0.45f, mat}), j1 = mb.vertex(Vertex{{p1.x, g1 - 0.05f, p1.y}, n, c * 0.45f, mat});
                const uint32_t j2 = mb.vertex(Vertex{{p1.x, g1 + h, p1.y}, n, c * 0.85f, mat}), j3 = mb.vertex(Vertex{{p0.x, g0 + h, p0.y}, n, c * 0.85f, mat});
                bothSides(mb, j0, j1, j2, j3);
            }
        }
    }
    return std::move(mb.data());
}

// ---- CropField -----------------------------------------------------------------------------

void CropField::setDay(float day)
{
    // Redrawn every 6 game hours: enough to watch a harvest sweep a field.
    const int stamp = int(std::floor(day * 4.0f));
    if (stamp != m_stamp) {
        m_stamp = stamp;
        m_day = day;
    }
}

void CropField::clear()
{
    m_tiles.clear();
    m_sheets.clear();
}

void CropField::tilePieces(const World& w, int tx, int tz, float day, std::vector<Piece>& out, std::vector<glm::mat4>* bales)
{
    out.clear();
    const Farmland& farms = farmland(w);
    const glm::vec2 lo = w.origin() + glm::vec2(float(tx), float(tz)) * kTile, hi = lo + glm::vec2(kTile);
    // The fields reaching into this tile (it may straddle two farm cells).
    std::vector<Field> fields;
    for (int j = 0; j <= 2; ++j)
        for (int i = 0; i <= 2; ++i) {
            const Field f = farms.fieldAt(glm::mix(lo, hi, glm::vec2(float(i), float(j)) * 0.5f) + glm::vec2(i == 2 ? -0.1f : 0.1f, j == 2 ? -0.1f : 0.1f));
            if (!f.valid())
                continue;
            bool seen = false;
            for (const Field& g : fields)
                seen = seen || (g.cellX == f.cellX && g.cellZ == f.cellZ);
            if (!seen)
                fields.push_back(f);
        }
    for (const Field& f : fields) {
        const int key = spacingKey(f.crop, f.rowSpacing);
        const int rows = keyRows(key);
        const float spacing = f.rowSpacing;
        const float group = spacing * float(rows);
        const glm::vec2 cellSize = f.cellMax - f.cellMin;
        const float acrossSize = f.alongX ? cellSize.y : cellSize.x, acrossMin = f.alongX ? f.cellMin.y : f.cellMin.x;
        const float a0 = f.alongX ? lo.y : lo.x, a1 = f.alongX ? hi.y : hi.x;
        const float t0 = f.alongX ? lo.x : lo.y, t1 = f.alongX ? hi.x : hi.y;
        auto world2 = [&](float along, float across) { return f.alongX ? glm::vec2(along, across) : glm::vec2(across, along); };
        auto same = [&](glm::vec2 p) {
            const Field g = farms.fieldAt(p);
            return g.valid() && g.cellX == f.cellX && g.cellZ == f.cellZ;
        };
        const float base = acrossMin + f.rowPhase;
        const int g0 = int(std::ceil((a0 - base) / group)), g1 = int(std::floor((a1 - base - 1e-3f) / group));
        for (int g = g0; g <= g1; ++g) {
            const float a = base + float(g) * group; // the group's first row
            const float across = std::clamp((a - acrossMin) / acrossSize, 0.0f, 1.0f);
            const CropState s = cropState(f, day, across);
            if (s.look == CropLook::Bare)
                continue;
            const int rowIndex = int(std::lround((a - acrossMin) / spacing));
            const bool windrowRow = (s.look == CropLook::HaySwath || s.look == CropLook::HayBales) && (rowIndex / rows) % 3 == 0 &&
                                    ((rowIndex / rows / 3) % 8) == int(f.seed % 8u);
            for (float t = t0 + floorMod(-t0, kPieceLength); t < t1 - 0.01f; t += kPieceLength) {
                const float mid = a + group * 0.5f;
                if (!same(world2(t + 0.2f, mid)) || !same(world2(t + kPieceLength - 0.2f, mid)))
                    continue;
                Piece p;
                p.look = s.look;
                p.key = uint8_t(key);
                Random r(hashOf(f.seed, g, int(std::floor(t / kPieceLength))));
                p.variant = uint8_t(r.next() % uint32_t(kCropVariants));
                // A little taller or shorter in patches: the field's wet and dry spots.
                const glm::vec2 c = world2(t + kPieceLength * 0.5f, mid);
                const float patch = 0.9f + 0.16f * float(hashOf(f.seed, 3, int(std::floor(c.x / 23.0f)), int(std::floor(c.y / 23.0f))) >> 40) / 16777216.0f;
                p.scale = std::clamp(s.grow, 0.12f, 1.1f) * patch * r.range(0.95f, 1.04f);
                if (!tallLook(s.look) && s.look != CropLook::CornSprout && s.look != CropLook::SoySprout && s.look != CropLook::WheatShoots)
                    p.scale = r.range(0.92f, 1.06f); // stubble and cut hay: as built
                // Sheared onto the ground: along the row and across it.
                float originAcross = a;
                if (!f.alongX)
                    originAcross = a + float(rows - 1) * spacing; // local +z runs to -x: start from the far row
                const glm::vec2 o = world2(t, originAcross);
                const glm::vec2 alongDir = f.alongX ? glm::vec2(1, 0) : glm::vec2(0, 1);
                const glm::vec2 acrossDir = f.alongX ? glm::vec2(0, 1) : glm::vec2(-1, 0);
                const float h0 = meshGround(w, o);
                const float hA = meshGround(w, o + alongDir * kPieceLength);
                const float hC = meshGround(w, o + acrossDir * std::max(group, 0.76f));
                const float sx = (hA - h0) / kPieceLength, sz = (hC - h0) / std::max(group, 0.76f);
                p.origin = {o.x, h0, o.y};
                const glm::vec3 X(alongDir.x, sx, alongDir.y), Z(acrossDir.x, sz, acrossDir.y);
                p.basis = glm::mat3(X, glm::vec3(0.0f, p.scale, 0.0f), Z);
                out.push_back(p);
                if (windrowRow) {
                    Piece wr = p;
                    wr.windrow = true;
                    wr.basis = glm::mat3(X, glm::vec3(0.0f, 1.0f, 0.0f), Z);
                    wr.origin = glm::vec3(o.x, h0, o.y) + glm::vec3(acrossDir.x, sz, acrossDir.y) * (group * 0.5f);
                    if (s.look == CropLook::HaySwath)
                        out.push_back(wr);
                    else if (bales && (r.next() % 9u) == 0u) {
                        // The baler's drops: a bale every ~18 m down the windrow, its axis across it.
                        glm::mat4 m(1.0f);
                        const glm::vec3 bc = wr.origin + glm::vec3(alongDir.x, sx, alongDir.y) * (kPieceLength * 0.5f);
                        const float yaw = std::atan2(alongDir.x, alongDir.y) + r.range(-0.15f, 0.15f);
                        m = glm::translate(m, bc);
                        m = glm::rotate(m, yaw + kPi * 0.5f, glm::vec3(0, 1, 0));
                        m[3][3] = float(r.next() % uint32_t(kCropVariants)) + 1.0f; // which bale (read back below)
                        bales->push_back(m);
                    }
                }
            }
        }
    }
}

const redline::Mesh* CropField::mesh(const Piece& p, int lod) const
{
    if (p.windrow)
        return m_windrows[p.variant].get();
    const size_t slot = ((size_t(p.look) * 3 + p.key) * kCropVariants + p.variant) * 2 + size_t(lod);
    return slot < m_lib.size() ? m_lib[slot].get() : nullptr;
}

void CropField::update(const World& world, const glm::vec3& view, int budget)
{
    if (m_lib.empty()) {
        m_lib.resize(size_t(kCropLooks) * 3 * kCropVariants * 2);
        m_libTried.assign(m_lib.size(), false);
        for (int v = 0; v < kCropVariants; ++v) {
            m_windrows[size_t(v)] = std::make_shared<redline::Mesh>(buildWindrow(v));
            m_bales[size_t(v)] = std::make_shared<redline::Mesh>(buildBale(v));
        }
    }
    const glm::vec2 v(view.x, view.z);
    // Near: the tiles round the camera.
    const float reach = kRange + kTile;
    const int tx0 = int(std::floor((v.x - reach - world.origin().x) / kTile)), tx1 = int(std::floor((v.x + reach - world.origin().x) / kTile));
    const int tz0 = int(std::floor((v.y - reach - world.origin().y) / kTile)), tz1 = int(std::floor((v.y + reach - world.origin().y) / kTile));
    std::vector<std::pair<float, std::pair<int, int>>> missing;
    for (int tz = tz0; tz <= tz1; ++tz)
        for (int tx = tx0; tx <= tx1; ++tx) {
            const glm::vec2 lo = world.origin() + glm::vec2(float(tx), float(tz)) * kTile;
            const glm::vec2 d = glm::max(glm::max(lo - v, v - (lo + glm::vec2(kTile))), glm::vec2(0.0f));
            const float dist = glm::length(d);
            if (dist > reach)
                continue;
            auto it = m_tiles.find(tileKey(tx, tz));
            if (it == m_tiles.end() || it->second.stamp != m_stamp)
                missing.push_back({dist, {tx, tz}});
        }
    std::sort(missing.begin(), missing.end());
    int work = 0;
    for (const auto& m : missing) {
        if (work >= budget)
            break;
        // Quick test before the work: does any field touch this tile?
        Tile t;
        t.lo = world.origin() + glm::vec2(float(m.second.first), float(m.second.second)) * kTile;
        t.stamp = m_stamp;
        tilePieces(world, m.second.first, m.second.second, m_day, t.pieces, &t.bales);
        work += t.pieces.empty() ? 0 : 1;
        for (const Piece& p : t.pieces) {
            if (p.windrow)
                continue;
            for (int lod = 0; lod < 2; ++lod) {
                const size_t slot = ((size_t(p.look) * 3 + p.key) * kCropVariants + p.variant) * 2 + size_t(lod);
                if (m_libTried[slot])
                    continue;
                m_libTried[slot] = true;
                const MeshData d = buildCropPiece(p.look, keySpacing(p.key), keyRows(p.key), p.variant, lod);
                if (!d.indices.empty())
                    m_lib[slot] = std::make_shared<redline::Mesh>(d);
            }
        }
        m_tiles[tileKey(m.second.first, m.second.second)] = std::move(t);
    }
    for (auto it = m_tiles.begin(); it != m_tiles.end();) {
        const glm::vec2 lo = it->second.lo;
        const glm::vec2 d = glm::max(glm::max(lo - v, v - (lo + glm::vec2(kTile))), glm::vec2(0.0f));
        if (glm::length(d) > reach + 40.0f)
            it = m_tiles.erase(it);
        else
            ++it;
    }
    // Far: one sheet a field block.
    const Farmland& farms = farmland(world);
    const int last = world.blocksPerSide() - 1;
    const int bx0 = std::max(world.blockX(v.x - kSheetRange), 0), bx1 = std::min(world.blockX(v.x + kSheetRange), last);
    const int bz0 = std::max(world.blockZ(v.y - kSheetRange), 0), bz1 = std::min(world.blockZ(v.y + kSheetRange), last);
    std::vector<std::pair<float, std::pair<int, int>>> sheets;
    int checks = 0;
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            const glm::vec2 lo = world.blockMin(bx, bz);
            const glm::vec2 d = glm::max(glm::max(lo - v, v - (lo + glm::vec2(world.pitch()))), glm::vec2(0.0f));
            const float dist = glm::length(d);
            if (dist > kSheetRange)
                continue;
            const uint64_t k = tileKey(bx, bz);
            auto it = m_sheets.find(k);
            if (it != m_sheets.end() && it->second.stamp == m_stamp)
                continue;
            // Working out whether a block is a field costs the first time:
            // spread over frames (the near ones first come from the sort).
            if (it == m_sheets.end() && ++checks > budget * 60 && dist > 300.0f)
                continue;
            if (!farms.fieldBlock(bx, bz)) {
                Sheet& s = m_sheets[k];
                s.stamp = m_stamp;
                s.lo = lo;
                s.hi = lo + glm::vec2(world.pitch());
                s.mesh.reset();
                continue;
            }
            sheets.push_back({dist, {bx, bz}});
        }
    std::sort(sheets.begin(), sheets.end());
    int built = 0;
    for (const auto& s : sheets) {
        if (built++ >= budget * 2)
            break;
        Sheet& sh = m_sheets[tileKey(s.second.first, s.second.second)];
        sh.stamp = m_stamp;
        sh.lo = world.blockMin(s.second.first, s.second.second) - glm::vec2(world.roadWidth());
        sh.hi = sh.lo + glm::vec2(world.pitch());
        const MeshData d = buildCropSheet(world, s.second.first, s.second.second, m_day);
        const Field f = farms.fieldOfBlock(s.second.first, s.second.second);
        sh.rows = f.rowSpacing * (f.alongX ? 1.0f : -1.0f);
        sh.mesh = d.indices.empty() ? nullptr : std::make_unique<redline::Mesh>(d);
    }
    for (auto it = m_sheets.begin(); it != m_sheets.end();) {
        const glm::vec2 d = glm::max(glm::max(it->second.lo - v, v - it->second.hi), glm::vec2(0.0f));
        if (glm::length(d) > kSheetRange + 200.0f)
            it = m_sheets.erase(it);
        else
            ++it;
    }
}

void CropField::draw(const glm::vec3& view, std::vector<redline::MeshInstance>& instances, float time, const glm::vec3* forcedWind) const
{
    m_stats = {};
    const glm::vec2 v(view.x, view.z);
    for (const auto& [k, t] : m_tiles) {
        ++m_stats.tiles;
        m_stats.pieces += t.pieces.size();
        if (t.pieces.empty())
            continue;
        const glm::vec2 d = glm::max(glm::max(t.lo - v, v - (t.lo + glm::vec2(kTile))), glm::vec2(0.0f));
        if (glm::length(d) > kRange)
            continue;
        const glm::vec2 c = t.lo + glm::vec2(kTile * 0.5f);
        const glm::vec3 wind = localWindAt({c.x, t.pieces.front().origin.y + 1.5f, c.y}, time, forcedWind);
        const glm::vec4 sway(wind.x, wind.z, wind.y, 1024.0f + 2048.0f + 32768.0f);
        for (const Piece& p : t.pieces) {
            const glm::vec2 pc(p.origin.x + p.basis[0].x + p.basis[2].x * 0.3f, p.origin.z + p.basis[0].z + p.basis[2].z * 0.3f);
            const float dist = glm::length(pc - v);
            if (dist > kRange)
                continue;
            const int lod = dist < kDetailRange ? 0 : 1;
            const redline::Mesh* m = mesh(p, lod);
            if (!m)
                continue;
            redline::MeshInstance mi{m, p.basis, p.origin, tallLook(p.look) && !p.windrow ? sway : glm::vec4(0.0f)};
            if (lod == 0 && !p.windrow)
                mi.shadowMesh = mesh(p, 1);
            if (dist > kRange - kFadeBand)
                mi.fade = -std::clamp((dist - (kRange - kFadeBand)) / kFadeBand, 0.0f, 0.999f);
            instances.push_back(mi);
            ++m_stats.drawn;
        }
        for (const glm::mat4& b : t.bales) {
            const glm::vec3 pos(b[3]);
            if (glm::length(glm::vec2(pos.x, pos.z) - v) > 400.0f)
                continue;
            const int variant = std::clamp(int(b[3][3]) - 1, 0, kCropVariants - 1);
            instances.push_back({m_bales[size_t(variant)].get(), glm::mat3(b), pos, glm::vec4(0.0f)});
            ++m_stats.bales;
        }
    }

    for (const auto& [k, s] : m_sheets) {
        if (!s.mesh)
            continue;
        const glm::vec2 d = glm::max(glm::max(s.lo - v, v - s.hi), glm::vec2(0.0f));
        if (glm::length(d) > kSheetRange)
            continue;
        instances.push_back({s.mesh.get(), glm::mat3(1.0f), glm::vec3(0.0f), glm::vec4(kRange, kFadeBand, s.rows, 16384.0f)});
        ++m_stats.sheets;
        m_stats.sheetTriangles += s.mesh->triangleCount();
    }
}

} // namespace sandbox::trees
