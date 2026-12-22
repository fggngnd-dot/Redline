#include "Houses.h"

#include "../Foliage.h"
#include "../Random.h"
#include "../Surfaces.h"
#include "HouseSurfaces.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>
#include <initializer_list>
#include <vector>

namespace sandbox::springfield {

using redline::Material;
using redline::MeshBuilder;

namespace {

constexpr float kStorey = 3.0f;

template <size_t N>
const glm::vec3& pickOf(Random& rng, const glm::vec3 (&items)[N])
{
    return items[rng.next() % N];
}

glm::vec3 shade(Random& rng, glm::vec3 c, float a) { return c * (1.0f + (rng.unit() - 0.5f) * 2.0f * a); }

// A wall in its own coordinates: u along it (left to right as you face it), v up, d out of it. Walls are
// axis-aligned, so a box in these is an ordinary box.
struct Wall {
    glm::vec3 o{0.0f}, t{0.0f}, n{0.0f};
    float len = 0.0f;

    glm::vec3 at(float u, float v, float d = 0.0f) const { return o + t * u + glm::vec3(0, v, 0) + n * d; }
    void rect(MeshBuilder& mb, float u0, float u1, float v0, float v1, float d, glm::vec3 c, Material m = Material::Plain) const
    {
        if (u1 - u0 > 1e-3f && v1 - v0 > 1e-3f)
            mb.quad(at(u0, v0, d), at(u1, v0, d), at(u1, v1, d), at(u0, v1, d), c, m);
    }
    void box(MeshBuilder& mb, float u0, float u1, float v0, float v1, float d0, float d1, glm::vec3 c, Material m = Material::Plain) const
    {
        const glm::vec3 a = at(u0, v0, d0), b = at(u1, v1, d1);
        mb.box(glm::min(a, b), glm::max(a, b), c, m, false);
    }
    // Trim on the wall: a box without the back you never see.
    void trim(MeshBuilder& mb, float u0, float u1, float v0, float v1, float d0, float d1, glm::vec3 c) const
    {
        rect(mb, u0, u1, v0, v1, d1, c);
        mb.quad(at(u0, v0, d0), at(u0, v0, d1), at(u0, v1, d1), at(u0, v1, d0), c, Material::Plain);
        mb.quad(at(u1, v0, d1), at(u1, v0, d0), at(u1, v1, d0), at(u1, v1, d1), c, Material::Plain);
        mb.quad(at(u0, v1, d1), at(u1, v1, d1), at(u1, v1, d0), at(u0, v1, d0), c, Material::Plain);
        mb.quad(at(u0, v0, d0), at(u1, v0, d0), at(u1, v0, d1), at(u0, v0, d1), c, Material::Plain);
    }
    // A wall of its own on a rectangle of this one's ground (u0..u1, back at d0, front at d1): 0 front, 1 right, 2 back, 3 left.
    Wall side(int which, float u0, float u1, float d0, float d1) const
    {
        switch (which) {
        case 0: return {at(u0, 0, d1), t, n, u1 - u0};
        case 1: return {at(u1, 0, d1), -n, t, d1 - d0};
        case 2: return {at(u1, 0, d0), -t, -n, u1 - u0};
        default: return {at(u0, 0, d0), n, -t, d1 - d0};
        }
    }
};

// The front of a rectangle facing `facing` (Lot::facing), its foot at y; *depth gets how far back it goes.
Wall frontOf(glm::vec2 lo, glm::vec2 hi, int facing, float y, float* depth)
{
    const float w = hi.x - lo.x, d = hi.y - lo.y;
    *depth = facing < 2 ? d : w;
    switch (facing) {
    case 0: return {{hi.x, y, lo.y}, {-1, 0, 0}, {0, 0, -1}, w};
    case 1: return {{lo.x, y, hi.y}, {1, 0, 0}, {0, 0, 1}, w};
    case 2: return {{lo.x, y, lo.y}, {0, 0, 1}, {-1, 0, 0}, d};
    default: return {{hi.x, y, hi.y}, {0, 0, -1}, {1, 0, 0}, d};
    }
}

struct Draw {
    MeshBuilder& mb;
    const HouseLook& look;
    int level;
    bool solid;
    bool fine() const { return level == 0 && !solid; } // small trim
};

// ---- Roofs -----------------------------------------------------------------------

// One plane of a roof with its thickness: three or four corners, the first two along the eave, counter-clockwise from
// above. The shingle courses run along the eave whichever way it faces.
void roofPlane(const Draw& dr, std::initializer_list<glm::vec3> corners)
{
    MeshBuilder& mb = dr.mb;
    const std::vector<glm::vec3> p(corners);
    const glm::vec3 along = glm::normalize(p[1] - p[0]);
    const glm::vec3 n = glm::normalize(glm::cross(p[1] - p[0], p[2] - p[0]));
    const glm::vec3 up = glm::cross(n, along);
    mb.texture = dr.look.roofTex;
    const size_t first = mb.vertexCount();
    if (p.size() == 4)
        mb.quad(p[0], p[1], p[2], p[3], dr.look.roof, Material::Plain);
    else
        mb.triangle(p[0], p[1], p[2], dr.look.roof, Material::Plain);
    auto& verts = mb.data().vertices;
    for (size_t i = first; i < verts.size(); ++i)
        verts[i].uv = {glm::dot(verts[i].position, along), -glm::dot(verts[i].position - p[0], up)};
    if (dr.level > 1)
        return;
    // The boarded underside, and the fascia round the edge.
    mb.texture = houseSurfaces().paint;
    const glm::vec3 h = n * 0.14f;
    const glm::vec3 soffit = dr.look.trim * 0.82f;
    if (p.size() == 4)
        mb.quad(p[3] - h, p[2] - h, p[1] - h, p[0] - h, soffit, Material::Plain);
    else
        mb.triangle(p[2] - h, p[1] - h, p[0] - h, soffit, Material::Plain);
    for (size_t i = 0; i < p.size(); ++i) {
        const glm::vec3 a = p[i], b = p[(i + 1) % p.size()];
        mb.quad(a - h, b - h, b, a, dr.look.trim, Material::Plain);
    }
}

struct Gable {
    float u0, u1, d0, d1; // walls under it, in the front wall's frame (d0 the back)
    float eave, rise;     // wall top above the ground, and the ridge above that
    bool ridgeAlongStreet;
    float eaveOut = 0.45f, endOut = 0.4f;
    bool endFront = true, endBack = true; // draw the wall in the gable (front/back, or right/left)
};

float slopeOf(const Gable& g) { return g.rise / ((g.ridgeAlongStreet ? g.d1 - g.d0 : g.u1 - g.u0) * 0.5f); }

void gableRoof(const Draw& dr, const Wall& f, const Gable& g, int endTex, glm::vec3 endTint)
{
    const float up = 0.16f; // the roof lies on top of the rafters
    const float e = g.eave - g.eaveOut * slopeOf(g) + up, top = g.eave + g.rise + up;
    MeshBuilder& mb = dr.mb;
    if (g.ridgeAlongStreet) {
        const float dm = (g.d0 + g.d1) * 0.5f, a = g.u0 - g.endOut, b = g.u1 + g.endOut;
        roofPlane(dr, {f.at(a, e, g.d1 + g.eaveOut), f.at(b, e, g.d1 + g.eaveOut), f.at(b, top, dm), f.at(a, top, dm)});
        roofPlane(dr, {f.at(b, e, g.d0 - g.eaveOut), f.at(a, e, g.d0 - g.eaveOut), f.at(a, top, dm), f.at(b, top, dm)});
        mb.texture = endTex;
        if (g.endFront)
            mb.triangle(f.at(g.u1, g.eave, g.d1), f.at(g.u1, g.eave, g.d0), f.at(g.u1, g.eave + g.rise, dm), endTint, Material::Plain);
        if (g.endBack)
            mb.triangle(f.at(g.u0, g.eave, g.d0), f.at(g.u0, g.eave, g.d1), f.at(g.u0, g.eave + g.rise, dm), endTint, Material::Plain);
    } else {
        const float um = (g.u0 + g.u1) * 0.5f, a = g.d0 - (g.endBack ? g.endOut : 0.0f), b = g.d1 + g.endOut;
        roofPlane(dr, {f.at(g.u1 + g.eaveOut, e, b), f.at(g.u1 + g.eaveOut, e, a), f.at(um, top, a), f.at(um, top, b)});
        roofPlane(dr, {f.at(g.u0 - g.eaveOut, e, a), f.at(g.u0 - g.eaveOut, e, b), f.at(um, top, b), f.at(um, top, a)});
        mb.texture = endTex;
        if (g.endFront)
            mb.triangle(f.at(g.u0, g.eave, g.d1), f.at(g.u1, g.eave, g.d1), f.at(um, g.eave + g.rise, g.d1), endTint, Material::Plain);
        if (g.endBack)
            mb.triangle(f.at(g.u1, g.eave, g.d0), f.at(g.u0, g.eave, g.d0), f.at(um, g.eave + g.rise, g.d0), endTint, Material::Plain);
    }
}

// All four sides slope.
void hipRoof(const Draw& dr, const Wall& f, float u0, float u1, float d0, float d1, float eave, float rise, float out)
{
    const float half = std::min(u1 - u0, d1 - d0) * 0.5f;
    const float e = eave - out * rise / half + 0.16f, top = eave + rise + 0.16f;
    u0 -= out, u1 += out, d0 -= out, d1 += out;
    const float reach = half + out;
    glm::vec3 r0, r1; // the ridge's ends: left and right, or front and back
    const glm::vec3 fl = f.at(u0, e, d1), fr = f.at(u1, e, d1), br = f.at(u1, e, d0), bl = f.at(u0, e, d0);
    if (u1 - u0 >= d1 - d0) {
        r0 = f.at(u0 + reach, top, (d0 + d1) * 0.5f);
        r1 = f.at(u1 - reach, top, (d0 + d1) * 0.5f);
        if (glm::length(r1 - r0) < 0.05f) {
            roofPlane(dr, {fl, fr, r1});
            roofPlane(dr, {br, bl, r1});
        } else {
            roofPlane(dr, {fl, fr, r1, r0});
            roofPlane(dr, {br, bl, r0, r1});
        }
        roofPlane(dr, {fr, br, r1});
        roofPlane(dr, {bl, fl, r0});
    } else {
        r0 = f.at((u0 + u1) * 0.5f, top, d1 - reach);
        r1 = f.at((u0 + u1) * 0.5f, top, d0 + reach);
        roofPlane(dr, {fr, br, r1, r0});
        roofPlane(dr, {bl, fl, r0, r1});
        roofPlane(dr, {fl, fr, r0});
        roofPlane(dr, {br, bl, r1});
    }
}

// ---- Windows and doors ----------------------------------------------------------------

enum class Pane : uint8_t { OneOverOne, ThreeOverOne, SixOverSix, Picture, Slider };

struct Opening {
    float u0, u1, v0, v1; // on its wall, v above the ground
    Pane pane = Pane::OneOverOne;
    bool door = false, garage = false, shutters = false, awning = false;
    int sashes = 1; // side by side in one frame
};

void glassPane(MeshBuilder& mb, const Wall& w, float u0, float u1, float v0, float v1, float d, uint64_t seed)
{
    // Vertex colour = (room seed, width / 4 m, height / 4 m), for the room behind it.
    Random r(seed);
    mb.texture = -1;
    const size_t first = mb.vertexCount();
    w.rect(mb, u0, u1, v0, v1, d, {r.unit(), (u1 - u0) / 4.0f, (v1 - v0) / 4.0f}, Material::Window);
    auto& verts = mb.data().vertices;
    const glm::vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
    for (size_t k = 0; k < 4 && first + k < verts.size(); ++k)
        verts[first + k].uv = uvs[k];
}

void reveal(MeshBuilder& mb, const Wall& w, const Opening& o, float deep, glm::vec3 c)
{
    mb.quad(w.at(o.u0, o.v0, 0), w.at(o.u0, o.v0, -deep), w.at(o.u0, o.v1, -deep), w.at(o.u0, o.v1, 0), c, Material::Plain);
    mb.quad(w.at(o.u1, o.v0, -deep), w.at(o.u1, o.v0, 0), w.at(o.u1, o.v1, 0), w.at(o.u1, o.v1, -deep), c, Material::Plain);
    mb.quad(w.at(o.u0, o.v1, -deep), w.at(o.u1, o.v1, -deep), w.at(o.u1, o.v1, 0), w.at(o.u0, o.v1, 0), c * 0.8f, Material::Plain);
    mb.quad(w.at(o.u0, o.v0, 0), w.at(o.u1, o.v0, 0), w.at(o.u1, o.v0, -deep), w.at(o.u0, o.v0, -deep), c, Material::Plain);
}

// A striped aluminium awning on its brackets.
void awning(const Draw& dr, const Wall& w, float u0, float u1, float v1, glm::vec3 stripe)
{
    MeshBuilder& mb = dr.mb;
    mb.texture = surfaces().metal;
    const float out = 0.75f, drop = 0.5f, y = v1 + 0.16f;
    u0 -= 0.12f, u1 += 0.12f;
    const int n = std::max(3, int((u1 - u0) / 0.2f)) | 1;
    for (int k = 0; k < n; ++k) {
        const float a = glm::mix(u0, u1, float(k) / float(n)), b = glm::mix(u0, u1, float(k + 1) / float(n));
        const glm::vec3 c = k % 2 ? stripe * 1.5f : glm::vec3(1.55f);
        mb.quad(w.at(a, y - drop, out), w.at(b, y - drop, out), w.at(b, y, 0.02f), w.at(a, y, 0.02f), c, Material::Plain);
        mb.quad(w.at(b, y - drop - 0.01f, out), w.at(a, y - drop - 0.01f, out), w.at(a, y - 0.01f, 0.02f), w.at(b, y - 0.01f, 0.02f), c * 0.6f, Material::Plain);
        // The scalloped valance.
        w.rect(mb, a, b, y - drop - (k % 2 ? 0.13f : 0.10f), y - drop, out, c);
        mb.quad(w.at(b, y - drop - 0.12f, out - 0.01f), w.at(a, y - drop - 0.12f, out - 0.01f), w.at(a, y - drop, out - 0.01f), w.at(b, y - drop, out - 0.01f), c * 0.6f,
                Material::Plain);
    }
    for (float u : {u0, u1 - 0.02f})
        w.box(mb, u, u + 0.02f, y - drop - 0.02f, y - drop + 0.01f, 0.0f, out, glm::vec3(1.2f));
}

void window(const Draw& dr, const Wall& w, const Opening& o, uint64_t seed)
{
    MeshBuilder& mb = dr.mb;
    const HouseLook& look = dr.look;
    const float deep = look.masonryWall ? 0.11f : 0.06f;
    if (dr.level > 0 || dr.solid) {
        glassPane(mb, w, o.u0, o.u1, o.v0, o.v1, dr.solid ? 0.0f : 0.004f, seed);
        return;
    }
    const Surfaces& s = surfaces();
    mb.texture = houseSurfaces().paint;
    reveal(mb, w, o, deep, look.trim * 0.9f);
    const glm::vec3 sash = look.trim * 0.96f;
    const float each = (o.u1 - o.u0) / float(o.sashes);
    for (int k = 0; k < o.sashes; ++k) {
        const float u0 = o.u0 + each * float(k), u1 = u0 + each;
        glassPane(mb, w, u0, u1, o.v0, o.v1, -deep, hashOf(seed, k / 2));
        mb.texture = houseSurfaces().paint;
        const float mid = (o.v0 + o.v1) * 0.5f, st = 0.045f, d = -deep + 0.012f, dUp = -deep + 0.026f;
        // The stiles and rails, the upper sash standing in front of the lower one.
        auto bar = [&](float a, float b, float c, float e, float dd) { w.rect(mb, a, b, c, e, dd, sash); };
        const bool hung = o.pane != Pane::Picture && o.pane != Pane::Slider;
        bar(u0, u0 + st, o.v0, o.v1, d);
        bar(u1 - st, u1, o.v0, o.v1, d);
        bar(u0, u1, o.v0, o.v0 + st * 1.4f, d);
        bar(u0, u1, o.v1 - st, o.v1, d);
        if (hung)
            w.trim(mb, u0, u1, mid - 0.022f, mid + 0.022f, -deep, dUp, sash);
        if (o.pane == Pane::Slider)
            bar((u0 + u1) * 0.5f - 0.025f, (u0 + u1) * 0.5f + 0.025f, o.v0, o.v1, dUp);
        const int across = o.pane == Pane::ThreeOverOne || o.pane == Pane::SixOverSix ? 3 : 1;
        for (int i = 1; i < across; ++i) {
            const float u = glm::mix(u0 + st, u1 - st, float(i) / float(across));
            bar(u - 0.009f, u + 0.009f, o.pane == Pane::SixOverSix ? o.v0 : mid, o.v1, d);
        }
        if (o.pane == Pane::SixOverSix)
            for (float v : {(o.v0 + mid) * 0.5f, (mid + o.v1) * 0.5f})
                bar(u0, u1, v - 0.009f, v + 0.009f, d);
        if (k > 0) // the mullion between two sashes
            w.trim(mb, u0 - 0.05f, u0 + 0.05f, o.v0, o.v1, -deep, 0.02f, look.trim);
    }
    if (look.masonryWall) {
        // A sloping sill and a soldier course of brick over the head.
        mb.texture = s.limestone;
        w.trim(mb, o.u0 - 0.1f, o.u1 + 0.1f, o.v0 - 0.09f, o.v0, 0.0f, 0.05f, glm::vec3(0.95f));
        mb.texture = s.brickRed;
        w.trim(mb, o.u0 - 0.1f, o.u1 + 0.1f, o.v1, o.v1 + 0.2f, 0.0f, 0.02f, glm::vec3(0.85f));
        mb.texture = houseSurfaces().paint;
    } else {
        const float cw = 0.11f;
        w.trim(mb, o.u0 - cw, o.u0, o.v0, o.v1, 0.0f, 0.03f, look.trim);
        w.trim(mb, o.u1, o.u1 + cw, o.v0, o.v1, 0.0f, 0.03f, look.trim);
        w.trim(mb, o.u0 - cw, o.u1 + cw, o.v1, o.v1 + 0.14f, 0.0f, 0.035f, look.trim);
        w.trim(mb, o.u0 - cw - 0.03f, o.u1 + cw + 0.03f, o.v1 + 0.14f, o.v1 + 0.17f, 0.0f, 0.06f, look.trim); // the drip cap
        w.trim(mb, o.u0 - cw - 0.03f, o.u1 + cw + 0.03f, o.v0 - 0.05f, o.v0, -0.02f, 0.065f, look.trim);
        w.trim(mb, o.u0 - cw, o.u1 + cw, o.v0 - 0.15f, o.v0 - 0.05f, 0.0f, 0.025f, look.trim);
    }
    if (o.shutters) {
        mb.texture = s.wood;
        const float edge = look.masonryWall ? 0.02f : 0.12f;
        for (int side = 0; side < 2; ++side) {
            const float a = side ? o.u1 + edge : o.u0 - edge - 0.36f;
            w.trim(mb, a, a + 0.36f, o.v0, o.v1, 0.0f, 0.035f, look.accent * 1.4f);
            const float mid = (o.v0 + o.v1) * 0.5f;
            for (int half = 0; half < 2; ++half) // two sunk panels
                w.rect(mb, a + 0.06f, a + 0.3f, half ? mid + 0.04f : o.v0 + 0.08f, half ? o.v1 - 0.08f : mid - 0.04f, 0.037f, look.accent * 1.1f);
        }
    }
    if (o.awning)
        awning(dr, w, o.u0, o.u1, o.v1, look.accent);
    mb.texture = -1;
}

void frontDoor(const Draw& dr, const Wall& w, const Opening& o, bool front, uint64_t seed)
{
    MeshBuilder& mb = dr.mb;
    const HouseLook& look = dr.look;
    const Surfaces& s = surfaces();
    const float deep = 0.09f;
    const glm::vec3 c = front ? look.doorColour : look.trim * 0.9f;
    mb.texture = houseSurfaces().paint;
    w.rect(mb, o.u0, o.u1, o.v0, o.v1, dr.solid ? 0.0f : -deep, c);
    if (!dr.fine())
        return;
    reveal(mb, w, o, deep, look.trim * 0.85f);
    w.trim(mb, o.u0 - 0.12f, o.u0, o.v0, o.v1 + 0.14f, 0.0f, 0.035f, look.trim);
    w.trim(mb, o.u1, o.u1 + 0.12f, o.v0, o.v1 + 0.14f, 0.0f, 0.035f, look.trim);
    w.trim(mb, o.u0, o.u1, o.v1, o.v1 + 0.14f, 0.0f, 0.035f, look.trim);
    w.trim(mb, o.u0 - 0.02f, o.u1 + 0.02f, o.v0 - 0.03f, o.v0 + 0.015f, -deep, 0.05f, glm::vec3(0.45f, 0.38f, 0.3f)); // the sill
    // A light in the top half, panels below it.
    const float wide = o.u1 - o.u0;
    w.trim(mb, o.u0 + 0.12f, o.u1 - 0.12f, o.v0 + 1.05f, o.v1 - 0.14f, -deep, -deep + 0.02f, c * 0.8f);
    glassPane(mb, w, o.u0 + 0.16f, o.u1 - 0.16f, o.v0 + 1.09f, o.v1 - 0.18f, -deep + 0.022f, seed);
    mb.texture = houseSurfaces().paint;
    for (int k = 0; k < 2; ++k) {
        const float a = o.u0 + 0.12f + (wide - 0.2f) * 0.5f * float(k);
        w.trim(mb, a, a + (wide - 0.28f) * 0.5f, o.v0 + 0.22f, o.v0 + 0.9f, -deep, -deep + 0.014f, c * 1.08f);
    }
    mb.texture = s.metal;
    w.box(mb, o.u1 - 0.11f, o.u1 - 0.05f, o.v0 + 0.94f, o.v0 + 1.0f, -deep, -deep + 0.07f, {1.5f, 1.2f, 0.6f});
    if (front) {
        // The porch light, the house number and the letter box beside the door.
        w.box(mb, o.u1 + 0.2f, o.u1 + 0.32f, o.v0 + 1.78f, o.v0 + 1.83f, 0.0f, 0.12f, glm::vec3(0.25f));
        mb.texture = -1;
        w.box(mb, o.u1 + 0.215f, o.u1 + 0.305f, o.v0 + 1.64f, o.v0 + 1.78f, 0.02f, 0.11f, {1.0f, 0.84f, 0.58f}, Material::Emissive);
        mb.texture = s.metal;
        w.box(mb, o.u0 - 0.55f, o.u0 - 0.22f, o.v0 + 1.2f, o.v0 + 1.42f, 0.0f, 0.1f, glm::vec3(0.22f));
    }
    mb.texture = -1;
}

void garageDoor(const Draw& dr, const Wall& w, const Opening& o, glm::vec3 c, bool swinging)
{
    MeshBuilder& mb = dr.mb;
    const Surfaces& s = surfaces();
    const float deep = 0.12f;
    mb.texture = houseSurfaces().paint;
    w.rect(mb, o.u0, o.u1, o.v0, o.v1, dr.solid ? 0.0f : -deep, c);
    if (!dr.fine())
        return;
    reveal(mb, w, o, deep, dr.look.trim * 0.85f);
    w.trim(mb, o.u0 - 0.12f, o.u0, o.v0, o.v1 + 0.14f, 0.0f, 0.03f, dr.look.trim);
    w.trim(mb, o.u1, o.u1 + 0.12f, o.v0, o.v1 + 0.14f, 0.0f, 0.03f, dr.look.trim);
    w.trim(mb, o.u0, o.u1, o.v1, o.v1 + 0.14f, 0.0f, 0.03f, dr.look.trim);
    if (swinging) {
        // A pair of hinged board doors, braced in a Z, on strap hinges.
        const float mid = (o.u0 + o.u1) * 0.5f;
        for (int k = 0; k < 2; ++k) {
            const float a = k ? mid + 0.01f : o.u0 + 0.02f, b = k ? o.u1 - 0.02f : mid - 0.01f;
            for (float v : {o.v0 + 0.12f, (o.v0 + o.v1) * 0.5f, o.v1 - 0.28f})
                w.trim(mb, a, b, v, v + 0.15f, -deep, -deep + 0.03f, c * 0.92f);
            const float lo = o.v0 + 0.27f, hi = (o.v0 + o.v1) * 0.5f, e = -deep + 0.025f;
            const float p = k ? b : a, q = k ? a : b, out = k ? -0.16f : 0.16f;
            const glm::vec3 brace[4] = {w.at(p, lo, e), w.at(p + out, lo, e), w.at(q, hi, e), w.at(q - out, hi, e)};
            k ? mb.quad(brace[1], brace[0], brace[3], brace[2], c * 0.92f, Material::Plain)
              : mb.quad(brace[0], brace[1], brace[2], brace[3], c * 0.92f, Material::Plain);
        }
        mb.texture = -1;
        w.rect(mb, mid - 0.008f, mid + 0.008f, o.v0, o.v1, -deep + 0.004f, glm::vec3(0.04f));
        return;
    }
    // A sectional door: four rows of raised panels, a groove between rows.
    const int cols = std::max(4, int(std::lround((o.u1 - o.u0) / 0.62f)));
    const float ph = (o.v1 - o.v0) / 4.0f, pw = (o.u1 - o.u0) / float(cols);
    for (int r = 0; r < 4; ++r) {
        mb.texture = -1;
        w.rect(mb, o.u0, o.u1, o.v0 + ph * float(r) - 0.006f, o.v0 + ph * float(r) + 0.006f, -deep + 0.003f, c * 0.35f);
        mb.texture = houseSurfaces().paint;
        for (int k = 0; k < cols; ++k)
            w.trim(mb, o.u0 + pw * float(k) + 0.07f, o.u0 + pw * float(k + 1) - 0.07f, o.v0 + ph * float(r) + 0.1f, o.v0 + ph * float(r + 1) - 0.1f, -deep, -deep + 0.016f,
                   c * 1.04f);
    }
    mb.texture = -1;
}

// ---- Walls -------------------------------------------------------------------------------

// A wall from v0 to v1 with its openings cut out of it.
void wall(const Draw& dr, const Wall& w, float v0, float v1, std::vector<Opening> holes, int tex, glm::vec3 tint, uint64_t seed, bool front)
{
    MeshBuilder& mb = dr.mb;
    if (dr.level > 1) {
        mb.texture = tex;
        w.rect(mb, 0.0f, w.len, v0, v1, 0.0f, tint);
        for (size_t i = 0; i < holes.size(); ++i)
            if (!holes[i].door && !holes[i].garage)
                glassPane(mb, w, holes[i].u0, holes[i].u1, holes[i].v0, holes[i].v1, 0.03f, hashOf(seed, i));
        return;
    }
    // Cut the wall into the rows the openings start and stop at, then each row into the runs between them.
    std::vector<float> rows{v0, v1};
    for (const Opening& o : holes) {
        rows.push_back(std::clamp(o.v0, v0, v1));
        rows.push_back(std::clamp(o.v1, v0, v1));
    }
    std::sort(rows.begin(), rows.end());
    std::sort(holes.begin(), holes.end(), [](const Opening& a, const Opening& b) { return a.u0 < b.u0; });
    mb.texture = tex;
    for (size_t r = 0; r + 1 < rows.size(); ++r) {
        if (rows[r + 1] - rows[r] < 1e-3f)
            continue;
        const float mid = (rows[r] + rows[r + 1]) * 0.5f;
        float u = 0.0f;
        for (const Opening& o : holes) {
            if (mid < o.v0 || mid > o.v1)
                continue;
            w.rect(mb, u, o.u0, rows[r], rows[r + 1], 0.0f, tint);
            u = std::max(u, o.u1);
        }
        w.rect(mb, u, w.len, rows[r], rows[r + 1], 0.0f, tint);
    }
    for (size_t i = 0; i < holes.size(); ++i) {
        const uint64_t own = hashOf(seed, i);
        if (holes[i].garage)
            garageDoor(dr, w, holes[i], dr.look.trim, false);
        else if (holes[i].door)
            frontDoor(dr, w, holes[i], front, own);
        else
            window(dr, w, holes[i], own);
    }
    mb.texture = -1;
}

// ---- Porches -------------------------------------------------------------------------------

enum class Post : uint8_t { Turned, Column, Battered, Stone, Iron, Square };

// Balusters between two posts, along the wall's u or straight out from it.
void railing(const Draw& dr, const Wall& f, float a, float b, float across, bool alongU, float y, glm::vec3 c, bool turned)
{
    if (b - a < 0.35f)
        return;
    MeshBuilder& mb = dr.mb;
    auto bar = [&](float p, float q, float v0, float v1, float half) {
        alongU ? f.box(mb, p, q, v0, v1, across - half, across + half, c) : f.box(mb, across - half, across + half, v0, v1, p, q, c);
    };
    bar(a, b, y + 0.68f, y + 0.75f, 0.045f);
    if (!dr.fine())
        return;
    bar(a, b, y + 0.1f, y + 0.15f, 0.03f);
    const int n = std::max(2, int((b - a) / 0.13f));
    for (int k = 1; k < n; ++k) {
        const float p = glm::mix(a, b, float(k) / float(n));
        bar(p - 0.018f, p + 0.018f, y + 0.15f, y + 0.68f, 0.018f);
        if (turned)
            bar(p - 0.028f, p + 0.028f, y + 0.36f, y + 0.46f, 0.028f);
    }
}

// Four sloping sides: a bungalow's tapered post.
void tapered(MeshBuilder& mb, const Wall& f, float u, float d, float y0, float y1, float foot, float head, glm::vec3 c)
{
    auto p = [&](int i, bool top) {
        static const float su[4] = {-1, 1, 1, -1}, sd[4] = {1, 1, -1, -1};
        const float h = top ? head : foot;
        return f.at(u + su[i] * h, top ? y1 : y0, d + sd[i] * h);
    };
    for (int i = 0; i < 4; ++i)
        mb.quad(p(i, false), p((i + 1) % 4, false), p((i + 1) % 4, true), p(i, true), c, Material::Plain);
}

void post(const Draw& dr, const Wall& f, Post kind, float u, float d, float floor, float top)
{
    MeshBuilder& mb = dr.mb;
    const HouseLook& look = dr.look;
    const Surfaces& s = surfaces();
    mb.texture = houseSurfaces().paint;
    const glm::vec3 c = look.trim;
    auto block = [&](float half, float y0, float y1, glm::vec3 col) { f.box(mb, u - half, u + half, y0, y1, d - half, d + half, col); };
    switch (kind) {
    case Post::Turned: {
        if (!dr.fine()) {
            block(0.06f, floor, top, c);
            return;
        }
        block(0.065f, floor, floor + 0.75f, c);
        const float a = floor + 0.75f, b = top - 0.45f;
        const glm::vec3 x = f.t, z = f.n;
        std::vector<redline::LoftRing> rings;
        const std::array<glm::vec2, 9> turned{{{0.0f, 0.062f}, {0.03f, 0.036f}, {0.07f, 0.058f}, {0.11f, 0.034f}, {0.3f, 0.055f}, {0.7f, 0.046f}, {0.9f, 0.034f}, {0.95f, 0.058f}, {1.0f, 0.06f}}};
        for (const glm::vec2& k : turned) {
            redline::LoftRing r;
            r.center = f.at(u, glm::mix(a, b, k.x), d);
            r.ra = r.rb = k.y;
            r.color = c;
            rings.push_back(r);
        }
        mb.loft(rings, x, z, 10, Material::Plain, false, false);
        block(0.065f, b, top, c);
        return;
    }
    case Post::Column:
        if (!dr.fine()) {
            block(0.12f, floor, top, c);
            return;
        }
        block(0.18f, floor, floor + 0.07f, c);
        mb.cylinder(f.at(u, floor + 0.07f, d), 0.165f, 0.06f, c, Material::Plain, 14, false, true);
        {
            std::vector<redline::LoftRing> rings;
            for (const glm::vec2& k : {glm::vec2(0.0f, 0.135f), glm::vec2(0.35f, 0.133f), glm::vec2(1.0f, 0.108f)}) {
                redline::LoftRing r;
                r.center = f.at(u, glm::mix(floor + 0.13f, top - 0.14f, k.x), d);
                r.ra = r.rb = k.y;
                r.color = c;
                rings.push_back(r);
            }
            mb.loft(rings, f.t, f.n, 14, Material::Plain, false, false);
        }
        mb.cylinder(f.at(u, top - 0.14f, d), 0.145f, 0.06f, c, Material::Plain, 14, true, false);
        block(0.17f, top - 0.08f, top, c);
        return;
    case Post::Battered:
        mb.texture = look.footTex;
        block(0.27f, 0.0f, floor + 0.78f, look.foot);
        mb.texture = s.concrete;
        block(0.32f, floor + 0.78f, floor + 0.86f, glm::vec3(0.95f));
        mb.texture = houseSurfaces().paint;
        if (dr.level == 0 && !dr.solid)
            tapered(mb, f, u, d, floor + 0.86f, top - 0.08f, 0.2f, 0.13f, c);
        else
            block(0.16f, floor + 0.86f, top, c);
        if (dr.fine())
            block(0.17f, top - 0.08f, top, c);
        return;
    case Post::Stone:
        mb.texture = look.footTex;
        block(0.24f, 0.0f, top, look.foot);
        return;
    case Post::Iron: {
        mb.texture = s.metal;
        const glm::vec3 iron = c * 1.2f;
        if (!dr.fine()) {
            block(0.05f, floor, top, iron);
            return;
        }
        // Two uprights with a running scroll between them (as short links).
        for (float side : {-0.13f, 0.13f})
            f.box(mb, u + side - 0.012f, u + side + 0.012f, floor, top, d - 0.012f, d + 0.012f, iron);
        const int n = int((top - floor) / 0.24f);
        const float step = (top - floor) / float(n);
        for (int k = 0; k < n; ++k) {
            const float y = floor + step * float(k), dir = k % 2 ? 1.0f : -1.0f;
            glm::vec2 last(-0.118f * dir, 0.0f);
            for (int i = 1; i <= 6; ++i) {
                const float a = float(i) / 6.0f;
                const glm::vec2 q((a * 2.0f - 1.0f) * 0.118f * dir, step * (0.5f - 0.5f * std::cos(a * 3.14159f)));
                const glm::vec2 e = glm::normalize(q - last);
                const glm::vec2 side(-e.y * 0.008f, e.x * 0.008f);
                for (int face = 0; face < 2; ++face) {
                    const glm::vec2 h = face ? -side : side;
                    mb.quad(f.at(u + last.x - h.x, y + last.y - h.y, d), f.at(u + q.x - h.x, y + q.y - h.y, d), f.at(u + q.x + h.x, y + q.y + h.y, d),
                            f.at(u + last.x + h.x, y + last.y + h.y, d), iron, Material::Plain);
                }
                last = q;
            }
        }
        return;
    }
    case Post::Square: block(0.09f, floor, top, c); return;
    }
}

struct Porch {
    float u0, u1, out;    // along the front wall, and how far it comes out
    float floor, top;     // its boards, and the underside of its beam
    Post post = Post::Column;
    int bays = 2;         // posts: bays + 1
    bool rails = true, gable = false;
    float rise = 0.6f;
    float door = 0.0f;    // the steps' middle
    float roofFrom = 0.0f; // how far back its gable reaches into the main roof (negative)
};

void porch(const Draw& dr, const Wall& f, const Porch& p, uint64_t seed)
{
    MeshBuilder& mb = dr.mb;
    const HouseLook& look = dr.look;
    const Surfaces& s = surfaces();
    const bool frame = p.post == Post::Turned || p.post == Post::Column;
    if (dr.level < 2) {
        // The deck, on its skirt.
        if (p.floor > 0.05f) {
            mb.texture = frame ? s.wood : s.concrete;
            f.box(mb, p.u0, p.u1, p.floor - 0.06f, p.floor, 0.0f, p.out + 0.05f, frame ? glm::vec3(0.95f, 0.98f, 1.02f) : glm::vec3(0.85f));
            mb.texture = look.footTex;
            f.box(mb, p.u0 + 0.04f, p.u1 - 0.04f, 0.0f, p.floor - 0.06f, 0.0f, p.out, frame ? look.foot * 0.55f : look.foot);
            if (frame && dr.fine()) {
                // Lattice between the piers.
                mb.texture = houseSurfaces().paint;
                const float h = p.floor - 0.06f;
                for (float u = p.u0 + 0.04f - h; u < p.u1 - 0.04f; u += 0.17f) {
                    const float a = std::max(u, p.u0 + 0.04f), b = std::min(u + h, p.u1 - 0.04f);
                    if (b - a < 0.03f)
                        continue;
                    mb.quad(f.at(a, a - u, p.out + 0.012f), f.at(a + 0.03f, a - u, p.out + 0.012f), f.at(b + 0.03f, b - u, p.out + 0.012f), f.at(b, b - u, p.out + 0.012f),
                            look.trim * 0.95f, Material::Plain);
                    mb.quad(f.at(a, h - (a - u), p.out + 0.02f), f.at(b, h - (b - u), p.out + 0.02f), f.at(b + 0.03f, h - (b - u), p.out + 0.02f),
                            f.at(a + 0.03f, h - (a - u), p.out + 0.02f), look.trim * 0.95f, Material::Plain);
                }
            }
        }
        // Steps down to the walk.
        const float wide = 0.75f;
        const int n = std::max(1, int(std::ceil(p.floor / 0.18f)));
        const float rise = p.floor / float(n);
        mb.texture = frame ? s.wood : s.concrete;
        for (int k = 1; k < n; ++k)
            f.box(mb, p.door - wide, p.door + wide, 0.0f, p.floor - rise * float(k), p.out + 0.29f * float(k - 1), p.out + 0.29f * float(k) + 0.02f,
                  frame ? glm::vec3(0.85f, 0.86f, 0.88f) : glm::vec3(0.85f));
        if (!frame && p.floor > 0.3f) {
            mb.texture = look.footTex;
            for (float side : {-1.0f, 1.0f}) {
                const float c = p.door + side * (wide + 0.15f);
                f.box(mb, c - 0.15f, c + 0.15f, 0.0f, p.floor - 0.05f, p.out, p.out + 0.6f, look.foot);
                mb.texture = s.concrete;
                f.box(mb, c - 0.18f, c + 0.18f, p.floor - 0.05f, p.floor + 0.02f, p.out - 0.02f, p.out + 0.64f, glm::vec3(0.9f));
                mb.texture = look.footTex;
            }
        }
        // Posts, set in from the corners, with a wider bay left for the steps.
        const float inset = p.post == Post::Battered || p.post == Post::Stone ? 0.3f : 0.12f;
        std::vector<float> at;
        for (int k = 0; k <= p.bays; ++k)
            at.push_back(glm::mix(p.u0 + inset, p.u1 - inset, float(k) / float(std::max(1, p.bays))));
        for (float& u : at)
            if (std::abs(u - p.door) < wide + 0.2f && u != at.front() && u != at.back())
                u = u < p.door ? p.door - wide - 0.25f : p.door + wide + 0.25f;
        const float line = p.out - inset;
        for (float u : at)
            post(dr, f, p.post, u, line, p.floor, p.top);
        mb.texture = houseSurfaces().paint;
        if (p.rails && p.floor > 0.25f) {
            const float half = p.post == Post::Battered || p.post == Post::Stone ? 0.27f : 0.07f;
            const bool turned = p.post == Post::Turned;
            for (size_t k = 0; k + 1 < at.size(); ++k) {
                const float a = at[k] + half, b = at[k + 1] - half;
                if (p.door > a && p.door < b) {
                    railing(dr, f, a, p.door - wide - 0.05f, line, true, p.floor, look.trim, turned);
                    railing(dr, f, p.door + wide + 0.05f, b, line, true, p.floor, look.trim, turned);
                } else {
                    railing(dr, f, a, b, line, true, p.floor, look.trim, turned);
                }
            }
            railing(dr, f, 0.02f, line - half, at.front(), false, p.floor, look.trim, turned);
            railing(dr, f, 0.02f, line - half, at.back(), false, p.floor, look.trim, turned);
        }
        // The beam round the top, and the ceiling, painted the blue that is said to keep the wasps off.
        const float bh = p.post == Post::Battered || p.post == Post::Stone ? 0.3f : 0.22f;
        const float hb = p.post == Post::Battered ? 0.13f : 0.08f;
        f.box(mb, p.u0 + inset - hb, p.u1 - inset + hb, p.top, p.top + bh, line - hb, line + hb, look.trim);
        for (float u : {at.front(), at.back()})
            f.box(mb, u - hb, u + hb, p.top, p.top + bh, 0.0f, line - hb, look.trim);
        mb.quad(f.at(p.u0, p.top + bh - 0.02f, 0.0f), f.at(p.u1, p.top + bh - 0.02f, 0.0f), f.at(p.u1, p.top + bh - 0.02f, p.out), f.at(p.u0, p.top + bh - 0.02f, p.out),
                frame ? glm::vec3(0.66f, 0.82f, 0.86f) : look.trim * 0.9f, Material::Plain);
        if (p.post == Post::Turned && dr.fine()) {
            // Spindles under the beam and a sawn bracket either side of every post.
            const float fr = p.top - 0.26f;
            f.box(mb, at.front(), at.back(), fr, fr + 0.04f, line - 0.025f, line + 0.025f, look.trim);
            const int sp = int((at.back() - at.front()) / 0.11f);
            for (int k = 1; k < sp; ++k) {
                const float u = glm::mix(at.front(), at.back(), float(k) / float(sp));
                f.box(mb, u - 0.014f, u + 0.014f, fr + 0.04f, p.top, line - 0.014f, line + 0.014f, look.trim);
            }
            for (float u : at)
                for (float side : {-1.0f, 1.0f}) {
                    if ((u == at.front() && side < 0) || (u == at.back() && side > 0))
                        continue;
                    // A quarter ring in short steps.
                    const float r = 0.36f;
                    glm::vec2 last(0.0f, -r);
                    for (int k = 1; k <= 5; ++k) {
                        const float a = float(k) / 5.0f * 1.5708f;
                        const glm::vec2 q(r * (1.0f - std::cos(a)), -r * (1.0f - std::sin(a)));
                        const float x0 = u + side * last.x, x1 = u + side * q.x;
                        const glm::vec3 c0 = f.at(x0, fr + last.y, line), c1 = f.at(x1, fr + q.y, line), c2 = f.at(x1, fr + std::min(0.0f, q.y + 0.09f), line),
                                        c3 = f.at(x0, fr + std::min(0.0f, last.y + 0.09f), line);
                        mb.quad(c0, c1, c2, c3, look.trim, Material::Plain);
                        mb.quad(c3, c2, c1, c0, look.trim, Material::Plain);
                        last = q;
                    }
                }
        }
    }
    const float bh = p.post == Post::Battered || p.post == Post::Stone ? 0.3f : 0.22f;
    const float eave = p.top + bh;
    if (p.gable) {
        gableRoof(dr, f, {p.u0, p.u1, p.roofFrom, p.out, eave, p.rise, false, 0.4f, 0.45f, true, false}, look.gableTex, look.gable);
        if (dr.fine() && p.post == Post::Battered) {
            // Knee braces under the rake, and a louvred vent in the gable.
            mb.texture = houseSurfaces().paint;
            const float um = (p.u0 + p.u1) * 0.5f;
            for (float u : {p.u0 + 0.15f, um, p.u1 - 0.15f}) {
                const float y = eave + p.rise * (1.0f - std::abs(u - um) / ((p.u1 - p.u0) * 0.5f)) - 0.05f;
                f.box(mb, u - 0.05f, u + 0.05f, y - 0.1f, y, p.out, p.out + 0.42f, look.trim);
                f.box(mb, u - 0.05f, u + 0.05f, y - 0.5f, y - 0.1f, p.out, p.out + 0.08f, look.trim);
                mb.quad(f.at(u - 0.04f, y - 0.44f, p.out + 0.06f), f.at(u + 0.04f, y - 0.44f, p.out + 0.06f), f.at(u + 0.04f, y - 0.1f, p.out + 0.36f),
                        f.at(u - 0.04f, y - 0.1f, p.out + 0.36f), look.trim, Material::Plain);
            }
            const Wall g = f.side(0, um - 0.5f, um + 0.5f, 0.0f, p.out);
            g.trim(mb, 0.18f, 0.82f, eave + 0.18f, eave + 0.62f, 0.0f, 0.03f, look.trim);
            for (float v = eave + 0.22f; v < eave + 0.56f; v += 0.055f)
                mb.quad(g.at(0.23f, v, 0.06f), g.at(0.77f, v, 0.06f), g.at(0.77f, v + 0.045f, 0.032f), g.at(0.23f, v + 0.045f, 0.032f), look.trim * 0.75f, Material::Plain);
        }
    } else {
        // A half-hipped roof against the wall.
        const float o = 0.35f, k = p.rise / (p.out + 0.001f), e = eave - o * k + 0.12f, top = eave + p.rise + 0.12f;
        const float in = std::min(p.out, (p.u1 - p.u0) * 0.45f);
        roofPlane(dr, {f.at(p.u0 - o, e, p.out + o), f.at(p.u1 + o, e, p.out + o), f.at(p.u1 - in, top, 0.0f), f.at(p.u0 + in, top, 0.0f)});
        roofPlane(dr, {f.at(p.u0 - o, e, 0.0f), f.at(p.u0 - o, e, p.out + o), f.at(p.u0 + in, top, 0.0f)});
        roofPlane(dr, {f.at(p.u1 + o, e, p.out + o), f.at(p.u1 + o, e, 0.0f), f.at(p.u1 - in, top, 0.0f)});
    }
    if (dr.fine() && p.floor > 0.25f && p.u1 - p.u0 > 5.0f && Random(hashOf(seed, 77)).chance(0.55f)) {
        // A porch swing on its chains at the end away from the steps.
        const bool right = p.door < (p.u0 + p.u1) * 0.5f;
        const float u = right ? p.u1 - 1.25f : p.u0 + 1.25f, d = p.out * 0.45f, y = p.floor + 0.45f;
        mb.texture = s.wood;
        const glm::vec3 c = Random(hashOf(seed, 78)).chance(0.5f) ? look.trim * 1.3f : glm::vec3(1.4f, 1.0f, 0.7f);
        for (int k = 0; k < 5; ++k)
            f.box(mb, u - 0.65f, u + 0.65f, y, y + 0.025f, d - 0.24f + 0.1f * float(k), d - 0.16f + 0.1f * float(k), c);
        for (int k = 0; k < 9; ++k)
            f.box(mb, u - 0.62f + 0.15f * float(k), u - 0.56f + 0.15f * float(k), y + 0.05f, y + 0.5f, d - 0.29f, d - 0.265f, c);
        f.box(mb, u - 0.65f, u + 0.65f, y + 0.5f, y + 0.56f, d - 0.3f, d - 0.255f, c);
        for (float side : {-0.65f, 0.61f}) {
            f.box(mb, u + side, u + side + 0.04f, y + 0.25f, y + 0.29f, d - 0.26f, d + 0.26f, c);
            f.box(mb, u + side, u + side + 0.04f, y, y + 0.25f, d + 0.2f, d + 0.24f, c);
        }
        mb.texture = s.metal;
        for (float side : {-0.67f, 0.655f})
            for (float dd : {-0.24f, 0.22f})
                f.box(mb, u + side, u + side + 0.012f, y, p.top + 0.18f, d + dd, d + dd + 0.012f, glm::vec3(0.6f));
    }
    mb.texture = -1;
}

// ---- What each kind is like ----------------------------------------------------------------------

float tanDeg(float deg) { return std::tan(deg * 3.14159265f / 180.0f); }

struct Openings {
    std::array<std::vector<Opening>, 4> walls; // front, right, back, left
};

// Everything about its openings that the kind and the year decide.
struct Fenestration {
    Pane pane = Pane::OneOverOne;
    float width = 0.86f, sill = 0.75f, head = 2.2f;
    float pairs = 0.0f; // the chance of two sashes together
    bool shutters = false;
    float awnings = 0.0f;
};

Fenestration fenestrationOf(const Lot& lot)
{
    Random r(hashOf(lot.seed, 803));
    const bool fifties = lot.year >= 1946 && lot.year < 1976;
    switch (lot.home) {
    case Home::TPlan: return {Pane::OneOverOne, 0.76f, 0.6f, 2.3f, 0.1f, false, fifties ? 0.12f : 0.03f};
    case Home::Foursquare: return {Pane::OneOverOne, 0.92f, 0.72f, 2.25f, 0.3f, false, fifties ? 0.15f : 0.04f};
    case Home::Bungalow: return {Pane::ThreeOverOne, 0.8f, 0.8f, 2.2f, 0.75f, false, fifties ? 0.25f : 0.06f};
    case Home::SlabRock: return {r.chance(0.5f) ? Pane::SixOverSix : Pane::OneOverOne, 0.84f, 0.85f, 2.15f, 0.4f, false, fifties ? 0.45f : 0.12f};
    case Home::Minimal: return {r.chance(0.6f) ? Pane::SixOverSix : Pane::OneOverOne, 0.84f, 0.85f, 2.15f, 0.25f, r.chance(0.6f), fifties ? 0.35f : 0.1f};
    case Home::Ranch: return {Pane::Slider, 1.4f, 1.0f, 2.15f, 0.0f, r.chance(0.55f), 0.05f};
    default: return {Pane::SixOverSix, 0.9f, 0.7f, 2.2f, 0.45f, r.chance(0.5f), 0.0f};
    }
}

struct Bay { // a wing coming out of the front, under its own gable
    float u0 = 0.0f, u1 = 0.0f, out = 0.0f;
    bool any() const { return u1 > u0; }
};

Bay bayOf(const Lot& lot, float len)
{
    Random r(hashOf(lot.seed, 804));
    Bay b;
    // On the drive's side for a garage, away from it otherwise.
    const bool right = lot.garageInside == lot.driveRight;
    float wide = 0.0f;
    switch (lot.home) {
    case Home::TPlan: wide = std::min(4.3f, len * 0.46f), b.out = 1.5f; break;
    case Home::Minimal: wide = r.chance(0.6f) ? std::min(4.0f, len * 0.42f) : 0.0f, b.out = 0.9f; break;
    case Home::Suburban: wide = std::min(lot.garageInside ? 6.0f : 4.2f, len * 0.55f), b.out = 1.2f; break;
    default: break;
    }
    if (wide > 2.4f) {
        b.u0 = right ? len - wide : 0.0f;
        b.u1 = b.u0 + wide;
    }
    return b;
}

float garageWidthOf(const Lot& lot, float len) { return lot.home == Home::Suburban && len > 11.0f ? 4.88f : 2.75f; }

// The windows and doors of one wall, spaced out along it.
std::vector<Opening> openingsFor(const Lot& lot, const HouseLook& look, const Fenestration& fe, const Bay& bay, int which, float len, uint64_t seed)
{
    std::vector<Opening> out;
    Random r(seed);
    const float storey = (look.shape.eaves - look.footing) / float(look.floors);
    const bool awned = r.chance(fe.awnings);
    std::vector<glm::vec2> taken; // already used along the wall, every floor
    if (which == 0 && bay.any())
        taken.push_back({bay.u0 - 0.15f, bay.u1 + 0.15f});
    if (which == 0) {
        const float d = look.door * len;
        Opening o{d - 0.46f, d + 0.46f, look.footing, look.footing + 2.1f};
        o.door = true;
        out.push_back(o);
        if (lot.garageInside && !bay.any()) {
            const float g = garageWidthOf(lot, len);
            const float u0 = lot.driveRight ? len - 0.3f - g : 0.3f;
            Opening door{u0, u0 + g, 0.04f, 2.2f};
            door.garage = true;
            out.push_back(door);
        }
    }
    if (which == 2) { // the back door
        const float d = len * r.range(0.25f, 0.75f);
        Opening o{d - 0.43f, d + 0.43f, look.footing, look.footing + 2.05f};
        o.door = true;
        out.push_back(o);
    }
    for (int fl = 0; fl < look.floors; ++fl) {
        const float base = look.footing + storey * float(fl);
        auto clear = [&](float a, float b, float v0, float v1) {
            if (a < 0.35f || b > len - 0.35f)
                return false;
            for (const glm::vec2& t : taken)
                if (a < t.y && b > t.x)
                    return false;
            for (const Opening& o : out)
                if (a - 0.35f < o.u1 && b + 0.35f > o.u0 && v0 < o.v1 && v1 > o.v0)
                    return false;
            return true;
        };
        const float head = std::min(fe.head, storey - 0.35f);
        if (which == 0 && fl == 0 && lot.home == Home::Ranch) {
            // The picture window, wherever it fits between the door and the end.
            for (float c : {0.28f, 0.72f, 0.5f, 0.2f, 0.8f}) {
                const float mid = c * len, half = 1.2f;
                if (!clear(mid - half, mid + half, base + 0.5f, base + head))
                    continue;
                Opening o{mid - half, mid + half, base + 0.55f, base + head, Pane::Picture};
                o.shutters = fe.shutters;
                out.push_back(o);
                break;
            }
        }
        const float bayWidth = lot.home == Home::Ranch ? 3.4f : 2.7f;
        const int n = std::max(1, int(len / bayWidth));
        for (int k = 0; k < n; ++k) {
            const float mid = len * (float(k) + 0.5f) / float(n) + (which == 0 ? 0.0f : r.range(-0.25f, 0.25f));
            if (which != 0 && r.chance(0.2f))
                continue;
            const bool small = which != 0 && r.chance(0.18f); // a bathroom or a landing
            const int sashes = !small && r.chance(fe.pairs) ? 2 : 1;
            const float w = small ? 0.6f : fe.width * float(sashes);
            const float v0 = base + (small ? 1.25f : fe.sill), v1 = base + head;
            if (!clear(mid - w * 0.5f, mid + w * 0.5f, v0, v1))
                continue;
            Opening o{mid - w * 0.5f, mid + w * 0.5f, v0, v1, fe.pane};
            o.sashes = sashes;
            o.shutters = fe.shutters && which == 0 && !small && n * (w + 0.9f) < len;
            o.awning = awned && !small;
            out.push_back(o);
        }
    }
    return out;
}

// ---- What stands round it --------------------------------------------------------------------------

void utilities(const Draw& dr, const Lot& lot, const Wall& f, float len, float depth, uint64_t seed)
{
    MeshBuilder& mb = dr.mb;
    const HouseLook& look = dr.look;
    const Surfaces& s = surfaces();
    Random r(hashOf(seed, 90));
    const int now = lot.year > 0 ? lot.year : 2026;
    const Wall away = f.side(lot.driveRight ? 3 : 1, 0.0f, len, -depth, 0.0f); // the side without the drive
    // Gutters along the eaves and a downspout at the back corner of each side.
    mb.texture = houseSurfaces().paint;
    if (!look.hip) {
        const bool alongStreet = look.shape.ridgeAlongX == (lot.facing < 2);
        const float span = alongStreet ? depth : len, y = look.shape.eaves - 0.45f * look.shape.rise / (span * 0.5f) + 0.08f;
        for (int k : {alongStreet ? 0 : 1, alongStreet ? 2 : 3}) {
            const Wall g = f.side(k, 0.0f, len, -depth, 0.0f);
            g.box(mb, -0.4f, g.len + 0.4f, y - 0.1f, y, 0.46f, 0.56f, look.trim);
            const float u = g.len - 0.1f;
            g.box(mb, u, u + 0.07f, 0.25f, y - 0.35f, 0.02f, 0.07f, look.trim);
            mb.quad(g.at(u, y - 0.37f, 0.07f), g.at(u + 0.07f, y - 0.37f, 0.07f), g.at(u + 0.07f, y - 0.08f, 0.5f), g.at(u, y - 0.08f, 0.5f), look.trim, Material::Plain);
        }
    }
    // The electric meter and its pipe.
    mb.texture = s.metal;
    const float mu = away.len * 0.82f;
    away.box(mb, mu, mu + 0.22f, 1.3f, 1.65f, 0.0f, 0.12f, glm::vec3(1.3f));
    away.box(mb, mu + 0.09f, mu + 0.13f, 1.65f, look.shape.eaves - 0.1f, 0.0f, 0.05f, glm::vec3(1.2f));
    if (now >= 1978 && r.chance(0.8f)) {
        // The air conditioner's condenser on its pad.
        const float u = away.len * 0.55f;
        mb.texture = s.concrete;
        away.box(mb, u - 0.5f, u + 0.5f, 0.0f, 0.07f, 0.25f, 1.25f, glm::vec3(0.85f));
        mb.texture = s.metal;
        const glm::vec3 c = r.chance(0.6f) ? glm::vec3(1.35f, 1.3f, 1.15f) : glm::vec3(0.75f);
        away.box(mb, u - 0.38f, u + 0.38f, 0.07f, 0.85f, 0.37f, 1.13f, c);
        mb.texture = -1;
        for (float v = 0.16f; v < 0.76f; v += 0.045f)
            away.rect(mb, u - 0.34f, u + 0.34f, v, v + 0.018f, 1.133f, glm::vec3(0.05f));
        mb.cylinder(away.at(u, 0.85f, 0.75f), 0.29f, 0.012f, glm::vec3(0.06f), Material::Plain, 16, false, true);
    }
    const bool aerial = now >= 1950 && now < 1988 ? r.chance(now < 1960 ? 0.55f : 0.85f) : now >= 1988 && r.chance(0.05f);
    if (aerial) {
        // A television aerial, pointed at Springfield's own towers (KTTS and KYTV went on the air in 1953).
        const glm::vec3 foot = f.at(len * 0.5f, look.shape.eaves + look.shape.rise + 0.1f, -depth * 0.5f);
        mb.texture = -1;
        const glm::vec3 c(0.55f);
        mb.box(foot - glm::vec3(0.02f, 0.2f, 0.02f), foot + glm::vec3(0.02f, 2.6f, 0.02f), c, Material::Plain);
        mb.box(foot + glm::vec3(-0.012f, 2.45f, -0.9f), foot + glm::vec3(0.012f, 2.474f, 0.9f), c, Material::Plain);
        for (int k = 0; k < 6; ++k) {
            const float z = -0.85f + 0.34f * float(k), half = 0.85f - 0.09f * float(k);
            mb.box(foot + glm::vec3(-half, 2.455f, z - 0.006f), foot + glm::vec3(half, 2.467f, z + 0.006f), c, Material::Plain);
        }
    }
    // Shrubs along the front, clear of the door and the drive.
    const float door = look.door * len;
    for (float u = 0.7f; u < len - 0.5f; u += r.range(1.1f, 1.9f)) {
        const bool drive = lot.garageInside && (lot.driveRight ? u > len * 0.5f : u < len * 0.5f);
        const bool porched = lot.home == Home::TPlan || lot.home == Home::Foursquare || lot.home == Home::Bungalow;
        if (std::abs(u - door) < 1.5f || drive || r.chance(0.3f))
            continue;
        bush(mb, f.at(u, 0.0f, porched ? 3.1f : bayOf(lot, len).out + 0.7f), r.range(0.4f, 0.7f), hashOf(seed, 91, int(u * 10.0f)));
    }
    mb.texture = -1;
}

} // namespace

// ---- Which house, and how big ------------------------------------------------------------------------

Plot plotFor(uint64_t seed, float d, float frontage, int year)
{
    Random r(hashOf(seed, 800));
    // How the town filled up, a mile being 16 blocks: the walking town round the square by 1900, the streetcar
    // streets by 1930, the edge of the 1940s city two miles out, ranch houses past that, subdivisions since.
    const float built = d < 9.0f    ? 1889.0f + d * 2.0f
                        : d < 20.0f ? 1907.0f + (d - 9.0f) * 2.2f
                        : d < 32.0f ? 1931.0f + (d - 20.0f) * 2.0f
                        : d < 48.0f ? 1955.0f + (d - 32.0f) * 1.5f
                                    : 1979.0f + (d - 48.0f) * 0.9f;
    Plot p;
    p.built = int(built + r.range(-9.0f, 12.0f));
    if (r.chance(0.08f)) // a gap filled in later
        p.built += r.range(15, 45);
    p.built = std::min(p.built, (year > 0 ? year : 2024) - r.range(1, 8));
    const float k = r.unit();
    const int b = p.built;
    p.kind = b < 1903   ? (k < 0.78f ? Home::TPlan : Home::Foursquare)
             : b < 1916 ? (k < 0.42f ? Home::TPlan : k < 0.8f ? Home::Foursquare : Home::Bungalow)
             : b < 1934 ? (k < 0.14f ? Home::Foursquare : k < 0.93f ? Home::Bungalow : Home::SlabRock)
             : b < 1951 ? (k < 0.34f ? Home::SlabRock : k < 0.88f ? Home::Minimal : Home::Bungalow)
             : b < 1962 ? (k < 0.16f ? Home::SlabRock : k < 0.32f ? Home::Minimal : Home::Ranch)
             : b < 1978 ? Home::Ranch
                        : Home::Suburban;
    switch (p.kind) {
    case Home::TPlan: p.width = r.range(8.0f, 10.0f), p.depth = r.range(10.0f, 13.5f); break;
    case Home::Foursquare: p.width = r.range(8.6f, 10.2f), p.depth = p.width + r.range(0.0f, 1.2f); break;
    case Home::Bungalow: p.width = r.range(8.4f, 10.6f), p.depth = r.range(11.5f, 14.5f); break;
    case Home::SlabRock: p.width = r.range(9.2f, 11.5f), p.depth = r.range(8.5f, 10.5f); break;
    case Home::Minimal: p.width = r.range(9.0f, 11.0f), p.depth = r.range(8.0f, 9.5f); break;
    case Home::Ranch: p.width = r.range(13.5f, 18.0f), p.depth = r.range(8.6f, 10.0f); break;
    default: p.width = r.range(12.0f, 15.5f), p.depth = r.range(11.0f, 14.0f); break;
    }
    if (p.kind == Home::Ranch || p.kind == Home::Suburban) {
        p.width = std::min(p.width, frontage - 2.4f);
        p.garageInside = p.width > 10.5f;
    }
    if (!p.garageInside) {
        p.width = std::min(p.width, frontage - 5.2f); // room for the drive
        p.garageBehind = b >= 1912 && r.chance(0.66f); // about two houses in three (Mid-Town's survey)
    }
    p.garageWidth = p.kind == Home::Suburban && p.width > 11.0f ? 4.88f : 2.75f;
    return p;
}

HouseLook houseLook(const Lot& lot)
{
    static const glm::vec3 kFrame[] = {{0.90f, 0.90f, 0.87f}, {0.90f, 0.90f, 0.87f}, {0.90f, 0.90f, 0.87f}, {0.88f, 0.83f, 0.66f}, {0.62f, 0.70f, 0.60f},
                                       {0.60f, 0.68f, 0.76f}, {0.66f, 0.65f, 0.62f}, {0.80f, 0.72f, 0.60f}, {0.52f, 0.24f, 0.20f}};
    static const glm::vec3 kShingle[] = {{0.88f, 0.88f, 0.85f}, {0.70f, 0.78f, 0.70f}, {0.84f, 0.72f, 0.70f}, {0.72f, 0.76f, 0.80f}, {0.84f, 0.80f, 0.68f}};
    static const glm::vec3 kVinyl[] = {{0.86f, 0.83f, 0.76f}, {0.74f, 0.70f, 0.62f}, {0.68f, 0.71f, 0.72f}, {0.90f, 0.89f, 0.86f}};
    static const glm::vec3 kRoof[] = {{0.50f, 0.49f, 0.50f}, {0.42f, 0.36f, 0.31f}, {0.36f, 0.37f, 0.40f}, {0.40f, 0.46f, 0.38f}, {0.52f, 0.32f, 0.26f}, {0.62f, 0.60f, 0.56f}};
    static const glm::vec3 kAccent[] = {{0.10f, 0.20f, 0.14f}, {0.07f, 0.07f, 0.08f}, {0.10f, 0.15f, 0.28f}, {0.38f, 0.10f, 0.08f}, {0.22f, 0.13f, 0.08f}};
    static const glm::vec3 kDoor[] = {{0.40f, 0.22f, 0.11f}, {0.40f, 0.22f, 0.11f}, {0.45f, 0.08f, 0.07f}, {0.10f, 0.20f, 0.14f}, {0.85f, 0.85f, 0.82f}, {0.12f, 0.20f, 0.34f}};
    const Surfaces& s = surfaces();
    const HouseSurfaces& hs = houseSurfaces();
    Random r(hashOf(lot.seed, 801));
    HouseLook l;
    HouseShape& sh = l.shape;
    sh.x0 = lot.x0 + 1.0f, sh.x1 = lot.x1 - 1.0f, sh.z0 = lot.z0 + 1.0f, sh.z1 = lot.z1 - 1.0f;
    const bool facesZ = lot.facing < 2;
    const float len = facesZ ? sh.x1 - sh.x0 : sh.z1 - sh.z0, depth = facesZ ? sh.z1 - sh.z0 : sh.x1 - sh.x0;
    l.roof = shade(r, pickOf(r, kRoof), 0.08f) * 1.35f;
    l.roofTex = hs.roofTabs;
    l.trim = {0.92f, 0.92f, 0.89f};
    l.accent = pickOf(r, kAccent);
    l.doorColour = pickOf(r, kDoor);
    l.wallTex = l.gableTex = hs.clapboard;
    l.wall = shade(r, pickOf(r, kFrame), 0.03f);
    l.footTex = hs.rockBlock;
    l.foot = glm::vec3(0.95f);
    bool ridgeAcross = false; // the ridge runs along the street
    float pitch = 35.0f;
    const float roll = r.unit();
    switch (lot.home) {
    case Home::TPlan:
        l.floors = roll < 0.35f ? 2 : 1;
        l.footing = 0.5f;
        pitch = r.range(40.0f, 46.0f);
        ridgeAcross = true;
        l.gableTex = hs.sidingShingle; // the shingled gable
        l.gable = r.chance(0.5f) ? l.wall : l.wall * glm::vec3(0.75f, 0.8f, 0.75f);
        l.footTex = r.chance(0.7f) ? s.limestone : hs.rockBlock;
        break;
    case Home::Foursquare:
        l.floors = 2;
        l.footing = 0.55f;
        l.hip = true;
        pitch = r.range(26.0f, 31.0f);
        if (roll < 0.3f) {
            l.wallTex = r.chance(0.6f) ? s.brickRed : s.brickDark;
            l.wall = glm::vec3(1.0f);
            l.masonryWall = true;
        }
        break;
    case Home::Bungalow:
        l.footing = 0.5f;
        pitch = r.range(23.0f, 28.0f);
        ridgeAcross = roll < 0.45f;
        if (r.chance(0.28f)) {
            l.wallTex = r.chance(0.5f) ? s.brickRed : s.brickYellow;
            l.wall = glm::vec3(1.0f);
            l.masonryWall = true;
        }
        l.footTex = r.chance(0.75f) ? s.brickRed : hs.slabRockDark; // brick piers, or slabs of the local sandstone
        l.foot = glm::vec3(0.95f);
        break;
    case Home::SlabRock:
        l.footing = 0.35f;
        pitch = r.range(33.0f, 40.0f);
        ridgeAcross = true;
        l.wallTex = r.chance(0.68f) ? hs.slabRockDark : hs.slabRockWhite;
        l.wall = shade(r, glm::vec3(1.05f), 0.08f);
        l.masonryWall = true;
        l.footTex = l.wallTex;
        l.foot = l.wall;
        break;
    case Home::Minimal:
        l.footing = 0.4f;
        pitch = r.range(29.0f, 35.0f);
        ridgeAcross = true;
        l.wallTex = l.gableTex = r.chance(0.6f) ? hs.sidingShingle : hs.clapboard;
        l.wall = shade(r, pickOf(r, kShingle), 0.03f);
        break;
    case Home::Ranch:
        l.footing = 0.2f;
        sh.eaves = 2.75f;
        pitch = r.range(15.0f, 20.0f);
        ridgeAcross = true;
        l.hip = roll < 0.4f;
        l.wallTex = r.chance(0.55f) ? s.brickRed : r.chance(0.5f) ? s.brickYellow : s.brickDark;
        l.wall = glm::vec3(1.0f);
        l.masonryWall = true;
        break;
    default:
        l.floors = roll < 0.45f ? 2 : 1;
        l.footing = 0.2f;
        pitch = r.range(33.0f, 40.0f);
        ridgeAcross = true;
        l.gable = l.wall = pickOf(r, kVinyl);
        break;
    }
    if (lot.home != Home::TPlan)
        l.gable = l.masonryWall ? shade(r, pickOf(r, kFrame), 0.03f) : l.wall;
    if (lot.home == Home::SlabRock && roll < 0.5f) {
        l.gableTex = l.wallTex;
        l.gable = l.wall;
    }
    sh.floors = l.floors;
    if (sh.eaves <= 0.0f)
        sh.eaves = float(l.floors) * kStorey + (lot.home == Home::Suburban ? 0.0f : l.floors == 1 ? 0.2f : 0.4f);
    if (l.hip)
        ridgeAcross = len >= depth;
    sh.ridgeAlongX = ridgeAcross == facesZ;
    const float span = l.hip ? std::min(len, depth) : ridgeAcross ? depth : len;
    sh.rise = std::min(span * 0.5f * tanDeg(pitch), lot.home == Home::Ranch ? 1.9f : 4.3f);
    sh.overhang = lot.home == Home::Bungalow || lot.home == Home::Foursquare ? 0.7f : 0.45f;

    // The front door: beside the front wing, or well clear of the garage.
    const Bay bay = bayOf(lot, len);
    if (lot.home == Home::SlabRock)
        l.door = 0.5f;
    else if (bay.any())
        l.door = (bay.u0 > 0.1f ? bay.u0 - 1.0f : bay.u1 + 1.0f) / len;
    else if (lot.garageInside)
        l.door = lot.driveRight ? 0.56f : 0.44f;
    else
        l.door = r.chance(0.5f) ? 0.5f : r.chance(0.5f) ? 0.3f : 0.7f;
    return l;
}

// ---- The house --------------------------------------------------------------------------------------------

void drawHouse(MeshBuilder& mb, const Lot& lot, float baseY, int level, bool solid)
{
    const HouseLook look = houseLook(lot);
    const HouseShape& sh = look.shape;
    const Surfaces& s = surfaces();
    const Draw dr{mb, look, level, solid};
    const Fenestration fe = fenestrationOf(lot);
    float depth = 0.0f;
    const Wall f = frontOf({sh.x0, sh.z0}, {sh.x1, sh.z1}, lot.facing, baseY, &depth);
    const float len = f.len;
    const Bay bay = bayOf(lot, len);
    const bool ridgeAcross = sh.ridgeAlongX == (lot.facing < 2);

    // Foundation and walls. A masonry front on later houses is only the front: siding goes round the rest.
    if (level < 2 && !look.masonryWall) {
        mb.texture = look.footTex;
        f.box(mb, -0.03f, len + 0.03f, -0.3f, look.footing - 0.05f, -depth - 0.03f, 0.03f, look.foot);
    }
    const float foot = look.masonryWall || level > 1 ? 0.0f : look.footing - 0.05f;
    const bool brickFront = lot.home == Home::Suburban;
    for (int k = 0; k < 4; ++k) {
        const Wall w = f.side(k, 0.0f, len, -depth, 0.0f);
        const uint64_t own = hashOf(lot.seed, 810, k);
        const auto holes = openingsFor(lot, look, fe, bay, k, w.len, own);
        const bool faced = brickFront && k == 0;
        wall(dr, w, foot, sh.eaves, holes, faced ? s.brickRed : look.wallTex, faced ? glm::vec3(1.0f) : look.wall, own, k == 0);
        if (dr.fine() && !look.masonryWall && !faced) {
            // Corner boards, the water table, and the frieze under the eaves.
            mb.texture = houseSurfaces().paint;
            w.trim(mb, 0.0f, 0.11f, foot, sh.eaves, 0.0f, 0.03f, look.trim);
            w.trim(mb, w.len - 0.11f, w.len, foot, sh.eaves, 0.0f, 0.03f, look.trim);
            w.trim(mb, 0.0f, w.len, foot - 0.02f, foot + 0.14f, 0.0f, 0.04f, look.trim);
            w.trim(mb, 0.0f, w.len, sh.eaves - 0.16f, sh.eaves, 0.0f, 0.035f, look.trim);
        }
        if (dr.fine() && lot.home == Home::SlabRock) {
            // Brick turned round the corners, two courses long and two short.
            mb.texture = Random(hashOf(lot.seed, 811)).chance(0.6f) ? s.brickRed : s.brickYellow;
            for (float v = 0.0f; v < sh.eaves - 0.05f; v += 0.152f) {
                const float q = int(v / 0.152f + 0.5f) % 2 ? 0.21f : 0.32f, top = std::min(v + 0.152f, sh.eaves);
                w.rect(mb, 0.0f, q, v, top, 0.012f, glm::vec3(1.0f));
                w.rect(mb, w.len - q, w.len, v, top, 0.012f, glm::vec3(1.0f));
            }
        }
        if (dr.fine() && k == 2) {
            // The back stoop.
            for (const Opening& o : holes)
                if (o.door) {
                    mb.texture = s.concrete;
                    w.box(mb, o.u0 - 0.3f, o.u1 + 0.3f, 0.0f, look.footing - 0.03f, 0.0f, 1.1f, glm::vec3(0.85f));
                    if (look.footing > 0.3f)
                        w.box(mb, o.u0 - 0.1f, o.u1 + 0.1f, 0.0f, look.footing * 0.5f, 1.1f, 1.4f, glm::vec3(0.85f));
                }
        }
    }

    // The roof.
    const float side = lot.home == Home::Ranch ? 0.6f : sh.overhang;
    if (look.hip)
        hipRoof(dr, f, 0.0f, len, -depth, 0.0f, sh.eaves, sh.rise, side);
    else
        gableRoof(dr, f, {0.0f, len, -depth, 0.0f, sh.eaves, sh.rise, ridgeAcross, side, side}, look.gableTex, look.gable);
    // Attic windows or vents in the end gables.
    if (!look.hip && level == 0) {
        for (int e = 0; e < 2; ++e) {
            const Wall w = f.side(ridgeAcross ? (e ? 1 : 3) : (e ? 0 : 2), 0.0f, len, -depth, 0.0f);
            if (sh.rise < 1.7f)
                continue;
            Opening o{w.len * 0.5f - 0.32f, w.len * 0.5f + 0.32f, sh.eaves + 0.35f, sh.eaves + std::min(1.35f, sh.rise * 0.6f), Pane::OneOverOne};
            // The pane stands on the wall, so nothing has to be cut out of the gable.
            Wall proud = w;
            proud.o += w.n * 0.07f;
            HouseLook frame = look;
            frame.masonryWall = false;
            const Draw on{mb, frame, level, solid};
            window(on, proud, o, hashOf(lot.seed, 812, e));
        }
        if (dr.fine() && lot.home == Home::Bungalow) {
            // Knee braces and the rafters' tails.
            mb.texture = houseSurfaces().paint;
            for (int e = 0; e < 2; ++e) {
                const Wall w = f.side(ridgeAcross ? (e ? 1 : 3) : (e ? 0 : 2), 0.0f, len, -depth, 0.0f);
                for (float at : {0.12f, 0.5f, 0.88f}) {
                    const float u = at * w.len, y = sh.eaves + sh.rise * (1.0f - std::abs(at - 0.5f) * 2.0f) - 0.02f;
                    w.box(mb, u - 0.05f, u + 0.05f, y - 0.1f, y, 0.0f, side - 0.03f, look.trim);
                    w.box(mb, u - 0.05f, u + 0.05f, y - 0.6f, y - 0.1f, 0.0f, 0.08f, look.trim);
                    mb.quad(w.at(u - 0.04f, y - 0.55f, 0.06f), w.at(u + 0.04f, y - 0.55f, 0.06f), w.at(u + 0.04f, y - 0.1f, side - 0.1f), w.at(u - 0.04f, y - 0.1f, side - 0.1f),
                            look.trim, Material::Plain);
                }
                const Wall v = f.side(ridgeAcross ? (e ? 0 : 2) : (e ? 1 : 3), 0.0f, len, -depth, 0.0f);
                const float drop = side * sh.rise / ((ridgeAcross ? depth : len) * 0.5f);
                for (float u = 0.1f; u < v.len; u += 0.61f)
                    v.box(mb, u - 0.03f, u + 0.03f, sh.eaves - drop - 0.06f, sh.eaves - drop + 0.06f, side * 0.35f, side - 0.02f, look.trim);
            }
        }
    }

    // The front wing under its own gable.
    if (bay.any()) {
        const float bw = bay.u1 - bay.u0;
        const bool faced = brickFront;
        const int tex = faced ? s.brickRed : look.wallTex;
        const glm::vec3 tint = faced ? glm::vec3(1.0f) : look.wall;
        const Wall front = f.side(0, bay.u0, bay.u1, 0.0f, bay.out);
        std::vector<Opening> holes;
        const float storey = (sh.eaves - look.footing) / float(look.floors);
        for (int fl = 0; fl < look.floors; ++fl) {
            const float base = look.footing + storey * float(fl), head = std::min(fe.head, storey - 0.35f);
            if (fl == 0 && lot.garageInside) {
                const float g = std::min(garageWidthOf(lot, len), bw - 0.7f);
                Opening o{bw * 0.5f - g * 0.5f, bw * 0.5f + g * 0.5f, 0.04f, 2.2f};
                o.garage = true;
                holes.push_back(o);
                continue;
            }
            const int sashes = lot.home == Home::TPlan ? (bw > 3.6f ? 2 : 1) : 2;
            const float w = fe.width * float(sashes);
            Opening o{bw * 0.5f - w * 0.5f, bw * 0.5f + w * 0.5f, base + fe.sill, base + head, fe.pane};
            o.sashes = sashes;
            o.shutters = fe.shutters;
            holes.push_back(o);
        }
        wall(dr, front, foot, sh.eaves, holes, tex, tint, hashOf(lot.seed, 820), false);
        for (int k : {1, 3})
            wall(dr, f.side(k, bay.u0, bay.u1, 0.0f, bay.out), foot, sh.eaves, {}, tex, tint, 0, false);
        if (level < 2 && !look.masonryWall) {
            mb.texture = look.footTex;
            f.box(mb, bay.u0 - 0.03f, bay.u1 + 0.03f, -0.3f, foot, 0.0f, bay.out + 0.03f, look.foot);
        }
        // Its ridge runs back into the main roof.
        const float rise = std::min(bw * 0.5f * (sh.rise / (depth * 0.5f)), sh.rise);
        const float back = std::max(-depth * 0.5f, -rise / (sh.rise / (depth * 0.5f)) - 0.2f);
        gableRoof(dr, f, {bay.u0, bay.u1, back, bay.out, sh.eaves, rise, false, 0.35f, 0.4f, true, false}, faced ? s.brickRed : look.gableTex, faced ? glm::vec3(1.0f) : look.gable);
        if (dr.fine() && !faced) {
            mb.texture = houseSurfaces().paint;
            for (float u : {0.0f, bw - 0.11f})
                front.trim(mb, u, u + 0.11f, foot, sh.eaves, 0.0f, 0.03f, look.trim);
            front.trim(mb, 0.0f, bw, sh.eaves - 0.16f, sh.eaves, 0.0f, 0.035f, look.trim);
            front.trim(mb, 0.0f, bw, foot - 0.02f, foot + 0.14f, 0.0f, 0.04f, look.trim);
            if (lot.home == Home::TPlan && rise > 1.2f) {
                // The sawn sunburst in the peak.
                const glm::vec3 peak = front.at(bw * 0.5f, sh.eaves + rise - 0.03f, 0.3f);
                const float k = rise / (bw * 0.5f);
                for (int i = 0; i < 9; ++i) {
                    const float a = -1.0f + 2.0f * float(i) / 8.0f;
                    const float x = a * 0.55f / k * 0.98f, len2 = 0.55f;
                    const glm::vec3 q = peak + front.t * x - glm::vec3(0, len2, 0);
                    mb.quad(q - front.t * 0.035f, q + front.t * 0.035f, peak + front.t * 0.012f, peak - front.t * 0.012f, look.trim, Material::Plain);
                }
                front.box(mb, bw * 0.5f - 0.55f / k, bw * 0.5f + 0.55f / k, sh.eaves + rise - 0.62f, sh.eaves + rise - 0.55f, 0.28f, 0.33f, look.trim);
            }
        }
    }

    // The porch.
    Random r(hashOf(lot.seed, 802));
    const float door = look.door * len;
    const float under = std::min(look.footing + 2.45f, sh.eaves - 0.35f);
    switch (lot.home) {
    case Home::TPlan: {
        const bool wingLeft = bay.u0 < 0.1f;
        const float a = wingLeft ? bay.u1 + 0.05f : 0.05f, b = wingLeft ? len - 0.05f : bay.u0 - 0.05f;
        porch(dr, f, {a, b, 2.1f, look.footing - 0.06f, look.floors > 1 ? under : sh.eaves - 0.75f, Post::Turned, 2, true, false, look.floors > 1 ? 0.6f : 0.3f, door}, lot.seed);
        break;
    }
    case Home::Foursquare: porch(dr, f, {0.0f, len, 2.5f, look.footing - 0.06f, look.footing + 2.35f, Post::Column, 3, true, false, 0.62f, door}, lot.seed); break;
    case Home::Bungalow: {
        // Full width under a front gable of its own, or half of it.
        const bool full = !ridgeAcross && r.chance(0.35f);
        const float wide = full ? len : len * r.range(0.55f, 0.72f);
        const float a = full ? 0.0f : std::clamp(door - wide * 0.5f, 0.0f, len - wide);
        const float rise = wide * 0.5f * (sh.rise / ((ridgeAcross ? depth : len) * 0.5f));
        porch(dr, f, {a, a + wide, 2.5f, look.footing - 0.06f, sh.eaves - 0.55f, Post::Battered, wide > 6.5f ? 2 : 1, true, true, rise, door, ridgeAcross ? -rise / (sh.rise / (depth * 0.5f)) : -0.05f},
              lot.seed);
        break;
    }
    case Home::SlabRock: {
        const float wide = 2.7f, rise = 1.35f;
        porch(dr, f, {door - wide * 0.5f, door + wide * 0.5f, 1.7f, look.footing - 0.05f, sh.eaves - 0.45f, Post::Stone, 1, false, true, rise, door, -rise / (sh.rise / (depth * 0.5f))}, lot.seed);
        break;
    }
    case Home::Minimal: porch(dr, f, {door - 0.95f, door + 0.95f, 1.3f, look.footing - 0.05f, look.footing + 2.25f, r.chance(0.5f) ? Post::Iron : Post::Square, 1, false, false, 0.32f, door}, lot.seed); break;
    case Home::Ranch: porch(dr, f, {door - 1.5f, door + 1.5f, 1.35f, look.footing - 0.04f, sh.eaves - 0.45f, Post::Iron, 1, false, false, 0.28f, door}, lot.seed); break;
    default: porch(dr, f, {door - 0.95f, door + 0.95f, 1.5f, look.footing - 0.04f, look.footing + 2.35f, Post::Square, 1, false, false, 0.5f, door}, lot.seed); break;
    }

    // A dormer in the front slope: always on a foursquare, often on a side-gabled bungalow.
    if (lot.home == Home::Foursquare || (lot.home == Home::Bungalow && ridgeAcross && r.chance(0.6f))) {
        const float wide = 2.3f, u = lot.home == Home::Foursquare ? len * 0.5f : (door < len * 0.5f ? len * 0.72f : len * 0.28f);
        const float half = (look.hip ? std::min(len, depth) : depth) * 0.5f, k = sh.rise / half;
        const float at = -0.9f, y0 = sh.eaves + 0.9f * k, y1 = std::min(y0 + 1.0f, sh.eaves + sh.rise - 0.35f);
        const float rise = std::min(0.65f, sh.eaves + sh.rise - y1);
        const float back = -std::min(half, (y1 + rise - sh.eaves) / k);
        const Wall face = f.side(0, u - wide * 0.5f, u + wide * 0.5f, back, at);
        std::vector<Opening> holes;
        if (y1 - y0 > 0.6f) {
            Opening o{0.3f, wide - 0.3f, y0 + 0.24f, y1 - 0.1f, Pane::Picture};
            o.sashes = 3;
            holes.push_back(o);
        }
        HouseLook skin = look;
        skin.masonryWall = false;
        const Draw on{mb, skin, level, solid};
        const int tex = houseSurfaces().sidingShingle;
        const glm::vec3 tint = look.masonryWall ? look.gable : look.wall;
        wall(on, face, y0 - 0.1f, y1, holes, tex, tint, hashOf(lot.seed, 830), false);
        for (int e : {1, 3})
            wall(on, f.side(e, u - wide * 0.5f, u + wide * 0.5f, back, at), y0 - 0.1f, y1, {}, tex, tint, 0, false);
        gableRoof(on, f, {u - wide * 0.5f, u + wide * 0.5f, back, at, y1, rise, false, 0.3f, 0.3f, true, false}, tex, tint);
    }

    // The chimney, on the side away from the drive.
    const glm::vec4 c = chimneyOf(lot, look);
    mb.texture = lot.home == Home::SlabRock ? look.wallTex : s.brickRed;
    const float ctop = baseY + sh.eaves + sh.rise + 0.55f;
    if (level < 2 || sh.rise > 1.0f)
        mb.box({c.x, baseY, c.y}, {c.z, ctop, c.w}, glm::vec3(lot.home == Home::SlabRock ? 1.0f : 0.92f), Material::Plain);
    if (dr.fine()) {
        mb.texture = s.concrete;
        mb.box({c.x - 0.05f, ctop, c.y - 0.05f}, {c.z + 0.05f, ctop + 0.08f, c.w + 0.05f}, glm::vec3(0.85f), Material::Plain);
        mb.texture = s.brickRed;
        const glm::vec2 m((c.x + c.z) * 0.5f, (c.y + c.w) * 0.5f);
        mb.cylinder({m.x, ctop + 0.08f, m.y}, 0.13f, 0.28f, {1.1f, 0.8f, 0.65f}, Material::Plain, 10, false, true);
        utilities(dr, lot, f, len, depth, lot.seed);
    }
    mb.texture = -1;
}

glm::vec4 chimneyOf(const Lot& lot, const HouseLook& look)
{
    float depth = 0.0f;
    const HouseShape& sh = look.shape;
    const Wall f = frontOf({sh.x0, sh.z0}, {sh.x1, sh.z1}, lot.facing, 0.0f, &depth);
    const Wall away = f.side(lot.driveRight ? 3 : 1, 0.0f, f.len, -depth, 0.0f);
    const float u = away.len * (lot.driveRight ? 0.62f : 0.38f);
    const glm::vec3 a = away.at(u - 0.45f, 0.0f, -0.02f), b = away.at(u + 0.45f, 0.0f, 0.6f);
    return {std::min(a.x, b.x), std::min(a.z, b.z), std::max(a.x, b.x), std::max(a.z, b.z)};
}

void drawGarage(MeshBuilder& mb, const Shed& shed, float baseY, int level, bool solid)
{
    // It wears what its house wore, near enough: frame, or slab rock.
    Lot like{shed.x0 - 1.0f, shed.z0 - 1.0f, shed.x1 + 1.0f, shed.z1 + 1.0f, shed.seed};
    like.facing = shed.facing;
    like.home = shed.home == Home::SlabRock ? Home::SlabRock : Home::Minimal;
    HouseLook look = houseLook(like);
    float depth = 0.0f;
    const Wall f = frontOf({shed.x0, shed.z0}, {shed.x1, shed.z1}, shed.facing, baseY, &depth);
    const Draw dr{mb, look, level, solid};
    const float eave = 2.35f;
    const float wide = std::min(2.55f, f.len - 0.7f);
    for (int k = 0; k < 4; ++k) {
        const Wall w = f.side(k, 0.0f, f.len, -depth, 0.0f);
        std::vector<Opening> holes;
        if (k == 1 || k == 3)
            holes.push_back({w.len * 0.5f - 0.35f, w.len * 0.5f + 0.35f, 1.1f, 1.85f, Pane::Slider});
        if (k == 0 && level < 2) {
            // The doorway, cut out here because its doors are not the house's.
            const float a = (w.len - wide) * 0.5f, b = a + wide;
            mb.texture = look.wallTex;
            w.rect(mb, 0.0f, a, 0.0f, eave, 0.0f, look.wall);
            w.rect(mb, b, w.len, 0.0f, eave, 0.0f, look.wall);
            w.rect(mb, a, b, 2.1f, eave, 0.0f, look.wall);
            Opening o{a, b, 0.02f, 2.1f};
            garageDoor(dr, w, o, look.trim * (Random(shed.seed).chance(0.3f) ? glm::vec3(0.45f, 0.55f, 0.45f) : glm::vec3(0.92f)), Random(shed.seed).chance(0.75f));
            continue;
        }
        wall(dr, w, 0.0f, eave, holes, look.wallTex, look.wall, hashOf(shed.seed, k), false);
    }
    gableRoof(dr, f, {0.0f, f.len, -depth, 0.0f, eave, f.len * 0.5f * 0.62f, false, 0.3f, 0.25f}, look.gableTex, look.gable);
    mb.texture = -1;
}

} // namespace sandbox::springfield
