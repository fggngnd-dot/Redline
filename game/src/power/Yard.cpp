#include "power/Yard.h"

#include "Surfaces.h"
#include "power/Substations.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <redline/MeshBuilder.h>

namespace sandbox::power {

using redline::Material;
using redline::MeshBuilder;

namespace {

constexpr float kFenceHeight = 2.4f;
const glm::vec3 kSteel{0.56f, 0.58f, 0.58f};      // galvanised
const glm::vec3 kTankPaint{0.40f, 0.45f, 0.43f};  // ANSI 70 grey-green
const glm::vec3 kPorcelain{0.42f, 0.22f, 0.10f};  // brown glazed insulators
const glm::vec3 kConcrete{0.62f, 0.61f, 0.58f};
const glm::vec3 kGravel{0.55f, 0.54f, 0.52f};
const glm::vec3 kHazard{0.95f, 0.78f, 0.08f};
const glm::vec3 kBlack{0.03f, 0.03f, 0.03f};
const glm::vec3 kBurnt{0.06f, 0.055f, 0.05f};

// Sets the roughness (uv.x) of Metal vertices added since `first`.
void roughness(MeshBuilder& mb, size_t first, float r)
{
    auto& v = mb.data().vertices;
    for (size_t i = first; i < v.size(); ++i)
        v[i].uv = {r, 0.0f};
}

// A square bar from a to b (a girder, a strut, a cable).
void beam(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float width, const glm::vec3& color, Material mat)
{
    glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f)
        return;
    d /= len;
    const glm::vec3 helper = std::abs(d.y) < 0.95f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 u = glm::normalize(glm::cross(d, helper)) * (width * 0.5f);
    const glm::vec3 v = glm::normalize(glm::cross(d, u)) * (width * 0.5f);
    const glm::vec3 c[4] = {u + v, -u + v, -u - v, u - v};
    for (int i = 0; i < 4; ++i) {
        const glm::vec3 p = c[i], q = c[(i + 1) % 4];
        mb.quad(a + q, a + p, b + p, b + q, color, mat);
    }
}

// A thin two-sided strip (chain-link wire, a cable seen from any side).
void wire(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, const glm::vec3& side, const glm::vec3& color)
{
    mb.quad(a - side, a + side, b + side, b - side, color, Material::Plain);
    mb.quad(a + side, a - side, b - side, b + side, color, Material::Plain);
}

// A porcelain insulator: a stack of sheds (discs) on a core, standing on `base`.
void insulator(MeshBuilder& mb, const glm::vec3& base, float height, float radius, const glm::vec3& color)
{
    const int sheds = std::max(3, int(height / 0.075f));
    mb.cylinder(base, radius * 0.45f, height, color, Material::Plain, 10);
    for (int i = 0; i < sheds; ++i) {
        const float y = (float(i) + 0.5f) / float(sheds) * height;
        const float r = (i % 2) ? radius * 0.8f : radius;
        mb.cylinder(base + glm::vec3(0.0f, y - 0.012f, 0.0f), r, 0.024f, color, Material::Plain, 14);
    }
    const size_t first = mb.vertexCount();
    mb.cylinder(base + glm::vec3(0.0f, height, 0.0f), radius * 0.55f, 0.09f, kSteel * 0.8f, Material::Metal, 10);
    roughness(mb, first, 0.35f);
}

// A yellow "DANGER" placard with a black lightning bolt, facing `out` (horizontal).
void hazardSign(MeshBuilder& mb, const glm::vec3& centre, const glm::vec3& out, float size)
{
    const glm::vec3 n = glm::normalize(out);
    const glm::vec3 right = glm::normalize(glm::cross(glm::vec3(0, 1, 0), n)) * -1.0f;
    const glm::vec3 up{0, 1, 0};
    const float w = size, h = size * 1.35f;
    const glm::vec3 c = centre + n * 0.012f;
    auto at = [&](float x, float y) { return c + right * (x * w) + up * (y * h); };
    // Board, then a red "DANGER" band, then the bolt.
    mb.quad(at(-0.5f, -0.5f) - n * 0.01f, at(0.5f, -0.5f) - n * 0.01f, at(0.5f, 0.5f) - n * 0.01f, at(-0.5f, 0.5f) - n * 0.01f,
            glm::vec3(0.92f), Material::Plain);
    mb.quad(at(-0.46f, 0.18f), at(0.46f, 0.18f), at(0.46f, 0.46f), at(-0.46f, 0.46f), {0.78f, 0.06f, 0.05f}, Material::Plain);
    // White letters suggested by a band in the red one.
    mb.quad(at(-0.34f, 0.28f) + n * 0.002f, at(0.34f, 0.28f) + n * 0.002f, at(0.34f, 0.36f) + n * 0.002f,
            at(-0.34f, 0.36f) + n * 0.002f, glm::vec3(0.95f), Material::Plain);
    // A yellow triangle with the bolt in it.
    mb.triangle(at(-0.36f, -0.44f), at(0.36f, -0.44f), at(0.0f, 0.12f), kHazard, Material::Plain);
    const glm::vec3 lift = n * 0.003f;
    mb.triangle(at(0.05f, 0.02f) + lift, at(-0.10f, -0.20f) + lift, at(0.02f, -0.18f) + lift, kBlack, Material::Plain);
    mb.triangle(at(-0.02f, -0.18f) + lift, at(0.09f, -0.16f) + lift, at(-0.04f, -0.40f) + lift, kBlack, Material::Plain);
}

// The fence along one side, from a to b (local, on the ground), leaving out [gapFrom, gapTo] metres along it.
void fenceRun(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float gapFrom, float gapTo, int seed)
{
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    const glm::vec3 dir = d / len;
    const glm::vec3 out = glm::normalize(glm::cross(dir, glm::vec3(0, 1, 0))); // outward (the fence runs counter-clockwise)
    const int posts = int(std::ceil(len / 3.0f));
    auto inGap = [&](float s) { return s > gapFrom && s < gapTo; };
    for (int i = 0; i <= posts; ++i) {
        const float s = len * float(i) / float(posts);
        if (inGap(s - 0.05f) && inGap(s + 0.05f))
            continue;
        const glm::vec3 p = a + dir * s;
        const size_t first = mb.vertexCount();
        mb.cylinder(p, 0.045f, kFenceHeight, kSteel, Material::Metal, 8);
        mb.cylinder(p + glm::vec3(0, kFenceHeight, 0), 0.055f, 0.05f, kSteel, Material::Metal, 8);
        roughness(mb, first, 0.45f);
        // The barbed wire arm: angled out at the top.
        beam(mb, p + glm::vec3(0, kFenceHeight, 0), p + glm::vec3(0, kFenceHeight + 0.42f, 0) + out * 0.42f, 0.035f, kSteel * 0.9f,
             Material::Plain);
        // A concrete footing.
        mb.cylinder(p - glm::vec3(0, 0.05f, 0), 0.13f, 0.12f, kConcrete, Material::Plain, 10);
    }
    // Rails, chain link and the barbed wire, in the pieces either side of the gap.
    std::vector<std::pair<float, float>> pieces;
    if (gapTo > gapFrom) {
        pieces.push_back({0.0f, gapFrom});
        pieces.push_back({gapTo, len});
    } else {
        pieces.push_back({0.0f, len});
    }
    const glm::vec3 wireColor = kSteel * 0.82f;
    for (auto [s0, s1] : pieces) {
        if (s1 - s0 < 0.1f)
            continue;
        const glm::vec3 p0 = a + dir * s0, p1 = a + dir * s1;
        beam(mb, p0 + glm::vec3(0, kFenceHeight - 0.03f, 0), p1 + glm::vec3(0, kFenceHeight - 0.03f, 0), 0.045f, kSteel, Material::Plain);
        beam(mb, p0 + glm::vec3(0, 0.08f, 0), p1 + glm::vec3(0, 0.08f, 0), 0.02f, kSteel, Material::Plain);
        // Chain link: two sets of diagonal wires make the diamonds.
        const float pitch = 0.22f, h = kFenceHeight - 0.12f;
        const float span = s1 - s0;
        for (float t = -h; t < span; t += pitch) {
            // Up-right wire from (t, 0) to (t + h, h), clipped to the piece.
            float u0 = std::max(0.0f, -t), u1 = std::min(h, span - t);
            if (u1 > u0) {
                const glm::vec3 A = p0 + dir * (t + u0) + glm::vec3(0, 0.1f + u0, 0);
                const glm::vec3 B = p0 + dir * (t + u1) + glm::vec3(0, 0.1f + u1, 0);
                wire(mb, A, B, dir * 0.006f * 0.7f + glm::vec3(0, -0.006f, 0) * 0.7f, wireColor);
            }
            // Up-left wire from (t + h, 0) to (t, h).
            float v0 = std::max(0.0f, t + h - span), v1 = std::min(h, t + h);
            if (v1 > v0) {
                const glm::vec3 A = p0 + dir * (t + h - v0) + glm::vec3(0, 0.1f + v0, 0);
                const glm::vec3 B = p0 + dir * (t + h - v1) + glm::vec3(0, 0.1f + v1, 0);
                wire(mb, A, B, dir * 0.006f * 0.7f + glm::vec3(0, 0.006f, 0) * 0.7f, wireColor);
            }
        }
        // Three strands of barbed wire on the arms, with barbs.
        for (int k = 1; k <= 3; ++k) {
            const float f = float(k) / 3.0f;
            const glm::vec3 off = glm::vec3(0, kFenceHeight + 0.42f * f, 0) + out * (0.42f * f);
            beam(mb, p0 + off, p1 + off, 0.012f, wireColor * 0.8f, Material::Plain);
            for (float s = 0.1f; s < s1 - s0; s += 0.14f) {
                const glm::vec3 c = p0 + off + dir * s;
                beam(mb, c - glm::vec3(0.03f, 0.03f, 0.0f), c + glm::vec3(0.03f, 0.03f, 0.0f), 0.006f, wireColor * 0.7f, Material::Plain);
            }
        }
        // Signs every ~9 m on the outside.
        for (float s = 4.0f + float(seed % 3); s < s1 - s0 - 1.0f; s += 9.0f)
            hazardSign(mb, p0 + dir * s + glm::vec3(0, 1.45f, 0) + out * 0.03f, out, 0.36f);
    }
}

// A lattice gantry: two square towers and a beam across, with insulator strings.
void gantry(MeshBuilder& mb, float x0, float x1, float z, float height)
{
    const float w = 0.55f;
    for (float x : {x0, x1}) {
        const glm::vec3 c{x, 0.0f, z};
        const glm::vec3 corners[4] = {c + glm::vec3(-w, 0, -w), c + glm::vec3(w, 0, -w), c + glm::vec3(w, 0, w),
                                      c + glm::vec3(-w, 0, w)};
        for (int i = 0; i < 4; ++i) {
            mb.box(corners[i] + glm::vec3(-0.12f, -0.05f, -0.12f), corners[i] + glm::vec3(0.12f, 0.25f, 0.12f), kConcrete,
                   Material::Plain);
            beam(mb, corners[i], corners[i] + glm::vec3(0, height, 0), 0.09f, kSteel, Material::Plain);
        }
        // Braces: zigzags up each face.
        for (int i = 0; i < 4; ++i) {
            const glm::vec3 p = corners[i], q = corners[(i + 1) % 4];
            for (float y = 0.4f; y + 1.2f <= height; y += 1.2f) {
                beam(mb, p + glm::vec3(0, y, 0), q + glm::vec3(0, y + 1.2f, 0), 0.045f, kSteel, Material::Plain);
                beam(mb, p + glm::vec3(0, y + 1.2f, 0), q + glm::vec3(0, y + 1.2f, 0), 0.04f, kSteel, Material::Plain);
            }
        }
    }
    // The beam across the top: a box truss.
    for (float dy : {-0.45f, 0.45f})
        for (float dz : {-0.4f, 0.4f})
            beam(mb, {x0, height + dy, z + dz}, {x1, height + dy, z + dz}, 0.08f, kSteel, Material::Plain);
    for (float x = x0; x + 0.9f <= x1; x += 0.9f)
        for (float dz : {-0.4f, 0.4f})
            beam(mb, {x, height - 0.45f, z + dz}, {x + 0.9f, height + 0.45f, z + dz}, 0.035f, kSteel, Material::Plain);
    // Three phases: insulator strings hanging from the beam, conductors down to the yard.
    for (int k = 0; k < 3; ++k) {
        const float x = x0 + (x1 - x0) * (0.25f + 0.25f * float(k));
        const glm::vec3 top{x, height - 0.45f, z};
        const glm::vec3 bottom = top - glm::vec3(0, 1.3f, 0);
        for (int d = 0; d < 9; ++d) {
            const glm::vec3 c = top - glm::vec3(0, 0.12f + 0.13f * float(d), 0);
            mb.cylinder(c, 0.13f, 0.035f, glm::vec3(0.30f, 0.45f, 0.38f), Material::Plain, 12); // glass discs, sea green
        }
        beam(mb, top, bottom, 0.03f, kSteel, Material::Plain);
        // Off into the distance (the line to Kaskaw Point leaves over the back fence).
        beam(mb, bottom, bottom + glm::vec3(0.0f, 2.6f, -14.0f), 0.03f, glm::vec3(0.18f), Material::Plain);
        // And down to the breakers.
        beam(mb, bottom, {x, 3.1f, z + 3.0f}, 0.03f, glm::vec3(0.2f), Material::Plain);
    }
}

// A dead-tank breaker: a horizontal tank on a frame, two bushings in a V.
void breaker(MeshBuilder& mb, const glm::vec3& c)
{
    const size_t first = mb.vertexCount();
    for (float dx : {-0.7f, 0.7f})
        for (float dz : {-0.35f, 0.35f})
            mb.box(c + glm::vec3(dx - 0.05f, 0.0f, dz - 0.05f), c + glm::vec3(dx + 0.05f, 1.4f, dz + 0.05f), kSteel, Material::Plain);
    mb.box(c + glm::vec3(-0.85f, 1.35f, -0.45f), c + glm::vec3(0.85f, 1.45f, 0.45f), kSteel, Material::Plain);
    mb.ellipsoid(c + glm::vec3(0.0f, 1.85f, 0.0f), {1.0f, 0.38f, 0.38f}, kTankPaint * 1.1f, Material::Plain, 16, 10);
    mb.box(c + glm::vec3(-0.3f, 1.2f, 0.36f), c + glm::vec3(0.3f, 1.7f, 0.62f), glm::vec3(0.5f, 0.52f, 0.5f), Material::Plain); // mechanism box
    roughness(mb, first, 0.5f);
    for (float dx : {-0.45f, 0.45f}) {
        const size_t f2 = mb.vertexCount();
        insulator(mb, glm::vec3(0, 0, 0), 1.3f, 0.12f, kPorcelain);
        const float tilt = dx < 0.0f ? 0.32f : -0.32f;
        mb.transformFrom(f2, glm::mat3_cast(glm::angleAxis(tilt, glm::vec3(0, 0, 1))), c + glm::vec3(dx, 2.1f, 0.0f));
    }
}

// The little brick control house, with its door, vents and an air conditioner.
void controlHouse(MeshBuilder& mb, const YardLayout& L)
{
    const Surfaces& sf = surfaces();
    const glm::vec3 lo = L.houseMin, hi = L.houseMax;
    mb.texture = sf.brickDark;
    mb.box(lo, hi, glm::vec3(1.0f), Material::Plain);
    mb.texture = sf.concrete;
    mb.box({lo.x - 0.12f, hi.y, lo.z - 0.12f}, {hi.x + 0.12f, hi.y + 0.35f, hi.z + 0.12f}, glm::vec3(0.8f), Material::Plain); // parapet
    mb.texture = sf.roofGravel;
    mb.quadXZ(lo.x, lo.z, hi.x, hi.z, hi.y + 0.36f, glm::vec3(0.7f), Material::Plain);
    mb.texture = -1;
    // Door (front, +z) with a frame, handle and a sign.
    const float dx = (lo.x + hi.x) * 0.5f + 0.8f, z = hi.z + 0.01f;
    mb.box({dx - 0.55f, 0.0f, z}, {dx + 0.55f, 2.15f, z + 0.04f}, glm::vec3(0.16f, 0.2f, 0.24f), Material::Plain);
    mb.box({dx - 0.62f, 2.15f, z}, {dx + 0.62f, 2.25f, z + 0.06f}, glm::vec3(0.3f), Material::Plain);
    mb.box({dx + 0.36f, 1.0f, z + 0.04f}, {dx + 0.44f, 1.08f, z + 0.1f}, glm::vec3(0.7f), Material::Plain);
    hazardSign(mb, {dx, 1.6f, z + 0.05f}, {0, 0, 1}, 0.3f);
    // The utility's own sign beside the door: red and white.
    mb.box({lo.x + 0.4f, 1.9f, z}, {lo.x + 2.0f, 2.5f, z + 0.03f}, glm::vec3(0.92f), Material::Plain);
    mb.box({lo.x + 0.45f, 2.3f, z + 0.03f}, {lo.x + 1.95f, 2.45f, z + 0.035f}, {0.8f, 0.07f, 0.06f}, Material::Plain);
    mb.box({lo.x + 0.5f, 1.98f, z + 0.03f}, {lo.x + 1.6f, 2.06f, z + 0.035f}, glm::vec3(0.15f), Material::Plain);
    mb.box({lo.x + 0.5f, 2.12f, z + 0.03f}, {lo.x + 1.85f, 2.2f, z + 0.035f}, glm::vec3(0.15f), Material::Plain);
    // Louvred vents on the side, and an AC unit on a bracket.
    for (int i = 0; i < 7; ++i)
        mb.box({hi.x, 1.2f + 0.09f * float(i), lo.z + 1.0f}, {hi.x + 0.06f, 1.24f + 0.09f * float(i), lo.z + 1.9f}, glm::vec3(0.45f),
               Material::Plain);
    mb.box({hi.x + 0.05f, 0.4f, lo.z + 2.4f}, {hi.x + 0.75f, 1.15f, lo.z + 3.5f}, glm::vec3(0.78f, 0.78f, 0.74f), Material::Plain);
    for (int i = 0; i < 6; ++i)
        mb.box({hi.x + 0.75f, 0.5f + 0.1f * float(i), lo.z + 2.5f}, {hi.x + 0.77f, 0.53f + 0.1f * float(i), lo.z + 3.4f}, glm::vec3(0.3f),
               Material::Plain);
    // Conduits from the house to the yard.
    for (int i = 0; i < 3; ++i)
        mb.box({hi.x - 0.4f - 0.2f * float(i), 0.0f, hi.z}, {hi.x - 0.3f - 0.2f * float(i), 2.6f, hi.z + 0.1f}, glm::vec3(0.5f),
               Material::Plain);
}

} // namespace

const YardLayout& yardLayout()
{
    static const YardLayout L = [] {
        YardLayout l;
        l.transformers = {glm::vec3(-1.8f, 0.0f, 3.2f), glm::vec3(4.4f, 0.0f, 3.2f), glm::vec3(10.6f, 0.0f, 3.2f)};
        l.houseMin = {-14.0f, 0.0f, -10.3f};
        l.houseMax = {-8.0f, 3.3f, -5.6f};
        l.cabinet = {-6.6f, 0.0f, -4.4f};
        l.gate = {-8.0f, 0.0f, kYardHalf.y};
        l.gateHalfWidth = 2.6f;
        l.crewSpot = {4.4f, 0.0f, 5.6f};
        return l;
    }();
    return L;
}

float yardGround(const World& world, const UtilitySite& site)
{
    if (site.urban)
        return world.settings().kerbHeight;
    float hi = -1e9f;
    for (int s = 0; s < 9; ++s) {
        const glm::vec2 q = site.centre + glm::vec2(float(s % 3 - 1) * kYardHalf.x, float(s / 3 - 1) * kYardHalf.y) * 1.15f;
        hi = std::max(hi, world.groundHeight(q));
    }
    return hi + 0.3f;
}

glm::mat3 yardRotation(const UtilitySite& site) { return glm::mat3_cast(glm::angleAxis(site.yaw, glm::vec3(0, 1, 0))); }

glm::vec3 yardToWorld(const World& world, const UtilitySite& site, const glm::vec3& local)
{
    return glm::vec3(site.centre.x, yardGround(world, site), site.centre.y) + yardRotation(site) * local;
}

glm::vec3 worldToYard(const World& world, const UtilitySite& site, const glm::vec3& p)
{
    return glm::transpose(yardRotation(site)) * (p - glm::vec3(site.centre.x, yardGround(world, site), site.centre.y));
}

bool insideYard(const World& world, const UtilitySite& site, const glm::vec3& p, float margin)
{
    const glm::vec3 l = worldToYard(world, site, p);
    return std::abs(l.x) < kYardHalf.x + margin && std::abs(l.z) < kYardHalf.y + margin && l.y > -3.0f && l.y < 12.0f;
}

void yardColliders(const World& world, const UtilitySite& site, std::vector<redline::Bounds>& out)
{
    const YardLayout& L = yardLayout();
    (void)world;
    auto add = [&](glm::vec3 lo, glm::vec3 hi) {
        redline::Bounds b;
        b.include(lo);
        b.include(hi);
        out.push_back(b);
    };
    const glm::vec2 h = kYardHalf;
    if (!site.urban) {
        // The level pad (down into the hillside below).
        add({-h.x - 1.0f, -4.0f, -h.y - 1.0f}, {h.x + 1.0f, 0.0f, h.y + 1.0f});
    }
    const float t = 0.08f, fh = kFenceHeight + 0.4f;
    add({-h.x, 0.0f, -h.y - t}, {h.x, fh, -h.y + t});  // back
    add({-h.x - t, 0.0f, -h.y}, {-h.x + t, fh, h.y});  // left
    add({h.x - t, 0.0f, -h.y}, {h.x + t, fh, h.y});    // right
    add({-h.x, 0.0f, h.y - t}, {L.gate.x - L.gateHalfWidth, fh, h.y + t});      // front, left of the gate
    add({L.gate.x + L.gateHalfWidth, 0.0f, h.y - t}, {h.x, fh, h.y + t});       // and right of it
    add(L.houseMin, L.houseMax + glm::vec3(0.0f, 0.35f, 0.0f));
    for (const glm::vec3& c : L.transformers)
        add(c - glm::vec3(L.transformerHalf.x + 0.9f, 0.0f, L.transformerHalf.z + 0.2f),
            c + glm::vec3(L.transformerHalf.x + 0.9f, L.transformerHalf.y * 2.0f + 0.4f, L.transformerHalf.z + 0.2f));
    for (int k = 0; k < 3; ++k)
        add(glm::vec3(-0.9f + 6.2f * float(k), 0.0f, -3.6f) - glm::vec3(0.9f, 0.0f, 0.45f),
            glm::vec3(-0.9f + 6.2f * float(k), 0.0f, -3.6f) + glm::vec3(0.9f, 2.2f, 0.45f));
    for (float x : {-3.0f, 13.0f})
        add({x - 0.7f, 0.0f, -7.7f}, {x + 0.7f, 9.0f, -6.3f}); // gantry towers
    add({L.cabinet.x - 0.6f, 0.0f, L.cabinet.z - 0.7f}, {L.cabinet.x + 0.6f, 1.95f, L.cabinet.z - 0.1f});
}

redline::MeshData buildYard(const World& world, const UtilitySite& site, YardPart part, int seed)
{
    MeshBuilder mb;
    const YardLayout& L = yardLayout();
    const Surfaces& sf = surfaces();
    const glm::vec2 h = kYardHalf;
    switch (part) {
    case YardPart::Base: {
        // Ground: a level gravel pad with a concrete kerb (out in the hills, a pad with a skirt down to the slope).
        if (!site.urban) {
            mb.texture = sf.concrete;
            const float drop = yardGround(world, site) - world.groundHeight(site.centre) + 3.5f;
            mb.box({-h.x - 1.0f, -drop, -h.y - 1.0f}, {h.x + 1.0f, -0.02f, h.y + 1.0f}, kConcrete * 0.9f, Material::Plain);
        }
        mb.texture = sf.roofGravel;
        mb.quadXZ(-h.x, -h.y, h.x, h.y, 0.03f, kGravel, Material::Plain);
        mb.texture = sf.concrete;
        mb.box({-h.x - 0.25f, -0.1f, -h.y - 0.25f}, {h.x + 0.25f, 0.06f, -h.y + 0.05f}, kConcrete, Material::Plain);
        mb.box({-h.x - 0.25f, -0.1f, h.y - 0.05f}, {h.x + 0.25f, 0.06f, h.y + 0.25f}, kConcrete, Material::Plain);
        mb.box({-h.x - 0.25f, -0.1f, -h.y}, {-h.x + 0.05f, 0.06f, h.y}, kConcrete, Material::Plain);
        mb.box({h.x - 0.05f, -0.1f, -h.y}, {h.x + 0.25f, 0.06f, h.y}, kConcrete, Material::Plain);
        // A concrete drive from the gate to the transformers.
        mb.quadXZ(L.gate.x - 2.2f, -1.0f, L.gate.x + 2.2f, h.y, 0.045f, kConcrete * 0.95f, Material::Plain);
        // Oil-containment pits under the transformers.
        for (const glm::vec3& c : L.transformers) {
            mb.box(c + glm::vec3(-2.3f, -0.05f, -1.8f), c + glm::vec3(2.3f, 0.12f, -1.65f), kConcrete, Material::Plain);
            mb.box(c + glm::vec3(-2.3f, -0.05f, 1.65f), c + glm::vec3(2.3f, 0.12f, 1.8f), kConcrete, Material::Plain);
            mb.box(c + glm::vec3(-2.3f, -0.05f, -1.8f), c + glm::vec3(-2.15f, 0.12f, 1.8f), kConcrete, Material::Plain);
            mb.box(c + glm::vec3(2.15f, -0.05f, -1.8f), c + glm::vec3(2.3f, 0.12f, 1.8f), kConcrete, Material::Plain);
        }
        mb.texture = -1;
        // The fence, counter-clockwise seen from above (so "out" is outward), with the gate gap in the front.
        fenceRun(mb, {-h.x, 0, h.y}, {h.x, 0, h.y}, h.x + L.gate.x - L.gateHalfWidth, h.x + L.gate.x + L.gateHalfWidth, seed);
        fenceRun(mb, {h.x, 0, h.y}, {h.x, 0, -h.y}, 1.0f, 0.0f, seed + 1);
        fenceRun(mb, {h.x, 0, -h.y}, {-h.x, 0, -h.y}, 1.0f, 0.0f, seed + 2);
        fenceRun(mb, {-h.x, 0, -h.y}, {-h.x, 0, h.y}, 1.0f, 0.0f, seed + 3);
        // Gate posts: heavier.
        for (float s : {-1.0f, 1.0f}) {
            const glm::vec3 p = L.gate + glm::vec3(s * L.gateHalfWidth, 0.0f, 0.0f);
            const size_t first = mb.vertexCount();
            mb.cylinder(p, 0.075f, kFenceHeight + 0.1f, kSteel, Material::Metal, 10);
            roughness(mb, first, 0.45f);
        }
        controlHouse(mb, L);
        gantry(mb, -3.0f, 13.0f, -7.0f, 9.0f);
        for (int k = 0; k < 3; ++k)
            breaker(mb, glm::vec3(-0.9f + 6.2f * float(k), 0.0f, -3.6f));
        // Bus work from the breakers over to each transformer.
        for (int k = 0; k < 3; ++k) {
            const glm::vec3 b = glm::vec3(-0.9f + 6.2f * float(k), 3.1f, -3.6f);
            const glm::vec3 t = L.transformers[size_t(k)] + glm::vec3(0.0f, L.transformerHalf.y * 2.0f + 1.6f, -0.6f);
            for (int ph = -1; ph <= 1; ++ph)
                beam(mb, b + glm::vec3(0.35f * float(ph), 0.0f, 0.0f), t + glm::vec3(0.55f * float(ph), 0.0f, 0.0f), 0.05f,
                     glm::vec3(0.62f, 0.44f, 0.24f), Material::Plain); // copper tube
            // A support post with an insulator under the run.
            const glm::vec3 mid = (b + t) * 0.5f;
            beam(mb, {mid.x, 0.0f, mid.z}, {mid.x, mid.y - 0.9f, mid.z}, 0.14f, kSteel, Material::Plain);
            insulator(mb, {mid.x, mid.y - 0.9f, mid.z}, 0.85f, 0.11f, kPorcelain);
        }
        // The breaker cabinet: what a saboteur opens.
        {
            const glm::vec3 c = L.cabinet;
            mb.box({c.x - 0.55f, 0.0f, c.z - 0.65f}, {c.x + 0.55f, 1.9f, c.z - 0.1f}, glm::vec3(0.52f, 0.55f, 0.55f), Material::Plain);
            mb.box({c.x - 0.6f, 1.9f, c.z - 0.7f}, {c.x + 0.6f, 1.96f, c.z - 0.05f}, glm::vec3(0.45f), Material::Plain);
            mb.box({c.x - 0.02f, 0.15f, c.z - 0.1f}, {c.x + 0.02f, 1.8f, c.z - 0.08f}, glm::vec3(0.3f), Material::Plain); // door seam
            mb.box({c.x + 0.12f, 0.95f, c.z - 0.1f}, {c.x + 0.18f, 1.2f, c.z - 0.04f}, glm::vec3(0.75f), Material::Plain); // handle
            hazardSign(mb, {c.x - 0.28f, 1.45f, c.z - 0.09f}, {0, 0, 1}, 0.2f);
            mb.box({c.x - 0.5f, 0.0f, c.z - 0.6f}, {c.x + 0.5f, 0.12f, c.z - 0.12f}, kConcrete, Material::Plain);
        }
        // Light poles in two corners, and the lamp housings (the glow is the Lights part).
        for (const glm::vec3 p : {glm::vec3(-h.x + 0.7f, 0, h.y - 0.7f), glm::vec3(h.x - 0.7f, 0, -h.y + 0.7f)}) {
            beam(mb, p, p + glm::vec3(0, 7.5f, 0), 0.16f, kSteel * 0.9f, Material::Plain);
            const glm::vec3 toMid = glm::normalize(glm::vec3(-p.x, 0, -p.z));
            beam(mb, p + glm::vec3(0, 7.4f, 0), p + glm::vec3(0, 7.4f, 0) + toMid * 0.9f, 0.08f, kSteel * 0.9f, Material::Plain);
            const glm::vec3 head = p + glm::vec3(0, 7.25f, 0) + toMid * 0.95f;
            mb.box(head - glm::vec3(0.32f, 0.12f, 0.32f), head + glm::vec3(0.32f, 0.12f, 0.32f), glm::vec3(0.2f), Material::Plain);
        }
        // The station's own sign on the fence by the gate.
        mb.box({L.gate.x + L.gateHalfWidth + 0.4f, 1.2f, h.y + 0.06f}, {L.gate.x + L.gateHalfWidth + 2.6f, 2.0f, h.y + 0.09f},
               glm::vec3(0.93f), Material::Plain);
        mb.box({L.gate.x + L.gateHalfWidth + 0.45f, 1.72f, h.y + 0.09f}, {L.gate.x + L.gateHalfWidth + 2.55f, 1.94f, h.y + 0.1f},
               {0.8f, 0.07f, 0.06f}, Material::Plain);
        for (int i = 0; i < 3; ++i)
            mb.box({L.gate.x + L.gateHalfWidth + 0.55f, 1.3f + 0.12f * float(i), h.y + 0.09f},
                   {L.gate.x + L.gateHalfWidth + 2.1f - 0.3f * float(i), 1.36f + 0.12f * float(i), h.y + 0.1f}, glm::vec3(0.12f),
                   Material::Plain);
        break;
    }
    case YardPart::Lights: {
        for (const glm::vec3 p : {glm::vec3(-h.x + 0.7f, 0, h.y - 0.7f), glm::vec3(h.x - 0.7f, 0, -h.y + 0.7f)}) {
            const glm::vec3 toMid = glm::normalize(glm::vec3(-p.x, 0, -p.z));
            const glm::vec3 head = p + glm::vec3(0, 7.12f, 0) + toMid * 0.95f;
            mb.box(head - glm::vec3(0.26f, 0.02f, 0.26f), head + glm::vec3(0.26f, 0.01f, 0.26f), {1.0f, 0.86f, 0.62f}, Material::Emissive);
        }
        const float dx = (L.houseMin.x + L.houseMax.x) * 0.5f + 0.8f;
        mb.box({dx - 0.15f, 2.4f, L.houseMax.z + 0.02f}, {dx + 0.15f, 2.55f, L.houseMax.z + 0.2f}, {1.0f, 0.9f, 0.7f}, Material::Emissive);
        // Little indicator lamps on the cabinet.
        mb.box({L.cabinet.x + 0.25f, 1.6f, L.cabinet.z - 0.1f}, {L.cabinet.x + 0.32f, 1.67f, L.cabinet.z - 0.07f}, {0.2f, 1.0f, 0.3f},
               Material::Emissive);
        break;
    }
    case YardPart::GateClosed:
    case YardPart::GateOpen: {
        // Two swinging leaves of chain link on tube frames, padlocked in the middle when shut.
        const bool open = part == YardPart::GateOpen;
        for (float s : {-1.0f, 1.0f}) {
            const glm::vec3 hinge = L.gate + glm::vec3(s * (L.gateHalfWidth - 0.1f), 0.0f, 0.0f);
            const float angle = open ? s * 1.45f : 0.0f; // swung inward
            const glm::mat3 R = glm::mat3_cast(glm::angleAxis(angle, glm::vec3(0, 1, 0)));
            const float w = L.gateHalfWidth - 0.15f;
            const size_t first = mb.vertexCount();
            const glm::vec3 a{0, 0, 0}, b{-s * w, 0, 0};
            beam(mb, a + glm::vec3(0, 0.1f, 0), b + glm::vec3(0, 0.1f, 0), 0.05f, kSteel, Material::Plain);
            beam(mb, a + glm::vec3(0, 2.2f, 0), b + glm::vec3(0, 2.2f, 0), 0.05f, kSteel, Material::Plain);
            beam(mb, a + glm::vec3(0, 0.1f, 0), a + glm::vec3(0, 2.2f, 0), 0.05f, kSteel, Material::Plain);
            beam(mb, b + glm::vec3(0, 0.1f, 0), b + glm::vec3(0, 2.2f, 0), 0.05f, kSteel, Material::Plain);
            beam(mb, a + glm::vec3(0, 0.1f, 0), b + glm::vec3(0, 2.2f, 0), 0.03f, kSteel, Material::Plain);
            for (float x = 0.15f; x < w; x += 0.22f) {
                wire(mb, glm::vec3(-s * x, 0.12f, 0), glm::vec3(-s * std::min(w, x + 2.0f), 2.18f, 0), glm::vec3(0, 0, 0.004f), kSteel * 0.82f);
                wire(mb, glm::vec3(-s * x, 2.18f, 0), glm::vec3(-s * std::min(w, x + 2.0f), 0.12f, 0), glm::vec3(0, 0, 0.004f), kSteel * 0.82f);
            }
            if (!open && s > 0.0f) {
                // Chain and padlock.
                beam(mb, b + glm::vec3(0.05f, 1.15f, -0.04f), b + glm::vec3(-0.05f, 1.05f, 0.04f), 0.03f, glm::vec3(0.4f), Material::Plain);
                mb.box(b + glm::vec3(-0.05f, 0.95f, 0.04f), b + glm::vec3(0.05f, 1.05f, 0.08f), {0.7f, 0.6f, 0.2f}, Material::Plain);
            }
            mb.transformFrom(first, R, hinge);
        }
        break;
    }
    default:
        break;
    }
    return std::move(mb.data());
}

redline::MeshData buildTransformer(bool burnt, int number)
{
    MeshBuilder mb;
    const YardLayout& L = yardLayout();
    const glm::vec3 hs = L.transformerHalf;
    const glm::vec3 paint = burnt ? kBurnt : kTankPaint;
    const glm::vec3 porcelain = burnt ? kBurnt * 1.3f : kPorcelain;
    const Surfaces& sf = surfaces();
    // Plinth.
    mb.texture = sf.concrete;
    mb.box({-hs.x - 0.5f, -0.05f, -hs.z - 0.4f}, {hs.x + 0.5f, 0.3f, hs.z + 0.4f}, kConcrete, Material::Plain);
    mb.texture = -1;
    // Tank: a body, a skirt at the base, a lid with a rim, stiffening ribs.
    const float y0 = 0.3f, y1 = y0 + hs.y * 2.0f;
    mb.box({-hs.x, y0, -hs.z}, {hs.x, y1, hs.z}, paint, Material::Plain);
    mb.box({-hs.x - 0.06f, y0, -hs.z - 0.06f}, {hs.x + 0.06f, y0 + 0.18f, hs.z + 0.06f}, paint * 0.85f, Material::Plain);
    mb.box({-hs.x - 0.08f, y1, -hs.z - 0.08f}, {hs.x + 0.08f, y1 + 0.1f, hs.z + 0.08f}, paint * 0.9f, Material::Plain);
    for (int i = 1; i < 4; ++i) {
        const float x = -hs.x + 2.0f * hs.x * float(i) / 4.0f;
        mb.box({x - 0.05f, y0 + 0.2f, hs.z}, {x + 0.05f, y1 - 0.05f, hs.z + 0.07f}, paint * 0.95f, Material::Plain);
        mb.box({x - 0.05f, y0 + 0.2f, -hs.z - 0.07f}, {x + 0.05f, y1 - 0.05f, -hs.z}, paint * 0.95f, Material::Plain);
    }
    // Radiator banks on both ends: rows of thin fins between header pipes.
    for (float side : {-1.0f, 1.0f}) {
        const float x0 = side * hs.x;
        for (int f = 0; f < 11; ++f) {
            const float z = -hs.z + 0.25f + (2.0f * hs.z - 0.5f) * float(f) / 10.0f;
            const float xa = x0 + side * 0.15f, xb = x0 + side * 0.85f;
            mb.box({std::min(xa, xb), y0 + 0.35f, z - 0.018f}, {std::max(xa, xb), y1 - 0.25f, z + 0.018f}, paint * 1.05f, Material::Plain);
        }
        for (float y : {y0 + 0.3f, y1 - 0.2f}) {
            mb.box({std::min(x0, x0 + side * 0.9f), y - 0.06f, -hs.z + 0.15f}, {std::max(x0, x0 + side * 0.9f), y + 0.06f, hs.z - 0.15f},
                   paint * 0.95f, Material::Plain);
        }
        // Cooling fans under the bank.
        if (!burnt)
            for (float z : {-0.5f, 0.5f})
                mb.cylinder({x0 + side * 0.5f, y0 + 0.05f, z}, 0.28f, 0.2f, glm::vec3(0.25f), Material::Plain, 14);
    }
    // Conservator tank on brackets along the back of the lid.
    mb.ellipsoid({0.2f, y1 + 0.95f, -hs.z + 0.35f}, {1.15f, 0.32f, 0.32f}, paint, Material::Plain, 18, 10);
    for (float x : {-0.6f, 0.9f})
        mb.box({x - 0.05f, y1, -hs.z + 0.3f}, {x + 0.05f, y1 + 0.7f, -hs.z + 0.4f}, paint * 0.8f, Material::Plain);
    mb.box({-0.15f, y1 + 0.95f, -hs.z + 0.6f}, {-0.05f, y1 + 1.25f, -hs.z + 0.7f}, glm::vec3(0.6f), Material::Plain); // oil gauge
    // Bushings: three tall high-voltage ones on top (broken off when burnt), three short low-voltage ones.
    for (int k = -1; k <= 1; ++k) {
        const glm::vec3 base{0.55f * float(k), y1 + 0.1f, -0.25f};
        mb.cylinder(base, 0.16f, 0.15f, paint * 0.9f, Material::Plain, 12);
        insulator(mb, base + glm::vec3(0, 0.15f, 0), burnt ? 0.35f + 0.1f * float(k + 1) : 1.35f, 0.15f, porcelain);
        const glm::vec3 lv{0.5f * float(k), y1 + 0.1f, hs.z - 0.35f};
        insulator(mb, lv, 0.45f, 0.09f, porcelain);
    }
    // Nameplate, a hazard sign and the unit number (bars) on the front.
    mb.box({-1.1f, y0 + 1.2f, hs.z + 0.005f}, {-0.45f, y0 + 1.65f, hs.z + 0.02f}, burnt ? kBurnt * 2.0f : glm::vec3(0.8f), Material::Plain);
    if (!burnt) {
        hazardSign(mb, {0.4f, y0 + 1.55f, hs.z + 0.02f}, {0, 0, 1}, 0.32f);
        for (int i = 0; i < number; ++i)
            mb.box({0.9f + 0.1f * float(i), y0 + 1.95f, hs.z + 0.005f}, {0.95f + 0.1f * float(i), y0 + 2.25f, hs.z + 0.02f},
                   glm::vec3(0.9f), Material::Plain);
        // Valves and a drain at the bottom.
        mb.cylinder({-1.2f, y0 + 0.25f, hs.z}, 0.07f, 0.06f, glm::vec3(0.35f), Material::Plain, 10);
        mb.box({-1.25f, y0 + 0.2f, hs.z + 0.02f}, {-1.15f, y0 + 0.32f, hs.z + 0.14f}, {0.7f, 0.1f, 0.05f}, Material::Plain);
    } else {
        // Scorched, split open: blackened ground around it and a torn seam.
        mb.quadXZ(-hs.x - 1.6f, -hs.z - 1.5f, hs.x + 1.6f, hs.z + 1.5f, 0.32f, glm::vec3(0.02f), Material::Plain);
        mb.box({-0.9f, y1 - 0.9f, hs.z - 0.02f}, {0.7f, y1 - 0.7f, hs.z + 0.12f}, glm::vec3(0.01f), Material::Plain);
        mb.box({-hs.x * 0.7f, y1 + 0.1f, -hs.z * 0.5f}, {hs.x * 0.3f, y1 + 0.16f, hs.z * 0.6f}, glm::vec3(0.12f, 0.07f, 0.04f),
               Material::Plain); // the lid buckled up
    }
    return std::move(mb.data());
}

} // namespace sandbox::power
