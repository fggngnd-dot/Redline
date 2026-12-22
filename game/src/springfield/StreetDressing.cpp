#include "StreetDressing.h"

#include "../Random.h"
#include "../Streets.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <redline/MeshBuilder.h>

namespace sandbox::springfield {

using redline::Material;
using redline::MeshBuilder;

namespace {

constexpr float kPi = 3.14159265f;

// The Post Office's enamel green, and the red, white and blue announced on 4 July 1955.
constexpr glm::vec3 kOlive{0.13f, 0.17f, 0.065f};
constexpr glm::vec3 kPostRed{0.5f, 0.025f, 0.03f};
constexpr glm::vec3 kPostBlue{0.03f, 0.08f, 0.32f};
constexpr glm::vec3 kWhite{0.8f, 0.8f, 0.77f};
constexpr glm::vec3 kLampGreen{0.06f, 0.1f, 0.08f};
constexpr glm::vec3 kCastGrey{0.33f, 0.34f, 0.34f};
constexpr glm::vec3 kAluminium{0.62f, 0.63f, 0.64f};
constexpr glm::vec3 kGalvanised{0.26f, 0.275f, 0.28f};

// ---- Lettering ------------------------------------------------------------------
// Painted letters as strokes of an even width, for signs too few and too
// close to be worth a texture sheet. Each letter is 1 high; strokes are
// polylines, x then y.

struct Letter {
    char name;
    float width;
    std::vector<std::vector<glm::vec2>> strokes;
};

const std::vector<Letter>& letters()
{
    static const std::vector<Letter> all = {
        {'A', 0.62f, {{{0, 0}, {0.31f, 1}, {0.62f, 0}}, {{0.12f, 0.34f}, {0.5f, 0.34f}}}},
        {'E', 0.5f, {{{0.5f, 1}, {0, 1}, {0, 0}, {0.5f, 0}}, {{0, 0.52f}, {0.42f, 0.52f}}}},
        {'H', 0.56f, {{{0, 0}, {0, 1}}, {{0.56f, 0}, {0.56f, 1}}, {{0, 0.52f}, {0.56f, 0.52f}}}},
        {'I', 0.0f, {{{0, 0}, {0, 1}}}},
        {'L', 0.46f, {{{0, 1}, {0, 0}, {0.46f, 0}}}},
        {'M', 0.7f, {{{0, 0}, {0, 1}, {0.35f, 0.35f}, {0.7f, 1}, {0.7f, 0}}}},
        {'N', 0.58f, {{{0, 0}, {0, 1}, {0.58f, 0}, {0.58f, 1}}}},
        {'O', 0.58f, {{{0, 0.5f}, {0, 1}, {0.29f, 1}, {0.58f, 1}, {0.58f, 0.5f}, {0.58f, 0}, {0.29f, 0}, {0, 0}, {0, 0.5f}}}},
        {'P', 0.54f, {{{0, 0}, {0, 1}, {0.2f, 1}}, {{0.15f, 1}, {0.54f, 1}, {0.54f, 0.46f}, {0, 0.46f}}}},
        {'S', 0.54f, {{{0.54f, 0.76f}, {0.54f, 1}, {0.27f, 1}, {0, 1}, {0, 0.74f}, {0, 0.56f}, {0.27f, 0.5f}, {0.54f, 0.44f}, {0.54f, 0.26f}, {0.54f, 0}, {0.27f, 0}, {0, 0}, {0, 0.24f}}}},
        {'T', 0.56f, {{{0, 1}, {0.56f, 1}}, {{0.28f, 1}, {0.28f, 0}}}},
        {'U', 0.56f, {{{0, 1}, {0, 0.3f}, {0, 0}, {0.28f, 0}, {0.56f, 0}, {0.56f, 0.3f}, {0.56f, 1}}}},
        {'.', 0.0f, {{{0, 0.04f}, {0, 0.1f}}}},
    };
    return all;
}

// A word centred on `centre`, reading left to right along `right`, standing up along +Y.
void word(MeshBuilder& mb, const char* text, glm::vec3 centre, glm::vec3 right, float height, float stroke, glm::vec3 colour,
          Material material, float narrow = 1.0f)
{
    const glm::vec3 up(0, 1, 0);
    const float gap = 0.3f;
    auto find = [](char c) -> const Letter* {
        for (const Letter& l : letters())
            if (l.name == c)
                return &l;
        return nullptr;
    };
    const float space = gap * narrow;
    float width = -space;
    for (const char* c = text; *c; ++c)
        width += space + (find(*c) ? find(*c)->width * narrow : 0.12f);
    float x = -width * 0.5f;
    const float half = stroke * 0.5f;
    for (const char* c = text; *c; ++c) {
        const Letter* l = find(*c);
        if (!l) {
            x += 0.12f + space;
            continue;
        }
        const bool round = l->name == 'O' || l->name == 'S' || l->name == 'U' || l->name == 'P';
        for (size_t k = 0; k < l->strokes.size(); ++k) {
            std::vector<glm::vec2> line = l->strokes[k];
            // Cut the corners of the round letters twice: a smooth bowl.
            for (int pass = 0; pass < 2 && round && !(l->name == 'P' && k == 0); ++pass) {
                std::vector<glm::vec2> cut = {line.front()};
                for (size_t i = 0; i + 1 < line.size(); ++i) {
                    cut.push_back(glm::mix(line[i], line[i + 1], 0.25f));
                    cut.push_back(glm::mix(line[i], line[i + 1], 0.75f));
                }
                cut.push_back(line.back());
                line = std::move(cut);
            }
            for (glm::vec2& p : line)
                p = (p * glm::vec2(narrow, 1.0f) + glm::vec2(x, -0.5f)) * height;
            const bool closed = line.front() == line.back();
            const size_t n = line.size();
            // Each point's two edges, along the mitre of the strokes meeting there.
            std::vector<glm::vec2> left(n), rightEdge(n);
            for (size_t i = 0; i < n; ++i) {
                const glm::vec2 in = i > 0 ? line[i] - line[i - 1] : closed ? line[i] - line[n - 2] : line[1] - line[0];
                const glm::vec2 on = i + 1 < n ? line[i + 1] - line[i] : closed ? line[1] - line[0] : in;
                const glm::vec2 a = glm::normalize(in), b = glm::normalize(on);
                const glm::vec2 na(-a.y, a.x), nb(-b.y, b.x);
                const glm::vec2 sum = na + nb;
                const glm::vec2 m = glm::length(sum) < 0.01f ? na : glm::normalize(sum);
                const glm::vec2 offset = m * (half / std::max(glm::dot(m, na), 0.4f));
                left[i] = line[i] + offset;
                rightEdge[i] = line[i] - offset;
            }
            auto at = [&](glm::vec2 p) { return centre + right * p.x + up * p.y; };
            for (size_t i = 0; i + 1 < n; ++i)
                mb.quad(at(rightEdge[i]), at(rightEdge[i + 1]), at(left[i + 1]), at(left[i]), colour, material);
        }
        x += l->width * narrow + space;
    }
}

// ---- Shapes ---------------------------------------------------------------------

// A convex outline in the plane across `axis` (counter-clockwise seen from
// +axis), pushed out from `a` to `b` along it. u and v span the outline, with u x v = axis.
void slab(MeshBuilder& mb, const std::vector<glm::vec2>& outline, glm::vec3 origin, glm::vec3 u, glm::vec3 v, float a, float b,
          glm::vec3 colour, Material material)
{
    const glm::vec3 axis = glm::cross(u, v);
    auto at = [&](size_t i, float t) { return origin + u * outline[i].x + v * outline[i].y + axis * t; };
    const size_t n = outline.size();
    for (size_t i = 0; i < n; ++i) {
        const size_t j = (i + 1) % n;
        mb.quad(at(i, a), at(j, a), at(j, b), at(i, b), colour, material);
    }
    for (size_t i = 1; i + 1 < n; ++i) {
        mb.triangle(at(0, b), at(i, b), at(i + 1, b), colour, material);
        mb.triangle(at(0, a), at(i + 1, a), at(i, a), colour, material);
    }
}

// A box with a half-round top, `width` wide across x and `depth` deep: every American mailbox.
std::vector<glm::vec2> roundTop(float half, float bottom, float spring, int segments)
{
    std::vector<glm::vec2> p = {{-half, bottom}, {half, bottom}};
    for (int i = 0; i <= segments; ++i) {
        const float t = kPi * float(i) / float(segments);
        p.push_back({half * std::cos(t), spring + half * std::sin(t)});
    }
    return p;
}

void upright(MeshBuilder& mb, const std::vector<glm::vec2>& heightAndRadius, glm::vec3 colour, Material material, int segments,
             glm::vec3 at = glm::vec3(0.0f))
{
    std::vector<redline::LoftRing> rings;
    for (const glm::vec2& r : heightAndRadius)
        rings.push_back({at + glm::vec3(0, r.x, 0), r.y, r.y, colour});
    mb.loft(rings, {1, 0, 0}, {0, 0, -1}, segments, material, true, true);
}

// A tapering shaft with hollow flutes down it, as the foundries cast them.
void flutedShaft(MeshBuilder& mb, float y0, float r0, float y1, float r1, int flutes, glm::vec3 colour)
{
    const int n = flutes * 2;
    auto at = [&](int i, float y, float r) {
        const float t = 2.0f * kPi * float(i) / float(n);
        const float q = r * (i % 2 ? 0.84f : 1.0f);
        return glm::vec3(std::cos(t) * q, y, -std::sin(t) * q);
    };
    for (int i = 0; i < n; ++i)
        mb.quad(at(i, y0, r0), at(i + 1, y0, r0), at(i + 1, y1, r1), at(i, y1, r1), colour, Material::Plain);
}

// ---- The things themselves --------------------------------------------------------

// The "white way" lamp: a fluted iron post with one opal globe (the globe is
// the chunk's, so it shines from far away: WorldMeshes.cpp).
void globeLamp(MeshBuilder& mb, bool detail)
{
    const int seg = detail ? 20 : 8;
    upright(mb, {{0.0f, 0.21f}, {0.1f, 0.21f}, {0.13f, 0.185f}, {0.42f, 0.165f}, {0.5f, 0.125f}, {0.56f, 0.135f}, {0.62f, 0.095f}}, kLampGreen,
            Material::Plain, seg);
    if (detail)
        flutedShaft(mb, 0.6f, 0.088f, 2.78f, 0.058f, 12, kLampGreen);
    else
        upright(mb, {{0.6f, 0.08f}, {2.78f, 0.055f}}, kLampGreen, Material::Plain, 6);
    // The capital, and the cup the globe sits in.
    upright(mb, {{2.74f, 0.062f}, {2.79f, 0.09f}, {2.83f, 0.066f}, {2.93f, 0.075f}, {3.02f, 0.135f}, {3.09f, 0.15f}, {3.11f, 0.13f}}, kLampGreen,
            Material::Plain, seg);
    if (detail) { // the ring that ties the finial down
        upright(mb, {{3.625f, 0.07f}, {3.64f, 0.05f}, {3.67f, 0.022f}, {3.71f, 0.03f}, {3.76f, 0.004f}}, kLampGreen, Material::Plain, 12);
        mb.box({0.08f, 0.2f, -0.05f}, {0.172f, 0.38f, 0.05f}, kLampGreen * 0.7f, Material::Plain); // the hand-hole door
    }
}

// The Park-O-Meter of the 1950s: a grey cast head 20 1/2 x 7 1/4 x 3 3/4 in.
// on a pipe, its dial behind a round window (front +Z).
void parkingMeter(MeshBuilder& mb, bool detail)
{
    upright(mb, {{0.0f, 0.055f}, {0.03f, 0.055f}, {0.05f, 0.03f}, {0.98f, 0.03f}}, kCastGrey * 0.8f, Material::Plain, detail ? 14 : 6);
    const float w = 0.092f, d = 0.0476f, y0 = 0.96f, top = 1.48f;
    std::vector<glm::vec2> head = {{-0.045f, y0}, {0.045f, y0}, {w * 0.82f, y0 + 0.09f}, {w * 0.82f, y0 + 0.27f}, {w, y0 + 0.33f}};
    const int seg = detail ? 14 : 6;
    for (int i = 0; i <= seg; ++i) {
        const float t = kPi * float(i) / float(seg);
        head.push_back({w * std::cos(t), top - w + w * std::sin(t)});
    }
    head.push_back({-w, y0 + 0.33f});
    head.push_back({-w * 0.82f, y0 + 0.27f});
    head.push_back({-w * 0.82f, y0 + 0.09f});
    slab(mb, head, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, -d, d, kCastGrey, Material::Plain);
    if (!detail)
        return;
    for (float side : {1.0f, -1.0f}) { // the window shows the pointer to the driver and to the meter maid
        const glm::vec3 u(side, 0, 0), v(0, 1, 0), o(0, 0, 0);
        std::vector<glm::vec2> glass, dial;
        for (int i = 0; i <= 12; ++i) {
            const float t = kPi * float(i) / 12.0f;
            glass.push_back({0.072f * std::cos(t), 1.385f + 0.072f * std::sin(t)});
            dial.push_back({0.064f * std::cos(t), 1.389f + 0.064f * std::sin(t)});
        }
        slab(mb, glass, o, u, v, d, d + 0.004f, glm::vec3(0.1f), Material::Plain);
        slab(mb, dial, o, u, v, d + 0.004f, d + 0.006f, kWhite * 0.85f, Material::Plain);
        // Minute marks round the arc, the pointer, and the red "violation" flag down out of sight on the left.
        for (int i = 0; i <= 6; ++i) {
            const float t = kPi * (0.08f + 0.84f * float(i) / 6.0f);
            const glm::vec2 a(std::cos(t) * 0.048f, 1.392f + std::sin(t) * 0.048f), e(std::cos(t) * 0.059f, 1.392f + std::sin(t) * 0.059f);
            const glm::vec2 n = glm::normalize(e - a) * 0.0016f, s(-n.y, n.x);
            auto at = [&](glm::vec2 p) { return u * p.x + v * p.y + glm::cross(u, v) * (d + 0.0075f); };
            mb.quad(at(a - s), at(e - s), at(e + s), at(a + s), glm::vec3(0.03f), Material::Plain);
        }
        slab(mb, {{-0.003f, 1.39f}, {0.003f, 1.39f}, {0.027f, 1.434f}}, o, u, v, d + 0.006f, d + 0.008f, kPostRed, Material::Plain);
    }
    // Front: the coin slot at the right with its plate, the winding handle, the instruction plate, the cash box door.
    mb.box({0.028f, 1.325f, d}, {0.07f, 1.365f, d + 0.006f}, kAluminium, Material::Plain);
    mb.box({0.046f, 1.33f, d + 0.006f}, {0.05f, 1.36f, d + 0.008f}, glm::vec3(0.01f), Material::Plain);
    mb.box({-0.065f, 1.322f, d}, {0.018f, 1.366f, d + 0.004f}, {0.55f, 0.2f, 0.04f}, Material::Plain); // the orange decal: no pennies
    mb.box({-0.02f, 1.255f, d}, {0.02f, 1.295f, d + 0.03f}, kAluminium, Material::Plain);
    mb.box({-0.045f, 1.268f, d + 0.022f}, {0.045f, 1.282f, d + 0.034f}, kAluminium, Material::Plain);
    mb.box({-0.055f, 1.07f, d}, {0.055f, 1.21f, d + 0.006f}, kCastGrey * 0.85f, Material::Plain);
    mb.box({-0.01f, 1.13f, d + 0.006f}, {0.01f, 1.15f, d + 0.012f}, glm::vec3(0.35f, 0.27f, 0.1f), Material::Plain); // its lock
}

// The letter box on a post (No. 2: 15 1/2 x 9 1/2 x 24 in.), front +Z.
void letterBox(MeshBuilder& mb, glm::vec3 body, bool detail)
{
    upright(mb, {{0.0f, 0.13f}, {0.05f, 0.12f}, {0.1f, 0.05f}, {1.45f, 0.045f}}, body * 0.85f, Material::Plain, detail ? 14 : 6);
    const float hw = 0.197f, z0 = 0.05f, y0 = 0.88f; // hung on the post's face
    const float hd = 0.1206f;
    // The round top runs side to side.
    slab(mb, roundTop(hd, y0, y0 + 0.61f - hd, detail ? 12 : 5), {0, 0, z0 + hd}, {0, 0, -1}, {0, 1, 0}, -hw, hw, body, Material::Plain);
    if (!detail)
        return;
    const float z = z0 + hd * 2.0f;
    for (float x : {-hw - 0.006f, hw - 0.006f}) // the pressed rims
        slab(mb, roundTop(hd + 0.008f, y0 - 0.008f, y0 + 0.61f - hd, 12), {0, 0, z0 + hd}, {0, 0, -1}, {0, 1, 0}, x, x + 0.012f, body * 0.9f, Material::Plain);
    mb.box({-0.15f, y0 + 0.405f, z - 0.01f}, {0.15f, y0 + 0.47f, z + 0.014f}, body * 1.1f, Material::Plain); // the pull-down lid
    mb.box({-0.06f, y0 + 0.4f, z + 0.014f}, {0.06f, y0 + 0.415f, z + 0.04f}, kAluminium * 0.7f, Material::Plain);
    word(mb, "U.S.MAIL", {0, y0 + 0.33f, z + 0.002f}, {1, 0, 0}, 0.05f, 0.009f, kWhite, Material::Plain);
    mb.box({-0.13f, y0 + 0.05f, z}, {0.13f, y0 + 0.27f, z + 0.004f}, body * 0.92f, Material::Plain);           // the collector's door
    mb.box({-0.075f, y0 + 0.1f, z + 0.004f}, {0.075f, y0 + 0.24f, z + 0.006f}, kWhite * 0.9f, Material::Plain); // the hours card
    for (int i = 0; i < 5; ++i)
        mb.box({-0.06f, y0 + 0.12f + 0.022f * float(i), z + 0.006f}, {0.06f - 0.012f * float(i % 3), y0 + 0.126f + 0.022f * float(i), z + 0.007f},
               glm::vec3(0.08f), Material::Plain);
}

// The big round-topped collection box that took over in the 1950s, front +Z.
void collectionBox(MeshBuilder& mb, glm::vec3 body, glm::vec3 top, bool detail)
{
    const float hw = 0.255f, hd = 0.25f, y0 = 0.16f, spring = 0.97f;
    for (float x : {-hw + 0.035f, hw - 0.035f})
        for (float z : {-hd + 0.035f, hd - 0.035f})
            mb.box({x - 0.025f, 0.0f, z - 0.025f}, {x + 0.025f, y0 + 0.02f, z + 0.025f}, body * 0.8f, Material::Plain);
    slab(mb, {{-hd, y0}, {hd, y0}, {hd, spring - 0.12f}, {-hd, spring - 0.12f}}, glm::vec3(0.0f), {0, 0, -1}, {0, 1, 0}, -hw, hw, body, Material::Plain);
    slab(mb, roundTop(hd, spring - 0.12f, spring, detail ? 18 : 6), glm::vec3(0.0f), {0, 0, -1}, {0, 1, 0}, -hw, hw, top, Material::Plain);
    if (!detail)
        return;
    for (float x : {-hw - 0.008f, hw - 0.008f})
        slab(mb, roundTop(hd + 0.01f, spring - 0.12f, spring, 18), glm::vec3(0.0f), {0, 0, -1}, {0, 1, 0}, x, x + 0.016f, top * 0.9f, Material::Plain);
    // The mouth: a pull-down door under the hood, tipped back with the curve.
    mb.box({-0.19f, spring - 0.05f, hd - 0.02f}, {0.19f, spring + 0.09f, hd + 0.012f}, top * 1.1f, Material::Plain);
    mb.box({-0.1f, spring + 0.045f, hd + 0.012f}, {0.1f, spring + 0.062f, hd + 0.045f}, kAluminium * 0.7f, Material::Plain);
    word(mb, "U.S.MAIL", {0, spring - 0.19f, hd + 0.003f}, {1, 0, 0}, 0.075f, 0.014f, kWhite, Material::Plain);
    for (float s : {1.0f, -1.0f})
        word(mb, "U.S.MAIL", {s * (hw + 0.003f), spring - 0.22f, 0}, {0, 0, -s}, 0.07f, 0.013f, kWhite, Material::Plain);
    mb.box({-0.19f, y0 + 0.05f, hd}, {0.19f, spring - 0.28f, hd + 0.005f}, body * 0.92f, Material::Plain); // collection door
    mb.box({-0.07f, spring - 0.45f, hd + 0.005f}, {0.07f, spring - 0.31f, hd + 0.007f}, kWhite * 0.9f, Material::Plain);
    mb.box({0.14f, 0.5f, hd + 0.005f}, {0.165f, 0.535f, hd + 0.012f}, glm::vec3(0.35f, 0.27f, 0.1f), Material::Plain);
}

// The Bell System's aluminium and glass "Airlight" booth, sold from 1954:
// 33 1/2 in. square and 86 1/8 in. tall, a red TELEPHONE panel round the top,
// a black three-slot telephone over the shelf and a tube in the ceiling
// (door +Z, folded open). The clear glass is left as air.
void phoneBooth(MeshBuilder& mb, bool detail)
{
    const float h = 0.425f, top = 2.1876f, post = 0.022f;
    const glm::vec3 red{0.42f, 0.03f, 0.025f}, black{0.012f, 0.012f, 0.014f};
    mb.box({-h - 0.06f, 0.0f, -h - 0.06f}, {h + 0.06f, 0.05f, h + 0.06f}, {0.42f, 0.41f, 0.39f}, Material::Plain); // its slab
    for (float x : {-h + post, h - post})
        for (float z : {-h + post, h - post})
            mb.box({x - post, 0.05f, z - post}, {x + post, top, z + post}, kAluminium, Material::Plain);
    auto rail = [&](float y0, float y1, bool front) {
        mb.box({-h, y0, -h}, {h, y1, -h + 0.03f}, kAluminium, Material::Plain, false);
        mb.box({-h, y0, -h}, {-h + 0.03f, y1, h}, kAluminium, Material::Plain, false);
        mb.box({h - 0.03f, y0, -h}, {h, y1, h}, kAluminium, Material::Plain, false);
        if (front)
            mb.box({-h, y0, h - 0.03f}, {h, y1, h}, kAluminium, Material::Plain, false);
    };
    rail(0.05f, 0.14f, false);
    rail(0.72f, 0.76f, false);
    rail(1.36f, 1.39f, false);
    rail(1.92f, 1.96f, true);
    // The red band, and the roof lipping out over it.
    mb.box({-h - 0.01f, 1.96f, -h - 0.01f}, {h + 0.01f, 2.13f, h + 0.01f}, red, Material::Plain, false);
    mb.box({-h - 0.045f, 2.13f, -h - 0.045f}, {h + 0.045f, top, h + 0.045f}, kAluminium, Material::Plain, false);
    mb.box({-0.25f, 1.925f, -0.09f}, {0.25f, 1.955f, 0.09f}, {0.85f, 0.95f, 1.0f}, Material::Emissive, false); // the ceiling tube
    // The telephone on the back wall.
    mb.box({-0.16f, 0.98f, -h + 0.03f}, {0.16f, 1.66f, -h + 0.05f}, kAluminium * 0.85f, Material::Plain);
    mb.box({-0.095f, 1.16f, -h + 0.05f}, {0.095f, 1.62f, -h + 0.2f}, black, Material::Plain);
    mb.box({-h + 0.03f, 0.94f, -h + 0.03f}, {h - 0.03f, 0.965f, -h + 0.3f}, kAluminium, Material::Plain, false);
    if (!detail)
        return;
    word(mb, "TELEPHONE", {0, 2.045f, h + 0.013f}, {1, 0, 0}, 0.095f, 0.017f, kWhite, Material::Sign);
    word(mb, "TELEPHONE", {0, 2.045f, -h - 0.013f}, {-1, 0, 0}, 0.095f, 0.017f, kWhite, Material::Sign);
    word(mb, "TELEPHONE", {h + 0.013f, 2.045f, 0}, {0, 0, -1}, 0.095f, 0.017f, kWhite, Material::Sign);
    word(mb, "TELEPHONE", {-h - 0.013f, 2.045f, 0}, {0, 0, 1}, 0.095f, 0.017f, kWhite, Material::Sign);
    // The middle bar of each window wall, and the two door leaves folded in against the side.
    mb.box({-0.012f, 0.14f, -h}, {0.012f, 0.94f, -h + 0.02f}, kAluminium, Material::Plain);
    for (float x : {-h, h - 0.02f})
        mb.box({x, 0.14f, -0.012f}, {x + 0.02f, 1.92f, 0.012f}, kAluminium, Material::Plain);
    for (float x : {-h + 0.05f, -h + 0.085f}) {
        mb.box({x, 0.08f, h - 0.44f}, {x + 0.022f, 1.91f, h - 0.41f}, kAluminium, Material::Plain);
        mb.box({x, 0.08f, h - 0.07f}, {x + 0.022f, 1.91f, h - 0.04f}, kAluminium, Material::Plain);
        for (float y : {0.08f, 0.98f, 1.87f})
            mb.box({x, y, h - 0.44f}, {x + 0.022f, y + 0.04f, h - 0.04f}, kAluminium, Material::Plain, false);
    }
    // The telephone's face: three coin slots, dial, coin return; the handset on its left hook with a cloth cord.
    const float z = -h + 0.2f;
    mb.box({-0.08f, 1.6f, z - 0.1f}, {0.08f, 1.635f, z - 0.02f}, kAluminium, Material::Plain);
    for (float x : {-0.05f, 0.0f, 0.05f})
        mb.cylinder({x, 1.635f, z - 0.06f}, 0.014f, 0.006f, glm::vec3(0.02f), Material::Plain, 10);
    std::vector<glm::vec2> ring, hub;
    for (int i = 0; i < 20; ++i) {
        const float t = 2.0f * kPi * float(i) / 20.0f;
        ring.push_back({0.052f * std::cos(t), 1.45f + 0.052f * std::sin(t)});
        hub.push_back({0.02f * std::cos(t), 1.45f + 0.02f * std::sin(t)});
    }
    slab(mb, ring, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, z, z + 0.012f, kAluminium, Material::Plain);
    slab(mb, hub, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, z + 0.012f, z + 0.015f, kWhite, Material::Plain);
    for (int i = 0; i < 10; ++i) {
        const float t = 2.0f * kPi * (float(i) + 0.5f) / 12.0f + 0.9f;
        const glm::vec3 c(0.037f * std::cos(t), 1.45f + 0.037f * std::sin(t), z + 0.0125f);
        mb.box(c - glm::vec3(0.0065f, 0.0065f, 0.002f), c + glm::vec3(0.0065f, 0.0065f, 0.001f), glm::vec3(0.02f), Material::Plain, false);
    }
    mb.box({0.045f, 1.2f, z}, {0.08f, 1.24f, z + 0.008f}, kAluminium, Material::Plain);
    mb.box({-0.15f, 1.36f, z - 0.09f}, {-0.115f, 1.58f, z - 0.055f}, black, Material::Plain);
    mb.box({-0.158f, 1.34f, z - 0.095f}, {-0.107f, 1.39f, z - 0.02f}, black, Material::Plain, false);
    mb.box({-0.158f, 1.55f, z - 0.095f}, {-0.107f, 1.6f, z - 0.02f}, black, Material::Plain, false);
    for (int i = 0; i < 8; ++i) { // the cord's loop
        const float a = kPi * float(i) / 8.0f, b = kPi * float(i + 1) / 8.0f;
        const glm::vec3 p(-0.09f - 0.042f * std::cos(a), 1.34f - 0.2f * std::sin(a), z - 0.05f), q(-0.09f - 0.042f * std::cos(b), 1.34f - 0.2f * std::sin(b), z - 0.05f);
        mb.box(glm::min(p, q) - glm::vec3(0.004f), glm::max(p, q) + glm::vec3(0.004f), glm::vec3(0.1f, 0.06f, 0.03f), Material::Plain, false);
    }
    // The directory, hung under the shelf in its swivel binder.
    mb.box({0.1f, 0.63f, -h + 0.08f}, {0.34f, 0.93f, -h + 0.13f}, {0.1f, 0.09f, 0.08f}, Material::Plain, false);
    mb.box({0.11f, 0.625f, -h + 0.088f}, {0.33f, 0.64f, -h + 0.122f}, {0.7f, 0.62f, 0.35f}, Material::Plain, false);
}

// A slatted steel litter basket.
void litterBasket(MeshBuilder& mb, bool detail)
{
    const glm::vec3 green{0.07f, 0.15f, 0.09f};
    upright(mb, {{0.04f, 0.2f}, {0.08f, 0.205f}, {0.72f, 0.245f}}, glm::vec3(0.03f, 0.032f, 0.03f), Material::Plain, detail ? 16 : 8);
    if (!detail) {
        upright(mb, {{0.03f, 0.225f}, {0.85f, 0.285f}}, green, Material::Plain, 8);
        return;
    }
    const int slats = 24;
    for (int i = 0; i < slats; ++i) {
        const float t = 2.0f * kPi * float(i) / float(slats);
        const glm::vec3 r(std::cos(t), 0, std::sin(t)), s(-r.z, 0, r.x);
        const glm::vec3 a = r * 0.225f, b = r * 0.285f + glm::vec3(0, 0.85f, 0), w = s * 0.014f;
        mb.quad(a + w, a - w, b - w, b + w, green, Material::Plain);
        mb.quad(a - w, a + w, b + w, b - w, green * 0.8f, Material::Plain);
    }
    for (float y : {0.05f, 0.42f, 0.83f}) {
        const float r = 0.228f + 0.06f * y / 0.85f;
        for (int i = 0; i < slats; ++i) {
            const float a = 2.0f * kPi * float(i) / float(slats), b = 2.0f * kPi * float(i + 1) / float(slats);
            const glm::vec3 p(std::cos(a) * r, y, std::sin(a) * r), q(std::cos(b) * r, y, std::sin(b) * r), up(0, 0.03f, 0);
            mb.quad(q, p, p + up, q + up, green * 1.1f, Material::Plain);
            mb.quad(p, q, q + up, p + up, green * 0.8f, Material::Plain);
        }
    }
    // Yesterday's paper on top.
    mb.box({-0.13f, 0.7f, -0.1f}, {0.1f, 0.745f, 0.08f}, {0.55f, 0.53f, 0.47f}, Material::Plain);
}

// Wooden slats on cast-iron ends (seat faces +Z).
void slatBench(MeshBuilder& mb, bool detail)
{
    const glm::vec3 iron{0.025f, 0.03f, 0.028f}, wood{0.2f, 0.27f, 0.16f};
    const int seat = detail ? 5 : 1, back = detail ? 4 : 1;
    for (int i = 0; i < seat; ++i) {
        const float w = 0.44f / float(seat), z = -0.2f + w * float(i);
        mb.box({-1.0f, 0.42f, z}, {1.0f, 0.45f, z + w * (detail ? 0.82f : 1.0f)}, wood * (0.92f + 0.05f * float(i % 3)), Material::Plain, false);
    }
    for (int i = 0; i < back; ++i) {
        const float hgt = 0.38f / float(back), y = 0.5f + hgt * float(i), z = -0.23f - 0.1f * (y - 0.5f);
        mb.box({-1.0f, y, z - 0.03f}, {1.0f, y + hgt * (detail ? 0.78f : 1.0f), z}, wood * (0.92f + 0.05f * float((i + 1) % 3)), Material::Plain, false);
    }
    for (float x : detail ? std::vector<float>{-0.92f, 0.0f, 0.92f} : std::vector<float>{-0.92f, 0.92f}) {
        mb.box({x - 0.02f, 0.0f, 0.17f}, {x + 0.02f, 0.42f, 0.22f}, iron, Material::Plain);
        mb.box({x - 0.02f, 0.0f, -0.25f}, {x + 0.02f, 0.52f, -0.2f}, iron, Material::Plain);
        mb.box({x - 0.02f, 0.38f, -0.22f}, {x + 0.02f, 0.42f, 0.22f}, iron, Material::Plain, false);
        slab(mb, {{0.25f, 0.5f}, {0.31f, 0.9f}, {0.27f, 0.9f}, {0.2f, 0.5f}}, {x, 0, 0}, {0, 0, -1}, {0, 1, 0}, -0.02f, 0.02f, iron, Material::Plain);
        if (x != 0.0f) { // arm rests
            mb.box({x - 0.022f, 0.42f, 0.16f}, {x + 0.022f, 0.64f, 0.19f}, iron, Material::Plain);
            mb.box({x - 0.03f, 0.64f, -0.26f}, {x + 0.03f, 0.665f, 0.21f}, iron, Material::Plain, false);
        }
    }
}

// Galvanised cans and a slatted crate at the wall, before plastic bags.
void ashCans(MeshBuilder& mb, bool detail)
{
    auto can = [&](glm::vec3 at, float s, bool lid) {
        std::vector<glm::vec2> p = {{0.02f, 0.2f}, {0.06f, 0.215f}};
        for (int i = 0; detail && i < 5; ++i) { // the swaged ribs
            const float y = 0.14f + 0.1f * float(i);
            p.insert(p.end(), {{y, 0.222f}, {y + 0.02f, 0.23f}, {y + 0.04f, 0.223f}});
        }
        p.insert(p.end(), {{0.64f, 0.235f}, {0.655f, 0.245f}});
        if (lid)
            p.insert(p.end(), {{0.67f, 0.252f}, {0.7f, 0.25f}, {0.75f, 0.13f}, {0.762f, 0.03f}});
        for (glm::vec2& r : p)
            r *= s;
        upright(mb, p, kGalvanised, Material::Plain, detail ? 20 : 8, at);
        if (detail && lid)
            mb.box(at + glm::vec3(-0.06f, 0.76f * s, -0.008f), at + glm::vec3(0.06f, 0.79f * s, 0.008f), kGalvanised * 0.8f, Material::Plain);
        if (detail)
            for (float x : {-0.255f, 0.225f})
                mb.box(at + glm::vec3(x * s, 0.5f * s, -0.05f), at + glm::vec3((x + 0.03f) * s, 0.53f * s, 0.05f), kGalvanised * 0.8f, Material::Plain, false);
    };
    can({-0.33f, 0, 0.02f}, 1.0f, true);
    can({0.2f, 0, -0.04f}, 0.94f, true);
    const glm::vec3 pine{0.36f, 0.25f, 0.13f};
    const glm::vec3 lo{0.52f, 0.0f, -0.2f}, hi{0.92f, 0.3f, 0.12f};
    if (!detail) {
        mb.box(lo, hi, pine, Material::Plain);
        return;
    }
    for (int i = 0; i < 3; ++i) {
        const float y = 0.02f + 0.1f * float(i);
        const glm::vec3 c = pine * (0.9f + 0.08f * float(i));
        mb.box({lo.x, y, lo.z}, {hi.x, y + 0.075f, lo.z + 0.012f}, c, Material::Plain, false);
        mb.box({lo.x, y, hi.z - 0.012f}, {hi.x, y + 0.075f, hi.z}, c, Material::Plain, false);
        mb.box({lo.x, y, lo.z}, {lo.x + 0.012f, y + 0.075f, hi.z}, c, Material::Plain, false);
        mb.box({hi.x - 0.012f, y, lo.z}, {hi.x, y + 0.075f, hi.z}, c, Material::Plain, false);
    }
    mb.box({lo.x, 0.01f, lo.z}, {hi.x, 0.025f, hi.z}, pine * 0.8f, Material::Plain);
    for (float x : {lo.x + 0.012f, hi.x - 0.037f})
        for (float z : {lo.z + 0.012f, hi.z - 0.037f})
            mb.box({x, 0.0f, z}, {x + 0.025f, 0.3f, z + 0.025f}, pine * 0.85f, Material::Plain);
}

// Enamelled steel on a pipe: 24 in. across until the 1970s, then 30. Yellow
// with black letters until 1954, red with white ones since. It faces +Z.
void stopSign(MeshBuilder& mb, bool yellow, int year, bool detail)
{
    const float across = year != 0 && year < 1970 ? 0.61f : 0.762f;
    const float bottom = year != 0 && year < 1970 ? 1.55f : 2.1f;
    const glm::vec3 face = yellow ? glm::vec3(0.72f, 0.46f, 0.02f) : glm::vec3(0.5f, 0.02f, 0.025f);
    const glm::vec3 ink = yellow ? glm::vec3(0.015f) : kWhite;
    const glm::vec3 centre(0.0f, bottom + across * 0.5f, 0.0f);
    upright(mb, {{0.0f, 0.03f}, {bottom + across * 0.86f, 0.03f}}, kGalvanised * 0.8f, Material::Plain, detail ? 10 : 5);
    auto octagon = [&](float size) {
        std::vector<glm::vec2> p;
        for (int i = 0; i < 8; ++i) {
            const float t = kPi * (0.125f + 0.25f * float(i)), r = size * 0.5f / std::cos(kPi / 8.0f);
            p.push_back({r * std::cos(t), r * std::sin(t)});
        }
        return p;
    };
    const glm::vec3 u(1, 0, 0), v(0, 1, 0);
    slab(mb, octagon(across), centre, u, v, 0.031f, 0.034f, kGalvanised * 0.7f, Material::Plain); // its back
    slab(mb, octagon(across), centre, u, v, 0.034f, 0.036f, yellow ? face : ink, Material::Plain);
    if (yellow && detail)
        slab(mb, octagon(across * 0.955f), centre, u, v, 0.036f, 0.0365f, ink, Material::Plain);
    slab(mb, octagon(across * (yellow ? 0.915f : 0.945f)), centre, u, v, 0.0365f, 0.037f, face, Material::Plain);
    word(mb, "STOP", centre + glm::vec3(0, 0, 0.0385f), u, across * 0.33f, across * 0.056f, ink, Material::Plain, 0.68f);
    if (detail)
        for (float y : {-0.36f, 0.36f}) // the bolts
            mb.box(centre + glm::vec3(-0.008f, across * y - 0.008f, 0.037f), centre + glm::vec3(0.008f, across * y + 0.008f, 0.043f), kAluminium, Material::Plain);
}

// ---- The hanging signal ------------------------------------------------------------

constexpr float kSignalY = 5.35f;   // middle of the housing: 15 ft clear under it
constexpr float kLensPitch = 0.29f;
constexpr float kLensR = 0.1016f;   // 8 in. lenses
constexpr float kBodyHalf = 0.17f;

} // namespace

bool streetPropInYear(StreetPropKind kind, int year)
{
    if (year == 0)
        return true;
    switch (kind) {
    case StreetPropKind::ParkingMeter: return year >= 1941; // the square had them by 1947; the first anywhere were 1935
    case StreetPropKind::Payphone: return year >= 1953;     // outdoors: the aluminium booth of 1954
    case StreetPropKind::Dumpster: return year >= 1965;
    case StreetPropKind::Newsboxes: return year >= 1970;
    case StreetPropKind::UtilityBox: return year >= 1970;
    case StreetPropKind::BikeRack: return year >= 1980;
    case StreetPropKind::Pallets: return year >= 1953;
    case StreetPropKind::StopSign: return year >= 1953;
    case StreetPropKind::StopSignYellow: return year >= 1924 && year < 1960;
    default: return true;
    }
}

bool periodStreetProp(StreetPropKind kind, int year, bool detail, redline::MeshData& out)
{
    MeshBuilder mb;
    const bool past = year != 0;
    if (kind == StreetPropKind::StopSign || kind == StreetPropKind::StopSignYellow)
        stopSign(mb, kind == StreetPropKind::StopSignYellow, year, detail);
    else if (kind == StreetPropKind::Lamp && globeLamps(year))
        globeLamp(mb, detail);
    else if (kind == StreetPropKind::ParkingMeter && past && year < 1980)
        parkingMeter(mb, detail);
    else if (kind == StreetPropKind::Mailbox && past && year < 1953)
        letterBox(mb, kOlive, detail);
    else if (kind == StreetPropKind::Mailbox && past && year < 1960)
        collectionBox(mb, kOlive, kOlive, detail);
    else if (kind == StreetPropKind::Mailbox && past && year < 1970)
        collectionBox(mb, kPostBlue, kPostRed, detail);
    else if (kind == StreetPropKind::Payphone && past && year < 1990)
        phoneBooth(mb, detail);
    else if (kind == StreetPropKind::TrashCan && past && year < 1970)
        litterBasket(mb, detail);
    else if (kind == StreetPropKind::Bench && past && year < 1970)
        slatBench(mb, detail);
    else if (kind == StreetPropKind::TrashBags && past && year < 1970)
        ashCans(mb, detail);
    else
        return false;
    out = std::move(mb.data());
    return true;
}

void stopSignsForBlock(const World& w, const BlockPlan& b, int bx, int bz, std::vector<StreetProp>& out)
{
    const int year = w.settings().year;
    const float y = w.settings().kerbHeight;
    for (int cx = 0; cx < 2; ++cx)
        for (int cz = 0; cz < 2; ++cz) {
            const int lx = bx + cx, lz = bz + cz;
            if (w.intersectionKind(lx, lz) != RoadKind::Street || streets::armCount(w, lx, lz) < 3 || streets::hasSignals(w, lx, lz))
                continue;
            // The one way into the junction with this corner on its right, before the crossing.
            const Heading h = cx == 0 ? (cz == 0 ? Heading::NegZ : Heading::NegX) : (cz == 0 ? Heading::PosX : Heading::PosZ);
            if (streets::roadFrom(w, lx, lz, opposite(h)) == RoadKind::None)
                continue;
            const glm::vec2 d = headingDir(h);
            const glm::vec2 corner(cx == 0 ? b.x0 : b.x1, cz == 0 ? b.z0 : b.z1);
            const glm::vec2 p = corner - d * 2.6f + rightOf(d) * 0.55f;
            Random dice(hashOf(uint64_t(w.settings().seed), 65, lx * 4 + int(h), lz));
            // Yellow ones came down over the years after 1954, not in a day.
            const bool yellow = year != 0 && (year < 1953 || (year < 1960 && dice.chance(0.3f)));
            out.push_back({yellow ? StreetPropKind::StopSignYellow : StreetPropKind::StopSign, {p.x, y, p.y}, std::atan2(-d.x, -d.y)});
        }
}

bool globeLamps(int year) { return year != 0 && year < 1970; }
bool signalsInYear(int year) { return year == 0 || year >= 1924; }
bool hangingSignals(int year) { return year != 0 && year >= 1924 && year < 1970; }

redline::MeshData buildHangingSignal(float o, int year)
{
    MeshBuilder mb;
    // Dark green at first; yellow with black visors by the 1950s.
    const glm::vec3 body = year < 1953 ? glm::vec3(0.02f, 0.06f, 0.035f) : glm::vec3(0.6f, 0.36f, 0.02f);
    const glm::vec3 trim = year < 1953 ? body * 0.8f : glm::vec3(0.012f);
    const glm::vec3 wire(0.03f), pole(0.3f, 0.32f, 0.31f);
    const glm::vec3 c(o, kSignalY, o);
    // The strain pole on the corner, with its cap and band, and the wire out to the middle, sagging.
    upright(mb, {{0.0f, 0.19f}, {0.25f, 0.18f}, {0.32f, 0.125f}, {7.7f, 0.085f}}, pole, Material::Plain, 14);
    mb.ellipsoid({0, 7.7f, 0}, {0.1f, 0.09f, 0.1f}, pole, Material::Plain, 10, 6);
    upright(mb, {{7.3f, 0.105f}, {7.38f, 0.105f}}, pole * 0.7f, Material::Plain, 12);
    const float half = kLensPitch * 1.5f + 0.02f, hang = c.y + half + 0.62f;
    glm::vec3 last(0.0f, 7.34f, 0.0f);
    const int pieces = 10;
    for (int i = 1; i <= pieces; ++i) {
        const float t = float(i) / float(pieces);
        const glm::vec3 p(o * t, 7.34f + (hang - 7.34f) * (1.0f - (1.0f - t) * (1.0f - t)), o * t);
        const glm::vec3 side = glm::vec3(0.7071f, 0, -0.7071f) * 0.009f, up(0, 0.009f, 0);
        mb.quad(last - side, last + side, p + side, p - side, wire, Material::Plain);
        mb.quad(last + side, last - side, p - side, p + side, wire, Material::Plain);
        mb.quad(last - up, p - up, p + up, last + up, wire, Material::Plain);
        mb.quad(p - up, last - up, last + up, p + up, wire, Material::Plain);
        last = p;
    }
    // The hanger, the stepped roof and the bottom plate.
    mb.box({c.x - 0.014f, c.y + half + 0.1f, c.z - 0.014f}, {c.x + 0.014f, hang + 0.03f, c.z + 0.014f}, pole, Material::Plain, false);
    mb.box({c.x - 0.215f, c.y + half, c.z - 0.215f}, {c.x + 0.215f, c.y + half + 0.03f, c.z + 0.215f}, body, Material::Plain, false);
    mb.box({c.x - 0.16f, c.y + half + 0.03f, c.z - 0.16f}, {c.x + 0.16f, c.y + half + 0.065f, c.z + 0.16f}, body, Material::Plain, false);
    mb.box({c.x - 0.09f, c.y + half + 0.065f, c.z - 0.09f}, {c.x + 0.09f, c.y + half + 0.1f, c.z + 0.09f}, body, Material::Plain, false);
    mb.box({c.x - 0.2f, c.y - half - 0.03f, c.z - 0.2f}, {c.x + 0.2f, c.y - half, c.z + 0.2f}, body, Material::Plain, false);
    mb.box({c.x - 0.1f, c.y - half - 0.06f, c.z - 0.1f}, {c.x + 0.1f, c.y - half - 0.03f, c.z + 0.1f}, body, Material::Plain, false);
    mb.box(c - glm::vec3(kBodyHalf - 0.01f, half, kBodyHalf - 0.01f), c + glm::vec3(kBodyHalf - 0.01f, half, kBodyHalf - 0.01f), body * 0.9f, Material::Plain, false);
    // This way's face: three doors, each with its dark lens and a cutaway visor.
    const float z = c.z - kBodyHalf;
    for (int k = 0; k < 3; ++k) {
        const float y = c.y + (1.0f - float(k)) * kLensPitch;
        mb.box({c.x - 0.135f, y - 0.135f, z - 0.012f}, {c.x + 0.135f, y + 0.135f, z + 0.012f}, trim, Material::Plain, false);
        const size_t first = mb.vertexCount();
        mb.cylinder({0, 0, 0}, kLensR, 0.014f, k == 0 ? glm::vec3(0.09f, 0.012f, 0.01f) : k == 1 ? glm::vec3(0.1f, 0.055f, 0.008f) : glm::vec3(0.008f, 0.06f, 0.04f),
                    Material::Plain, 20);
        mb.transformFrom(first, glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, 0, -1), glm::vec3(0, 1, 0)), {c.x, y, z - 0.012f});
        const int seg = 14;
        const float r = kLensR + 0.014f;
        for (int i = 0; i < seg; ++i) {
            // Round the top and down past the sides, longer at the top.
            auto at = [&](int j, bool out) {
                const float t = kPi * (-0.12f + 1.24f * float(j) / float(seg));
                const float reach = 0.09f + 0.11f * std::max(0.0f, std::sin(t));
                return glm::vec3(c.x + r * std::cos(t), y + r * std::sin(t), z - 0.012f - (out ? reach : 0.0f));
            };
            mb.quad(at(i, false), at(i, true), at(i + 1, true), at(i + 1, false), trim, Material::Plain);
            mb.quad(at(i + 1, false), at(i + 1, true), at(i, true), at(i, false), trim * 0.8f, Material::Plain);
        }
    }
    return std::move(mb.data());
}

redline::MeshData buildHangingSignalLamp(float o, int lens)
{
    MeshBuilder mb;
    // Glass of the time: a blue-green "go".
    const glm::vec3 lit = lens == 0 ? glm::vec3(1.0f, 0.1f, 0.05f) : lens == 1 ? glm::vec3(1.0f, 0.55f, 0.06f) : glm::vec3(0.12f, 1.0f, 0.62f);
    mb.ellipsoid({o, kSignalY + (1.0f - float(lens)) * kLensPitch, o - kBodyHalf - 0.026f}, {kLensR * 0.96f, kLensR * 0.96f, 0.022f}, lit, Material::Emissive, 18, 8);
    return std::move(mb.data());
}

glm::vec3 hangingSignalGlowPoint(float o) { return {o, kSignalY, o - kBodyHalf - 0.6f}; }

} // namespace sandbox::springfield
