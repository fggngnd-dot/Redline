#include "destruction/Facades.h"

#include "destruction/Blast.h"
#include "Surfaces.h"
#include "WorldMeshes.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <istream>
#include <ostream>
#include <sstream>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>
#include <redline/Log.h>

namespace sandbox::destruction {
using redline::Material;
using redline::MeshData;
using redline::Vertex;
using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {

float hashUnit(uint32_t seed, uint32_t k)
{
    uint32_t h = seed * 0x9E3779B1u ^ (k + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return float(h & 0xFFFFFFu) / float(0x1000000);
}

float rectDistance(glm::vec2 p, glm::vec2 lo, glm::vec2 hi)
{
    const glm::vec2 d = glm::max(glm::max(lo - p, p - hi), glm::vec2(0.0f));
    return glm::length(d);
}

uint64_t woundKey(uint64_t lot, int pane) { return lot * 0x9E3779B97F4A7C15ull ^ uint64_t(uint32_t(pane)); }

Material materialOf(const Vertex& v) { return Material(int(v.material + 0.5f)); }

// --- the hole, in the wall's own frame --------------------------------------

struct Frame {
    glm::vec3 o{0.0f}, u{1, 0, 0}, v{0, 1, 0}, n{0, 0, 1};
    glm::vec2 uv(const glm::vec3& p) const { return {glm::dot(p - o, u), glm::dot(p - o, v)}; }
    float out(const glm::vec3& p) const { return glm::dot(p - o, n); }
    glm::vec3 at(float a, float b, float c) const { return o + u * a + v * b + n * c; }
};

Frame frameOf(const FacadeWound& w) { return {w.centre, w.right, glm::vec3(0, 1, 0), w.normal}; }

// The hole's outline: the bay with its corners broken off unevenly (still
// convex, so the clipping stays simple), counter-clockwise in (u, v).
std::vector<glm::vec2> outline(const FacadeWound& w)
{
    const float hw = w.halfWidth, vb = w.y0 - w.centre.y, vt = w.y1 - w.centre.y;
    float c[8];
    for (int i = 0; i < 8; ++i)
        c[i] = 0.06f + 0.3f * hashUnit(w.seed, 20 + uint32_t(i));
    return {{-hw + c[0], vb}, {hw - c[1], vb}, {hw, vb + c[2]}, {hw, vt - c[3]},
            {hw - c[4], vt}, {-hw + c[5], vt}, {-hw, vt - c[6]}, {-hw, vb + c[7]}};
}

struct Cut {
    Frame f;
    std::vector<glm::vec2> corner, outward;
    float side(int i, const glm::vec3& p) const { return glm::dot(f.uv(p) - corner[size_t(i)], outward[size_t(i)]); }
    int count() const { return int(corner.size()); }
};

Cut makeCut(const FacadeWound& w)
{
    Cut k;
    k.f = frameOf(w);
    k.corner = outline(w);
    glm::vec2 mid(0.0f);
    for (const glm::vec2& c : k.corner)
        mid += c / float(k.corner.size());
    for (size_t i = 0; i < k.corner.size(); ++i) {
        const glm::vec2 e = k.corner[(i + 1) % k.corner.size()] - k.corner[i];
        glm::vec2 n{e.y, -e.x};
        if (glm::dot(n, mid - k.corner[i]) > 0.0f)
            n = -n;
        k.outward.push_back(glm::normalize(n));
    }
    return k;
}

Vertex lerpVertex(const Vertex& a, const Vertex& b, float t)
{
    Vertex v = a;
    v.position = glm::mix(a.position, b.position, t);
    const glm::vec3 n = glm::mix(a.normal, b.normal, t);
    const float l = glm::length(n);
    v.normal = l > 1e-6f ? n / l : a.normal;
    v.color = glm::mix(a.color, b.color, t);
    v.uv = glm::mix(a.uv, b.uv, t);
    if (materialOf(a) == Material::Terrain)
        v.uv.x = a.uv.x;
    return v;
}

using Poly = std::vector<Vertex>;

Poly clipEdge(const Poly& in, const Cut& k, int i, bool outside)
{
    Poly out;
    const size_t n = in.size();
    for (size_t j = 0; j < n; ++j) {
        const Vertex& a = in[j];
        const Vertex& b = in[(j + 1) % n];
        float sa = k.side(i, a.position), sb = k.side(i, b.position);
        if (!outside)
            sa = -sa, sb = -sb;
        const bool ina = sa >= 0.0f, inb = sb >= 0.0f;
        if (ina)
            out.push_back(a);
        if (ina != inb)
            out.push_back(lerpVertex(a, b, sa / (sa - sb)));
    }
    if (out.size() < 3)
        out.clear();
    return out;
}

// --- building bits -----------------------------------------------------------

Vertex look(Material m, int layer, const glm::vec3& colour)
{
    Vertex v{};
    v.material = float(m);
    v.layer = float(layer);
    v.color = colour;
    return v;
}

// A quad facing `normal` (the winding is turned to match), uvs in metres.
void quad(MeshData& d, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& e, const glm::vec3& normal,
          const Vertex& lk)
{
    glm::vec3 p[4] = {a, b, c, e};
    if (glm::dot(glm::cross(b - a, c - a), normal) < 0.0f)
        std::swap(p[1], p[3]);
    const glm::vec3 helper = std::abs(normal.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 ta = glm::normalize(glm::cross(helper, normal)), tb = glm::cross(normal, ta);
    const auto base = uint32_t(d.vertices.size());
    for (const glm::vec3& q : p) {
        Vertex v = lk;
        v.position = q;
        v.normal = normal;
        v.uv = {glm::dot(q, ta), glm::dot(q, tb)};
        d.vertices.push_back(v);
    }
    d.indices.insert(d.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

void orientedBox(MeshData& d, const glm::vec3& centre, const glm::mat3& basis, const glm::vec3& half, const Vertex& lk)
{
    glm::vec3 p[8];
    for (int i = 0; i < 8; ++i)
        p[i] = centre + basis * glm::vec3((i & 1) ? half.x : -half.x, (i & 2) ? half.y : -half.y, (i & 4) ? half.z : -half.z);
    const int faces[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
    for (const auto& f : faces) {
        const glm::vec3 mid = (p[f[0]] + p[f[2]]) * 0.5f;
        quad(d, p[f[0]], p[f[1]], p[f[2]], p[f[3]], glm::normalize(mid - centre), lk);
    }
}

// A broken chunk of wall about `half` in size: a box whose corners are each pulled in toward the middle by
// their own amount, cut into 12 flat triangles. Face +z carries `outer` (the wall's face); the rest `core`.
// Always kDebrisVertices vertices (the view refreshes the shared mesh in place when the count holds).
void brokenChunk(MeshData& d, const glm::vec3& centre, const glm::mat3& basis, const glm::vec3& half, uint32_t seed,
                 const Vertex& outer, const Vertex& core)
{
    glm::vec3 p[8];
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 sign((i & 1) ? 1.0f : -1.0f, (i & 2) ? 1.0f : -1.0f, (i & 4) ? 1.0f : -1.0f);
        const glm::vec3 pull(0.12f + 0.4f * hashUnit(seed, 10 + uint32_t(i)), 0.12f + 0.4f * hashUnit(seed, 20 + uint32_t(i)),
                             0.1f + 0.3f * hashUnit(seed, 30 + uint32_t(i)));
        p[i] = centre + basis * (sign * half * (glm::vec3(1.0f) - pull));
    }
    const int faces[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
    for (int f = 0; f < 6; ++f) {
        const Vertex& lk = f == 1 ? outer : core;
        const int* q = faces[f];
        // Each face split along a seeded diagonal: two tilted facets.
        const bool flip = hashUnit(seed, 40 + uint32_t(f)) < 0.5f;
        const int tris[2][3] = {{q[0], q[1], flip ? q[3] : q[2]}, {flip ? q[1] : q[0], q[2], q[3]}};
        for (const auto& t : tris) {
            glm::vec3 a = p[t[0]], b = p[t[1]], c = p[t[2]];
            glm::vec3 n = glm::cross(b - a, c - a);
            const float len = glm::length(n);
            n = len > 1e-9f ? n / len : glm::vec3(0, 1, 0);
            if (glm::dot(n, (a + b + c) / 3.0f - centre) < 0.0f) {
                std::swap(b, c);
                n = -n;
            }
            const glm::vec3 helper = std::abs(n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
            const glm::vec3 ta = glm::normalize(glm::cross(helper, n)), tb = glm::cross(n, ta);
            const auto base = uint32_t(d.vertices.size());
            for (const glm::vec3& v3 : {a, b, c}) {
                Vertex v = lk;
                v.position = v3;
                v.normal = n;
                v.uv = {glm::dot(v3, ta), glm::dot(v3, tb)};
                d.vertices.push_back(v);
            }
            d.indices.insert(d.indices.end(), {base, base + 1, base + 2});
        }
    }
}

glm::mat3 turn(float yaw, float pitch, float roll)
{
    const glm::mat3 y(glm::vec3(std::cos(yaw), 0, -std::sin(yaw)), glm::vec3(0, 1, 0), glm::vec3(std::sin(yaw), 0, std::cos(yaw)));
    const glm::mat3 p(glm::vec3(1, 0, 0), glm::vec3(0, std::cos(pitch), std::sin(pitch)), glm::vec3(0, -std::sin(pitch), std::cos(pitch)));
    const glm::mat3 r(glm::vec3(std::cos(roll), std::sin(roll), 0), glm::vec3(-std::sin(roll), std::cos(roll), 0), glm::vec3(0, 0, 1));
    return y * p * r;
}

// The room behind a blown bay, and the hole's broken edges (near detail).
// openLeft/openRight > 0: the bay beside it on that side is blown out too,
// that far along (to the middle of the pier between): one long gutted room,
// no wall across it.
void woundGeometry(MeshData& d, const FacadeWound& w, bool collision, const glm::vec3& org, float openLeft = 0.0f, float openRight = 0.0f)
{
    const Surfaces& sf = surfaces();
    const Frame f = frameOf(w);
    const std::vector<glm::vec2> hole = outline(w);
    const float soot = w.scorch;
    const float wall = w.glass ? 0.18f : 0.32f; // its thickness
    const glm::vec3 edgeTint = w.wallTint * (0.72f - 0.25f * soot);
    const Vertex edge = look(Material::Plain, w.wallLayer, edgeTint);
    auto P = [&](float a, float b, float c) { return f.at(a, b, c) - org; };
    // The reveal: the cut face of the wall all round the hole.
    glm::vec2 mid(0.0f);
    for (const glm::vec2& c : hole)
        mid += c / float(hole.size());
    for (size_t i = 0; i < hole.size(); ++i) {
        const glm::vec2 a = hole[i], b = hole[(i + 1) % hole.size()];
        glm::vec2 inward = glm::normalize(glm::vec2(-(b - a).y, (b - a).x));
        if (glm::dot(inward, mid - a) < 0.0f)
            inward = -inward;
        const glm::vec3 n = glm::normalize(f.u * inward.x + f.v * inward.y);
        const bool top = a.y > mid.y && b.y > mid.y && std::abs(a.y - b.y) < 0.01f;
        const Vertex lk = top || (a.y < mid.y && b.y < mid.y && std::abs(a.y - b.y) < 0.01f)
                              ? look(Material::Concrete, sf.concrete, glm::vec3(0.62f - 0.3f * soot)) // the slab's edge
                              : edge;
        quad(d, P(a.x, a.y, 0.0f), P(b.x, b.y, 0.0f), P(b.x, b.y, -wall), P(a.x, a.y, -wall), n, lk);
    }
    if (w.stage == FacadeWound::Stage::Boarded) {
        // 4 x 8 ft sheets of plywood screwed over the opening, with battens.
        const Vertex ply = look(Material::Plain, sf.wood, glm::vec3(0.86f, 0.72f, 0.52f));
        const float hw = w.halfWidth + 0.08f, vb = w.y0 - w.centre.y - 0.05f, vt = w.y1 - w.centre.y + 0.05f;
        const int across = std::max(1, int(std::ceil(2.0f * hw / 1.22f)));
        const float sheet = 2.0f * hw / float(across);
        for (int i = 0; i < across; ++i) {
            const float a0 = -hw + float(i) * sheet, a1 = a0 + sheet - 0.004f;
            orientedBox(d, P((a0 + a1) * 0.5f, (vb + vt) * 0.5f, 0.03f), glm::mat3(f.u, f.v, f.n), {(a1 - a0) * 0.5f, (vt - vb) * 0.5f, 0.009f}, ply);
        }
        if (!collision)
            for (int k = 0; k < 2; ++k) {
                const float y = glm::mix(vb, vt, k == 0 ? 0.25f : 0.75f);
                orientedBox(d, P(0.0f, y, 0.06f), glm::mat3(f.u, f.v, f.n), {hw + 0.1f, 0.045f, 0.02f}, ply);
            }
        return;
    }
    // The room: sooted, gutted, open to the street.
    const float hwL = openLeft > 0.0f ? openLeft : w.halfWidth + 0.55f, hwR = openRight > 0.0f ? openRight : w.halfWidth + 0.55f;
    const float hw = std::max(hwL, hwR), depth = std::max(w.depth, 2.0f);
    const float vb = w.y0 - w.centre.y, vt = (w.slab ? w.y1 + w.storey : w.y1) - w.centre.y;
    if (!w.shop) {
        const Vertex floorLk = look(Material::Concrete, sf.concrete, glm::vec3(0.55f - 0.32f * soot));
        const Vertex ceilLk = look(Material::Concrete, sf.concrete, glm::vec3(0.45f - 0.3f * soot));
        const Vertex wallLk = look(Material::Plain, sf.plaster, glm::vec3(0.62f - 0.42f * soot, 0.6f - 0.42f * soot, 0.57f - 0.4f * soot));
        quad(d, P(-hwL, vb, -wall), P(hwR, vb, -wall), P(hwR, vb, -depth), P(-hwL, vb, -depth), glm::vec3(0, 1, 0), floorLk);
        quad(d, P(-hwL, vt, -wall), P(hwR, vt, -wall), P(hwR, vt, -depth), P(-hwL, vt, -depth), glm::vec3(0, -1, 0), ceilLk);
        quad(d, P(-hwL, vb, -depth), P(hwR, vb, -depth), P(hwR, vt, -depth), P(-hwL, vt, -depth), f.n, wallLk);
        if (openLeft <= 0.0f)
            quad(d, P(-hwL, vb, -wall), P(-hwL, vb, -depth), P(-hwL, vt, -depth), P(-hwL, vt, -wall), f.u, wallLk);
        if (openRight <= 0.0f)
            quad(d, P(hwR, vb, -wall), P(hwR, vb, -depth), P(hwR, vt, -depth), P(hwR, vt, -wall), -f.u, wallLk);
        // The wall behind the piers (inside face), so the room has no gaps beside the hole.
        quad(d, P(-hwL, vb, -wall), P(-w.halfWidth, vb, -wall), P(-w.halfWidth, vt, -wall), P(-hwL, vt, -wall), -f.n, wallLk);
        quad(d, P(w.halfWidth, vb, -wall), P(hwR, vb, -wall), P(hwR, vt, -wall), P(w.halfWidth, vt, -wall), -f.n, wallLk);
        if (w.slab) {
            // What's left of the floor above: a ledge along the back and sides, the rest gone.
            const float sy = w.y1 - w.centre.y;
            const float ledge = 0.35f + 0.4f * hashUnit(w.seed, 60);
            orientedBox(d, P(0.0f, sy + 0.15f, -depth + ledge * 0.5f), glm::mat3(f.u, f.v, f.n), {hw, 0.15f, ledge * 0.5f}, floorLk);
            if (openLeft <= 0.0f)
                orientedBox(d, P(-hwL + 0.25f, sy + 0.15f, -(wall + depth) * 0.5f), glm::mat3(f.u, f.v, f.n), {0.25f, 0.15f, (depth - wall) * 0.5f},
                        floorLk);
            if (!collision) // a slab section hanging off its rebar into the room below
                orientedBox(d, P(0.25f * hw, sy - 0.9f, -depth * 0.55f), glm::mat3(f.u, f.v, f.n) * turn(0.2f, 0.9f, 0.15f),
                            {hw * 0.55f, 0.13f, 0.9f}, floorLk);
        }
    }
    if (collision)
        return;
    // Broken brick or block standing proud along the hole's edges.
    for (int i = 0; i < 14; ++i) {
        const float t = hashUnit(w.seed, 100 + uint32_t(i));
        const int e = int(hashUnit(w.seed, 130 + uint32_t(i)) * 8.0f) % 8;
        const glm::vec2 a = hole[size_t(e)], b = hole[size_t(e + 1) % hole.size()];
        const glm::vec2 q = glm::mix(a, b, t) + (mid - glm::mix(a, b, t)) * 0.04f;
        const float s = 0.06f + 0.1f * hashUnit(w.seed, 160 + uint32_t(i));
        orientedBox(d, P(q.x, q.y, -wall * 0.5f), glm::mat3(f.u, f.v, f.n) * turn((t - 0.5f) * 0.5f, (t - 0.5f) * 0.3f, (t - 0.5f) * 0.4f), {s * 1.4f, s, wall * 0.45f},
                    edge);
    }
    // Rebar stubs out of the slab edges at the top and bottom of the hole, bent by the blast.
    const Vertex steel = look(Material::Plain, -1, glm::vec3(0.22f, 0.13f, 0.08f));
    const float vbH = w.y0 - w.centre.y, vtH = w.y1 - w.centre.y;
    for (int i = 0; i < int(w.halfWidth * 7.0f); ++i) {
        const bool top = (i & 1) != 0;
        const float u = -w.halfWidth + (float(i) + 0.5f) * (2.0f * w.halfWidth) / float(int(w.halfWidth * 7.0f));
        const float len = 0.18f + 0.35f * hashUnit(w.seed, 200 + uint32_t(i));
        const float bend = (top ? -1.0f : 1.0f) * (0.3f + 0.9f * hashUnit(w.seed, 240 + uint32_t(i)));
        const glm::mat3 b = glm::mat3(f.u, f.v, f.n) * turn(0.0f, bend, 0.0f);
        orientedBox(d, P(u, top ? vtH : vbH, -0.1f) + b * glm::vec3(0, 0, len * 0.5f), b, {0.007f, 0.007f, len * 0.5f}, steel);
    }
    if (w.shop)
        return;
    // Ceiling grid and wires hanging down; rubble and burnt contents on the floor.
    const Vertex tile = look(Material::Plain, -1, glm::vec3(0.75f - 0.45f * soot));
    for (int i = 0; i < 5; ++i) {
        const float u = (hashUnit(w.seed, 300 + uint32_t(i)) * 2.0f - 1.0f) * hw * 0.8f;
        const float z = -wall - 0.4f - hashUnit(w.seed, 320 + uint32_t(i)) * (depth - wall - 0.8f);
        orientedBox(d, P(u, vt - 0.35f, z), glm::mat3(f.u, f.v, f.n) * turn(hashUnit(w.seed, 340 + uint32_t(i)) * 3.0f, 1.0f, 0.3f),
                    {0.3f, 0.006f, 0.3f}, tile);
    }
    for (int i = 0; i < 16; ++i) {
        const float u = (hashUnit(w.seed, 400 + uint32_t(i)) * 2.0f - 1.0f) * hw * 0.9f;
        const float z = -wall - 0.15f - std::pow(hashUnit(w.seed, 420 + uint32_t(i)), 1.6f) * (depth - wall - 0.4f);
        const float s = 0.08f + 0.22f * hashUnit(w.seed, 440 + uint32_t(i));
        const bool burnt = hashUnit(w.seed, 460 + uint32_t(i)) < 0.35f;
        const Vertex lk = burnt ? look(Material::Plain, sf.wood, glm::vec3(0.12f, 0.1f, 0.09f)) : edge;
        orientedBox(d, P(u, vb + s * 0.5f, z), glm::mat3(f.u, f.v, f.n) * turn(u * 5.0f, 0.3f * u, z), {s * 1.3f, s * 0.6f, s}, lk);
    }
}

// Far off: just a dark box behind the hole.
void farRoom(MeshData& d, const FacadeWound& w, const glm::vec3& org)
{
    const Frame f = frameOf(w);
    auto P = [&](float a, float b, float c) { return f.at(a, b, c) - org; };
    const float hw = w.halfWidth + 0.3f, depth = 2.0f, vb = w.y0 - w.centre.y, vt = w.y1 - w.centre.y;
    const Vertex dark = look(Material::Plain, -1,
                             w.stage == FacadeWound::Stage::Boarded ? glm::vec3(0.6f, 0.5f, 0.36f) : glm::vec3(0.04f, 0.035f, 0.03f));
    if (w.stage == FacadeWound::Stage::Boarded) {
        quad(d, P(-hw, vb, 0.03f), P(hw, vb, 0.03f), P(hw, vt, 0.03f), P(-hw, vt, 0.03f), f.n, dark);
        return;
    }
    quad(d, P(-hw, vb, -depth), P(hw, vb, -depth), P(hw, vt, -depth), P(-hw, vt, -depth), f.n, dark);
    quad(d, P(-hw, vb, -0.2f), P(hw, vb, -0.2f), P(hw, vb, -depth), P(-hw, vb, -depth), glm::vec3(0, 1, 0), dark);
    quad(d, P(-hw, vt, -0.2f), P(hw, vt, -0.2f), P(hw, vt, -depth), P(-hw, vt, -depth), glm::vec3(0, -1, 0), dark);
    quad(d, P(-hw, vb, -0.2f), P(-hw, vb, -depth), P(-hw, vt, -depth), P(-hw, vt, -0.2f), f.u, dark);
    quad(d, P(hw, vb, -0.2f), P(hw, vb, -depth), P(hw, vt, -depth), P(hw, vt, -0.2f), -f.u, dark);
}

} // namespace

void carveWounds(MeshData& data, const std::vector<FacadeWound>& wounds, glm::vec2 lo, glm::vec2 hi, bool far, bool collision)
{
    const glm::vec3 org = data.origin;
    bool changed = false;
    for (const FacadeWound& w : wounds) {
        const float reach = w.halfWidth + std::max(w.depth, 2.0f) + 1.0f;
        if (w.centre.x + reach < lo.x || w.centre.x - reach > hi.x || w.centre.z + reach < lo.y || w.centre.z - reach > hi.y)
            continue;
        const Cut k = makeCut(w);
        const float vb = w.y0 - w.centre.y - 0.02f, vt = w.y1 - w.centre.y + 0.02f;
        std::vector<uint32_t> indices;
        indices.reserve(data.indices.size());
        for (size_t t = 0; t + 2 < data.indices.size(); t += 3) {
            Vertex v[3] = {data.vertices[data.indices[t]], data.vertices[data.indices[t + 1]], data.vertices[data.indices[t + 2]]};
            for (Vertex& q : v)
                q.position += org;
            bool touches = materialOf(v[0]) != Material::Water && materialOf(v[0]) != Material::LightSprite;
            float uMin = 1e30f, uMax = -1e30f, vMin = 1e30f, vMax = -1e30f;
            for (const Vertex& q : v) {
                const float o = k.f.out(q.position);
                touches = touches && o > -0.95f && o < 0.8f;
                const glm::vec2 uv = k.f.uv(q.position);
                uMin = std::min(uMin, uv.x), uMax = std::max(uMax, uv.x), vMin = std::min(vMin, uv.y), vMax = std::max(vMax, uv.y);
            }
            touches = touches && uMax > -w.halfWidth && uMin < w.halfWidth && vMax > vb && vMin < vt;
            if (touches)
                for (int i = 0; i < k.count() && touches; ++i)
                    if (k.side(i, v[0].position) >= 0.0f && k.side(i, v[1].position) >= 0.0f && k.side(i, v[2].position) >= 0.0f)
                        touches = false;
            if (!touches) {
                indices.insert(indices.end(), {data.indices[t], data.indices[t + 1], data.indices[t + 2]});
                continue;
            }
            changed = true;
            Poly cur{v[0], v[1], v[2]};
            for (int i = 0; i < k.count() && !cur.empty(); ++i) {
                const Poly outside = clipEdge(cur, k, i, true);
                for (size_t j = 1; j + 1 < outside.size(); ++j) {
                    const auto base = uint32_t(data.vertices.size());
                    for (const Vertex* q : {&outside[0], &outside[j], &outside[j + 1]}) {
                        Vertex r = *q;
                        r.position -= org;
                        data.vertices.push_back(r);
                    }
                    indices.insert(indices.end(), {base, base + 1, base + 2});
                }
                cur = clipEdge(cur, k, i, false);
            }
        }
        data.indices = std::move(indices);
        const bool owns = w.centre.x >= lo.x && w.centre.x < hi.x && w.centre.z >= lo.y && w.centre.z < hi.y;
        if (!owns)
            continue;
        MeshData extra;
        if (far)
            farRoom(extra, w, org);
        else {
            // Neighbours on the same storey of the same face, blown out too.
            float openL = 0.0f, openR = 0.0f;
            for (const FacadeWound& o : wounds) {
                if (&o == &w || o.lot != w.lot || glm::dot(o.normal, w.normal) < 0.99f || std::abs(o.y0 - w.y0) > 0.2f ||
                    std::abs(glm::dot(o.centre - w.centre, w.normal)) > 0.2f || o.shop != w.shop)
                    continue;
                const float along = glm::dot(o.centre - w.centre, w.right);
                if (std::abs(along) > w.halfWidth + o.halfWidth + 1.2f)
                    continue;
                if (along > 0.0f)
                    openR = openR > 0.0f ? std::min(openR, along * 0.5f) : along * 0.5f;
                else
                    openL = openL > 0.0f ? std::min(openL, -along * 0.5f) : -along * 0.5f;
            }
            woundGeometry(extra, w, collision, org, openL, openR);
        }
        const auto shift = uint32_t(data.vertices.size());
        data.vertices.insert(data.vertices.end(), extra.vertices.begin(), extra.vertices.end());
        for (uint32_t i : extra.indices)
            data.indices.push_back(i + shift);
        changed = true;
    }
    if (changed) {
        data.bounds = {};
        for (const Vertex& v : data.vertices)
            data.bounds.include(v.position);
    }
}

void debrisMesh(const std::vector<FacadeDebris>& debris, const glm::vec3& origin, MeshData& out)
{
    out.origin = origin;
    // Each piece is a broken chunk, not a box: its eight corners pulled in by different amounts, so every face
    // is a pair of tilted facets. The wall's own face is one side; the rest is raw grey core.
    const Surfaces& sf = surfaces();
    for (const FacadeDebris& d : debris)
        brokenChunk(out, d.position - origin, glm::mat3_cast(d.rotation), d.half, d.seed, look(Material::Plain, d.layer, d.tint),
                    look(Material::Concrete, sf.concrete, glm::mix(glm::vec3(0.5f, 0.48f, 0.45f), d.tint, 0.25f) *
                                                          (0.8f + 0.25f * hashUnit(d.seed, 7))));
    out.bounds = {};
    for (const Vertex& v : out.vertices)
        out.bounds.include(v.position + origin);
}

// --- the system ---------------------------------------------------------------

FacadeDamage::FacadeDamage(redline::physics::PhysicsWorld& physics, std::shared_ptr<const World> world)
    : m_physics(physics), m_world(std::move(world))
{
}

FacadeDamage::~FacadeDamage()
{
    for (FacadeDebris& d : m_debris)
        if (!d.body.IsInvalid())
            m_physics.removeAndDestroy(d.body);
    if (!m_wounds.empty())
        m_world->setWounds({}); // the world outlives this game (tests run several)
}

namespace {

JPH::Ref<JPH::Shape> boxShape(const glm::vec3& half)
{
    JPH::BoxShapeSettings s(toJolt(glm::max(half, glm::vec3(0.03f))), 0.01f);
    return s.Create().Get();
}

// How hard a lot's walls are, and where its bays are (for impact()).
float holdsKpa(const FacadeBay& b) { return b.shop ? kShopFrontFails : b.glass ? kCurtainWallFails : kInfillFails; }

} // namespace

int FacadeDamage::blast(const glm::vec3& centre, float tntKg)
{
    if (tntKg <= 0.0f)
        return 0;
    const World& w = *m_world;
    // Out to where even a shop front squarely facing it would hold.
    const float reach = std::min(rangeForKpa(tntKg, kShopFrontFails / 2.2f), 160.0f);
    const glm::vec2 p{centre.x, centre.z};
    struct Target {
        float d;
        int bx, bz;
        size_t lot;
    };
    std::vector<Target> targets;
    for (int bz = w.blockZ(p.y - reach); bz <= w.blockZ(p.y + reach); ++bz)
        for (int bx = w.blockX(p.x - reach); bx <= w.blockX(p.x + reach); ++bx) {
            if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide())
                continue;
            const BlockPlan plan = w.planBlock(bx, bz);
            for (size_t i = 0; i < plan.lots.size(); ++i) {
                const Lot& l = plan.lots[i];
                const float d = rectDistance(p, {l.x0, l.z0}, {l.x1, l.z1});
                if (d <= reach && !l.house)
                    targets.push_back({d, bx, bz, i});
            }
        }
    std::sort(targets.begin(), targets.end(), [](const Target& a, const Target& b) { return a.d < b.d; });
    if (targets.size() > 28)
        targets.resize(28); // each costs a building's worth of facade to look at
    int blown = 0;
    std::vector<FacadeBay> bays;
    for (const Target& t : targets) {
        const BlockPlan plan = w.planBlock(t.bx, t.bz);
        const Lot& lot = plan.lots[t.lot];
        if (skipLot && skipLot(plan, lot))
            continue;
        bays.clear();
        facadeBays(plan, lot, w.settings().kerbHeight, bays);
        for (const FacadeBay& b : bays) {
            // The nearest point of the bay, not its middle (a charge at the foot of a wide bay).
            const glm::vec3 rel = centre - b.centre;
            const glm::vec3 near = b.centre + b.right * std::clamp(glm::dot(rel, b.right), -b.halfWidth, b.halfWidth) +
                                   glm::vec3(0.0f, std::clamp(centre.y, b.y0, b.y1) - b.centre.y, 0.0f);
            const glm::vec3 to = centre - near;
            const float d = std::max(glm::length(to), 0.3f);
            const float facing = glm::dot(b.normal, to / d);
            if (facing < 0.08f)
                continue; // round the side or behind: the building shields it
            const float kpa = overpressureKpa(tntKg, d) * (1.0f + 1.2f * facing);
            if (std::getenv("REDLINE_FACADE_LOG") && d < 30.0f)
                std::fprintf(stderr, "[facade?] lot %llu bay %d y %.1f..%.1f d %.1f facing %.2f %.0f kPa (holds %.0f)\n", (unsigned long long)lot.seed,
                             b.pane, b.y0, b.y1, d, facing, kpa, holdsKpa(b));
            if (kpa < holdsKpa(b))
                continue;
            // The slab over the room, from underneath (only when the charge is below it and close).
            bool slab = false;
            if (centre.y < b.y1 && !b.shop) {
                const glm::vec3 under = near + glm::vec3(0.0f, b.y1 - near.y, 0.0f) - b.normal * 0.8f;
                slab = overpressureKpa(tntKg, std::max(glm::length(centre - under), 0.3f)) * 1.6f > kSlabFails;
            }
            if (wound(lot, b, kpa, slab, centre))
                ++blown;
        }
    }
    if (blown > 0) {
        char line[160];
        std::snprintf(line, sizeof line, "Facades: a %.1f kg charge blew out %d bays (%zu open now)", tntKg, blown, m_wounds.size());
        redline::log::info(line);
    }
    return blown;
}

int FacadeDamage::impact(const glm::vec3& point, const glm::vec3& dir, float joules)
{
    // What a vehicle takes to go through: a shop front's glass and frame
    // ~60 kJ (a car at ~35 km/h), a curtain wall's ground-floor units ~45 kJ,
    // brick or block infill ~260 kJ (a loaded van at 50, a car at 75).
    if (joules < 40e3f)
        return 0;
    const World& w = *m_world;
    const int bx = w.blockX(point.x), bz = w.blockZ(point.z);
    std::vector<FacadeBay> bays;
    for (int z = bz - 1; z <= bz + 1; ++z)
        for (int x = bx - 1; x <= bx + 1; ++x) {
            if (x < 0 || z < 0 || x >= w.blocksPerSide() || z >= w.blocksPerSide())
                continue;
            const BlockPlan plan = w.planBlock(x, z);
            for (const Lot& lot : plan.lots) {
                if (lot.house || rectDistance({point.x, point.z}, {lot.x0, lot.z0}, {lot.x1, lot.z1}) > 2.5f)
                    continue;
                if (skipLot && skipLot(plan, lot))
                    continue;
                bays.clear();
                facadeBays(plan, lot, w.settings().kerbHeight, bays);
                for (const FacadeBay& b : bays) {
                    if (b.floor != 0 || point.y < b.y0 - 0.6f || point.y > b.y1)
                        continue;
                    const glm::vec3 rel = point - b.centre;
                    if (std::abs(glm::dot(rel, b.right)) > b.halfWidth + 0.4f || std::abs(glm::dot(rel, b.normal)) > 1.6f)
                        continue;
                    if (glm::dot(dir, -b.normal) < 0.35f)
                        continue; // glancing along the wall: scrapes
                    const float needs = b.shop ? 60e3f : b.glass ? 45e3f : 260e3f;
                    if (joules < needs)
                        return 0;
                    return wound(lot, b, holdsKpa(b) * joules / needs, false, point + b.normal * 2.0f) ? 1 : 0;
                }
            }
        }
    return 0;
}

int FacadeDamage::woundPanes(const BlockPlan& block, const Lot& lot, const std::vector<int>& panes, bool slab)
{
    std::vector<FacadeBay> bays;
    facadeBays(block, lot, m_world->settings().kerbHeight, bays);
    int n = 0;
    for (const FacadeBay& b : bays)
        if (std::find(panes.begin(), panes.end(), b.pane) != panes.end())
            n += wound(lot, b, holdsKpa(b) + 25.0f, slab, b.centre - b.normal * 3.0f) ? 1 : 0;
    return n;
}

bool FacadeDamage::wound(const Lot& lot, const FacadeBay& b, float pressure, bool slab, const glm::vec3& from)
{
    for (FacadeWound& o : m_wounds)
        if (o.lot == lot.seed && o.pane == b.pane) {
            if (slab && !o.slab) { // a second, closer blast takes the floor above too
                o.slab = true, o.stage = FacadeWound::Stage::Open, o.hours = 0.0f, o.scorch = 1.0f;
                publish(o);
                return true;
            }
            return false;
        }
    if (m_wounds.size() >= kMaxWounds) {
        // The city's crews are behind: the oldest boarded hole is quietly finished.
        auto oldest = std::max_element(m_wounds.begin(), m_wounds.end(), [](const FacadeWound& a, const FacadeWound& c) {
            return (a.stage == FacadeWound::Stage::Boarded ? a.hours + 1e4f : a.hours) <
                   (c.stage == FacadeWound::Stage::Boarded ? c.hours + 1e4f : c.hours);
        });
        const FacadeWound gone = *oldest;
        m_wounds.erase(oldest);
        if (paneGone)
            paneGone(gone.lot, gone.centre - gone.normal, gone.pane, false);
        publish(gone);
    }
    FacadeWound w;
    w.lot = lot.seed;
    w.pane = b.pane;
    w.centre = b.centre;
    w.right = b.right;
    w.normal = b.normal;
    w.halfWidth = b.halfWidth;
    w.y0 = b.y0;
    w.y1 = b.y1;
    w.storey = b.storey;
    w.depth = b.depth;
    w.seed = uint32_t(lot.seed ^ (lot.seed >> 32)) * 2654435761u ^ uint32_t(b.pane) * 40503u;
    w.glass = b.glass;
    w.shop = b.shop;
    w.slab = slab;
    w.wallTint = b.wallTint;
    w.wallLayer = b.wallLayer;
    m_wounds.push_back(w);
    if (std::getenv("REDLINE_FACADE_LOG"))
        std::fprintf(stderr, "[facade] lot %llu bay %d floor %.1f..%.1f at %.1f %.1f %.1f facing %.2f %.2f, %.0f kPa%s%s%s\n",
                     (unsigned long long)w.lot, w.pane, w.y0, w.y1, w.centre.x, w.centre.y, w.centre.z, w.normal.x, w.normal.z, pressure,
                     w.glass ? " glass" : "", w.shop ? " shop" : "", slab ? " +slab" : "");
    if (paneGone)
        paneGone(w.lot, w.centre - w.normal, w.pane, true);
    publish(w);
    // One cloud of brick dust per few metres of facade, not per bay.
    const glm::vec3 dustAt = w.centre + w.normal * 0.4f;
    bool near = false;
    for (FacadeEvent& e : m_events)
        if (e.kind == FacadeEvent::Kind::BlownOut && glm::length(e.position - dustAt) < 7.0f) {
            e.size += 2.0f * w.halfWidth * (w.y1 - w.y0);
            near = true;
            break;
        }
    if (!near)
        // (Its dust the colour of the wall, paler and greyer, as ground-up brick or stone is.)
        m_events.push_back({FacadeEvent::Kind::BlownOut, dustAt, 2.0f * w.halfWidth * (w.y1 - w.y0),
                            glm::mix(w.wallTint, glm::vec3(0.62f, 0.6f, 0.57f), 0.4f)});
    // Nothing should rest on the old wall for the moment the collision takes to catch up.
    const glm::vec3 a = w.centre - w.right * w.halfWidth + glm::vec3(0, w.y0 - w.centre.y, 0) - w.normal * 0.5f;
    const glm::vec3 c = w.centre + w.right * w.halfWidth + glm::vec3(0, w.y1 - w.centre.y, 0) + w.normal * 0.3f;
    m_ghosts.push_back({glm::min(a, c), glm::max(a, c), 0.0f});
    const float push = std::clamp(std::sqrt(std::max(pressure - holdsKpa(b), 0.0f)) * 0.9f, 0.4f, 9.0f);
    throwDebris(w, push, from);
    return true;
}

void FacadeDamage::throwDebris(const FacadeWound& w, float push, const glm::vec3& from)
{
    // A blast outside drives the infill in: most of it ends up as rubble on
    // the room's floor (drawn with the room). What lands in the street is the
    // broken edge, spandrel and sill coming away and dropping, thrown out a
    // little on the rebound (the negative phase pulls loose pieces outward).
    // Glass is the glass system's.
    const int pieces = w.glass ? 2 : std::clamp(int(w.halfWidth * 2.4f), 3, 8);
    const bool fromOutside = glm::dot(from - w.centre, w.normal) > 0.0f;
    for (int i = 0; i < pieces && m_debris.size() < kMaxDebris; ++i) {
        FacadeDebris d;
        const float a = (hashUnit(w.seed, 500 + uint32_t(i)) * 2.0f - 1.0f) * w.halfWidth * 0.85f;
        const bool sill = (i & 1) == 0;
        const float y = sill ? w.y0 + 0.25f : w.y1 - 0.3f;
        const float s = 0.12f + 0.16f * hashUnit(w.seed, 520 + uint32_t(i));
        d.half = {s * 1.6f, s * 0.75f, s};
        d.position = w.centre + w.right * a + glm::vec3(0.0f, y - w.centre.y, 0.0f) + w.normal * (s + 0.12f);
        d.rotation = glm::angleAxis(hashUnit(w.seed, 540 + uint32_t(i)) * 6.283f, glm::normalize(glm::vec3(0.3f, 1.0f, 0.2f)));
        d.tint = w.wallTint * 0.85f;
        d.layer = w.wallLayer;
        d.seed = w.seed * 7919u + uint32_t(i) * 104729u + 17u;
        d.mass = 1900.0f * 8.0f * d.half.x * d.half.y * d.half.z; // brick/concrete ~1.9 t/m3
        d.lot = w.lot;
        // (The chunk drawn is the box with its corners pulled in: a collision box this much smaller keeps it on the ground.)
        d.body = m_physics.addDynamic(boxShape(d.half * 0.72f), d.position, d.rotation, d.mass, 0.6f, 0.1f);
        JPH::BodyInterface& bi = m_physics.bodies();
        const float out = (fromOutside ? 0.25f : 1.0f) * push * (0.5f + hashUnit(w.seed, 560 + uint32_t(i)));
        const glm::vec3 v = w.normal * out + w.right * (hashUnit(w.seed, 580 + uint32_t(i)) - 0.5f) * push * 0.4f +
                            glm::vec3(0.0f, 0.4f * push * hashUnit(w.seed, 600 + uint32_t(i)), 0.0f);
        bi.SetLinearVelocity(d.body, toJolt(v));
        bi.SetAngularVelocity(d.body, toJolt(glm::vec3(hashUnit(w.seed, 620 + uint32_t(i)) - 0.5f, hashUnit(w.seed, 640 + uint32_t(i)) - 0.5f,
                                                       hashUnit(w.seed, 660 + uint32_t(i)) - 0.5f) * 6.0f));
        m_debris.push_back(std::move(d));
    }
}

void FacadeDamage::removeDebris(size_t i)
{
    if (!m_debris[i].body.IsInvalid())
        m_physics.removeAndDestroy(m_debris[i].body);
    m_debris.erase(m_debris.begin() + std::ptrdiff_t(i));
    ++m_version;
}

void FacadeDamage::publish(const FacadeWound& changed)
{
    ++m_version;
    m_world->setWounds(m_wounds);
    const World& w = *m_world;
    const float cs = w.chunkSize();
    const float reach = changed.halfWidth + std::max(changed.depth, 2.0f) + 1.5f;
    const int x0 = int(std::floor((changed.centre.x - reach - w.origin().x) / cs)), x1 = int(std::floor((changed.centre.x + reach - w.origin().x) / cs));
    const int z0 = int(std::floor((changed.centre.z - reach - w.origin().y) / cs)), z1 = int(std::floor((changed.centre.z + reach - w.origin().y) / cs));
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            const redline::ChunkCoord ch{x, z};
            if (std::find(m_rebuilds.begin(), m_rebuilds.end(), ch) == m_rebuilds.end())
                m_rebuilds.push_back(ch);
        }
}

bool FacadeDamage::inHole(const glm::vec3& p) const
{
    for (const FacadeWound& w : m_wounds) {
        const glm::vec3 r = p - w.centre;
        if (std::abs(glm::dot(r, w.normal)) < 0.7f && std::abs(glm::dot(r, w.right)) < w.halfWidth + 0.15f && p.y > w.y0 - 0.15f &&
            p.y < w.y1 + 0.15f)
            return true;
    }
    return false;
}

void FacadeDamage::step(float dt)
{
    // Debris: follow the bodies, thud on landing, settle into drawn-only rubble.
    JPH::BodyInterface& bi = m_physics.bodies();
    int loose = 0;
    for (FacadeDebris& d : m_debris) {
        d.age += dt;
        if (d.body.IsInvalid())
            continue;
        JPH::RVec3 pos;
        JPH::Quat rot;
        bi.GetPositionAndRotation(d.body, pos, rot);
        d.position = toGlm(JPH::Vec3(pos));
        d.rotation = toGlm(rot);
        const glm::vec3 v = toGlm(bi.GetLinearVelocity(d.body));
        if (!d.landed && d.age > 0.1f && v.y > -0.6f && glm::length(v) < 3.0f) {
            d.landed = true;
            m_events.push_back({FacadeEvent::Kind::Thud, d.position, d.mass});
        }
        d.still = glm::length(v) < 0.12f ? d.still + dt : 0.0f;
        ++loose;
    }
    for (FacadeDebris& d : m_debris)
        if (!d.body.IsInvalid() && (d.still > 1.2f || d.age > 25.0f || (loose > 120 && d.age > 2.0f) || d.position.y < -60.0f)) {
            m_physics.removeAndDestroy(d.body);
            d.body = JPH::BodyID();
            --loose;
            ++m_version;
        }
    for (Ghost& g : m_ghosts)
        g.age += dt;
    std::erase_if(m_ghosts, [](const Ghost& g) { return g.age > 4.0f; });
}

void FacadeDamage::upkeep(double clock, const glm::vec3& viewer)
{
    // Game hours: boards go up, then the bay's rebuilt, while nobody's watching.
    const float hours = m_lastClock < 0.0 ? 0.0f : float(std::max(0.0, clock - m_lastClock));
    m_lastClock = clock;
    if (hours <= 0.0f)
        return;
    for (size_t i = m_wounds.size(); i-- > 0;) {
        FacadeWound& w = m_wounds[i];
        w.hours += hours;
        const float oldScorch = w.scorch;
        w.scorch = std::max(0.0f, 1.0f - w.hours / 200.0f);
        const float away = glm::length(glm::vec2(viewer.x - w.centre.x, viewer.z - w.centre.z));
        if (away < 90.0f)
            continue;
        if (w.hours >= kRepairedHours) {
            const FacadeWound gone = w;
            m_wounds.erase(m_wounds.begin() + std::ptrdiff_t(i));
            if (paneGone)
                paneGone(gone.lot, gone.centre - gone.normal, gone.pane, false);
            publish(gone);
            continue;
        }
        if (w.stage == FacadeWound::Stage::Open && w.hours >= kBoardedHours) {
            w.stage = FacadeWound::Stage::Boarded;
            // The crew sweeping the street takes the rubble with it.
            for (size_t k = m_debris.size(); k-- > 0;)
                if (m_debris[k].lot == w.lot && glm::length(m_debris[k].position - w.centre) < 30.0f)
                    removeDebris(k);
            publish(w);
        } else if (std::abs(oldScorch - w.scorch) > 0.0f && std::floor(oldScorch * 4.0f) != std::floor(w.scorch * 4.0f)) {
            publish(w); // soot washing off, in steps
        }
    }
}

void FacadeDamage::clear()
{
    for (size_t i = m_debris.size(); i-- > 0;)
        removeDebris(i);
    const std::vector<FacadeWound> old = std::move(m_wounds);
    m_wounds.clear();
    for (const FacadeWound& w : old) {
        if (paneGone)
            paneGone(w.lot, w.centre - w.normal, w.pane, false);
        publish(w);
    }
    m_world->setWounds({});
    m_ghosts.clear();
}

std::vector<redline::ChunkCoord> FacadeDamage::takeChunkRebuilds() { return std::exchange(m_rebuilds, {}); }
std::vector<FacadeEvent> FacadeDamage::takeEvents() { return std::exchange(m_events, {}); }

std::vector<std::pair<glm::vec3, glm::vec3>> FacadeDamage::ghostBoxes() const
{
    std::vector<std::pair<glm::vec3, glm::vec3>> out;
    for (const Ghost& g : m_ghosts)
        out.emplace_back(g.lo, g.hi);
    return out;
}

void FacadeDamage::save(std::ostream& f) const
{
    for (const FacadeWound& w : m_wounds) {
        char line[512];
        std::snprintf(line, sizeof line,
                      "facade %llu %d %d %.3f %.3f %d %.3f %.3f %.3f %.4f %.4f %.4f %.4f %.3f %.3f %.3f %.3f %.3f %u %d %d %.3f %.3f %.3f %d\n",
                      (unsigned long long)w.lot, w.pane, int(w.stage), w.hours, w.scorch, w.slab ? 1 : 0, w.centre.x, w.centre.y,
                      w.centre.z, w.right.x, w.right.z, w.normal.x, w.normal.z, w.halfWidth, w.y0, w.y1, w.storey, w.depth, w.seed,
                      w.glass ? 1 : 0, w.shop ? 1 : 0, w.wallTint.x, w.wallTint.y, w.wallTint.z, w.wallLayer);
        f << line;
    }
}

bool FacadeDamage::loadLine(const std::string& line)
{
    if (line.rfind("facade ", 0) != 0)
        return false;
    std::istringstream in(line.substr(7));
    FacadeWound w;
    unsigned long long lot = 0;
    int stage = 0, slab = 0, glass = 0, shop = 0;
    in >> lot >> w.pane >> stage >> w.hours >> w.scorch >> slab >> w.centre.x >> w.centre.y >> w.centre.z >> w.right.x >> w.right.z >>
        w.normal.x >> w.normal.z >> w.halfWidth >> w.y0 >> w.y1 >> w.storey >> w.depth >> w.seed >> glass >> shop >> w.wallTint.x >>
        w.wallTint.y >> w.wallTint.z >> w.wallLayer;
    if (!in)
        return true; // a broken line: skip it
    w.lot = lot;
    w.stage = stage == 1 ? FacadeWound::Stage::Boarded : FacadeWound::Stage::Open;
    w.slab = slab != 0, w.glass = glass != 0, w.shop = shop != 0;
    w.right = glm::normalize(glm::vec3(w.right.x, 0.0f, w.right.z));
    w.normal = glm::normalize(glm::vec3(w.normal.x, 0.0f, w.normal.z));
    for (const FacadeWound& o : m_wounds)
        if (o.lot == w.lot && o.pane == w.pane)
            return true;
    if (m_wounds.size() >= kMaxWounds)
        return true;
    m_wounds.push_back(w);
    if (paneGone)
        paneGone(w.lot, w.centre - w.normal, w.pane, true);
    publish(w);
    return true;
}

} // namespace sandbox::destruction
