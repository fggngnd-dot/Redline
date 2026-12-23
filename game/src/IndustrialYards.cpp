#include "IndustrialYards.h"
#include "Grass.h"
#include "Random.h"
#include "Surfaces.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <vector>

namespace sandbox {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;

namespace {

constexpr float kPi = 3.14159265f;
const glm::vec3 kGalv{0.55f, 0.56f, 0.57f};
const glm::vec3 kRust{0.36f, 0.17f, 0.08f};
const glm::vec3 kPalletWood{0.5f, 0.4f, 0.27f};
const glm::vec3 kConcreteGrey{0.58f, 0.57f, 0.54f};

glm::mat3 yawMatrix(float yaw)
{
    const float c = std::cos(yaw), s = std::sin(yaw);
    return glm::mat3(glm::vec3(c, 0, -s), glm::vec3(0, 1, 0), glm::vec3(s, 0, c));
}

// Builds a piece around the origin, then places it turned and moved.
template <typename F>
void placed(MeshBuilder& mb, const glm::mat3& rot, const glm::vec3& at, F build)
{
    MeshBuilder tmp;
    tmp.texture = mb.texture;
    build(tmp);
    mb.append(tmp.data(), rot, at);
}

// A thin two-sided strip from a to b, `side` wide each way.
void strip(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, const glm::vec3& side, const glm::vec3& color, Material m)
{
    mb.quad(a - side, b - side, b + side, a + side, color, m);
    mb.quad(a + side, b + side, b - side, a - side, color, m);
}

// A tube lying from a to b (a pipe, a rail, a rebar).
void tube(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float r, const glm::vec3& color, Material m, int sides = 8)
{
    glm::vec3 d = glm::normalize(b - a);
    glm::vec3 sa = glm::cross(d, glm::vec3(0, 1, 0));
    if (glm::length(sa) < 1e-3f)
        sa = glm::cross(d, glm::vec3(1, 0, 0));
    sa = glm::normalize(sa);
    const glm::vec3 sb = glm::normalize(glm::cross(d, sa));
    mb.loft({{a, r, r, color}, {b, r, r, color}}, sa, sb, sides, m, true, true);
}

// ---- The fence --------------------------------------------------------------

constexpr float kFenceH = 2.1f;

// One run of chain-link fence from a to b (on the ground at y), with an
// optional gap (a gate opening) between gapFrom and gapTo metres along it.
void fenceRun(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float gapFrom, float gapTo, bool barbed, Random& rng, bool far,
              bool forCollision)
{
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 0.5f)
        return;
    const glm::vec3 dir = d / len;
    const glm::vec3 out = glm::normalize(glm::cross(dir, glm::vec3(0, 1, 0)));
    std::vector<std::pair<float, float>> pieces;
    if (gapTo > gapFrom) {
        pieces.push_back({0.0f, gapFrom});
        pieces.push_back({gapTo, len});
    } else {
        pieces.push_back({0.0f, len});
    }
    if (forCollision) {
        for (auto [s0, s1] : pieces)
            if (s1 - s0 > 0.1f) {
                const glm::vec3 p0 = a + dir * s0, p1 = a + dir * s1;
                mb.box(glm::min(p0, p1) - glm::abs(out) * 0.04f, glm::max(p0, p1) + glm::abs(out) * 0.04f + glm::vec3(0, kFenceH, 0),
                       kGalv, Material::Plain);
            }
        return;
    }
    // Some panels have been leaned on or hit: the whole run wavers a little.
    const float wobble = rng.range(0.0f, 0.06f);
    for (auto [s0, s1] : pieces) {
        if (s1 - s0 < 0.1f)
            continue;
        const int posts = std::max(1, int(std::ceil((s1 - s0) / 3.0f)));
        for (int i = 0; i <= posts; ++i) {
            const glm::vec3 p = a + dir * (s0 + (s1 - s0) * float(i) / float(posts));
            mb.cylinder(p - glm::vec3(0, 0.1f, 0), (i == 0 || i == posts) ? 0.045f : 0.032f, kFenceH + 0.15f, kGalv * rng.range(0.85f, 1.05f),
                        Material::Metal, far ? 4 : 8);
            if (barbed && !far)
                strip(mb, p + glm::vec3(0, kFenceH + 0.05f, 0), p + glm::vec3(0, kFenceH + 0.42f, 0) + out * 0.3f, dir * 0.02f, kGalv * 0.8f,
                      Material::Metal);
        }
        const glm::vec3 p0 = a + dir * s0, p1 = a + dir * s1;
        tube(mb, p0 + glm::vec3(0, kFenceH, 0), p1 + glm::vec3(0, kFenceH, 0), 0.021f, kGalv, Material::Metal, far ? 4 : 6);
        if (far)
            continue;
        tube(mb, p0 + glm::vec3(0, 0.1f, 0), p1 + glm::vec3(0, 0.1f, 0), 0.006f, kGalv * 0.8f, Material::Metal, 4); // bottom tension wire
        // Chain link: two sets of diagonal wires make the diamonds.
        const float pitch = 0.11f, h = kFenceH - 0.08f, span = s1 - s0;
        const glm::vec3 wireCol = kGalv * 0.72f;
        auto bulge = [&](float s, float y) { return out * (wobble * std::sin(kPi * s / std::max(span, 0.1f)) * std::sin(kPi * y / h)); };
        for (float t = -h; t < span; t += pitch) {
            float u0 = std::max(0.0f, -t), u1 = std::min(h, span - t);
            if (u1 > u0) {
                const glm::vec3 A = p0 + dir * (t + u0) + glm::vec3(0, 0.05f + u0, 0) + bulge(t + u0, u0);
                const glm::vec3 B = p0 + dir * (t + u1) + glm::vec3(0, 0.05f + u1, 0) + bulge(t + u1, u1);
                strip(mb, A, B, (dir - glm::vec3(0, 1, 0)) * 0.0045f, wireCol, Material::Metal);
            }
            float v0 = std::max(0.0f, t + h - span), v1 = std::min(h, t + h);
            if (v1 > v0) {
                const glm::vec3 A = p0 + dir * (t + h - v0) + glm::vec3(0, 0.05f + v0, 0) + bulge(t + h - v0, v0);
                const glm::vec3 B = p0 + dir * (t + h - v1) + glm::vec3(0, 0.05f + v1, 0) + bulge(t + h - v1, v1);
                strip(mb, A, B, (dir + glm::vec3(0, 1, 0)) * 0.0045f, wireCol, Material::Metal);
            }
        }
        if (barbed)
            for (int k = 1; k <= 3; ++k) {
                const float f = float(k) / 3.0f;
                const glm::vec3 off = glm::vec3(0, kFenceH + 0.05f + 0.37f * f, 0) + out * (0.3f * f);
                tube(mb, p0 + off, p1 + off, 0.006f, kGalv * 0.6f, Material::Metal, 4);
            }
    }
}

// ---- Clutter -----------------------------------------------------------------

void pallet(MeshBuilder& mb, glm::vec3 base, const glm::vec3& color)
{
    // Three stringers and seven top boards (and three bottom ones).
    for (int i = 0; i < 3; ++i) {
        const float x = -0.55f + 0.55f * float(i);
        mb.box(base + glm::vec3(x - 0.04f, 0.02f, -0.6f), base + glm::vec3(x + 0.04f, 0.12f, 0.6f), color * 0.85f, Material::Plain);
        mb.box(base + glm::vec3(-0.6f, 0.0f, x - 0.05f), base + glm::vec3(0.6f, 0.02f, x + 0.05f), color * 0.9f, Material::Plain);
    }
    for (int i = 0; i < 7; ++i) {
        const float z = -0.57f + 0.19f * float(i);
        mb.box(base + glm::vec3(-0.6f, 0.12f, z - 0.045f), base + glm::vec3(0.6f, 0.14f, z + 0.045f), color * (0.9f + 0.03f * float(i % 3)),
               Material::Plain);
    }
}

void drum(MeshBuilder& mb, glm::vec3 base, const glm::vec3& color, Random& rng)
{
    const glm::vec3 c = glm::mix(color, kRust, rng.range(0.0f, 0.55f));
    mb.cylinder(base, 0.29f, 0.88f, c, Material::Metal, 16);
    for (float y : {0.29f, 0.58f}) // the rolling hoops
        mb.cylinder(base + glm::vec3(0, y - 0.012f, 0), 0.298f, 0.024f, c * 0.85f, Material::Metal, 16, false, false);
    mb.cylinder(base + glm::vec3(0, 0.88f, 0), 0.3f, 0.02f, c * 0.8f, Material::Metal, 16);
}

void tyre(MeshBuilder& mb, glm::vec3 base)
{
    const glm::vec3 black{0.035f, 0.035f, 0.037f};
    mb.cylinder(base, 0.36f, 0.24f, black, Material::Plain, 16, false, false);
    mb.cylinder(base + glm::vec3(0, 0.235f, 0), 0.36f, 0.005f, black, Material::Plain, 16, false, true);
    mb.cylinder(base + glm::vec3(0, 0.02f, 0), 0.22f, 0.22f, glm::vec3(0.01f), Material::Plain, 12, false, false); // the hole
}

void barrier(MeshBuilder& mb, const glm::vec3& color)
{
    // A concrete jersey barrier along X, 3.8 m.
    const float L = 1.9f;
    auto ring = [&](float x) {
        return std::vector<glm::vec3>{{x, 0.0f, -0.3f}, {x, 0.0f, 0.3f}, {x, 0.08f, 0.3f}, {x, 0.33f, 0.2f}, {x, 0.81f, 0.1f}, {x, 0.81f, -0.1f},
                                      {x, 0.33f, -0.2f}, {x, 0.08f, -0.3f}};
    };
    const auto r0 = ring(-L), r1 = ring(L);
    for (size_t i = 0; i < r0.size(); ++i) {
        const size_t j = (i + 1) % r0.size();
        mb.quad(r0[i], r0[j], r1[j], r1[i], color, Material::Concrete);
    }
    for (size_t i = 1; i + 1 < r0.size(); ++i) {
        mb.triangle(r0[0], r0[i + 1], r0[i], color, Material::Concrete);
        mb.triangle(r1[0], r1[i], r1[i + 1], color, Material::Concrete);
    }
}

void container(MeshBuilder& mb, const glm::vec3& color, Random& rng)
{
    // A 20 ft box along X: 6.06 x 2.44 x 2.59, corrugated sides, doors at +X.
    const float hx = 3.03f, hz = 1.22f, h = 2.59f;
    const glm::vec3 c = glm::mix(color, kRust, rng.range(0.05f, 0.35f));
    mb.box({-hx, 0.0f, -hz}, {hx, h, hz}, c, Material::Metal, false);
    // Corrugation: shallow vertical ribs on the long sides.
    for (float x = -hx + 0.2f; x < hx - 0.15f; x += 0.28f)
        for (float side : {-1.0f, 1.0f})
            mb.box({x, 0.1f, side * hz - 0.04f}, {x + 0.13f, h - 0.1f, side * hz + 0.04f}, c * 0.92f, Material::Metal, true);
    // Corner castings and the frame rails.
    for (float x : {-hx, hx})
        for (float z : {-hz, hz})
            mb.box({x - 0.08f, 0.0f, z - 0.08f}, {x + 0.08f, h + 0.01f, z + 0.08f}, c * 0.7f, Material::Metal, true);
    // Door bars at the +X end.
    for (float z : {-0.75f, -0.35f, 0.35f, 0.75f})
        mb.box({hx + 0.01f, 0.25f, z - 0.025f}, {hx + 0.06f, h - 0.25f, z + 0.025f}, glm::vec3(0.4f), Material::Metal, true);
}

// A rubble pile: broken slabs and bricks heaped into a mound.
void rubble(MeshBuilder& mb, glm::vec3 c, float radius, Random& rng, bool forCollision)
{
    if (forCollision)
        return; // you walk over it
    const int pieces = int(radius * radius * 22.0f);
    for (int i = 0; i < pieces; ++i) {
        const float a = rng.range(0.0f, 2.0f * kPi), r = radius * std::sqrt(rng.unit());
        const float hgt = (1.0f - r / radius) * radius * 0.55f;
        const glm::vec3 at = c + glm::vec3(std::cos(a) * r, hgt * rng.range(0.6f, 1.0f), std::sin(a) * r);
        const bool brick = rng.chance(0.4f);
        const glm::vec3 col = brick ? glm::vec3(0.42f, 0.17f, 0.1f) * rng.range(0.7f, 1.2f) : kConcreteGrey * rng.range(0.6f, 1.15f);
        const glm::vec3 half = brick ? glm::vec3(0.11f, 0.035f, 0.055f) * rng.range(0.8f, 1.3f)
                                     : glm::vec3(rng.range(0.08f, 0.35f), rng.range(0.03f, 0.08f), rng.range(0.08f, 0.3f));
        const glm::mat3 rot = glm::mat3(yawMatrix(rng.range(0.0f, 2.0f * kPi))) *
                              glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, std::cos(0.5f), std::sin(0.5f)) * 1.0f, glm::vec3(0, -std::sin(0.5f), std::cos(0.5f)));
        const glm::mat3 tilt = rng.chance(0.5f) ? rot : yawMatrix(rng.range(0.0f, 2.0f * kPi));
        placed(mb, tilt, at, [&](MeshBuilder& t) { t.box(-half, half, col, Material::Concrete, false); });
        if (!brick && rng.chance(0.2f)) // a bent rebar sticking out of a slab
            tube(mb, at, at + glm::vec3(rng.range(-0.4f, 0.4f), rng.range(0.2f, 0.7f), rng.range(-0.4f, 0.4f)), 0.008f, kRust, Material::Metal, 4);
    }
}

// ---- The rail spur ---------------------------------------------------------------

void railSpur(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, Random& rng, bool far, bool forCollision, bool boxcar)
{
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    const glm::vec3 dir = d / len;
    const glm::vec3 side = glm::normalize(glm::cross(dir, glm::vec3(0, 1, 0)));
    const float gauge = 1.435f;
    if (!forCollision) {
        // Ballast: a low gravel bank with sloped shoulders.
        const Surfaces& sf = surfaces();
        mb.texture = sf.roofGravel;
        const glm::vec3 ballast(0.62f, 0.56f, 0.5f);
        const float top = 0.22f, wTop = 1.6f, wBase = 2.3f;
        // (Faces wound counter-clockwise seen from above; whichever way the track runs.)
        auto upQuad = [&](glm::vec3 p0, glm::vec3 p1, glm::vec3 p2, glm::vec3 p3, const glm::vec3& col) {
            if (glm::cross(p1 - p0, p3 - p0).y > 0.0f)
                mb.quad(p0, p1, p2, p3, col, Material::Concrete);
            else
                mb.quad(p3, p2, p1, p0, col, Material::Concrete);
        };
        upQuad(a - side * wTop + glm::vec3(0, top, 0), b - side * wTop + glm::vec3(0, top, 0), b + side * wTop + glm::vec3(0, top, 0),
               a + side * wTop + glm::vec3(0, top, 0), ballast);
        for (float s : {-1.0f, 1.0f}) {
            const glm::vec3 inner = side * (wTop * s) + glm::vec3(0, top, 0), outer = side * (wBase * s) + glm::vec3(0, 0.01f, 0);
            upQuad(a + inner, b + inner, b + outer, a + outer, ballast * 0.9f);
        }
        mb.texture = -1;
        // Sleepers, weathered grey-brown, a few missing or askew.
        if (!far)
            for (float s = 0.4f; s < len - 0.3f; s += 0.62f) {
                if (rng.chance(0.04f))
                    continue;
                const glm::vec3 c = a + dir * s + glm::vec3(0, top, 0);
                const float skew = rng.chance(0.15f) ? rng.range(-0.12f, 0.12f) : 0.0f;
                const glm::vec3 col = glm::vec3(0.27f, 0.22f, 0.17f) * rng.range(0.75f, 1.15f);
                const glm::vec3 across = glm::normalize(side - dir * skew);
                placed(mb, yawMatrix(std::atan2(-across.z, across.x)), c, [&](MeshBuilder& t) {
                    t.box({-1.3f, 0.0f, -0.12f}, {1.3f, 0.13f, 0.12f}, col, Material::Plain);
                });
                // Tie plates.
                for (float g : {-1.0f, 1.0f})
                    mb.box(c + side * (g * gauge * 0.5f) - glm::vec3(0.1f, -0.13f, 0.1f), c + side * (g * gauge * 0.5f) + glm::vec3(0.1f, 0.15f, 0.1f),
                           kRust * 0.7f, Material::Metal);
            }
        // The rails: rusty sides, a polished head.
        for (float g : {-1.0f, 1.0f}) {
            const glm::vec3 o = side * (g * gauge * 0.5f) + glm::vec3(0, top + 0.15f, 0);
            mb.box(glm::min(a + o, b + o) - glm::abs(side) * 0.04f - glm::vec3(0, 0.01f, 0),
                   glm::max(a + o, b + o) + glm::abs(side) * 0.04f + glm::vec3(0, 0.01f, 0), kRust * 0.8f, Material::Metal); // the foot
            mb.box(glm::min(a + o, b + o) - glm::abs(side) * 0.008f, glm::max(a + o, b + o) + glm::abs(side) * 0.008f + glm::vec3(0, 0.11f, 0),
                   kRust * 0.7f, Material::Metal); // the web
            const size_t first = mb.vertexCount();
            mb.box(glm::min(a + o, b + o) - glm::abs(side) * 0.035f + glm::vec3(0, 0.11f, 0),
                   glm::max(a + o, b + o) + glm::abs(side) * 0.035f + glm::vec3(0, 0.155f, 0), glm::vec3(0.5f, 0.48f, 0.46f), Material::Metal);
            for (size_t i = first; i < mb.vertexCount(); ++i)
                mb.data().vertices[i].uv.x = 0.25f; // shiny where the wheels run
        }
        // Weeds between the sleepers and along the ballast.
        if (!far)
            for (float s = 0.2f; s < len; s += 0.45f) {
                if (!rng.chance(0.55f))
                    continue;
                const float off = rng.chance(0.5f) ? rng.range(-0.6f, 0.6f) : rng.range(1.5f, 2.3f) * (rng.chance(0.5f) ? 1.0f : -1.0f);
                const glm::vec3 p = a + dir * s + side * off + glm::vec3(0, std::abs(off) < 1.6f ? 0.2f : 0.05f, 0);
                grassTuft(mb, p, rng.next(), rng.chance(0.35f) ? 1 : rng.chance(0.2f) ? 3 : 0, rng.range(0.25f, 0.6f), 2);
            }
    }
    // The buffer stop at the far end: a steel frame and a red-and-white beam.
    {
        const glm::vec3 e = b - dir * 0.6f + glm::vec3(0, 0.22f, 0);
        mb.box(glm::min(e - side * 1.3f, e + side * 1.3f) + glm::vec3(0, 0.5f, 0) - glm::abs(dir) * 0.15f,
               glm::max(e - side * 1.3f, e + side * 1.3f) + glm::vec3(0, 0.9f, 0) + glm::abs(dir) * 0.15f, glm::vec3(0.7f, 0.12f, 0.08f),
               Material::Plain);
        if (!forCollision)
            for (float g : {-0.75f, 0.75f}) {
                tube(mb, e + side * g + glm::vec3(0, 0.15f, 0), e + side * g + glm::vec3(0, 0.75f, 0) - dir * 0.05f, 0.08f, kRust, Material::Metal);
                tube(mb, e + side * g + glm::vec3(0, 0.7f, 0), e + side * g + glm::vec3(0, 0.1f, 0) - dir * 1.4f, 0.06f, kRust, Material::Metal);
            }
    }
    if (!boxcar || len < 22.0f)
        return;
    // An old boxcar waiting at the end of the line.
    const float carLen = 15.0f;
    const glm::vec3 mid = b - dir * (carLen * 0.5f + 1.2f) + glm::vec3(0, 0.22f + 0.15f + 0.155f, 0);
    const float yaw = std::atan2(dir.x, dir.z) - kPi * 0.5f; // the car's local +X runs along the track
    const glm::mat3 rot = yawMatrix(yaw);
    const glm::vec3 paint = rng.chance(0.5f) ? glm::vec3(0.33f, 0.12f, 0.07f) : glm::vec3(0.22f, 0.25f, 0.27f);
    placed(mb, rot, mid, [&](MeshBuilder& t) {
        const float hx = carLen * 0.5f, hz = 1.5f;
        const float floorY = 1.15f, roofY = 4.35f;
        if (forCollision) {
            t.box({-hx, 0.5f, -hz}, {hx, roofY, hz}, paint, Material::Plain);
            return;
        }
        t.box({-hx, floorY, -hz}, {hx, roofY, hz}, paint, Material::Metal, false);
        // Ribs up the sides, the roof walk, the sliding doors.
        for (float x = -hx + 0.35f; x < hx - 0.2f; x += 0.9f)
            for (float s : {-1.0f, 1.0f})
                t.box({x, floorY + 0.05f, s * hz - 0.05f}, {x + 0.12f, roofY - 0.05f, s * hz + 0.05f}, paint * 0.85f, Material::Metal);
        t.box({-hx + 0.3f, roofY, -0.25f}, {hx - 0.3f, roofY + 0.05f, 0.25f}, paint * 0.7f, Material::Metal);
        for (float s : {-1.0f, 1.0f}) {
            t.box({-1.6f, floorY + 0.1f, s * hz - 0.09f}, {1.6f, roofY - 0.25f, s * hz + 0.09f}, paint * 1.08f, Material::Metal);
            t.box({-1.65f, roofY - 0.28f, s * hz - 0.12f}, {1.65f, roofY - 0.2f, s * hz + 0.12f}, glm::vec3(0.2f), Material::Metal); // door track
            // A faded reporting mark: a pale band.
            t.box({hx - 4.6f, floorY + 0.5f, s * hz - 0.055f}, {hx - 2.4f, floorY + 0.75f, s * hz + 0.055f}, glm::vec3(0.75f, 0.73f, 0.66f) * 0.8f,
                  Material::Plain);
        }
        // Underframe, couplers, two trucks with their wheels.
        t.box({-hx - 0.3f, floorY - 0.35f, -0.25f}, {hx + 0.3f, floorY, 0.25f}, glm::vec3(0.08f), Material::Metal);
        for (float x : {-hx + 2.2f, hx - 2.2f}) {
            t.box({x - 1.3f, 0.35f, -1.0f}, {x + 1.3f, 0.8f, 1.0f}, glm::vec3(0.1f), Material::Metal);
            for (float wx : {x - 0.9f, x + 0.9f})
                for (float s : {-1.0f, 1.0f}) {
                    const glm::vec3 c(wx, 0.42f, s * 0.72f);
                    tube(t, c - glm::vec3(0, 0, s * 0.07f), c + glm::vec3(0, 0, s * 0.07f), 0.42f, glm::vec3(0.12f, 0.08f, 0.06f), Material::Metal, 14);
                }
        }
    });
}

} // namespace

namespace {
void buildYard(MeshBuilder& mb, const Lot& lot, float k, bool far, bool forCollision);
}

bool isYardLot(const BlockPlan& b, const Lot& lot)
{
    if (b.style != DistrictKind::Industrial || lot.shop != ShopKind::None || lot.place != PlaceId::None || lot.utility || lot.house)
        return false;
    Random rng(hashOf(lot.seed, 0x7a8d));
    return rng.chance(0.4f);
}

void industrialYard(MeshBuilder& mb, const BlockPlan& b, const Lot& lot, float k, bool far, bool forCollision)
{
    const size_t firstVertex = mb.vertexCount();
    buildYard(mb, lot, k, far, forCollision);
    // Metal's texture coordinate x is its roughness: weathered steel all round
    // (the rail heads, set to 0.25, stay polished).
    for (size_t i = firstVertex; i < mb.vertexCount(); ++i) {
        redline::Vertex& v = mb.data().vertices[i];
        if (int(v.material + 0.5f) == int(Material::Metal) && v.uv.x != 0.25f)
            v.uv.x = 0.62f;
    }
    (void)b;
}

void vacantLot(MeshBuilder& mb, const Lot& lot, float k, bool far, bool forCollision)
{
    Random rng(hashOf(lot.seed, 0x7a90));
    const float x0 = lot.x0, z0 = lot.z0, x1 = lot.x1, z1 = lot.z1;
    if (!forCollision) {
        // Meadow: a dry, sun-faded green over the old ground, with a worn path across.
        mb.texture = surfaces().grass;
        const glm::vec3 meadow = glm::vec3(0.62f, 0.66f, 0.38f) * rng.range(0.9f, 1.05f);
        mb.quadXZ(x0, z0, x1, z1, k + 0.03f, meadow, Material::Foliage);
        mb.texture = surfaces().sand;
        const bool alongX = (x1 - x0) >= (z1 - z0);
        const float at = alongX ? rng.range(z0 + 4.0f, z1 - 4.0f) : rng.range(x0 + 4.0f, x1 - 4.0f);
        if (alongX)
            mb.quadXZ(x0, at - 0.5f, x1, at + 0.5f, k + 0.04f, glm::vec3(0.45f, 0.4f, 0.32f), Material::Concrete);
        else
            mb.quadXZ(at - 0.5f, z0, at + 0.5f, z1, k + 0.04f, glm::vec3(0.45f, 0.4f, 0.32f), Material::Concrete);
        mb.texture = -1;
        if (!far) {
            // Tall grass and weeds all over, thicker toward the edges.
            const int tufts = int((x1 - x0) * (z1 - z0) / 2.5f);
            for (int i = 0; i < tufts; ++i) {
                const glm::vec3 p{rng.range(x0 + 0.3f, x1 - 0.3f), k + 0.03f, rng.range(z0 + 0.3f, z1 - 0.3f)};
                const float edge = std::min(std::min(p.x - x0, x1 - p.x), std::min(p.z - z0, z1 - p.z));
                if (std::abs((alongX ? p.z : p.x) - at) < 0.8f || !rng.chance(edge < 3.0f ? 0.9f : 0.55f))
                    continue;
                const float roll = rng.unit();
                const int pic = roll < 0.2f ? 3 : roll < 0.55f ? 1 : roll < 0.65f ? 2 : 0;
                grassTuft(mb, p, rng.next(), pic, rng.range(0.5f, pic == 3 ? 1.3f : 1.0f), 3);
            }
        }
    }
    // Brick heaps where the building stood.
    const int heaps = rng.range(1, 3);
    for (int i = 0; i < heaps; ++i) {
        const float r = rng.range(1.6f, 3.2f);
        if (x1 - x0 < 2.0f * r + 4.0f || z1 - z0 < 2.0f * r + 4.0f)
            break;
        rubble(mb, {rng.range(x0 + r + 2.0f, x1 - r - 2.0f), k, rng.range(z0 + r + 2.0f, z1 - r - 2.0f)}, r, rng, forCollision);
    }
    // A chain-link fence round it, a gap where people cut through.
    const float in = 0.3f;
    const glm::vec3 c00{x0 + in, k, z0 + in}, c10{x1 - in, k, z0 + in}, c11{x1 - in, k, z1 - in}, c01{x0 + in, k, z1 - in};
    Random fr(hashOf(lot.seed, 0x7a91));
    const float gap = rng.range(2.0f, std::max(2.5f, (x1 - x0) - 6.0f));
    fenceRun(mb, c00, c10, gap, gap + 3.0f, false, fr, far, forCollision);
    fenceRun(mb, c11, c01, 0.0f, 0.0f, false, fr, far, forCollision);
    fenceRun(mb, c01, c00, 0.0f, 0.0f, false, fr, far, forCollision);
    fenceRun(mb, c10, c11, 0.0f, 0.0f, false, fr, far, forCollision);
}

namespace {

void buildYard(MeshBuilder& mb, const Lot& lot, float k, bool far, bool forCollision)
{
    Random rng(hashOf(lot.seed, 0x7a8e));
    const Surfaces& sf = surfaces();
    const float x0 = lot.x0, z0 = lot.z0, x1 = lot.x1, z1 = lot.z1;
    const float y = k;
    const float w = x1 - x0, d = z1 - z0;
    const bool alongX = w >= d;
    // Rail spur through the middle along the long side (some yards).
    const bool spur = std::max(w, d) >= 38.0f && rng.chance(0.55f);
    const float spurAt = alongX ? glm::mix(z0, z1, rng.range(0.35f, 0.65f)) : glm::mix(x0, x1, rng.range(0.35f, 0.65f));
    auto onSpur = [&](glm::vec2 p, float margin) { return spur && std::abs((alongX ? p.y : p.x) - spurAt) < 2.4f + margin; };

    if (!forCollision) {
        // Ground: cracked concrete with dirt and oil stains.
        mb.texture = sf.concrete;
        mb.quadXZ(x0, z0, x1, z1, y + 0.02f, glm::vec3(0.66f, 0.64f, 0.6f), Material::Concrete);
        mb.texture = sf.sand;
        if (!far)
            for (int i = 0; i < 12; ++i) {
                // Ragged patches of bare dirt where the concrete has broken up.
                const float r = rng.range(1.2f, 4.5f);
                const glm::vec2 c{rng.range(x0 + r, x1 - r), rng.range(z0 + r, z1 - r)};
                const glm::vec3 col = glm::vec3(0.36f, 0.3f, 0.23f) * rng.range(0.6f, 1.0f);
                const float py = y + 0.025f + 0.001f * float(i);
                const int n = 20;
                float radii[n];
                for (int j = 0; j < n; ++j)
                    radii[j] = r * rng.range(0.55f, 1.05f);
                for (int j = 0; j < n; ++j) {
                    const float a0 = -2.0f * kPi * float(j) / float(n), a1 = -2.0f * kPi * float(j + 1) / float(n);
                    const float r0 = radii[j], r1 = radii[(j + 1) % n];
                    mb.triangle({c.x, py, c.y}, {c.x + std::cos(a0) * r0, py, c.y + std::sin(a0) * r0},
                                {c.x + std::cos(a1) * r1, py, c.y + std::sin(a1) * r1}, col, Material::Concrete);
                }
            }
        mb.texture = -1;
        if (!far)
            for (int i = 0; i < 6; ++i) { // oil stains
                const float cx = rng.range(x0 + 2.0f, x1 - 2.0f), cz = rng.range(z0 + 2.0f, z1 - 2.0f), r = rng.range(0.4f, 1.3f);
                mb.quadXZ(cx - r, cz - r * 0.7f, cx + r, cz + r * 0.7f, y + 0.04f, glm::vec3(0.06f, 0.055f, 0.05f), Material::Concrete);
            }
    }

    // The fence, a little in from the lot's edge, with a gate gap on the street side.
    const float in = 0.3f;
    const glm::vec3 c00{x0 + in, y, z0 + in}, c10{x1 - in, y, z0 + in}, c11{x1 - in, y, z1 - in}, c01{x0 + in, y, z1 - in};
    const bool barbed = rng.chance(0.6f);
    const int gateSide = rng.range(0, 3);
    auto gate = [&](int side, float len) -> std::pair<float, float> {
        if (side != gateSide || len < 14.0f)
            return {0.0f, 0.0f};
        const float g = rng.range(4.0f, len - 10.0f);
        return {g, g + 6.0f};
    };
    {
        Random fr(hashOf(lot.seed, 0x7a8f));
        auto g0 = gate(0, w), g1 = gate(1, w), g2 = gate(2, d), g3 = gate(3, d);
        if (spur) {
            // The track runs out through gaps in both end fences.
            if (alongX) {
                const float s = spurAt - (z0 + in);
                g2 = {d - 2.0f * in - s - 2.6f, d - 2.0f * in - s + 2.6f};
                g3 = {s - 2.6f, s + 2.6f};
            } else {
                const float s = spurAt - (x0 + in);
                g0 = {s - 2.6f, s + 2.6f};
                g1 = {w - 2.0f * in - s - 2.6f, w - 2.0f * in - s + 2.6f};
            }
        }
        fenceRun(mb, c00, c10, g0.first, g0.second, barbed, fr, far, forCollision); // -Z side, running +X
        fenceRun(mb, c11, c01, g1.first, g1.second, barbed, fr, far, forCollision); // +Z side, running -X
        fenceRun(mb, c01, c00, g2.first, g2.second, barbed, fr, far, forCollision); // -X side, running -Z
        fenceRun(mb, c10, c11, g3.first, g3.second, barbed, fr, far, forCollision); // +X side, running +Z
    }

    if (spur) {
        const glm::vec3 a = alongX ? glm::vec3(x0 - 0.5f, y, spurAt) : glm::vec3(spurAt, y, z0 - 0.5f);
        const glm::vec3 e = alongX ? glm::vec3(x1 - 1.5f, y, spurAt) : glm::vec3(spurAt, y, z1 - 1.5f);
        const bool flip = rng.chance(0.5f);
        railSpur(mb, flip ? e : a, flip ? a : e, rng, far, forCollision, rng.chance(0.6f));
    }

    // Weeds along the fence line, thick in the corners, and patches in the yard.
    if (!far && !forCollision) {
        const glm::vec3 corners[4] = {c00, c10, c11, c01};
        for (int s = 0; s < 4; ++s) {
            const glm::vec3 p0 = corners[s], p1 = corners[(s + 1) % 4];
            const float len = glm::length(p1 - p0);
            const glm::vec3 dir = (p1 - p0) / len, inward = glm::cross(glm::vec3(0, 1, 0), dir);
            for (float t = 0.2f; t < len; t += 0.38f) {
                const float corner = std::min(t, len - t);
                if (!rng.chance(corner < 3.0f ? 0.95f : 0.6f))
                    continue;
                const float off = rng.range(-0.45f, corner < 3.0f ? 1.6f : 0.9f);
                const glm::vec3 p = p0 + dir * t + inward * off + glm::vec3(0, 0.02f, 0);
                if (onSpur({p.x, p.z}, 0.0f))
                    continue;
                const float roll = rng.unit();
                const int pic = roll < 0.12f ? 3 : roll < 0.45f ? 1 : roll < 0.52f ? 2 : 0;
                grassTuft(mb, p, rng.next(), pic, rng.range(0.4f, pic == 3 ? 1.1f : 0.8f), 3);
            }
        }
        const int patches = rng.range(3, 7);
        for (int i = 0; i < patches; ++i) {
            const glm::vec2 c{rng.range(x0 + 3.0f, x1 - 3.0f), rng.range(z0 + 3.0f, z1 - 3.0f)};
            const float r = rng.range(1.0f, 3.5f);
            for (int j = 0; j < int(r * r * 4.0f); ++j) {
                const float a = rng.range(0.0f, 2.0f * kPi), rr = r * std::sqrt(rng.unit());
                const glm::vec2 p = c + glm::vec2(std::cos(a), std::sin(a)) * rr;
                if (onSpur(p, 0.2f))
                    continue;
                grassTuft(mb, {p.x, y + 0.02f, p.y}, rng.next(), rng.chance(0.4f) ? 1 : 0, rng.range(0.25f, 0.6f) * (1.0f - rr / r * 0.5f), 2);
            }
        }
    }

    // Clutter, kept off the track and out of the gateway.
    const int items = int(w * d / 140.0f) + rng.range(2, 5);
    std::vector<glm::vec4> taken; // x, z, radius
    auto freeSpot = [&](float radius, glm::vec2& p) {
        for (int tries = 0; tries < 12; ++tries) {
            p = {rng.range(x0 + 1.0f + radius, x1 - 1.0f - radius), rng.range(z0 + 1.0f + radius, z1 - 1.0f - radius)};
            if (x1 - x0 < 2.0f * radius + 2.0f || z1 - z0 < 2.0f * radius + 2.0f)
                return false;
            if (onSpur(p, radius))
                continue;
            bool ok = true;
            for (const glm::vec4& t : taken)
                if (glm::length(glm::vec2(t.x, t.y) - p) < t.z + radius)
                    ok = false;
            if (ok) {
                taken.push_back({p.x, p.y, radius, 0.0f});
                return true;
            }
        }
        return false;
    };
    const glm::vec3 drumColours[] = {{0.08f, 0.2f, 0.45f}, {0.05f, 0.05f, 0.055f}, {0.6f, 0.45f, 0.05f}, {0.35f, 0.08f, 0.06f}, {0.15f, 0.3f, 0.15f}};
    const glm::vec3 boxColours[] = {{0.45f, 0.14f, 0.08f}, {0.1f, 0.25f, 0.42f}, {0.18f, 0.32f, 0.2f}, {0.55f, 0.42f, 0.2f}, {0.35f, 0.35f, 0.36f}};
    for (int i = 0; i < items; ++i) {
        const int kind = rng.range(0, 7);
        glm::vec2 p;
        const float yaw = rng.chance(0.6f) ? float(rng.range(0, 3)) * kPi * 0.5f + rng.range(-0.08f, 0.08f) : rng.range(0.0f, 2.0f * kPi);
        const glm::mat3 rot = yawMatrix(yaw);
        switch (kind) {
        case 0: { // a stack of pallets (or a couple lying about)
            if (!freeSpot(1.0f, p)) break;
            const int n = rng.range(1, 9);
            if (forCollision) {
                placed(mb, rot, {p.x, y, p.y}, [&](MeshBuilder& t) { t.box({-0.6f, 0, -0.6f}, {0.6f, 0.145f * float(n), 0.6f}, kPalletWood, Material::Plain); });
                break;
            }
            for (int j = 0; j < n; ++j) {
                const glm::mat3 r2 = yawMatrix(yaw + rng.range(-0.06f, 0.06f));
                const glm::vec3 col = kPalletWood * rng.range(0.6f, 1.1f);
                placed(mb, r2, {p.x, y + 0.145f * float(j), p.y}, [&](MeshBuilder& t) { pallet(t, glm::vec3(0.0f), col); });
            }
            break;
        }
        case 1: { // oil drums, some on their side
            if (!freeSpot(1.0f, p)) break;
            const int n = rng.range(1, 5);
            for (int j = 0; j < n; ++j) {
                const glm::vec3 col = drumColours[rng.range(0, 4)];
                const glm::vec2 q = p + glm::vec2(float(j % 2) * 0.6f - 0.3f, float(j / 2) * 0.6f - 0.3f);
                if (forCollision) {
                    mb.cylinder({q.x, y, q.y}, 0.29f, 0.88f, col, Material::Plain, 8);
                    continue;
                }
                if (rng.chance(0.2f)) {
                    const glm::mat3 lie = rot * glm::mat3(glm::vec3(0, 1, 0), glm::vec3(-1, 0, 0), glm::vec3(0, 0, 1));
                    placed(mb, lie, {q.x, y + 0.29f, q.y}, [&](MeshBuilder& t) { drum(t, glm::vec3(0, -0.44f, 0), col, rng); });
                } else {
                    drum(mb, {q.x, y, q.y}, col, rng);
                }
            }
            break;
        }
        case 2: { // a pile of old tyres
            if (!freeSpot(1.0f, p)) break;
            if (forCollision) break;
            const int n = rng.range(2, 7);
            for (int j = 0; j < n; ++j) {
                const glm::vec2 q = p + glm::vec2(rng.range(-0.15f, 0.15f), rng.range(-0.15f, 0.15f)) + (j >= 4 ? glm::vec2(0.75f, 0.0f) : glm::vec2(0.0f));
                tyre(mb, {q.x, y + 0.24f * float(j % 4), q.y});
            }
            break;
        }
        case 3: { // concrete barriers in a row
            if (!freeSpot(2.5f, p)) break;
            const int n = rng.range(1, 3);
            for (int j = 0; j < n; ++j) {
                const glm::vec3 at = glm::vec3(p.x, y, p.y) + rot * glm::vec3(0.0f, 0.0f, (float(j) - float(n - 1) * 0.5f) * 0.75f);
                const glm::vec3 col = kConcreteGrey * rng.range(0.8f, 1.1f);
                placed(mb, yawMatrix(yaw + rng.range(-0.05f, 0.05f)), at, [&](MeshBuilder& t) {
                    if (forCollision) t.box({-1.9f, 0, -0.3f}, {1.9f, 0.81f, 0.3f}, col, Material::Plain);
                    else barrier(t, col);
                });
            }
            break;
        }
        case 4: { // a heap of rubble
            if (!freeSpot(3.0f, p)) break;
            rubble(mb, {p.x, y, p.y}, rng.range(1.4f, 2.8f), rng, forCollision);
            break;
        }
        case 5: { // a shipping container (sometimes two, stacked)
            if (!freeSpot(3.4f, p)) break;
            const glm::mat3 r2 = yawMatrix(float(rng.range(0, 1)) * kPi * 0.5f + rng.range(-0.03f, 0.03f));
            const int n = rng.chance(0.3f) ? 2 : 1;
            for (int j = 0; j < n; ++j) {
                const glm::vec3 col = boxColours[rng.range(0, 4)];
                placed(mb, j ? yawMatrix(yaw * 0.02f) * r2 : r2, {p.x, y + 2.6f * float(j), p.y}, [&](MeshBuilder& t) {
                    if (forCollision) t.box({-3.03f, 0, -1.22f}, {3.03f, 2.59f, 1.22f}, col, Material::Plain);
                    else container(t, col, rng);
                });
            }
            break;
        }
        case 6: { // scrap: rusty sheets, pipes and rebar lying about
            if (!freeSpot(2.0f, p) || forCollision) break;
            for (int j = 0; j < rng.range(2, 5); ++j) {
                const glm::vec3 at{p.x + rng.range(-1.0f, 1.0f), y + 0.03f + 0.02f * float(j), p.y + rng.range(-1.0f, 1.0f)};
                const float ang = rng.range(0.0f, kPi);
                if (rng.chance(0.5f)) {
                    const float L = rng.range(1.0f, 2.4f), W = rng.range(0.6f, 1.2f);
                    placed(mb, yawMatrix(ang), at, [&](MeshBuilder& t) {
                        t.box({-L * 0.5f, 0, -W * 0.5f}, {L * 0.5f, 0.01f, W * 0.5f}, kRust * rng.range(0.6f, 1.2f), Material::Metal, false);
                    });
                } else {
                    const glm::vec3 dir(std::cos(ang), 0.0f, std::sin(ang));
                    const float L = rng.range(1.5f, 4.5f), r = rng.chance(0.5f) ? rng.range(0.04f, 0.12f) : 0.01f;
                    tube(mb, at - dir * (L * 0.5f) + glm::vec3(0, r, 0), at + dir * (L * 0.5f) + glm::vec3(0, r, 0), r, kRust * rng.range(0.7f, 1.3f),
                         Material::Metal, r > 0.03f ? 10 : 4);
                }
            }
            break;
        }
        default: { // a broken-down wooden cable reel
            if (!freeSpot(1.2f, p) || forCollision) break;
            const glm::mat3 lie = rot * glm::mat3(glm::vec3(0, 1, 0), glm::vec3(-1, 0, 0), glm::vec3(0, 0, 1));
            const float R = rng.range(0.6f, 0.95f);
            placed(mb, lie, {p.x, y + R, p.y}, [&](MeshBuilder& t) {
                t.cylinder({0, -0.45f, 0}, R, 0.06f, kPalletWood * 0.7f, Material::Plain, 16);
                t.cylinder({0, 0.39f, 0}, R, 0.06f, kPalletWood * 0.7f, Material::Plain, 16);
                t.cylinder({0, -0.4f, 0}, R * 0.45f, 0.8f, kPalletWood * 0.55f, Material::Plain, 12);
            });
            break;
        }
        }
    }
}

} // namespace

} // namespace sandbox
