#include "Landmarks.h"
#include "nuclear/Plant.h"
#include "Foliage.h"
#include "GroundMeshes.h"
#include "Random.h"
#include "Surfaces.h"
#include "buildings/WheeliesTower.h"
#include "buildings/MarinaPity.h"

#include <algorithm>
#include <array>
#include <vector>
#include <cmath>
#include <glm/glm.hpp>

using redline::Material;
using redline::MeshBuilder;

namespace sandbox {

namespace {

constexpr float kPi = 3.14159265f;
// World +Z is south, so north is -Z.
const glm::vec3 kNorth{0, 0, -1}, kSouth{0, 0, 1}, kEast{1, 0, 0}, kWest{-1, 0, 0};

const glm::vec3 kBlackGlass{0.10f, 0.10f, 0.11f};
const glm::vec3 kCopper{0.36f, 0.62f, 0.52f}; // green patina
const glm::vec3 kMarble{1.55f, 1.52f, 1.45f}; // tints the pale stone texture up to bright white
const glm::vec3 kSteel{0.18f, 0.19f, 0.2f};

void sign(MeshBuilder& mb, const char* name, const glm::vec3& centre, const glm::vec3& out, float height, float maxWidth = 1e9f)
{
    if (const SignRef* s = signNamed(name))
        wallSign(mb, centre, out, height, *s, maxWidth);
}

// A paved plaza with a kerb, like a city block's sidewalk.
void plaza(MeshBuilder& mb, glm::vec2 lo, glm::vec2 hi, float k)
{
    const Surfaces& sf = surfaces();
    mb.texture = sf.concrete;
    mb.box({lo.x, 0.0f, lo.y}, {hi.x, k - 0.01f, hi.y}, glm::vec3(0.9f), Material::Concrete);
    mb.texture = sf.sidewalk;
    mb.quadXZ(lo.x, lo.y, hi.x, hi.y, k, glm::vec3(1.0f), Material::Concrete);
    mb.texture = -1;
}

void lawn(MeshBuilder& mb, glm::vec2 lo, glm::vec2 hi, float y)
{
    mb.texture = surfaces().grass;
    mb.quadXZ(lo.x, lo.y, hi.x, hi.y, y, glm::vec3(kLawnTint[0], kLawnTint[1], kLawnTint[2]), Material::Foliage);
    mb.texture = -1;
}

void parkTree(MeshBuilder& mb, glm::vec3 base, uint64_t seed, bool far)
{
    broadleafTree(mb, base, seed, 1.15f, far);
}

// A frustum-shaped tower (each side may lean in), lo/hi corners at the bottom and the top.
void taperedBox(MeshBuilder& mb, glm::vec2 lo0, glm::vec2 hi0, glm::vec2 lo1, glm::vec2 hi1, float y0, float y1,
                const glm::vec3& color, Material m)
{
    const glm::vec3 b[4] = {{lo0.x, y0, lo0.y}, {hi0.x, y0, lo0.y}, {hi0.x, y0, hi0.y}, {lo0.x, y0, hi0.y}};
    const glm::vec3 t[4] = {{lo1.x, y1, lo1.y}, {hi1.x, y1, lo1.y}, {hi1.x, y1, hi1.y}, {lo1.x, y1, hi1.y}};
    // Sides: -Z, +X, +Z, -X; corners ordered counter-clockwise seen from outside.
    mb.quad(b[1], b[0], t[0], t[1], color, m);
    mb.quad(b[2], b[1], t[1], t[2], color, m);
    mb.quad(b[3], b[2], t[2], t[3], color, m);
    mb.quad(b[0], b[3], t[3], t[0], color, m);
    mb.quad(t[0], t[3], t[2], t[1], color, m);
}

void column(MeshBuilder& mb, glm::vec3 base, float radius, float height, const glm::vec3& color, bool far)
{
    if (far) {
        mb.box(base - glm::vec3(radius, 0, radius), base + glm::vec3(radius, height, radius), color, Material::Plain);
        return;
    }
    mb.box(base - glm::vec3(radius * 1.3f, 0, radius * 1.3f), base + glm::vec3(radius * 1.3f, 0.5f, radius * 1.3f), color, Material::Plain);
    mb.cylinder(base + glm::vec3(0, 0.5f, 0), radius, height - 1.1f, color, Material::Plain, 14, false, false);
    mb.box(base + glm::vec3(-radius * 1.35f, height - 0.6f, -radius * 1.35f), base + glm::vec3(radius * 1.35f, height, radius * 1.35f), color,
           Material::Plain);
}

// A triangular pediment over a portico, across `from`..`to`, facing `out`.
void pediment(MeshBuilder& mb, glm::vec3 from, glm::vec3 to, float rise, float depth, const glm::vec3& out, const glm::vec3& color)
{
    const glm::vec3 mid = (from + to) * 0.5f + glm::vec3(0, rise, 0);
    const glm::vec3 back = -out * depth;
    // Both windings on the gable ends (cheap, and never shows a hole).
    for (const glm::vec3& o : {glm::vec3(0.0f), back}) {
        mb.triangle(from + o, to + o, mid + o, color, Material::Plain);
        mb.triangle(to + o, from + o, mid + o, color, Material::Plain);
    }
    // Sloping roof faces.
    mb.quad(from + back, from, mid, mid + back, color, Material::Plain);
    mb.quad(to, to + back, mid + back, mid, color, Material::Plain);
}

// ---- The towers -------------------------------------------------------------------


void handcuffTower(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    // 100 floors, tapering, crossed by giant X braces, two masts.
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    const glm::vec2 base{24.0f, 30.0f}, top{14.5f, 19.0f};
    const float h = 344.0f;
    taperedBox(mb, c - base, c + base, c - top, c + top, k, k + h, kBlackGlass, Material::Glass);
    mb.texture = surfaces().metal;
    const int bays = 5;
    for (int face = 0; face < 4; ++face) {
        for (int b = 0; b < bays; ++b) {
            const float t0 = float(b) / float(bays), t1 = float(b + 1) / float(bays);
            auto pt = [&](float t, float side) { // side: -1 left corner .. 1 right corner, on this face
                const glm::vec2 half = glm::mix(base, top, t);
                const float y = k + h * t;
                glm::vec2 p;
                glm::vec2 out;
                switch (face) {
                case 0: p = {c.x + half.x * side, c.y - half.y}; out = {0, -1}; break;
                case 1: p = {c.x + half.x, c.y + half.y * side}; out = {1, 0}; break;
                case 2: p = {c.x - half.x * side, c.y + half.y}; out = {0, 1}; break;
                default: p = {c.x - half.x, c.y - half.y * side}; out = {-1, 0}; break;
                }
                p += out * 0.35f;
                return glm::vec3(p.x, y, p.y);
            };
            const float bw = 1.6f;
            for (int d = 0; d < 2; ++d) {
                const glm::vec3 a = d == 0 ? pt(t0, -1.0f) : pt(t0, 1.0f), z = d == 0 ? pt(t1, 1.0f) : pt(t1, -1.0f);
                const glm::vec3 up{0, bw, 0};
                const glm::vec3 n = glm::normalize(glm::cross(z - a, up));
                glm::vec3 q[4] = {a - up * 0.5f, z - up * 0.5f, z + up * 0.5f, a + up * 0.5f};
                const glm::vec2 outv = face == 0 ? glm::vec2(0, -1) : face == 1 ? glm::vec2(1, 0) : face == 2 ? glm::vec2(0, 1) : glm::vec2(-1, 0);
                if (glm::dot(glm::vec2(n.x, n.z), outv) < 0.0f)
                    std::swap(q[1], q[3]);
                mb.quad(q[0], q[1], q[2], q[3], kSteel, Material::Plain);
            }
            // Horizontal tie at each bay's top.
            const glm::vec3 l0 = pt(t1, -1.0f), r0 = pt(t1, 1.0f);
            glm::vec3 q[4] = {l0 - glm::vec3(0, 0.9f, 0), r0 - glm::vec3(0, 0.9f, 0), r0 + glm::vec3(0, 0.9f, 0), l0 + glm::vec3(0, 0.9f, 0)};
            const glm::vec3 n = glm::cross(q[1] - q[0], q[2] - q[0]);
            const glm::vec2 outv = face == 0 ? glm::vec2(0, -1) : face == 1 ? glm::vec2(1, 0) : face == 2 ? glm::vec2(0, 1) : glm::vec2(-1, 0);
            if (glm::dot(glm::vec2(n.x, n.z), outv) < 0.0f)
                std::swap(q[1], q[3]);
            mb.quad(q[0], q[1], q[2], q[3], kSteel, Material::Plain);
        }
    }
    mb.texture = -1;
    for (float dx : {-6.0f, 6.0f}) {
        const glm::vec3 b{c.x + dx, k + h, c.y};
        mb.cylinder(b, 0.9f, 60.0f, glm::vec3(0.9f), Material::Plain, 8);
        mb.cylinder(b + glm::vec3(0, 60.0f, 0), 0.45f, 40.0f, {0.85f, 0.2f, 0.15f}, Material::Plain, 6);
        mb.ellipsoid(b + glm::vec3(0, 100.5f, 0), glm::vec3(0.6f), {1.0f, 0.1f, 0.05f}, Material::Emissive, 8, 5);
    }
    if (!far) {
        mb.texture = surfaces().limestone;
        mb.box({c.x - base.x - 2.0f, k, c.y - base.y - 2.0f}, {c.x + base.x + 2.0f, k + 1.2f, c.y + base.y + 2.0f}, {1.4f, 1.35f, 1.3f},
               Material::Plain);
        mb.texture = -1;
    }
}

void wrigglyBuilding(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    // Gleaming white terracotta: a clock tower with a lantern, on the river.
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    mb.texture = surfaces().plaster;
    const glm::vec3 white{1.25f, 1.24f, 1.2f};
    // Main block toward the river (south), lower annex north.
    mb.box({c.x - 22.0f, k, c.y - 4.0f}, {c.x + 22.0f, k + 62.0f, c.y + 24.0f}, white, Material::Facade);
    mb.box({c.x - 18.0f, k, c.y - 26.0f}, {c.x + 18.0f, k + 48.0f, c.y - 8.0f}, white, Material::Facade);
    mb.box({c.x - 6.0f, k + 18.0f, c.y - 8.0f}, {c.x + 6.0f, k + 24.0f, c.y - 4.0f}, white, Material::Facade); // the bridge between
    // The tower, stepping back, then the clock stage and lantern.
    mb.box({c.x - 12.0f, k + 62.0f, c.y + 2.0f}, {c.x + 12.0f, k + 82.0f, c.y + 20.0f}, white, Material::Facade);
    mb.box({c.x - 8.5f, k + 82.0f, c.y + 2.5f}, {c.x + 8.5f, k + 100.0f, c.y + 19.5f}, white, Material::Plain);
    mb.texture = -1;
    if (!far) {
        // Clock faces on all four sides.
        const glm::vec3 cc{c.x, k + 92.0f, c.y + 11.0f};
        const glm::vec3 dirs[4] = {kNorth, kSouth, kEast, kWest};
        for (const glm::vec3& d : dirs) {
            const glm::vec3 face = cc + d * 8.55f;
            const glm::vec3 right = glm::normalize(glm::cross(glm::vec3(0, 1, 0), d));
            const int seg = 24;
            for (int i = 0; i < seg; ++i) {
                const float a0 = 2.0f * kPi * float(i) / float(seg), a1 = 2.0f * kPi * float(i + 1) / float(seg);
                const glm::vec3 p0 = face + (right * std::cos(a0) + glm::vec3(0, std::sin(a0), 0)) * 5.0f;
                const glm::vec3 p1 = face + (right * std::cos(a1) + glm::vec3(0, std::sin(a1), 0)) * 5.0f;
                mb.triangle(face + d * 0.05f, p0 + d * 0.05f, p1 + d * 0.05f, {0.95f, 0.93f, 0.85f}, Material::Emissive);
            }
            // Hands at ten past ten.
            const glm::vec3 hc = face + d * 0.12f;
            for (const auto& [ang, len] : {std::pair{2.1f, 3.4f}, std::pair{0.6f, 4.3f}}) {
                const glm::vec3 dir = right * std::cos(ang) + glm::vec3(0, std::sin(ang), 0);
                const glm::vec3 side = glm::cross(dir, d) * 0.18f;
                glm::vec3 q[4] = {hc - side, hc + side, hc + side + dir * len, hc - side + dir * len};
                if (glm::dot(glm::cross(q[1] - q[0], q[2] - q[0]), d) < 0.0f)
                    std::swap(q[1], q[3]);
                mb.quad(q[0], q[1], q[2], q[3], glm::vec3(0.05f), Material::Plain);
            }
        }
        sign(mb, "CLOCKTOWER", {c.x, k + 7.0f, c.y + 24.0f}, kSouth, 1.6f);
    }
    mb.texture = surfaces().plaster;
    mb.box({c.x - 6.0f, k + 100.0f, c.y + 5.0f}, {c.x + 6.0f, k + 108.0f, c.y + 17.0f}, white, Material::Plain);
    mb.loft({{{c.x, k + 108.0f, c.y + 11.0f}, 5.0f, 5.0f, white}, {{c.x, k + 112.0f, c.y + 11.0f}, 4.0f, 4.0f, white},
             {{c.x, k + 132.0f, c.y + 11.0f}, 0.2f, 0.2f, white}},
            {1, 0, 0}, {0, 0, -1}, 8, Material::Plain, false, true);
    mb.texture = -1;
}

void tribulationTower(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    // Gothic limestone newspaper tower, crowned with flying buttresses.
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    const glm::vec3 stone{1.55f, 1.5f, 1.4f};
    mb.texture = surfaces().limestone;
    mb.box({c.x - 24.0f, k, c.y - 24.0f}, {c.x + 24.0f, k + 22.0f, c.y + 24.0f}, stone, Material::Facade);
    mb.box({c.x - 16.0f, k + 22.0f, c.y - 16.0f}, {c.x + 16.0f, k + 112.0f, c.y + 16.0f}, stone, Material::Facade);
    // Vertical piers that run up the faces.
    if (!far)
        for (int i = -3; i <= 3; ++i)
            for (const glm::vec3& d : {kNorth, kSouth, kEast, kWest}) {
                const glm::vec3 r = glm::normalize(glm::cross(glm::vec3(0, 1, 0), d));
                const glm::vec3 p = glm::vec3(c.x, k + 22.0f, c.y) + d * 16.0f + r * (float(i) * 4.5f);
                mb.box(glm::min(p - r * 0.5f, p - r * 0.5f + d * 0.6f), glm::max(p + r * 0.5f + glm::vec3(0, 90.0f, 0), p + r * 0.5f + d * 0.6f + glm::vec3(0, 90.0f, 0)),
                       stone * 0.95f, Material::Plain);
            }
    // The crown: an octagonal lantern ringed by buttresses and pinnacles.
    const glm::vec3 top{c.x, k + 112.0f, c.y};
    mb.loft({{top, 11.0f, 11.0f, stone}, {top + glm::vec3(0, 20.0f, 0), 9.0f, 9.0f, stone}}, {1, 0, 0}, {0, 0, -1}, 8, Material::Plain, false, true);
    for (int i = 0; i < 8; ++i) {
        const float a = 2.0f * kPi * (float(i) + 0.5f) / 8.0f;
        const glm::vec3 d{std::cos(a), 0, std::sin(a)};
        const glm::vec3 foot = top + d * 15.0f, head = top + d * 10.0f + glm::vec3(0, 18.0f, 0);
        mb.box(foot - glm::vec3(0.9f, 0, 0.9f), foot + glm::vec3(0.9f, 26.0f, 0.9f), stone, Material::Plain);
        mb.loft({{foot + glm::vec3(0, 26.0f, 0), 1.0f, 1.0f, stone}, {foot + glm::vec3(0, 32.0f, 0), 0.1f, 0.1f, stone}},
                {1, 0, 0}, {0, 0, -1}, 6, Material::Plain, false, true);
        // The buttress: a slanted slab from the pinnacle to the lantern.
        const glm::vec3 side = glm::cross(d, glm::vec3(0, 1, 0)) * 0.5f;
        const glm::vec3 a0 = foot + glm::vec3(0, 14.0f, 0);
        mb.quad(a0 - side, head - side, head + side, a0 + side, stone, Material::Plain);
        mb.quad(a0 + side, head + side, head - side, a0 - side, stone, Material::Plain);
    }
    mb.texture = -1;
    if (!far)
        sign(mb, "HERALD TOWER", {c.x, k + 6.0f, c.y + 24.0f}, kSouth, 1.2f);
}

void library(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    // Shy Town Central Library: red granite base, red brick above, huge
    // green-copper ornaments (with owls) at the roof's corners.
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    const float hx = 26.0f, hz = 26.0f;
    mb.texture = surfaces().limestone;
    mb.box({c.x - hx, k, c.y - hz}, {c.x + hx, k + 14.0f, c.y + hz}, {0.95f, 0.55f, 0.45f}, Material::Facade);
    mb.texture = surfaces().brickRed;
    mb.box({c.x - hx + 0.5f, k + 14.0f, c.y - hz + 0.5f}, {c.x + hx - 0.5f, k + 46.0f, c.y + hz - 0.5f}, glm::vec3(1.0f), Material::Facade);
    mb.texture = surfaces().limestone;
    mb.box({c.x - hx - 0.6f, k + 46.0f, c.y - hz - 0.6f}, {c.x + hx + 0.6f, k + 48.0f, c.y + hz + 0.6f}, {1.4f, 1.3f, 1.2f}, Material::Plain);
    mb.texture = -1;
    // Glass-and-steel roof pavilion, and a pediment on each side.
    mb.box({c.x - hx + 4.0f, k + 48.0f, c.y - hz + 4.0f}, {c.x + hx - 4.0f, k + 54.0f, c.y + hz - 4.0f}, {0.4f, 0.5f, 0.55f}, Material::Glass);
    const glm::vec3 dirs[4] = {kNorth, kSouth, kEast, kWest};
    for (const glm::vec3& d : dirs) {
        const glm::vec3 r = glm::normalize(glm::cross(glm::vec3(0, 1, 0), d));
        const glm::vec3 mid = glm::vec3(c.x, k + 48.0f, c.y) + d * (hz + 0.6f);
        pediment(mb, mid - r * 14.0f, mid + r * 14.0f, 9.0f, 3.0f, d, kCopper);
        // Corner ornaments: tall curling leaves of copper, an owl at the front.
        for (float s : {-1.0f, 1.0f}) {
            const glm::vec3 corner = glm::vec3(c.x, k + 48.0f, c.y) + d * (hz - 1.0f) + r * s * (hx - 1.0f);
            mb.loft({{corner, 2.2f, 2.2f, kCopper}, {corner + glm::vec3(0, 6.0f, 0), 1.8f, 1.8f, kCopper},
                     {corner + glm::vec3(0, 11.0f, 0) + d * 1.5f, 1.2f, 1.2f, kCopper * 1.05f}, {corner + glm::vec3(0, 13.0f, 0) + d * 2.8f, 0.2f, 0.2f, kCopper}},
                    {1, 0, 0}, {0, 0, -1}, 8, Material::Plain);
            if (!far) {
                const glm::vec3 owl = corner + d * 2.2f + glm::vec3(0, 6.2f, 0);
                mb.ellipsoid(owl, {1.1f, 1.6f, 1.1f}, kCopper * 0.85f, Material::Plain, 10, 7);
                mb.ellipsoid(owl + glm::vec3(0, 1.9f, 0), glm::vec3(0.9f), kCopper * 0.9f, Material::Plain, 10, 7);
                for (float e : {-0.35f, 0.35f})
                    mb.ellipsoid(owl + glm::vec3(0, 2.0f, 0) + d * 0.8f + r * e, glm::vec3(0.22f), {0.9f, 0.75f, 0.2f}, Material::Plain, 6, 4);
            }
        }
    }
    if (!far) {
        sign(mb, "SHY TOWN CENTRAL LIBRARY", glm::vec3(c.x, k + 15.5f, c.y + hz + 0.05f), kSouth, 1.6f, 30.0f);
        // Tall arched windows on the brick: dark glass inset strips.
        for (const glm::vec3& d : dirs) {
            const glm::vec3 r = glm::normalize(glm::cross(glm::vec3(0, 1, 0), d));
            for (int i = -2; i <= 2; ++i) {
                const glm::vec3 p = glm::vec3(c.x, k + 18.0f, c.y) + d * (hz - 0.45f) + r * (float(i) * 9.0f);
                glm::vec3 q[4] = {p - r * 2.2f, p + r * 2.2f, p + r * 2.2f + glm::vec3(0, 24.0f, 0), p - r * 2.2f + glm::vec3(0, 24.0f, 0)};
                if (glm::dot(glm::cross(q[1] - q[0], q[2] - q[0]), d) < 0.0f)
                    std::swap(q[1], q[3]);
                for (auto& v : q) v += d * 0.02f;
                mb.quad(q[0], q[1], q[2], q[3], {0.05f, 0.06f, 0.07f}, Material::Glass);
            }
        }
    }
}

// ---- Parks on the lakefront -----------------------------------------------------------

void theLegume(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    lawn(mb, l.min + glm::vec2(4.0f), l.max - glm::vec2(4.0f), k + 0.02f);
    mb.texture = surfaces().marble;
    mb.quadXZ(c.x - 22.0f, c.y - 16.0f, c.x + 22.0f, c.y + 16.0f, k + 0.04f, glm::vec3(1.1f), Material::Concrete);
    mb.texture = -1;
    // The bean: a mirror-polished steel blob, 20 m long and 10 m high, with an arch under it.
    const size_t first = mb.vertexCount();
    const glm::vec3 centre{c.x, k + 5.0f, c.y};
    mb.ellipsoid(centre, {10.0f, 5.0f, 6.5f}, glm::vec3(0.95f), Material::Metal, far ? 18 : 48, far ? 10 : 28);
    auto& v = mb.data().vertices;
    for (size_t i = first; i < v.size(); ++i) {
        // Flatten the bottom onto the plaza and pull it up in the middle (the "omphalos").
        glm::vec3& p = v[i].position;
        const float x = (p.x - centre.x) / 10.0f;
        if (p.y < centre.y) {
            const float arch = std::max(0.0f, 1.0f - x * x * 2.2f) * 2.6f;
            p.y = std::max(p.y, k + 0.05f + arch * std::clamp((centre.y - p.y) / 5.0f, 0.0f, 1.0f));
        }
        v[i].uv = {0.04f, 0.0f}; // mirror smooth
    }
    if (far)
        return;
    for (int i = 0; i < 10; ++i) {
        const float a = float(i) / 10.0f * 2.0f * kPi;
        parkTree(mb, {c.x + std::cos(a) * 26.0f, k, c.y + std::sin(a) * 24.0f}, hashOf(42, i), far);
    }
}

void courtlandFountain(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    lawn(mb, l.min + glm::vec2(4.0f), l.max - glm::vec2(4.0f), k + 0.02f);
    const glm::vec3 pink{0.95f, 0.78f, 0.72f};
    const glm::vec3 base{c.x, k, c.y};
    mb.texture = surfaces().marble;
    mb.cylinder(base, 26.0f, 0.02f + 0.06f, glm::vec3(1.05f), Material::Concrete, 40);
    mb.cylinder(base, 21.0f, 0.9f, pink, Material::Plain, 40, false, true); // the rim
    mb.texture = -1;
    mb.cylinder(base + glm::vec3(0, 0.6f, 0), 20.6f, 0.01f, glm::vec3(1.0f), Material::Water, 40, false, true);
    mb.texture = surfaces().marble;
    // Three tiers, like a wedding cake.
    float y = k + 0.6f;
    for (const auto& [r, h] : {std::pair{9.0f, 2.2f}, std::pair{5.5f, 2.4f}, std::pair{3.0f, 2.4f}}) {
        mb.cylinder({c.x, y, c.y}, r * 0.45f, h, pink, Material::Plain, 20, false, false);
        mb.cylinder({c.x, y + h, c.y}, r, 0.5f, pink, Material::Plain, 28, true, true);
        if (!far)
            mb.cylinder({c.x, y + h + 0.5f, c.y}, r - 0.4f, 0.01f, glm::vec3(1.0f), Material::Water, 28, false, true);
        y += h + 0.5f;
    }
    mb.texture = -1;
    // The centre jet and four bronze sea horses.
    mb.loft({{{c.x, y, c.y}, 0.5f, 0.5f, glm::vec3(0.92f)}, {{c.x, y + 14.0f, c.y}, 0.15f, 0.15f, glm::vec3(0.95f)}}, {1, 0, 0}, {0, 0, -1}, 8,
            Material::Plain, false, true);
    if (!far)
        for (int i = 0; i < 4; ++i) {
            const float a = (float(i) + 0.5f) * kPi * 0.5f;
            const glm::vec3 p{c.x + std::cos(a) * 15.0f, k + 0.6f, c.y + std::sin(a) * 15.0f};
            mb.ellipsoid(p + glm::vec3(0, 1.4f, 0), {0.9f, 1.4f, 0.7f}, {0.42f, 0.3f, 0.18f}, Material::Plain, 10, 7);
            mb.ellipsoid(p + glm::vec3(0, 3.0f, 0) + glm::vec3(std::cos(a), 0, std::sin(a)) * -0.5f, {0.5f, 0.7f, 0.5f}, {0.42f, 0.3f, 0.18f},
                         Material::Plain, 8, 6);
        }
}

// ---- The pier ------------------------------------------------------------------------

void navelPier(MeshBuilder& mb, const World& w, const LandmarkPlacement& l, float k, bool far)
{
    const Surfaces& sf = surfaces();
    // From the shore out into the lake: find where the water starts along its middle.
    const float zc = (l.min.y + l.max.y) * 0.5f;
    float x0 = l.min.x;
    for (float x = l.min.x - 60.0f; x < l.max.x; x += 2.0f)
        if (w.island().heightAt({x, zc}) < -0.2f) {
            x0 = x - 12.0f;
            break;
        }
    const float x1 = l.max.x, z0 = l.min.y + 2.0f, z1 = l.max.y - 2.0f;
    // Deck on concrete piles.
    mb.texture = sf.concrete;
    mb.box({x0, kWaterLevel - 2.0f, z0}, {x1, k - 0.01f, z1}, glm::vec3(0.75f), Material::Concrete);
    mb.texture = sf.wood;
    mb.quadXZ(x0, z0, x1, z1, k, {0.95f, 0.85f, 0.75f}, Material::Plain);
    mb.texture = -1;
    // The land end: a terracotta-and-brick headhouse with twin towers.
    mb.texture = sf.brickRed;
    mb.box({x0 + 4.0f, k, z0 + 6.0f}, {x0 + 34.0f, k + 18.0f, z1 - 6.0f}, glm::vec3(1.0f), Material::Facade);
    for (float z : {z0 + 6.0f, z1 - 16.0f}) {
        mb.box({x0 + 8.0f, k + 18.0f, z}, {x0 + 18.0f, k + 30.0f, z + 10.0f}, glm::vec3(1.0f), Material::Facade);
        mb.texture = -1;
        mb.loft({{{x0 + 13.0f, k + 30.0f, z + 5.0f}, 5.5f, 5.5f, kCopper}, {{x0 + 13.0f, k + 36.0f, z + 5.0f}, 0.4f, 0.4f, kCopper}}, {1, 0, 0},
                {0, 0, -1}, 8, Material::Plain, false, true);
        mb.texture = sf.brickRed;
    }
    // The long exhibition hall down the south side, a promenade on the north.
    mb.box({x0 + 34.0f, k, z1 - 30.0f}, {x1 - 70.0f, k + 11.0f, z1 - 4.0f}, glm::vec3(1.0f), Material::Facade);
    mb.texture = sf.metal;
    mb.box({x0 + 34.0f, k + 11.0f, z1 - 30.0f}, {x1 - 70.0f, k + 12.5f, z1 - 4.0f}, {0.35f, 0.4f, 0.42f}, Material::Plain);
    mb.texture = -1;
    // The ballroom at the far end: a round hall under a dome.
    const glm::vec3 ball{x1 - 34.0f, k, (z0 + z1) * 0.5f};
    mb.texture = sf.brickYellow;
    mb.cylinder(ball, 27.0f, 14.0f, glm::vec3(1.0f), Material::Facade, 32, false, false);
    mb.texture = -1;
    mb.ellipsoid(ball + glm::vec3(0, 14.0f, 0), {27.5f, 12.0f, 27.5f}, kCopper, Material::Plain, 32, 12);
    if (!far)
        sign(mb, "NAVEL PIER", {x0 + 4.0f - 0.05f, k + 15.0f, (z0 + z1) * 0.5f}, kWest, 2.4f);

    // The Pier Wheel: a 60 m Ferris wheel facing along the pier.
    const glm::vec3 hub{x0 + 150.0f, k + 33.0f, z0 + 16.0f};
    const float R = 29.0f;
    const int spokes = far ? 16 : 40;
    const glm::vec3 white{0.92f, 0.92f, 0.9f};
    mb.texture = -1;
    // A-frame legs on both sides of the wheel.
    for (float dz : {-3.2f, 3.2f})
        for (float dx : {-14.0f, 14.0f}) {
            const glm::vec2 a{hub.x + dx, hub.z + dz * 2.2f}, b{hub.x, hub.z + dz};
            const glm::vec3 foot{a.x, k, a.y}, top{b.x, hub.y, b.y};
            const glm::vec3 axis = glm::normalize(top - foot);
            const glm::vec3 side = glm::normalize(glm::cross(axis, glm::vec3(0, 0, 1))) * 0.55f;
            mb.quad(foot - side, foot + side, top + side, top - side, white, Material::Plain);
            mb.quad(foot + side, foot - side, top - side, top + side, white, Material::Plain);
        }
    mb.cylinder(hub - glm::vec3(0, 0, 4.0f), 1.6f, 0.01f, white, Material::Plain, 12); // marker so the hub has volume
    for (int i = 0; i < spokes; ++i) {
        const float a0 = 2.0f * kPi * float(i) / float(spokes), a1 = 2.0f * kPi * float(i + 1) / float(spokes);
        const glm::vec3 r0{std::cos(a0), std::sin(a0), 0}, r1{std::cos(a1), std::sin(a1), 0};
        for (float dz : {-2.2f, 2.2f}) {
            const glm::vec3 off{0, 0, dz};
            // Rim segment and spoke.
            const glm::vec3 p0 = hub + off + r0 * R, p1 = hub + off + r1 * R;
            const glm::vec3 t = glm::vec3(0, 0, 0.35f);
            mb.quad(p0 - t, p1 - t, p1 + t, p0 + t, white, Material::Plain);
            mb.quad(p0 + t, p1 + t, p1 - t, p0 - t, white, Material::Plain);
            const glm::vec3 s0 = hub + off, s1 = p0;
            const glm::vec3 sd = glm::cross(glm::normalize(s1 - s0), glm::vec3(0, 0, 1)) * 0.12f;
            mb.quad(s0 - sd, s1 - sd, s1 + sd, s0 + sd, white, Material::Plain);
            mb.quad(s0 + sd, s1 + sd, s1 - sd, s0 - sd, white, Material::Plain);
        }
        if (!far) {
            // A gondola hanging under each rim point, and a light.
            const glm::vec3 g = hub + r0 * (R + 0.2f) - glm::vec3(0, 2.4f, 0);
            mb.box(g - glm::vec3(1.1f, 1.1f, 1.3f), g + glm::vec3(1.1f, 1.2f, 1.3f), i % 3 == 0 ? glm::vec3(0.75f, 0.12f, 0.1f) : glm::vec3(0.15f, 0.35f, 0.7f),
                   Material::Plain);
            mb.box(g - glm::vec3(1.0f, 0.1f, 1.32f), g + glm::vec3(1.0f, 0.9f, 1.32f), glm::vec3(0.02f), Material::Glass);
            mb.ellipsoid(hub + r0 * R + glm::vec3(0, 0, 2.6f), glm::vec3(0.25f), {1.0f, 0.85f, 0.5f}, Material::Emissive, 6, 4);
        }
    }
    mb.cylinder(hub + glm::vec3(0, 0, -3.0f), 1.5f, 0.01f, white, Material::Plain, 10);
    {
        // The hub: an axle across the wheel.
        const glm::vec3 a = hub - glm::vec3(0, 0, 4.0f), b = hub + glm::vec3(0, 0, 4.0f);
        mb.loft({{a, 1.4f, 1.4f, white}, {b, 1.4f, 1.4f, white}}, {1, 0, 0}, {0, 1, 0}, 12, Material::Plain);
    }
    if (!far)
        sign(mb, "THE PIER WHEEL", {hub.x, k + 4.0f, z0 + 1.9f}, kNorth, 1.4f);
}

// ---- Museum campus -------------------------------------------------------------------

void templeFront(MeshBuilder& mb, glm::vec3 centre, const glm::vec3& out, float width, int columns, float height, bool far)
{
    const glm::vec3 r = glm::normalize(glm::cross(glm::vec3(0, 1, 0), out));
    const Surfaces& sf = surfaces();
    mb.texture = sf.limestone;
    // Steps up to the portico.
    for (int s = 0; s < 5; ++s) {
        const glm::vec3 a = centre - r * (width * 0.5f + 2.0f) + out * (8.0f - float(s) * 1.0f);
        const glm::vec3 b = centre + r * (width * 0.5f + 2.0f) + out * (7.0f - float(s) * 1.0f) + glm::vec3(0, 0.3f * float(s + 1), 0);
        mb.box(glm::min(a, b), glm::max(a, b), kMarble, Material::Plain);
    }
    const glm::vec3 floor = centre + glm::vec3(0, 1.5f, 0);
    for (int i = 0; i < columns; ++i) {
        const float t = columns > 1 ? float(i) / float(columns - 1) : 0.5f;
        column(mb, floor + r * ((t - 0.5f) * width) + out * 3.5f, 0.9f, height, kMarble, far);
    }
    const glm::vec3 e0 = floor + glm::vec3(0, height, 0) - r * (width * 0.5f + 1.2f) + out * 4.6f;
    const glm::vec3 e1 = floor + glm::vec3(0, height + 2.5f, 0) + r * (width * 0.5f + 1.2f) - out * 0.5f;
    mb.box(glm::min(e0, e1), glm::max(e0, e1), kMarble, Material::Plain); // entablature
    pediment(mb, floor + glm::vec3(0, height + 2.5f, 0) - r * (width * 0.5f + 1.2f) + out * 4.6f,
             floor + glm::vec3(0, height + 2.5f, 0) + r * (width * 0.5f + 1.2f) + out * 4.6f, 5.0f, 5.0f, out, kMarble);
    mb.texture = -1;
}

void fieldMuseum(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    mb.texture = surfaces().limestone;
    mb.box({c.x - 27.0f, k, c.y - 16.0f}, {c.x + 27.0f, k + 22.0f, c.y + 20.0f}, kMarble, Material::Facade);
    mb.box({c.x - 12.0f, k + 22.0f, c.y - 10.0f}, {c.x + 12.0f, k + 28.0f, c.y + 14.0f}, kMarble, Material::Plain);
    mb.texture = -1;
    templeFront(mb, {c.x, k, c.y - 16.0f}, kNorth, 22.0f, 8, 15.0f, far);
    if (!far)
        sign(mb, "SHY TOWN MUSEUM OF NATURAL HISTORY", {c.x, k + 18.3f, c.y - 20.7f}, kNorth, 1.1f, 24.0f);
}

void campusGround(MeshBuilder& mb, const World& w, const LandmarkPlacement& l, float k, float plazaR)
{
    TerrainOptions t;
    t.sand = false; // a lawn down to the lake
    const glm::vec2 size = l.max - l.min;
    terrainPatch(mb, w, l.min, l.max, int(size.x / 8.0f), int(size.y / 8.0f), t);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    mb.texture = surfaces().sidewalk;
    mb.cylinder({c.x, -0.3f, c.y}, plazaR, 0.3f + k, glm::vec3(1.0f), Material::Concrete, 32, false, true);
    mb.texture = -1;
}

void sheddingAquarium(MeshBuilder& mb, const World& w, const LandmarkPlacement& l, float k, bool far)
{
    campusGround(mb, w, l, k, 28.0f);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    mb.texture = surfaces().limestone;
    // An octagon with a pyramid-domed hall, and a Doric portico facing the city (west).
    mb.cylinder({c.x, k, c.y}, 21.0f, 16.0f, kMarble, Material::Facade, 8, false, true);
    mb.texture = -1;
    mb.loft({{{c.x, k + 16.0f, c.y}, 14.0f, 14.0f, glm::vec3(0.5f, 0.55f, 0.6f)}, {{c.x, k + 26.0f, c.y}, 2.0f, 2.0f, glm::vec3(0.5f, 0.55f, 0.6f)}},
            {1, 0, 0}, {0, 0, -1}, 8, Material::Glass, false, true);
    templeFront(mb, {c.x - 19.0f, k, c.y}, kWest, 14.0f, 4, 11.0f, far);
    if (!far)
        sign(mb, "LAKEFRONT AQUARIUM", {c.x - 23.7f, k + 14.0f, c.y}, kWest, 1.0f, 16.0f);
}

void addledPlanetarium(MeshBuilder& mb, const World& w, const LandmarkPlacement& l, float k, bool far)
{
    campusGround(mb, w, l, k, 26.0f);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    mb.texture = surfaces().limestone;
    mb.cylinder({c.x, k, c.y}, 19.0f, 10.0f, {0.95f, 0.85f, 0.8f}, Material::Facade, 12, false, true);
    mb.texture = -1;
    mb.ellipsoid({c.x, k + 10.0f, c.y}, {13.5f, 11.0f, 13.5f}, kCopper, Material::Plain, far ? 16 : 32, far ? 8 : 16);
    if (!far)
        sign(mb, "SHY TOWN PLANETARIUM", {c.x - 19.0f * 0.966f, k + 6.5f, c.y}, kWest, 0.9f, 14.0f);
}

// ---- Sports ------------------------------------------------------------------------

// A bank of seats rising away from a line: from (a, b) at the front edge, `depth` back toward `back`.
void seatingBank(MeshBuilder& mb, glm::vec2 a, glm::vec2 b, glm::vec2 back, float depth, float y0, float y1, int rows,
                 const glm::vec3& seatColor, bool far)
{
    const Surfaces& sf = surfaces();
    if (far || rows <= 0) {
        mb.texture = sf.concrete;
        const glm::vec3 p0{a.x, y0, a.y}, p1{b.x, y0, b.y};
        const glm::vec3 q0 = glm::vec3(a.x, y1, a.y) + glm::vec3(back.x, 0, back.y) * depth, q1 = glm::vec3(b.x, y1, b.y) + glm::vec3(back.x, 0, back.y) * depth;
        glm::vec3 v[4] = {p0, p1, q1, q0};
        if (glm::cross(v[1] - v[0], v[2] - v[0]).y < 0.0f)
            std::swap(v[1], v[3]);
        mb.quad(v[0], v[1], v[2], v[3], seatColor, Material::Plain);
        mb.texture = -1;
        return;
    }
    const float stepD = depth / float(rows), stepH = (y1 - y0) / float(rows);
    const glm::vec2 t = glm::normalize(b - a);
    const float len = glm::length(b - a);
    for (int r = 0; r < rows; ++r) {
        const glm::vec2 f0 = a + back * (stepD * float(r));
        mb.texture = sf.concrete;
        orientedBox(mb, f0 + back * (stepD * 0.5f), f0 + back * (stepD * 0.5f) + t * len, stepD * 0.5f, y0, y0 + stepH * float(r + 1),
                    glm::vec3(0.75f), Material::Concrete);
        mb.texture = -1;
        // A row of seats on the step.
        orientedBox(mb, f0 + back * (stepD * 0.65f), f0 + back * (stepD * 0.65f) + t * len, stepD * 0.18f, y0 + stepH * float(r + 1),
                    y0 + stepH * float(r + 1) + 0.45f, seatColor, Material::Plain);
    }
}

void wrigglyField(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    // A century-old ballpark: brick, ivy on the outfield wall, a red marquee.
    plaza(mb, l.min, l.max, k);
    const Surfaces& sf = surfaces();
    // Home plate in the south-west; the field opens to the north-east.
    const glm::vec2 home{l.min.x + 34.0f, l.max.y - 34.0f};
    const glm::vec2 alongRight{1, 0}, alongLeft{0, -1}; // right-field line runs east, left-field line north
    const float wallR = 100.0f;
    const int arc = far ? 10 : 28;
    auto arcPt = [&](int i, float r) {
        const float a = (float(i) / float(arc)) * kPi * 0.5f; // 0 = right-field line, pi/2 = left-field line
        return home + (alongRight * std::cos(a) + alongLeft * std::sin(a)) * r;
    };
    // The grass (a fan from home plate), the infield dirt, the bases.
    mb.texture = sf.grass;
    for (int i = 0; i < arc; ++i) {
        const glm::vec2 p0 = arcPt(i, wallR), p1 = arcPt(i + 1, wallR);
        mb.triangle({home.x, k + 0.02f, home.y}, {p0.x, k + 0.02f, p0.y}, {p1.x, k + 0.02f, p1.y}, {0.5f, 1.0f, 0.4f}, Material::Foliage);
    }
    mb.texture = sf.sand;
    for (int i = 0; i < arc; ++i) {
        const glm::vec2 p0 = arcPt(i, 29.0f), p1 = arcPt(i + 1, 29.0f);
        mb.triangle({home.x, k + 0.04f, home.y}, {p0.x, k + 0.04f, p0.y}, {p1.x, k + 0.04f, p1.y}, {0.95f, 0.72f, 0.55f}, Material::Plain);
    }
    mb.texture = sf.grass;
    {
        const float d = 27.43f; // 90 feet between bases
        const glm::vec2 first = home + alongRight * d, third = home + alongLeft * d, second = home + (alongRight + alongLeft) * d;
        const float s = 2.2f;
        const glm::vec2 inset = (alongRight + alongLeft) * s;
        glm::vec3 q[4] = {{home.x + inset.x, k + 0.06f, home.y + inset.y}, {first.x + alongLeft.x * s - alongRight.x * 0.0f, k + 0.06f, first.y + alongLeft.y * s},
                          {second.x - inset.x, k + 0.06f, second.y - inset.y}, {third.x + alongRight.x * s, k + 0.06f, third.y + alongRight.y * s}};
        if (glm::cross(q[1] - q[0], q[2] - q[0]).y < 0.0f)
            std::swap(q[1], q[3]);
        mb.quad(q[0], q[1], q[2], q[3], {0.55f, 1.05f, 0.45f}, Material::Foliage);
        mb.texture = -1;
        for (const glm::vec2& b : {first, second, third, home})
            mb.box({b.x - 0.25f, k + 0.06f, b.y - 0.25f}, {b.x + 0.25f, k + 0.14f, b.y + 0.25f}, glm::vec3(0.95f), Material::Plain);
        const glm::vec2 mound = home + (alongRight + alongLeft) * (18.44f / 1.4142f);
        mb.texture = sf.sand;
        mb.ellipsoid({mound.x, k + 0.04f, mound.y}, {2.7f, 0.25f, 2.7f}, {0.95f, 0.72f, 0.55f}, Material::Plain, 14, 4);
        mb.texture = -1;
    }
    // The outfield wall: brick under ivy, then bleachers behind it.
    for (int i = 0; i < arc; ++i) {
        const glm::vec2 p0 = arcPt(i, wallR), p1 = arcPt(i + 1, wallR);
        mb.texture = sf.brickRed;
        orientedBox(mb, p0, p1, 0.4f, k, k + 3.5f, glm::vec3(1.0f), Material::Plain);
        mb.texture = sf.grass;
        if (!far) { // ivy: a leafy skin on the field side
            const glm::vec2 inward = glm::normalize(home - (p0 + p1) * 0.5f) * 0.45f;
            orientedBox(mb, p0 + inward, p1 + inward, 0.08f, k + 0.1f, k + 3.4f, {0.3f, 0.6f, 0.25f}, Material::Foliage);
        }
        mb.texture = -1;
        const glm::vec2 out = glm::normalize((p0 + p1) * 0.5f - home);
        const glm::vec2 c0 = p0 + out * 0.5f, c1 = p1 + out * 0.5f;
        seatingBank(mb, c0, c1, out, std::min(14.0f, 138.0f - wallR - 4.0f), k + 3.5f, k + 10.0f, far ? 0 : 8,
                    {0.15f, 0.35f, 0.2f}, far);
    }
    // The grandstand wrapping home plate, both deck levels, under a roof.
    const glm::vec3 seat{0.12f, 0.3f, 0.6f};
    const float lineLen = 90.0f;
    struct Run { glm::vec2 a, b, back; };
    const Run runs[2] = {
        {home + alongRight * 4.0f - alongLeft * 12.0f, home + alongRight * lineLen - alongLeft * 12.0f, -alongLeft},
        {home + alongLeft * 4.0f - alongRight * 12.0f, home + alongLeft * lineLen - alongRight * 12.0f, -alongRight},
    };
    for (const Run& r : runs) {
        seatingBank(mb, r.a, r.b, r.back, 18.0f, k, k + 9.0f, far ? 0 : 12, seat, far);
        seatingBank(mb, r.a + r.back * 14.0f, r.b + r.back * 14.0f, r.back, 10.0f, k + 11.0f, k + 18.0f, far ? 0 : 7, seat, far);
        // Back wall of brick, and the roof on steel posts.
        mb.texture = sf.brickRed;
        orientedBox(mb, r.a + r.back * 24.5f, r.b + r.back * 24.5f, 0.5f, k, k + 21.0f, glm::vec3(1.0f), Material::Facade);
        mb.texture = sf.metal;
        orientedBox(mb, r.a + r.back * 12.0f, r.b + r.back * 12.0f, 12.5f, k + 21.0f, k + 21.6f, glm::vec3(0.55f), Material::Plain);
        if (!far)
            for (float t = 0.0f; t <= 1.0f; t += 0.125f) {
                const glm::vec2 p = glm::mix(r.a, r.b, t) + r.back * 6.0f;
                mb.box({p.x - 0.2f, k + 9.0f, p.y - 0.2f}, {p.x + 0.2f, k + 21.0f, p.y + 0.2f}, {0.2f, 0.3f, 0.45f}, Material::Plain);
            }
        mb.texture = -1;
    }
    // Light towers on the roof.
    for (const Run& r : runs)
        for (float t : {0.3f, 0.8f}) {
            const glm::vec2 p = glm::mix(r.a, r.b, t) + r.back * 20.0f;
            mb.box({p.x - 0.4f, k + 21.6f, p.y - 0.4f}, {p.x + 0.4f, k + 38.0f, p.y + 0.4f}, kSteel, Material::Plain);
            mb.box({p.x - 3.0f, k + 36.0f, p.y - 0.6f}, {p.x + 3.0f, k + 40.0f, p.y + 0.6f}, {1.0f, 0.97f, 0.9f}, Material::Emissive);
        }
    // The hand-turned scoreboard over centre field.
    const glm::vec2 cf = arcPt(arc / 2, wallR + 12.0f);
    mb.box({cf.x - 13.0f, k + 10.0f, cf.y - 1.5f}, {cf.x + 13.0f, k + 22.0f, cf.y + 1.5f}, {0.12f, 0.35f, 0.18f}, Material::Plain);
    // The red marquee at the corner behind home plate.
    if (!far) {
        const glm::vec2 corner = l.max * glm::vec2(0, 1) + l.min * glm::vec2(1, 0) + glm::vec2(5.0f, -5.0f);
        const glm::vec3 out = glm::normalize(glm::vec3(-1, 0, 1));
        mb.box({corner.x - 0.3f, k, corner.y - 0.3f}, {corner.x + 0.3f, k + 4.5f, corner.y + 0.3f}, kSteel, Material::Plain);
        sign(mb, "LAKEVIEW FIELD", {corner.x, k + 7.4f, corner.y}, out, 1.7f);
        sign(mb, "HOME OF THE SHY TOWN IVIES", {corner.x, k + 5.4f, corner.y}, out, 0.9f, 13.6f);
        mb.box({corner.x - 5.5f, k + 4.5f, corner.y - 5.5f}, {corner.x + 5.5f, k + 4.7f, corner.y + 5.5f}, {0.6f, 0.08f, 0.08f}, Material::Plain);
    }
}

void shoulderField(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    // A football stadium: a modern bowl rising over old stone colonnades.
    plaza(mb, l.min, l.max, k);
    const Surfaces& sf = surfaces();
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    // Field along north-south: 110 x 49 m with yard lines.
    mb.texture = sf.grass;
    mb.quadXZ(c.x - 30.0f, c.y - 62.0f, c.x + 30.0f, c.y + 62.0f, k + 0.02f, {0.5f, 1.0f, 0.4f}, Material::Foliage);
    mb.texture = -1;
    if (!far) {
        for (int y = -50; y <= 50; y += 5)
            mb.quadXZ(c.x - 24.4f, c.y + float(y) * 0.9144f - 0.08f, c.x + 24.4f, c.y + float(y) * 0.9144f + 0.08f, k + 0.04f, glm::vec3(0.95f), Material::Plain);
        for (float s : {-1.0f, 1.0f})
            mb.quadXZ(c.x - 24.4f, c.y + s * 50.0f * 0.9144f, c.x + 24.4f, c.y + s * 55.0f * 0.9144f, k + 0.04f, {0.7f, 0.25f, 0.05f}, Material::Plain);
    }
    const glm::vec3 seat{0.1f, 0.18f, 0.35f};
    seatingBank(mb, {c.x - 30.0f, c.y - 55.0f}, {c.x - 30.0f, c.y + 55.0f}, {-1, 0}, 32.0f, k, k + 26.0f, far ? 0 : 16, seat, far);
    seatingBank(mb, {c.x + 30.0f, c.y - 55.0f}, {c.x + 30.0f, c.y + 55.0f}, {1, 0}, 32.0f, k, k + 26.0f, far ? 0 : 16, seat, far);
    seatingBank(mb, {c.x - 30.0f, c.y - 62.0f}, {c.x + 30.0f, c.y - 62.0f}, {0, -1}, 6.0f, k, k + 5.0f, far ? 0 : 4, seat, far);
    seatingBank(mb, {c.x - 30.0f, c.y + 62.0f}, {c.x + 30.0f, c.y + 62.0f}, {0, 1}, 6.0f, k, k + 5.0f, far ? 0 : 4, seat, far);
    // The colonnades: a row of tall stone columns along each long side.
    for (float s : {-1.0f, 1.0f}) {
        const float x = c.x + s * 64.0f;
        mb.texture = sf.limestone;
        for (float z = c.y - 56.0f; z <= c.y + 56.0f; z += 7.0f)
            column(mb, {x, k, z}, 0.9f, 17.0f, kMarble, far);
        mb.box({x - 1.6f, k + 17.0f, c.y - 58.0f}, {x + 1.6f, k + 19.5f, c.y + 58.0f}, kMarble, Material::Plain);
        mb.texture = -1;
        // The modern bowl's glass-and-steel rim over them.
        mb.texture = sf.metal;
        mb.box({c.x + s * 61.0f - 1.5f, k + 26.0f, c.y - 55.0f}, {c.x + s * 61.0f + 1.5f, k + 36.0f, c.y + 55.0f}, {0.6f, 0.62f, 0.65f}, Material::Plain);
        mb.texture = -1;
    }
    if (!far)
        sign(mb, "LAKEFRONT STADIUM", {c.x, k + 8.0f, l.min.y + 2.0f}, kNorth, 2.2f);
}

} // namespace

// St. Lose's arch: a weighted catenary of stainless steel as tall as it is wide (192 m), its
// section an equilateral triangle that narrows from 16.5 m a side at the ground to 5.2 m at the
// top, standing on the levee's lawn with a walk to each leg. The curve is the real arch's
// published formula (Gateway Arch, y = 693.8597 - 68.7672 cosh(0.0100333 x), in feet; nps.gov
// "Mathematics of the Gateway Arch"), turned to metres; the arch itself is our own model.
// A sternwheel riverboat moored along the bank, after the excursion boats on the Mississippi:
// a black-and-red hull, three white decks stacked and stepped back, each with its railing, a
// pilothouse on top, twin black stacks and the red paddlewheel in its frame at the stern. Built
// along +X in its own space (so every box faces the right way), then turned to `along` and set
// at `at` on the water.
void riverboat(MeshBuilder& mb, glm::vec3 at, glm::vec2 along, float length, bool far)
{
    const size_t first = mb.vertexCount();
    const float half = length * 0.5f, beam = std::max(7.0f, length * 0.2f) * 0.5f;
    const glm::vec3 white{1.25f, 1.24f, 1.2f}, red{0.62f, 0.07f, 0.06f}, black{0.06f, 0.06f, 0.07f}, hullCol{0.12f, 0.12f, 0.13f};
    auto box = [&](float x0, float x1, float z0, float z1, float y0, float y1, glm::vec3 c, Material m) {
        mb.box({x0, y0, z0}, {x1, y1, z1}, c, m, true);
    };
    // Hull: dark, a red band at the deck edge, a raked bow.
    box(-half, half - 4.0f, -beam, beam, -1.0f, 1.2f, hullCol, Material::Metal);
    taperedBox(mb, {half - 4.0f, -beam}, {half, beam}, {half - 4.0f, -beam}, {half + 2.0f, beam}, -1.0f, 1.2f, hullCol, Material::Metal);
    box(-half - 0.05f, half - 3.9f, -beam - 0.05f, beam + 0.05f, 0.9f, 1.25f, red, Material::Plain);
    // Three decks, each a little shorter, with a red trim line under its eaves.
    struct Deck { float x0, x1, w, y0, y1; };
    const Deck decks[3] = {{-half + 1.0f, half - 5.0f, beam - 0.3f, 1.2f, 4.2f},
                           {-half + 3.0f, half - 9.0f, beam - 0.6f, 4.4f, 7.2f},
                           {-half + 8.0f, half - 15.0f, beam - 1.6f, 7.4f, 9.8f}};
    for (int d = 0; d < 3; ++d) {
        const Deck& k = decks[d];
        // The cabin is set in from the deck edge: a walk all round, under the deck above.
        box(k.x0 + 1.5f, k.x1 - 1.5f, -k.w + 1.4f, k.w - 1.4f, k.y0, k.y1 - 0.25f, white, Material::Plain);
        box(k.x0, k.x1, -k.w, k.w, k.y1 - 0.25f, k.y1, white, Material::Plain); // the deck above / the roof
        box(k.x0, k.x1, -k.w - 0.02f, k.w + 0.02f, k.y1 - 0.45f, k.y1 - 0.25f, red, Material::Plain);
        if (!far) {
            // Windows: a dark band along each side of the cabin.
            box(k.x0 + 2.0f, k.x1 - 2.0f, -k.w + 1.37f, k.w - 1.37f, k.y0 + 1.0f, k.y0 + 2.1f, glm::vec3(0.08f, 0.09f, 0.1f), Material::Glass);
            // Railing round the deck edge: a top rail and posts.
            for (float z : {-k.w + 0.05f, k.w - 0.05f}) {
                box(k.x0, k.x1, z - 0.04f, z + 0.04f, k.y0 + 1.0f, k.y0 + 1.08f, white, Material::Plain);
                for (float x = k.x0; x <= k.x1; x += 1.6f)
                    box(x - 0.04f, x + 0.04f, z - 0.04f, z + 0.04f, k.y0, k.y0 + 1.0f, white, Material::Plain);
            }
        }
    }
    // Rail round the top deck's roof, the pilothouse on it, and the stacks forward of it.
    const Deck& top = decks[2];
    box(top.x1 - 9.0f, top.x1 - 3.0f, -2.6f, 2.6f, top.y1, top.y1 + 2.8f, white, Material::Plain);
    box(top.x1 - 9.3f, top.x1 - 2.7f, -2.9f, 2.9f, top.y1 + 2.8f, top.y1 + 3.1f, red, Material::Plain);
    if (!far)
        box(top.x1 - 8.8f, top.x1 - 3.2f, -2.62f, 2.62f, top.y1 + 1.2f, top.y1 + 2.3f, glm::vec3(0.08f, 0.09f, 0.1f), Material::Glass);
    for (float z : {-2.2f, 2.2f}) {
        mb.cylinder({top.x1 + 1.0f, top.y1 - 2.0f, z}, 0.65f, 11.0f, black, Material::Metal, 10);
        mb.cylinder({top.x1 + 1.0f, top.y1 + 8.6f, z}, 0.95f, 0.5f, black, Material::Metal, 10); // the crown
    }
    // The paddlewheel at the stern: two red rims, the buckets between them, in a white frame.
    const float r = 3.8f, wx = -half - r - 0.4f, wy = 2.4f, ww = beam - 0.8f;
    const int n = far ? 8 : 16;
    for (int i = 0; i < n; ++i) {
        const float a = float(i) / float(n) * 2.0f * kPi, a1 = float(i + 1) / float(n) * 2.0f * kPi;
        const glm::vec2 p0{std::cos(a), std::sin(a)}, p1{std::cos(a1), std::sin(a1)};
        // A bucket: a board from the hub out to the rim, across the wheel's width.
        const glm::vec3 in{wx + p0.x * 0.8f, wy + p0.y * 0.8f, 0.0f}, out{wx + p0.x * r, wy + p0.y * r, 0.0f};
        const glm::vec3 t = glm::vec3(-p0.y, p0.x, 0.0f) * 0.12f;
        mb.box(glm::min(in, out) - glm::abs(t) - glm::vec3(0, 0, ww), glm::max(in, out) + glm::abs(t) + glm::vec3(0, 0, ww), red, Material::Plain, false);
        for (float z : {-ww, ww}) { // the rims
            const glm::vec3 q0{wx + p0.x * r, wy + p0.y * r, z}, q1{wx + p1.x * r, wy + p1.y * r, z};
            mb.box(glm::min(q0, q1) - glm::vec3(0.12f), glm::max(q0, q1) + glm::vec3(0.12f), red, Material::Plain, false);
        }
    }
    box(wx - 0.3f, wx + 0.3f, -ww - 0.4f, ww + 0.4f, wy - 0.3f, wy + 0.3f, black, Material::Metal); // the axle
    for (float z : {-beam + 0.3f, beam - 0.3f}) // the frame from the hull to the axle
        box(-half - 0.2f, wx + 0.3f, z - 0.25f, z + 0.25f, wy - 0.3f, wy + 0.3f, white, Material::Plain);
    // Turn into place.
    auto& v = mb.data().vertices;
    const glm::vec2 f = glm::normalize(along);
    const glm::vec3 X{f.x, 0.0f, f.y}, Z{-f.y, 0.0f, f.x};
    for (size_t i = first; i < v.size(); ++i) {
        const glm::vec3 p = v[i].position, nrm = v[i].normal;
        v[i].position = at + X * p.x + glm::vec3(0, p.y, 0) + Z * p.z;
        v[i].normal = X * nrm.x + glm::vec3(0, nrm.y, 0) + Z * nrm.z;
    }
}

void riverArch(MeshBuilder& mb, const World& w, const LandmarkPlacement& l, float k, bool far)
{
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    lawn(mb, l.min, l.max, k + 0.01f);
    mb.texture = surfaces().sidewalk;
    mb.quadXZ(l.min.x, c.y - 3.0f, l.max.x, c.y + 3.0f, k + 0.03f, glm::vec3(1.0f), redline::Material::Concrete);
    // The walk on the arch's axis, from the city side down to the river.
    mb.quadXZ(c.x - 4.0f, l.min.y, c.x + 4.0f, l.max.y, k + 0.035f, glm::vec3(1.0f), redline::Material::Concrete);
    mb.texture = -1;
    // Which way the river is, and the grand stairs down the levee to it (the real arch's grounds
    // meet the riverfront by a broad flight of steps), then a riverboat or two along the wharf.
    const RiverInfo ri = w.island().river(c);
    if (ri.halfWidth > 0.0f) {
        glm::vec2 n(-ri.direction.y, ri.direction.x);
        if (w.island().river(c + n * 20.0f).distance > ri.distance)
            n = -n; // (towards the water)
        const float edge = n.y < 0.0f ? l.min.y : l.max.y, sgn = n.y < 0.0f ? -1.0f : 1.0f;
        const float drop = std::max(0.4f, k - std::max(w.groundHeight({c.x, edge + sgn * 14.0f}), kWaterLevel + 0.4f));
        const int steps = std::max(3, int(drop / 0.16f));
        mb.texture = surfaces().concrete;
        for (int i = 0; i < steps; ++i) {
            const float z0 = edge + sgn * (14.0f * float(i) / float(steps)), z1 = edge + sgn * (14.0f * float(i + 1) / float(steps));
            const float top = k - drop * float(i + 1) / float(steps);
            mb.box({c.x - 30.0f, top - 1.5f, std::min(z0, z1)}, {c.x + 30.0f, top, std::max(z0, z1)}, glm::vec3(0.95f, 0.93f, 0.88f),
                   Material::Concrete, true);
        }
        mb.texture = -1;
        const glm::vec2 bank = c + n * (ri.distance - ri.halfWidth); // the water's edge below the stairs
        const glm::vec2 water = bank + n * 24.0f;                       // the boats' line, off the landing stages
        const glm::vec2 along = glm::normalize(ri.direction);
        // Clear of the bridges (the city's through streets: every eighth line, World::mergeTownBlocks).
        auto clear = [&](glm::vec2 p, float len) {
            for (int line = 0; line < w.blocksPerSide(); line += 8) {
                const float x = w.origin().x + float(line + 4) * w.pitch() + w.roadWidth() * 0.5f;
                const float z = w.origin().y + float(line + 4) * w.pitch() + w.roadWidth() * 0.5f;
                if (std::abs(p.x - x) < len * 0.5f + 25.0f || std::abs(p.y - z) < len * 0.5f + 25.0f)
                    return false;
            }
            return true;
        };
        // Each at its own mooring: a landing stage (a steel barge with a gangway up the bank) and
        // well apart, a boat's length and more between them.
        std::vector<std::pair<float, float>> placed; // (t along the wharf, length)
        for (float t : {-50.0f, 70.0f, -150.0f, 170.0f, -250.0f, 270.0f, -350.0f, 370.0f}) {
            if (placed.size() >= 2)
                break;
            const float len = placed.empty() ? 62.0f : 48.0f;
            bool room = true;
            for (const auto& [pt, pl] : placed)
                room = room && std::abs(pt - t) > (pl + len) * 0.5f + 45.0f;
            const glm::vec2 p = water + along * t;
            if (!room || !clear(p, len))
                continue;
            riverboat(mb, {p.x, kWaterLevel, p.y}, along, len, far); // (both bows downstream: each wheel shows)
            placed.push_back({t, len});
            // The landing stage between the boat and the bank, and the gangway up to the stairs' foot.
            const glm::vec2 stage = bank + along * t + n * 10.0f;
            const glm::vec2 a0 = stage - along * 14.0f - n * 3.0f, a1 = stage + along * 14.0f + n * 3.0f;
            mb.box({std::min(a0.x, a1.x), kWaterLevel - 0.6f, std::min(a0.y, a1.y)}, {std::max(a0.x, a1.x), kWaterLevel + 0.9f, std::max(a0.y, a1.y)},
                   glm::vec3(0.22f, 0.24f, 0.25f), Material::Metal, true);
            const glm::vec2 g0 = stage - n * 3.0f - along * 1.5f, g1 = stage - n * 13.0f + along * 1.5f;
            mb.box({std::min(g0.x, g1.x), kWaterLevel + 0.9f, std::min(g0.y, g1.y)}, {std::max(g0.x, g1.x), kWaterLevel + 1.2f, std::max(g0.y, g1.y)},
                   glm::vec3(0.4f, 0.42f, 0.43f), Material::Metal, true);
        }
    }
    constexpr float kFt = 0.3048f;
    auto curve = [](float xm) { return kFt * (693.8597f - 68.7672f * std::cosh(0.0100333f * xm / kFt)); };
    const float span = 299.2239f * kFt; // half the span at the ground: where the curve meets it
    const int steps = far ? 24 : 96;
    // Walk the centre line by arc length so the rings are even all the way up.
    std::vector<glm::vec2> line; // (x along the arch, height)
    for (int i = 0; i <= 2000; ++i) {
        const float x = -span + 2.0f * span * float(i) / 2000.0f;
        line.push_back({x, curve(x)});
    }
    std::vector<float> len(line.size(), 0.0f);
    for (size_t i = 1; i < line.size(); ++i)
        len[i] = len[i - 1] + glm::distance(line[i - 1], line[i]);
    const glm::vec3 steel{1.25f, 1.27f, 1.3f};
    std::vector<std::array<glm::vec3, 3>> rings;
    size_t j = 0;
    for (int s = 0; s <= steps; ++s) {
        const float want = len.back() * float(s) / float(steps);
        while (j + 2 < len.size() && len[j + 1] < want)
            ++j;
        const float t = std::clamp((want - len[j]) / std::max(1e-4f, len[j + 1] - len[j]), 0.0f, 1.0f);
        const glm::vec2 p = glm::mix(line[j], line[j + 1], t);
        const glm::vec2 tan = glm::normalize(line[j + 1] - line[j]);
        const glm::vec2 outN{-tan.y, tan.x}; // in the arch's plane, away from its middle (the same way all along)
        const float side = glm::mix(16.5f, 5.2f, glm::clamp(p.y / 192.0f, 0.0f, 1.0f));
        // Equilateral: one corner out of the arch's plane each way (south and north), the third
        // pointing away from the arch's middle, so each leg shows a flat face inside.
        const float r = side / std::sqrt(3.0f); // centre to a corner
        const glm::vec3 at{c.x + p.x, k + std::max(0.0f, p.y), c.y};
        const glm::vec3 o{outN.x, outN.y, 0.0f};
        rings.push_back({at + o * r, at - o * (r * 0.5f) + glm::vec3(0, 0, side * 0.5f), at - o * (r * 0.5f) - glm::vec3(0, 0, side * 0.5f)});
    }
    // Brushed stainless: each of the three faces one smooth sheet up the whole curve (its normal
    // turns with the ring, so the reflection runs on unbroken instead of in a band per ring), a
    // little rough (uv.x: the metal's roughness) so it holds a soft sheen, not a mirror.
    mb.texture = -1;
    for (int f = 0; f < 3; ++f) {
        const int g = (f + 1) % 3;
        uint32_t prevA = 0, prevB = 0;
        for (size_t s = 0; s < rings.size(); ++s) {
            const glm::vec3 a = rings[s][size_t(f)], b = rings[s][size_t(g)];
            const glm::vec3 mid = (rings[s][0] + rings[s][1] + rings[s][2]) / 3.0f;
            const glm::vec3 n = glm::normalize((a + b) * 0.5f - mid);
            redline::Vertex v{};
            v.normal = n;
            v.color = steel;
            v.material = float(redline::Material::Metal);
            v.uv = {0.38f, 0.0f};
            v.layer = -1.0f;
            v.position = a;
            const uint32_t ia = mb.vertex(v);
            v.position = b;
            const uint32_t ib = mb.vertex(v);
            if (s > 0) {
                mb.addTriangle(prevA, ia, ib);
                mb.addTriangle(prevA, ib, prevB);
            }
            prevA = ia;
            prevB = ib;
        }
    }
    if (far)
        return;
    for (int i = 0; i < 14; ++i) {
        const float x = l.min.x + 8.0f + (l.max.x - l.min.x - 16.0f) * float(i) / 13.0f;
        if (std::abs(x - c.x) > span + 10.0f || std::abs(x - c.x) < span - 25.0f)
            parkTree(mb, {x, k, c.y + ((i & 1) ? 16.0f : -16.0f)}, hashOf(1965, i), far);
    }
}

// St. Lose's old courthouse: a Greek Revival cross of four wings round a rotunda, cream-painted
// walls, a six-column portico at the end of each wing, and over the middle a drum ringed with
// columns under a dark iron dome and a lantern, 58 m to the top (after the Old Courthouse in
// St. Louis, 1839-1862: nps.gov/jeff, its dome raised in the 1860s; our own model).
void oldCourthouse(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    lawn(mb, l.min + glm::vec2(3.0f), l.max - glm::vec2(3.0f), k + 0.02f);
    const glm::vec3 cream{1.35f, 1.28f, 1.1f}, iron{0.16f, 0.21f, 0.2f}, roof{0.33f, 0.35f, 0.36f};
    const float wing = 23.0f, half = 9.0f, wallTop = k + 17.0f;
    mb.texture = surfaces().limestone;
    mb.box({c.x - wing, k, c.y - half}, {c.x + wing, wallTop, c.y + half}, cream, Material::Facade);
    mb.box({c.x - half, k, c.y - wing}, {c.x + half, wallTop, c.y + wing}, cream, Material::Facade);
    mb.box({c.x - 12.0f, k, c.y - 12.0f}, {c.x + 12.0f, wallTop + 1.0f, c.y + 12.0f}, cream, Material::Facade);
    mb.box({c.x - wing - 0.5f, wallTop, c.y - half - 0.5f}, {c.x + wing + 0.5f, wallTop + 1.2f, c.y + half + 0.5f}, cream * 1.05f, Material::Plain);
    mb.box({c.x - half - 0.5f, wallTop, c.y - wing - 0.5f}, {c.x + half + 0.5f, wallTop + 1.2f, c.y + wing + 0.5f}, cream * 1.05f, Material::Plain);
    mb.texture = -1;
    // Low pitched roofs on the wings, a portico of six columns and a pediment at each end.
    const glm::vec3 dirs[4] = {kNorth, kSouth, kEast, kWest};
    for (const glm::vec3& d : dirs) {
        const glm::vec3 r = glm::normalize(glm::cross(glm::vec3(0, 1, 0), d));
        const glm::vec3 end = glm::vec3(c.x, wallTop + 1.2f, c.y) + d * wing;
        pediment(mb, end - r * (half + 0.5f), end + r * (half + 0.5f), 4.0f, wing - 12.0f, d, roof);
        const glm::vec3 porch = glm::vec3(c.x, k, c.y) + d * (wing + 5.0f);
        mb.texture = surfaces().limestone;
        mb.box(glm::min(porch - r * (half + 1.0f) - d * 5.0f, porch + r * (half + 1.0f) + d * 1.0f) + glm::vec3(0, 0, 0),
               glm::max(porch - r * (half + 1.0f) - d * 5.0f, porch + r * (half + 1.0f) + d * 1.0f) + glm::vec3(0, 1.2f, 0), cream, Material::Plain);
        mb.texture = -1;
        for (int i = 0; i < 6; ++i)
            column(mb, porch + glm::vec3(0, 1.2f, 0) + r * (-half + 1.2f + float(i) * (2.0f * half - 2.4f) / 5.0f), 0.75f, wallTop - k - 1.2f, cream, far);
        const glm::vec3 top = porch + glm::vec3(0, wallTop - k, 0);
        mb.box(glm::min(top - r * (half + 0.6f) - d * 5.0f, top + r * (half + 0.6f) + d * 0.8f),
               glm::max(top - r * (half + 0.6f) - d * 5.0f, top + r * (half + 0.6f) + d * 0.8f) + glm::vec3(0, 1.2f, 0), cream, Material::Plain);
        pediment(mb, top + glm::vec3(0, 1.2f, 0) - r * (half + 0.6f) + d * 0.8f, top + glm::vec3(0, 1.2f, 0) + r * (half + 0.6f) + d * 0.8f, 4.0f,
                 5.8f, d, cream);
        if (!far)
            for (int i = -1; i <= 1; ++i)
                for (int f = 0; f < 2; ++f) { // tall windows either side of each wing
                    for (float sd : {-1.0f, 1.0f}) {
                        const glm::vec3 p = glm::vec3(c.x, k + 2.5f + float(f) * 7.0f, c.y) + d * (15.0f + float(i) * 3.2f) + r * sd * (half + 0.03f);
                        const glm::vec3 o = r * sd;
                        glm::vec3 q[4] = {p - d * 0.8f, p + d * 0.8f, p + d * 0.8f + glm::vec3(0, 4.5f, 0), p - d * 0.8f + glm::vec3(0, 4.5f, 0)};
                        if (glm::dot(glm::cross(q[1] - q[0], q[2] - q[0]), o) < 0.0f)
                            std::swap(q[1], q[3]);
                        mb.quad(q[0], q[1], q[2], q[3], {0.06f, 0.07f, 0.08f}, Material::Glass);
                    }
                }
    }
    // The drum, its ring of columns, the dome and the lantern.
    const glm::vec3 base{c.x, wallTop + 1.0f, c.y};
    mb.texture = surfaces().limestone;
    mb.cylinder(base, 10.5f, 13.0f, cream, Material::Facade, far ? 12 : 32);
    mb.texture = -1;
    for (int i = 0; i < (far ? 8 : 20); ++i) {
        const float a = float(i) / float(far ? 8 : 20) * 2.0f * kPi;
        column(mb, base + glm::vec3(std::cos(a) * 11.6f, 0.0f, std::sin(a) * 11.6f), 0.5f, 12.0f, cream, far);
    }
    mb.cylinder(base + glm::vec3(0, 12.0f, 0), 12.4f, 1.6f, cream, Material::Plain, far ? 12 : 32);
    mb.cylinder(base + glm::vec3(0, 13.6f, 0), 10.8f, 3.0f, iron, Material::Metal, far ? 12 : 32);
    mb.ellipsoid(base + glm::vec3(0, 16.6f, 0), {10.8f, 13.0f, 10.8f}, iron, Material::Metal, far ? 12 : 32, far ? 8 : 18);
    const glm::vec3 lantern = base + glm::vec3(0, 29.4f, 0);
    mb.cylinder(lantern, 2.6f, 5.0f, cream, Material::Plain, 12);
    mb.ellipsoid(lantern + glm::vec3(0, 5.0f, 0), {2.8f, 2.4f, 2.8f}, iron, Material::Metal, 12, 8);
    mb.cylinder(lantern + glm::vec3(0, 7.2f, 0), 0.15f, 2.0f, {0.8f, 0.65f, 0.25f}, Material::Metal, 6);
}

// --- Debtroit (S6 D3). Real kinds of building at their real sizes and materials (reference
// board: Debtroit reference board doc), our own names, no signs or logos of the real ones. ---

// Harbor Center: a ring of glass towers on the waterfront, after the Renaissance Center (1977):
// a 73-floor cylinder 57 m across and 222 m to the roof, four 39-floor towers of 159 m round it,
// all on a five-floor podium (31 m) with a glass winter garden opening onto the water.
// A paved car park: stall lines in rows, a light pole per row. Rows run along x.
void carPark(MeshBuilder& mb, glm::vec2 lo, glm::vec2 hi, float k, bool far)
{
    mb.texture = surfaces().asphalt;
    mb.quadXZ(lo.x, lo.y, hi.x, hi.y, k + 0.02f, glm::vec3(0.42f), Material::Asphalt);
    mb.texture = -1;
    if (far)
        return;
    const glm::vec3 paint{0.92f, 0.9f, 0.82f}, pole{0.3f, 0.31f, 0.32f};
    // Two rows of stalls back to back per 16 m (5 m stalls, 6 m aisle).
    for (float z = lo.y + 1.0f; z + 10.0f <= hi.y - 1.0f; z += 16.0f) {
        for (float x = lo.x + 1.0f; x <= hi.x - 1.0f; x += 2.6f)
            mb.quadXZ(x - 0.06f, z, x + 0.06f, z + 10.0f, k + 0.03f, paint, Material::Plain);
        mb.quadXZ(lo.x + 1.0f, z + 4.94f, hi.x - 1.0f, z + 5.06f, k + 0.03f, paint, Material::Plain);
        const float px = (lo.x + hi.x) * 0.5f;
        mb.cylinder({px, k, z + 5.0f}, 0.1f, 8.0f, pole, Material::Metal, 6, false, true);
        mb.box({px - 0.9f, k + 7.8f, z + 4.8f}, {px + 0.9f, k + 8.0f, z + 5.2f}, glm::vec3(1.3f), Material::Emissive);
    }
}

// A paved walk with granite kerbs, `w` wide, from a to b.
void walkway(MeshBuilder& mb, glm::vec2 a, glm::vec2 b, float w, float k)
{
    const glm::vec2 d = glm::normalize(b - a), n(-d.y, d.x);
    mb.texture = surfaces().sidewalk;
    auto P = [&](glm::vec2 p) { return glm::vec3(p.x, k + 0.06f, p.y); };
    mb.quad(P(a - n * w * 0.5f), P(a + n * w * 0.5f), P(b + n * w * 0.5f), P(b - n * w * 0.5f), glm::vec3(1.0f), Material::Concrete);
    mb.quad(P(b - n * w * 0.5f), P(b + n * w * 0.5f), P(a + n * w * 0.5f), P(a - n * w * 0.5f), glm::vec3(1.0f), Material::Concrete);
    mb.texture = -1;
}

// Circus Park (Debtroit): the half-round park at the head of downtown, cut in two by Main Line
// Avenue like the real Grand Circus Park by Woodward. Each half is its own landmark: lawns inside
// the arc, a ring walk and walks out along the avenues' lines, a ring of shade trees at the rim,
// and a fountain in each half (a classical bowl on a column to the west, a low granite basin with
// a tall jet to the east, after the real park's two memorial fountains), benches and lamps.
void circusPark(MeshBuilder& mb, const World& w, const LandmarkPlacement& l, float k, bool far)
{
    plaza(mb, l.min, l.max, k);
    const glm::vec2 o = w.circusPark();
    const float R = World::kCircusRadius - 6.0f;
    const bool west = (l.min.x + l.max.x) * 0.5f < o.x;
    const glm::vec2 mid = (l.min + l.max) * 0.5f;
    const glm::vec2 fountain = glm::mix(mid, glm::vec2(o.x, l.max.y), 0.3f);
    // Walks: a ring, two lines out along the avenues' bearings, and one from the fountain to the
    // avenue corner.
    const float bearings[2] = {glm::radians(west ? -42.0f : 42.0f), glm::radians(west ? -78.0f : 78.0f)};
    auto onWalk = [&](glm::vec2 p) {
        const float r = glm::distance(p, o);
        if (std::abs(r - 100.0f) < 2.5f || glm::distance(p, fountain) < 16.0f)
            return true;
        for (float b : bearings) {
            const glm::vec2 d(std::sin(b), -std::cos(b));
            const float t = glm::dot(p - o, d);
            if (t > 0.0f && std::abs(d.x * (p.y - o.y) - d.y * (p.x - o.x)) < 2.0f)
                return true;
        }
        const glm::vec2 corner(o.x, l.max.y);
        const glm::vec2 e = glm::normalize(fountain - corner);
        const float t = glm::dot(p - corner, e);
        return t > 0.0f && t < glm::distance(fountain, corner) && std::abs(e.x * (p.y - corner.y) - e.y * (p.x - corner.x)) < 1.6f;
    };
    // Lawn over the whole of it, then the walks laid on top, smooth: the rim walk tracing the
    // half circle, the ring walk, the walks out along the avenues and to the corner, and the
    // fountain's round plaza.
    lawn(mb, l.min + glm::vec2(3.0f), l.max - glm::vec2(3.0f), k + 0.03f);
    (void)onWalk;
    mb.texture = surfaces().sidewalk;
    auto clip = [&](glm::vec2 p) { return glm::clamp(p, l.min + glm::vec2(3.0f), l.max - glm::vec2(3.0f)); };
    auto ring = [&](float r0, float r1) {
        const int n = far ? 24 : 96;
        for (int i = 0; i < n; ++i) {
            const float a0 = 6.2831853f * float(i) / float(n), a1 = 6.2831853f * float(i + 1) / float(n);
            const glm::vec2 d0(std::cos(a0), std::sin(a0)), d1(std::cos(a1), std::sin(a1));
            const glm::vec2 m = o + (d0 + d1) * 0.5f * (r0 + r1) * 0.5f;
            if (m.x < l.min.x + 3.0f || m.x > l.max.x - 3.0f || m.y < l.min.y + 3.0f || m.y > l.max.y - 3.0f)
                continue;
            const glm::vec3 q[4] = {{clip(o + d0 * r0).x, k + 0.06f, clip(o + d0 * r0).y}, {clip(o + d0 * r1).x, k + 0.06f, clip(o + d0 * r1).y},
                                    {clip(o + d1 * r1).x, k + 0.06f, clip(o + d1 * r1).y}, {clip(o + d1 * r0).x, k + 0.06f, clip(o + d1 * r0).y}};
            mb.quad(q[0], q[1], q[2], q[3], glm::vec3(1.0f), Material::Concrete);
            mb.quad(q[3], q[2], q[1], q[0], glm::vec3(1.0f), Material::Concrete);
        }
    };
    ring(R - 2.5f, R + 2.5f);
    ring(97.5f, 102.5f);
    mb.texture = -1;
    for (float b : bearings) {
        const glm::vec2 d(std::sin(b), -std::cos(b));
        // From the ring walk out to where the line leaves the park.
        float t1 = 102.0f;
        while (t1 < 400.0f) {
            const glm::vec2 q = o + d * (t1 + 1.0f);
            if (q.x < l.min.x + 3.0f || q.x > l.max.x - 3.0f || q.y < l.min.y + 3.0f || q.y > l.max.y - 3.0f)
                break;
            t1 += 1.0f;
        }
        walkway(mb, o + d * 20.0f, o + d * t1, 4.0f, k);
    }
    walkway(mb, glm::vec2(o.x + (west ? -3.0f : 3.0f), l.max.y - 3.0f), fountain, 3.2f, k);
    mb.texture = surfaces().sidewalk;
    mb.cylinder({fountain.x, k + 0.02f, fountain.y}, 16.0f, 0.05f, glm::vec3(1.0f), Material::Concrete, far ? 16 : 40, false, true);
    mb.texture = -1;
    // Shade trees round the rim and along the ring walk.
    int i = 0;
    for (const float r : {R - 8.0f, 112.0f, 86.0f})
        for (float a = 0.0f; a < 6.2831853f; a += (r > 120.0f ? 13.0f : 17.0f) / r) {
            const glm::vec2 p = o + glm::vec2(std::cos(a), std::sin(a)) * r;
            ++i;
            if (p.x < l.min.x + 5.0f || p.x > l.max.x - 5.0f || p.y < l.min.y + 5.0f || p.y > l.max.y - 5.0f ||
                glm::distance(p, fountain) < 22.0f || (r < 120.0f && (hashOf(77, i) & 3) == 0))
                continue;
            parkTree(mb, {p.x, k, p.y}, hashOf(1806, i), far);
        }
    // Groves in the corners outside the arc.
    for (int g = 0; g < 40; ++g) {
        const glm::vec2 p{l.min.x + 6.0f + float(hashOf(1807, g) % 1000) / 1000.0f * (l.max.x - l.min.x - 12.0f),
                          l.min.y + 6.0f + float(hashOf(1808, g) % 1000) / 1000.0f * (l.max.y - l.min.y - 12.0f)};
        if (glm::distance(p, o) > R + 7.0f)
            parkTree(mb, {p.x, k, p.y}, hashOf(1809, g), far);
    }
    // The fountain.
    const glm::vec3 base{fountain.x, k, fountain.y};
    const glm::vec3 granite{0.62f, 0.58f, 0.56f}, stone{1.3f, 1.25f, 1.12f}, bronze{0.32f, 0.36f, 0.3f};
    mb.texture = west ? surfaces().limestone : surfaces().concreteWall;
    if (west) {
        mb.cylinder(base, 9.0f, 0.7f, stone, Material::Plain, 32, false, true);
        mb.texture = -1;
        mb.cylinder(base + glm::vec3(0, 0.5f, 0), 8.6f, 0.01f, glm::vec3(1.0f), Material::Water, 32, false, true);
        mb.texture = surfaces().limestone;
        mb.cylinder(base, 0.9f, 3.2f, stone, Material::Plain, 16, false, false);
        mb.cylinder(base + glm::vec3(0, 3.2f, 0), 3.2f, 0.45f, stone, Material::Plain, 24, true, true);
        mb.texture = -1;
        if (!far)
            mb.cylinder(base + glm::vec3(0, 3.65f, 0), 2.9f, 0.01f, glm::vec3(1.0f), Material::Water, 24, false, true);
        // A bronze figure on a plinth behind the bowl, facing the avenue.
        const glm::vec3 back = base + glm::vec3(0, 0, -11.5f);
        mb.texture = surfaces().concreteWall;
        mb.box(back + glm::vec3(-2.2f, 0, -1.2f), back + glm::vec3(2.2f, 2.6f, 1.2f), granite, Material::Plain);
        mb.texture = -1;
        mb.ellipsoid(back + glm::vec3(0, 3.6f, 0), {0.5f, 1.1f, 0.4f}, bronze, Material::Metal, 10, 8);
        mb.ellipsoid(back + glm::vec3(0, 4.9f, 0), {0.22f, 0.26f, 0.22f}, bronze, Material::Metal, 8, 6);
    } else {
        mb.cylinder(base, 11.0f, 0.55f, granite, Material::Plain, 36, false, true);
        mb.texture = -1;
        mb.cylinder(base + glm::vec3(0, 0.42f, 0), 10.6f, 0.01f, glm::vec3(1.0f), Material::Water, 36, false, true);
        mb.texture = surfaces().concreteWall;
        mb.box(base + glm::vec3(-1.0f, 0, -1.0f), base + glm::vec3(1.0f, 1.2f, 1.0f), granite, Material::Plain);
        mb.texture = -1;
        if (!far) // the jet
            mb.cylinder(base + glm::vec3(0, 1.2f, 0), 0.18f, 7.5f, glm::vec3(1.0f), Material::Water, 8, false, true);
    }
    mb.texture = -1;
    if (far)
        return;
    // Benches facing the fountain and lamps round the ring walk.
    const glm::vec3 wood{0.45f, 0.3f, 0.18f}, iron{0.08f, 0.09f, 0.09f};
    for (int b = 0; b < 8; ++b) {
        const float a = 6.2831853f * (float(b) + 0.5f) / 8.0f;
        const glm::vec2 d(std::cos(a), std::sin(a)), at = fountain + d * 19.0f, side(-d.y, d.x);
        if (glm::distance(at, o) > R - 4.0f)
            continue;
        const glm::vec2 p0 = at - side * 0.9f, p1 = at + side * 0.9f;
        mb.box({std::min(p0.x, p1.x) - 0.25f, k + 0.42f, std::min(p0.y, p1.y) - 0.25f},
               {std::max(p0.x, p1.x) + 0.25f, k + 0.48f, std::max(p0.y, p1.y) + 0.25f}, wood, Material::Plain);
        mb.box({at.x - 0.08f, k, at.y - 0.08f}, {at.x + 0.08f, k + 0.42f, at.y + 0.08f}, iron, Material::Metal);
    }
    for (float a = 0.0f; a < 6.2831853f; a += 24.0f / 100.0f) {
        const glm::vec2 p = o + glm::vec2(std::cos(a), std::sin(a)) * 103.5f;
        if (p.x < l.min.x + 3.0f || p.x > l.max.x - 3.0f || p.y < l.min.y + 3.0f || p.y > l.max.y - 3.0f)
            continue;
        mb.cylinder({p.x, k, p.y}, 0.07f, 3.8f, iron, Material::Metal, 6, false, true);
        mb.ellipsoid({p.x, k + 4.0f, p.y}, {0.22f, 0.28f, 0.22f}, glm::vec3(1.6f, 1.5f, 1.2f), Material::Emissive, 8, 6);
    }
}

// A tall arched window (Material::Window) in a wall facing `n` (+-x or +-z): a rectangle with a
// half-round head, its foot at y0.
void archWindow(MeshBuilder& mb, glm::vec2 at, glm::vec2 n, float y0, float w, float h, int segs = 10)
{
    const glm::vec2 a(-n.y, n.x);
    const glm::vec2 c = at + n * 0.06f;
    auto P = [&](float u, float y) { return glm::vec3(c.x + a.x * u, y, c.y + a.y * u); };
    const glm::vec3 glass(0.55f, 0.62f, 0.66f);
    const float r = w * 0.5f, spring = y0 + h - r;
    glm::vec3 q[4] = {P(-r, y0), P(r, y0), P(r, spring), P(-r, spring)};
    const glm::vec3 nn(n.x, 0.0f, n.y);
    if (glm::dot(glm::cross(q[1] - q[0], q[2] - q[0]), nn) < 0.0f)
        std::swap(q[1], q[3]);
    mb.quad(q[0], q[1], q[2], q[3], glass, Material::Window);
    for (int i = 0; i < segs; ++i) {
        const float t0 = 3.14159265f * float(i) / float(segs), t1 = 3.14159265f * float(i + 1) / float(segs);
        glm::vec3 t[3] = {P(0, spring), P(r * std::cos(t0), spring + r * std::sin(t0)), P(r * std::cos(t1), spring + r * std::sin(t1))};
        if (glm::dot(glm::cross(t[1] - t[0], t[2] - t[0]), nn) < 0.0f)
            std::swap(t[1], t[2]);
        mb.triangle(t[0], t[1], t[2], glass, Material::Window);
    }
}

// Central Station (Debtroit), after the reference board's 1913 Beaux-Arts station: an office
// tower of 18 storeys, its ends standing forward as pavilions, its windows set back between stone
// piers, under a deep cornice and an attic stepped back; before it the waiting hall of pale stone,
// three great arched windows of glass and iron between paired columns; lower wings either side;
// a park with walks and trees in front and a car park beside it.
void centralStation(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    const glm::vec3 stone{1.32f, 1.25f, 1.1f}, brick{1.12f, 0.98f, 0.8f}, roof{0.25f, 0.26f, 0.27f}, dark{0.16f, 0.15f, 0.14f};
    // The park in front (south): lawn quarters cut by walks, trees round it.
    const float parkZ0 = c.y + 38.0f, parkZ1 = l.max.y - 4.0f;
    lawn(mb, {l.min.x + 4.0f, parkZ0}, {l.max.x - 4.0f, parkZ1}, k + 0.02f);
    walkway(mb, {c.x, parkZ0}, {c.x, parkZ1}, 6.0f, k);
    walkway(mb, {l.min.x + 4.0f, parkZ1 - 1.5f}, {c.x, parkZ0 + 3.0f}, 3.0f, k);
    walkway(mb, {l.max.x - 4.0f, parkZ1 - 1.5f}, {c.x, parkZ0 + 3.0f}, 3.0f, k);
    for (int i = 0; i < 12; ++i) {
        const float x = l.min.x + 10.0f + float(i) * (l.max.x - l.min.x - 20.0f) / 11.0f;
        if (std::abs(x - c.x) > 6.0f)
            parkTree(mb, {x, k, parkZ1 - 5.0f}, hashOf(1913, i), far);
    }
    // The car park to the west of the station, the drive and taxi rank before the hall.
    carPark(mb, {l.min.x + 4.0f, l.min.y + 4.0f}, {c.x - 52.0f, c.y + 34.0f}, k, far);
    mb.texture = surfaces().asphalt;
    mb.quadXZ(c.x - 48.0f, c.y + 31.0f, c.x + 48.0f, parkZ0, k + 0.02f, glm::vec3(0.4f), Material::Asphalt);
    mb.texture = -1;

    // The waiting hall: 70 x 28 m, 24 m high, with a deep entablature and attic.
    const float hx = 35.0f, z0 = c.y + 2.0f, z1 = c.y + 30.0f;
    mb.texture = surfaces().limestone;
    mb.box({c.x - hx, k, z0}, {c.x + hx, k + 1.4f, z1 + 1.2f}, stone * 0.92f, Material::Plain); // plinth
    // The hall's body stands back 1.2 m; its front wall is piers between the arch openings and
    // spandrels over them, so the arches are real openings onto the glass.
    mb.box({c.x - hx, k, z0}, {c.x + hx, k + 24.0f, z1 - 1.2f}, stone, Material::Plain);
    {
        const float zf = z1 - 1.2f;
        const float piers[5][2] = {{-hx, -23.5f}, {-12.5f, -5.5f}, {5.5f, 12.5f}, {23.5f, hx}, {0, 0}};
        for (int i = 0; i < 4; ++i)
            mb.box({c.x + piers[i][0], k, zf}, {c.x + piers[i][1], k + 24.0f, z1}, stone, Material::Plain);
        for (int i = 0; i < 3; ++i) {
            const float x = c.x - 18.0f + float(i) * 18.0f, spring = k + 2.4f + 17.0f - 5.5f;
            mb.box({x - 5.5f, k + 19.4f, zf}, {x + 5.5f, k + 24.0f, z1}, stone, Material::Plain); // over the crown
            // The spandrels: stepped to follow the arch's curve.
            for (int st = 0; st < 6; ++st) {
                const float y0 = spring + 5.5f * float(st) / 6.0f, y1 = spring + 5.5f * float(st + 1) / 6.0f;
                const float half = 5.5f * std::sqrt(std::max(0.0f, 1.0f - std::pow(float(st + 1) / 6.0f, 2.0f)));
                for (const float sg : {-1.0f, 1.0f})
                    mb.box({std::min(x + sg * half, x + sg * 5.5f), y0, zf}, {std::max(x + sg * half, x + sg * 5.5f), y1, z1}, stone, Material::Plain);
            }
            // The sill under each opening.
            mb.box({x - 5.5f, k, zf}, {x + 5.5f, k + 2.4f, z1}, stone * 0.95f, Material::Plain);
        }
    }
    mb.box({c.x - hx - 0.8f, k + 20.6f, z0 - 0.8f}, {c.x + hx + 0.8f, k + 22.6f, z1 + 3.2f}, stone * 1.04f, Material::Plain); // entablature
    mb.box({c.x - hx - 1.2f, k + 22.6f, z0 - 1.2f}, {c.x + hx + 1.2f, k + 23.4f, z1 + 3.6f}, stone * 1.06f, Material::Plain); // cornice
    mb.box({c.x - hx + 1.0f, k + 23.4f, z0 + 1.0f}, {c.x + hx - 1.0f, k + 27.0f, z1 + 0.5f}, stone, Material::Plain); // attic
    // Paired columns on pedestals between and beside the arches, standing 2.8 m proud.
    for (int i = 0; i < 4; ++i) {
        const float x = c.x - 27.0f + float(i) * 18.0f;
        mb.box({x - 3.0f, k, z1}, {x + 3.0f, k + 2.2f, z1 + 3.0f}, stone * 0.95f, Material::Plain);
        for (const float dx : {-1.5f, 1.5f}) {
            mb.cylinder({x + dx, k + 2.2f, z1 + 1.5f}, 0.78f, 17.4f, stone * 1.05f, Material::Plain, far ? 6 : 14);
            if (!far)
                mb.box({x + dx - 1.0f, k + 19.6f, z1 + 0.5f}, {x + dx + 1.0f, k + 20.6f, z1 + 2.5f}, stone * 1.08f, Material::Plain); // capital
        }
    }
    mb.texture = -1;
    // The three arches: recessed 1.2 m into the wall, glass in an iron grid.
    for (int i = 0; i < 3; ++i) {
        const float x = c.x - 18.0f + float(i) * 18.0f;
        archWindow(mb, {x, z1 - 1.2f}, {0.0f, 1.0f}, k + 2.4f, 11.0f, 17.0f, far ? 4 : 12);
        if (!far) {
            // Mullions and transoms of iron over the glass.
            for (float u = -4.4f; u <= 4.41f; u += 2.2f) {
                const float r = 5.5f, top = k + 2.4f + 17.0f - r + std::sqrt(std::max(0.0f, r * r - u * u));
                mb.box({x + u - 0.07f, k + 2.4f, z1 - 1.12f}, {x + u + 0.07f, top, z1 - 1.0f}, dark, Material::Metal);
            }
            for (float y = k + 5.4f; y < k + 2.4f + 17.0f - 5.5f; y += 3.0f)
                mb.box({x - 5.5f, y - 0.07f, z1 - 1.12f}, {x + 5.5f, y + 0.07f, z1 - 1.0f}, dark, Material::Metal);
            mb.box({x - 5.5f, k + 13.9f - 0.12f, z1 - 1.12f}, {x + 5.5f, k + 13.9f + 0.12f, z1 - 0.98f}, dark, Material::Metal); // springing bar
            // The doors under it, bronze, and a lamp each side.
            mb.box({x - 3.0f, k + 0.0f, z1 - 0.9f}, {x + 3.0f, k + 4.2f, z1 - 0.8f}, {0.28f, 0.2f, 0.12f}, Material::Metal);
            for (const float s : {-4.6f, 4.6f})
                mb.ellipsoid({x + s, k + 4.6f, z1 + 0.3f}, {0.35f, 0.5f, 0.35f}, glm::vec3(1.6f, 1.45f, 1.1f), Material::Emissive, 8, 6);
        }
    }
    // Side arches along the hall's ends.
    for (const float s : {-1.0f, 1.0f})
        for (int i = 0; i < 2; ++i)
            archWindow(mb, {c.x + s * hx, z0 + 8.0f + float(i) * 12.0f}, {s, 0.0f}, k + 5.0f, 6.0f, 12.0f, far ? 4 : 8);
    // The wings either side: four storeys of brick over a stone ground floor.
    for (const float s : {-1.0f, 1.0f}) {
        const float xa = c.x + s * hx, xb = c.x + s * (hx + 16.0f);
        mb.texture = surfaces().limestone;
        mb.box({std::min(xa, xb), k, z0 - 4.0f}, {std::max(xa, xb), k + 5.0f, z1 - 4.0f}, stone, Material::Facade);
        mb.texture = surfaces().limestone;
        mb.box({std::min(xa, xb), k + 5.0f, z0 - 4.0f}, {std::max(xa, xb), k + 17.0f, z1 - 4.0f}, brick, Material::Facade);
        mb.texture = surfaces().limestone;
        mb.box({std::min(xa, xb) - 0.6f, k + 17.0f, z0 - 4.6f}, {std::max(xa, xb) + 0.6f, k + 18.2f, z1 - 3.4f}, stone * 1.04f, Material::Plain);
    }
    // The office tower behind: 18 storeys, 76 x 22 m; its end bays stand 1.5 m forward.
    const float tz0 = c.y - 24.0f, tz1 = c.y + 2.0f, tx = 38.0f;
    mb.texture = surfaces().limestone;
    mb.box({c.x - tx, k, tz0}, {c.x + tx, k + 12.0f, tz1}, stone, Material::Facade);
    mb.texture = surfaces().limestone;
    mb.box({c.x - tx + 1.0f, k + 12.0f, tz0 + 1.0f}, {c.x + tx - 1.0f, k + 60.0f, tz1 - 1.0f}, brick, Material::Facade); // (recessed)
    for (const float s : {-1.0f, 1.0f}) // the end pavilions
        mb.box({std::min(c.x + s * tx, c.x + s * (tx - 11.0f)) - 0.5f, k + 12.0f, tz0 - 0.5f},
               {std::max(c.x + s * tx, c.x + s * (tx - 11.0f)) + 0.5f, k + 60.0f, tz1 + 0.5f}, brick * 1.02f, Material::Facade);
    // Stone piers between the window bays, standing proud of the recessed brick.
    mb.texture = surfaces().limestone;
    if (!far)
        for (float x = c.x - tx + 11.0f; x <= c.x + tx - 11.0f + 0.01f; x += 4.5f)
            for (const float z : {tz0 + 1.0f, tz1 - 1.0f}) {
                const float out = z < c.y - 10.0f ? -0.6f : 0.6f;
                mb.box({x - 0.45f, k + 12.0f, std::min(z, z + out)}, {x + 0.45f, k + 60.0f, std::max(z, z + out)}, stone * 0.98f, Material::Plain);
            }
    // Bands at the 4th and 16th floors, the deep cornice, then the attic stepped back.
    for (const float y : {k + 12.0f, k + 52.0f})
        mb.box({c.x - tx - 0.8f, y, tz0 - 0.8f}, {c.x + tx + 0.8f, y + 0.9f, tz1 + 0.8f}, stone * 1.04f, Material::Plain);
    mb.box({c.x - tx, k + 60.0f, tz0}, {c.x + tx, k + 64.0f, tz1}, stone, Material::Facade);
    mb.box({c.x - tx - 0.6f, k + 62.6f, tz0 - 0.6f}, {c.x + tx + 0.6f, k + 63.4f, tz1 + 0.6f}, stone * 1.02f, Material::Plain); // dentil band
    mb.box({c.x - tx - 1.6f, k + 63.4f, tz0 - 1.6f}, {c.x + tx + 1.6f, k + 65.8f, tz1 + 1.6f}, stone * 1.06f, Material::Plain);
    mb.box({c.x - tx + 3.0f, k + 65.8f, tz0 + 3.0f}, {c.x + tx - 3.0f, k + 69.0f, tz1 - 3.0f}, stone, Material::Facade);
    mb.box({c.x - tx + 2.6f, k + 69.0f, tz0 + 2.6f}, {c.x + tx - 2.6f, k + 69.6f, tz1 - 2.6f}, stone * 1.04f, Material::Plain);
    mb.texture = surfaces().roofGravel;
    mb.box({c.x - tx + 3.2f, k + 69.6f, tz0 + 3.2f}, {c.x + tx - 3.2f, k + 70.0f, tz1 - 3.2f}, roof, Material::Plain);
    // A train shed behind it, low and long, over the platforms.
    mb.texture = surfaces().metal;
    for (int i = 0; i < 4; ++i) {
        const float x0 = c.x - 34.0f + float(i) * 17.0f;
        mb.box({x0, k + 7.0f, l.min.y + 6.0f}, {x0 + 15.0f, k + 7.6f, tz0}, {0.3f, 0.32f, 0.33f}, Material::Metal);
        if (!far)
            for (float z = l.min.y + 8.0f; z < tz0; z += 12.0f)
                for (const float x : {x0 + 1.0f, x0 + 14.0f})
                    mb.box({x - 0.2f, k, z - 0.2f}, {x + 0.2f, k + 7.0f, z + 0.2f}, {0.2f, 0.22f, 0.22f}, Material::Metal);
    }
    mb.texture = -1;
}

// The Market Sheds (Debtroit), after the reference board's open-air market of 1891 onward: rows
// of long open sheds on steel posts under pitched roofs, each gable end painted its own colour
// with its number, market stalls under them and a brick market hall along the street.
const glm::vec3 kPalletish{0.5f, 0.38f, 0.25f};

void marketSheds(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    const glm::vec3 kColours[] = {{0.62f, 0.14f, 0.12f}, {0.16f, 0.36f, 0.22f}, {0.78f, 0.58f, 0.18f}, {0.2f, 0.3f, 0.5f}};
    const glm::vec3 steel{0.16f, 0.17f, 0.17f}, roofCol{0.62f, 0.64f, 0.6f}, canvas[3] = {{0.85f, 0.82f, 0.74f}, {0.7f, 0.2f, 0.18f}, {0.25f, 0.45f, 0.3f}};
    const float len = std::min(120.0f, (l.max.y - l.min.y) - 40.0f), wide = 22.0f, gap = 16.0f;
    const int sheds = std::max(1, int((l.max.x - l.min.x - 20.0f) / (wide + gap)));
    const float x0 = c.x - (float(sheds) * (wide + gap) - gap) * 0.5f;
    for (int s = 0; s < sheds; ++s) {
        const float xa = x0 + float(s) * (wide + gap), xb = xa + wide, xm = (xa + xb) * 0.5f;
        const float za = c.y - len * 0.5f + 8.0f, zb = c.y + len * 0.5f + 8.0f;
        const float eave = k + 5.5f, ridge = k + 9.0f;
        // Posts.
        if (!far)
            for (float z = za; z <= zb + 0.1f; z += 8.0f)
                for (const float x : {xa + 0.5f, xb - 0.5f}) {
                    mb.box({x - 0.15f, k, z - 0.15f}, {x + 0.15f, eave, z + 0.15f}, steel, Material::Metal);
                    if (z + 8.0f <= zb + 0.1f) // a stall between posts
                        mb.box({x + (x < xm ? 0.6f : -2.6f), k, z + 1.0f}, {x + (x < xm ? 2.6f : -0.6f), k + 0.95f, z + 7.0f},
                               canvas[hashOf(1891, s, int(z)) % 3] * 0.9f, Material::Plain);
                }
        // The roof: two slopes, with a little overhang.
        mb.texture = surfaces().metal;
        const glm::vec3 ra(xa - 1.2f, eave - 0.4f, za - 1.0f), rb(xm, ridge, za - 1.0f), rc(xm, ridge, zb + 1.0f), rd(xa - 1.2f, eave - 0.4f, zb + 1.0f);
        mb.quad(ra, rd, rc, rb, roofCol, Material::Plain);
        mb.quad(rb, rc, rd, ra, roofCol * 0.8f, Material::Plain);
        const glm::vec3 sa(xb + 1.2f, eave - 0.4f, za - 1.0f), sd(xb + 1.2f, eave - 0.4f, zb + 1.0f);
        mb.quad(rb, rc, sd, sa, roofCol, Material::Plain);
        mb.quad(sa, sd, rc, rb, roofCol * 0.8f, Material::Plain);
        // The gables, painted, at both ends.
        mb.texture = -1;
        const glm::vec3 paint = kColours[s % 4];
        for (const float z : {za - 1.0f, zb + 1.0f}) {
            mb.triangle({xa - 1.2f, eave - 0.4f, z}, {xb + 1.2f, eave - 0.4f, z}, {xm, ridge, z}, paint, Material::Plain);
            mb.triangle({xa - 1.2f, eave - 0.4f, z}, {xm, ridge, z}, {xb + 1.2f, eave - 0.4f, z}, paint, Material::Plain);
            mb.box({xa - 1.2f, eave - 1.6f, z - 0.15f}, {xb + 1.2f, eave - 0.4f, z + 0.15f}, paint, Material::Plain);
        }
    }
    // Car parks either side of the sheds, trees between them and the sheds.
    {
        const float xa = x0 - 4.0f, xb = x0 + float(sheds) * (wide + gap) - gap + 4.0f;
        const float pz0 = l.min.y + 26.0f, pz1 = l.max.y - 4.0f;
        if (xa - (l.min.x + 4.0f) > 12.0f)
            carPark(mb, {l.min.x + 4.0f, pz0}, {xa - 3.0f, pz1}, k, far);
        if ((l.max.x - 4.0f) - xb > 12.0f)
            carPark(mb, {xb + 3.0f, pz0}, {l.max.x - 4.0f, pz1}, k, far);
        for (float z = pz0 + 4.0f; z < pz1; z += 11.0f)
            for (const float x : {xa - 1.5f, xb + 1.5f})
                parkTree(mb, {x, k, z}, hashOf(1891, int(x), int(z)), far);
    }
    // Pop-up stalls under striped tents in the aisles between the sheds.
    if (!far)
        for (int s = 0; s + 1 < sheds; ++s) {
            const float xm = x0 + float(s) * (wide + gap) + wide + gap * 0.5f;
            for (float z = c.y - len * 0.5f + 14.0f; z < c.y + len * 0.5f; z += 9.0f) {
                const glm::vec3 col = canvas[hashOf(1892, s, int(z)) % 3];
                for (const float side : {-1.0f, 1.0f}) {
                    const float cx = xm + side * 4.0f;
                    for (const float dx : {-1.4f, 1.4f})
                        for (const float dz : {-1.4f, 1.4f})
                            mb.box({cx + dx - 0.04f, k, z + dz - 0.04f}, {cx + dx + 0.04f, k + 2.2f, z + dz + 0.04f}, steel, Material::Metal);
                    const glm::vec3 top{cx, k + 3.0f, z};
                    const glm::vec3 q[4] = {{cx - 1.6f, k + 2.2f, z - 1.6f}, {cx + 1.6f, k + 2.2f, z - 1.6f}, {cx + 1.6f, k + 2.2f, z + 1.6f}, {cx - 1.6f, k + 2.2f, z + 1.6f}};
                    for (int e = 0; e < 4; ++e) {
                        mb.triangle(q[e], top, q[(e + 1) % 4], col * ((e & 1) ? 1.0f : 0.85f), Material::Plain);
                        mb.triangle(q[e], q[(e + 1) % 4], top, col * 0.7f, Material::Plain);
                    }
                    mb.box({cx - 1.2f, k, z - 0.5f}, {cx + 1.2f, k + 0.9f, z + 0.5f}, kPalletish, Material::Plain); // the table
                }
            }
        }
    // The old market hall of brick along the north street.
    mb.texture = surfaces().brickRed;
    mb.box({c.x - 40.0f, k, l.min.y + 4.0f}, {c.x + 40.0f, k + 9.0f, l.min.y + 22.0f}, {1.0f, 0.78f, 0.62f}, Material::Facade);
    mb.texture = surfaces().roofGravel;
    mb.box({c.x - 40.5f, k + 9.0f, l.min.y + 3.5f}, {c.x + 40.5f, k + 9.6f, l.min.y + 22.5f}, {0.3f, 0.3f, 0.3f}, Material::Plain);
    mb.texture = -1;
}

// Debtroit's ballpark: an open park facing downtown, home plate toward the south-west corner and
// the outfield opening north-east; a grass field and infield dirt, a seating bowl in three tiers
// wrapped round home plate and down both lines, bleachers in the outfield, a brick concourse wall
// along the two streets behind home, light towers and a big scoreboard over left field.
void ballpark(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    const glm::vec2 home = c + glm::vec2(-52.0f, 52.0f);
    const glm::vec2 out = glm::normalize(glm::vec2(1.0f, -1.0f));
    const glm::vec3 turf{0.28f, 0.52f, 0.2f}, dirt{0.62f, 0.42f, 0.28f}, seat{0.2f, 0.28f, 0.45f}, concrete{0.72f, 0.7f, 0.66f};
    const int segs = far ? 12 : 32;
    auto dirAt = [&](float t) { // t 0..1 across the field from the third base line to the first base line
        const float a = glm::radians(-45.0f + 90.0f * t);
        return glm::vec2(out.x * std::cos(a) - out.y * std::sin(a), out.x * std::sin(a) + out.y * std::cos(a));
    };
    auto P = [](glm::vec2 p, float y) { return glm::vec3(p.x, y, p.y); };
    auto both = [&](glm::vec3 a, glm::vec3 b, glm::vec3 cc, glm::vec3 d, glm::vec3 col) {
        mb.quad(a, b, cc, d, col, Material::Plain);
        mb.quad(d, cc, b, a, col, Material::Plain);
    };
    const float fence = 112.0f;
    for (int i = 0; i < segs; ++i) {
        const glm::vec2 d0 = dirAt(float(i) / float(segs)), d1 = dirAt(float(i + 1) / float(segs));
        mb.triangle(P(home, k + 0.04f), P(home + d1 * fence, k + 0.04f), P(home + d0 * fence, k + 0.04f), turf, Material::Foliage);
        both(P(home + d0 * 27.0f, k + 0.06f), P(home + d0 * 40.0f, k + 0.06f), P(home + d1 * 40.0f, k + 0.06f), P(home + d1 * 27.0f, k + 0.06f), dirt);
        both(P(home + d0 * (fence - 5.0f), k + 0.06f), P(home + d0 * fence, k + 0.06f), P(home + d1 * fence, k + 0.06f),
             P(home + d1 * (fence - 5.0f), k + 0.06f), dirt);
        both(P(home + d0 * fence, k), P(home + d1 * fence, k), P(home + d1 * fence, k + 2.6f), P(home + d0 * fence, k + 2.6f), {0.12f, 0.3f, 0.2f});
        // Outfield bleachers between the power alleys.
        const float t = (float(i) + 0.5f) / float(segs);
        if (t > 0.22f && t < 0.78f)
            for (int tier = 0; tier < 2; ++tier) {
                const float r0 = fence + 2.0f + float(tier) * 9.0f, r1 = r0 + 9.0f, y0 = k + 2.6f + float(tier) * 6.0f, y1 = y0 + 6.0f;
                both(P(home + d0 * r0, y0), P(home + d1 * r0, y0), P(home + d1 * r1, y1), P(home + d0 * r1, y1), seat * 0.9f);
                if (tier == 1)
                    both(P(home + d0 * r1, y1), P(home + d1 * r1, y1), P(home + d1 * r1, k), P(home + d0 * r1, k), concrete);
            }
    }
    mb.cylinder(P(home + out * 18.4f, k), 2.8f, 0.3f, dirt, Material::Plain, 16); // the mound
    // The bowl round home: three tiers on arcs behind the plate, from line to line.
    const float tiers[3][3] = {{14.0f, 0.5f, 8.0f}, {26.0f, 10.0f, 19.0f}, {38.0f, 21.0f, 30.0f}}; // inner radius, foot, top
    const int arc = far ? 8 : 20;
    for (int i = 0; i < arc; ++i) {
        const float a0 = glm::radians(45.0f + 270.0f * float(i) / float(arc)), a1 = glm::radians(45.0f + 270.0f * float(i + 1) / float(arc));
        // (round the back of home: from the first base line, behind the plate, to the third)
        const glm::vec2 e0 = dirAt(1.0f) * std::cos(a0 - glm::radians(45.0f)) + glm::vec2(-dirAt(1.0f).y, dirAt(1.0f).x) * std::sin(a0 - glm::radians(45.0f));
        const glm::vec2 e1 = dirAt(1.0f) * std::cos(a1 - glm::radians(45.0f)) + glm::vec2(-dirAt(1.0f).y, dirAt(1.0f).x) * std::sin(a1 - glm::radians(45.0f));
        if (glm::dot(e0, out) > -0.05f && glm::dot(e1, out) > -0.05f && i != 0 && i != arc - 1)
            continue; // (the field side)
        for (const auto& tr : tiers) {
            const float r1 = tr[0] + 11.0f;
            both(P(home + e0 * tr[0], k + tr[1]), P(home + e1 * tr[0], k + tr[1]), P(home + e1 * r1, k + tr[2]), P(home + e0 * r1, k + tr[2]), seat);
            both(P(home + e0 * r1, k + tr[2]), P(home + e1 * r1, k + tr[2]), P(home + e1 * r1, k), P(home + e0 * r1, k), concrete);
        }
    }
    // Stands along both lines out toward the corners.
    for (const float t : {0.0f, 1.0f}) {
        const glm::vec2 d = dirAt(t), side = t < 0.5f ? glm::vec2(d.y, -d.x) : glm::vec2(-d.y, d.x);
        for (int tier = 0; tier < 3; ++tier) {
            const float in = 14.0f + float(tier) * 12.0f, y0 = k + 0.5f + float(tier) * 10.0f, y1 = y0 + 8.0f;
            const glm::vec2 a = home + d * 14.0f + side * in, b = home + d * (fence - 4.0f) + side * in;
            const glm::vec2 a2 = a + side * 11.0f, b2 = b + side * 11.0f;
            both(P(a, y0), P(b, y0), P(b2, y1), P(a2, y1), seat);
            both(P(a2, y1), P(b2, y1), P(b2, k), P(a2, k), concrete);
            both(P(b, y0), P(b2, y1), P(b2, k), P(b, k), concrete);
        }
    }
    // The concourse wall of brick with tall openings along the two streets behind home.
    mb.texture = surfaces().brickRed;
    mb.box({l.min.x + 2.0f, k, l.max.y - 8.0f}, {l.max.x - 30.0f, k + 14.0f, l.max.y - 2.0f}, {1.0f, 0.74f, 0.58f}, Material::Facade);
    mb.box({l.min.x + 2.0f, k, l.min.y + 30.0f}, {l.min.x + 8.0f, k + 14.0f, l.max.y - 2.0f}, {1.0f, 0.74f, 0.58f}, Material::Facade);
    mb.texture = -1;
    // Light towers and the scoreboard over left field.
    const glm::vec3 steel{0.75f, 0.76f, 0.78f};
    for (const float t : {-0.04f, 0.3f, 0.7f, 1.04f}) {
        const glm::vec2 p = home + dirAt(t) * (t > 0.0f && t < 1.0f ? fence + 22.0f : fence + 8.0f);
        mb.box(P(p, k) - glm::vec3(0.5f, 0, 0.5f), P(p, k + 46.0f) + glm::vec3(0.5f, 0, 0.5f), steel, Material::Metal);
        mb.box(P(p, k + 46.0f) - glm::vec3(3.5f, 0, 0.6f), P(p, k + 51.0f) + glm::vec3(3.5f, 0, 0.6f), glm::vec3(1.4f), Material::Emissive);
    }
    const glm::vec2 sb = home + dirAt(0.12f) * (fence + 14.0f);
    mb.box(P(sb, k) - glm::vec3(1.0f, 0, 1.0f), P(sb, k + 18.0f) + glm::vec3(1.0f, 0, 1.0f), steel * 0.5f, Material::Metal);
    mb.box(P(sb, k + 18.0f) - glm::vec3(14.0f, 0, 1.2f), P(sb, k + 30.0f) + glm::vec3(14.0f, 0, 1.2f), {0.06f, 0.07f, 0.08f}, Material::Plain);
    mb.box(P(sb, k + 19.0f) - glm::vec3(13.0f, 0, 1.3f), P(sb, k + 29.0f) + glm::vec3(13.0f, 0, 1.3f), {0.4f, 0.9f, 0.5f}, Material::Emissive);
    // Trees in the plaza beyond the outfield.
    for (int i = 0; i < 9; ++i) {
        const glm::vec2 p = home + dirAt(0.1f + 0.1f * float(i)) * (fence + 34.0f);
        if (p.x > l.min.x + 6.0f && p.x < l.max.x - 6.0f && p.y > l.min.y + 6.0f && p.y < l.max.y - 6.0f)
            parkTree(mb, P(p, k), hashOf(2000, i), far);
    }
}

// Debtroit's covered football stadium: a big shed roof of white and silver over a bowl, and set
// into its west side an old seven-storey brick warehouse kept as its offices and suites (as on the
// reference board's stadium, built round a 1920 department-store warehouse).
void domeStadium(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    const float hx = 92.0f, hz = 78.0f, wall = 30.0f;
    const glm::vec3 glass{0.42f, 0.5f, 0.56f}, white{1.25f, 1.25f, 1.22f}, silver{0.78f, 0.8f, 0.82f};
    mb.texture = surfaces().concreteWall;
    mb.box({c.x - hx + 26.0f, k, c.y - hz}, {c.x + hx, k + wall, c.y + hz}, {0.72f, 0.72f, 0.74f}, Material::Plain);
    mb.texture = -1;
    // Glass on the east side, over the concourse.
    {
        const float x = c.x + hx + 0.05f;
        glm::vec3 q[4] = {{x, k + 4.0f, c.y - hz + 4.0f}, {x, k + 4.0f, c.y + hz - 4.0f}, {x, k + wall - 2.0f, c.y + hz - 4.0f}, {x, k + wall - 2.0f, c.y - hz + 4.0f}};
        if (glm::cross(q[1] - q[0], q[2] - q[0]).x < 0.0f)
            std::swap(q[1], q[3]);
        mb.quad(q[0], q[1], q[2], q[3], glass, Material::Glass);
        for (float z = c.y - hz + 4.0f; z <= c.y + hz - 4.0f; z += 10.0f) // mullions
            mb.box({x - 0.1f, k + 4.0f, z - 0.25f}, {x + 0.4f, k + wall - 2.0f, z + 0.25f}, silver * 0.7f, Material::Metal);
    }
    // Glass along the north and south ends.
    for (const float s : {-1.0f, 1.0f}) {
        const float z = c.y + s * (hz + 0.05f);
        glm::vec3 q[4] = {{c.x - hx + 30.0f, k + 4.0f, z}, {c.x + hx - 4.0f, k + 4.0f, z}, {c.x + hx - 4.0f, k + wall - 2.0f, z},
                          {c.x - hx + 30.0f, k + wall - 2.0f, z}};
        if (glm::dot(glm::cross(q[1] - q[0], q[2] - q[0]), glm::vec3(0, 0, s)) < 0.0f)
            std::swap(q[1], q[3]);
        mb.quad(q[0], q[1], q[2], q[3], glass, Material::Glass);
    }
    // The roof: a low barrel across the width, white panels with a silver band at the crown.
    const int segs = far ? 6 : 14;
    for (int i = 0; i < segs; ++i) {
        const float u0 = float(i) / float(segs), u1 = float(i + 1) / float(segs);
        const float x0 = c.x - hx + 26.0f + u0 * (hx * 2.0f - 26.0f), x1 = c.x - hx + 26.0f + u1 * (hx * 2.0f - 26.0f);
        const float y0 = k + wall + 16.0f * std::sin(u0 * 3.14159f), y1 = k + wall + 16.0f * std::sin(u1 * 3.14159f);
        const glm::vec3 col = (i == segs / 2 - 1 || i == segs / 2) ? silver : white;
        mb.quad({x0, y0, c.y + hz + 1.0f}, {x1, y1, c.y + hz + 1.0f}, {x1, y1, c.y - hz - 1.0f}, {x0, y0, c.y - hz - 1.0f}, col, Material::Metal);
        // The barrel's ends.
        for (const float s : {-1.0f, 1.0f}) {
            const float z = c.y + s * (hz + 1.0f);
            glm::vec3 t[3] = {{x0, k + wall, z}, {x1, k + wall, z}, {x1, y1, z}};
            glm::vec3 t2[3] = {{x0, k + wall, z}, {x1, y1, z}, {x0, y0, z}};
            for (glm::vec3* tri : {t, t2}) {
                if (glm::dot(glm::cross(tri[1] - tri[0], tri[2] - tri[0]), glm::vec3(0, 0, s)) < 0.0f)
                    std::swap(tri[1], tri[2]);
                mb.triangle(tri[0], tri[1], tri[2], white * 0.9f, Material::Plain);
            }
        }
    }
    // The old warehouse on the west side.
    mb.texture = surfaces().brickRed;
    mb.box({c.x - hx, k, c.y - hz + 4.0f}, {c.x - hx + 26.0f, k + 31.0f, c.y + hz - 4.0f}, {1.02f, 0.72f, 0.56f}, Material::Facade);
    mb.texture = surfaces().limestone;
    mb.box({c.x - hx - 0.5f, k + 31.0f, c.y - hz + 3.5f}, {c.x - hx + 26.5f, k + 32.4f, c.y + hz - 3.5f}, {1.3f, 1.24f, 1.1f}, Material::Plain);
    mb.texture = -1;
    // Ribs over the barrel every 12 m, and the steel trusses showing at the barrel's ends.
    const glm::vec3 rib{0.62f, 0.64f, 0.66f};
    for (float z = c.y - hz + 6.0f; z <= c.y + hz - 5.9f; z += 12.0f)
        for (int i = 0; i < segs; ++i) {
            const float u0 = float(i) / float(segs), u1 = float(i + 1) / float(segs);
            const float x0 = c.x - hx + 26.0f + u0 * (hx * 2.0f - 26.0f), x1 = c.x - hx + 26.0f + u1 * (hx * 2.0f - 26.0f);
            const float y0 = k + wall + 16.0f * std::sin(u0 * 3.14159f), y1 = k + wall + 16.0f * std::sin(u1 * 3.14159f);
            mb.quad({x0, y0 + 0.5f, z - 0.4f}, {x0, y0 + 0.5f, z + 0.4f}, {x1, y1 + 0.5f, z + 0.4f}, {x1, y1 + 0.5f, z - 0.4f}, rib, Material::Metal);
            mb.quad({x0, y0, z - 0.4f}, {x0, y0 + 0.5f, z - 0.4f}, {x1, y1 + 0.5f, z - 0.4f}, {x1, y1, z - 0.4f}, rib * 0.8f, Material::Metal);
            mb.quad({x1, y1, z + 0.4f}, {x1, y1 + 0.5f, z + 0.4f}, {x0, y0 + 0.5f, z + 0.4f}, {x0, y0, z + 0.4f}, rib * 0.8f, Material::Metal);
        }
    if (!far)
        for (const float s : {-1.0f, 1.0f}) {
            // Diagonal truss members across each gable, a hand's width proud of it.
            const float z = c.y + s * (hz + 1.3f);
            const float span = hx * 2.0f - 26.0f;
            for (int i = 0; i < 10; ++i) {
                const float u0 = float(i) / 10.0f, u1 = float(i + 1) / 10.0f;
                const float xa = c.x - hx + 26.0f + u0 * span, xb = c.x - hx + 26.0f + u1 * span;
                const float ya = k + wall + 16.0f * std::sin(u0 * 3.14159f), yb = k + wall + 16.0f * std::sin(u1 * 3.14159f);
                const float lo = k + wall - 1.0f;
                mb.box({xa - 0.2f, lo, z - 0.2f}, {xa + 0.2f, ya, z + 0.2f}, rib * 0.7f, Material::Metal);
                const glm::vec3 a{xa, (i & 1) ? lo : ya, z}, e{xb, (i & 1) ? yb : lo, z};
                const glm::vec3 d = glm::normalize(e - a), side = glm::normalize(glm::cross(d, glm::vec3(0, 0, 1))) * 0.18f;
                mb.quad(a - side, e - side, e + side, a + side, rib * 0.7f, Material::Metal);
                mb.quad(a + side, e + side, e - side, a - side, rib * 0.7f, Material::Metal);
            }
        }
    // Entrances: a glass pavilion under a canopy at the middle of each end and on the east side,
    // with a lit name band over it.
    const glm::vec3 band{1.6f, 1.3f, 0.6f};
    for (const float s : {-1.0f, 1.0f}) {
        const float z = c.y + s * hz;
        mb.box({c.x - 16.0f, k, std::min(z, z + s * 8.0f)}, {c.x + 16.0f, k + 7.0f, std::max(z, z + s * 8.0f)}, glass, Material::Glass);
        mb.box({c.x - 19.0f, k + 7.0f, std::min(z, z + s * 11.0f)}, {c.x + 19.0f, k + 7.8f, std::max(z, z + s * 11.0f)}, silver, Material::Metal);
        mb.box({c.x - 14.0f, k + 9.0f, std::min(z + s * 0.1f, z + s * 0.4f)}, {c.x + 14.0f, k + 11.5f, std::max(z + s * 0.1f, z + s * 0.4f)}, band,
               Material::Emissive);
    }
    mb.box({c.x + hx, k, c.y - 14.0f}, {c.x + hx + 8.0f, k + 7.0f, c.y + 14.0f}, glass, Material::Glass);
    mb.box({c.x + hx, k + 7.0f, c.y - 17.0f}, {c.x + hx + 11.0f, k + 7.8f, c.y + 17.0f}, silver, Material::Metal);
    mb.box({c.x + hx + 0.1f, k + 9.0f, c.y - 12.0f}, {c.x + hx + 0.4f, k + 11.5f, c.y + 12.0f}, band, Material::Emissive);
    // The warehouse's windows and its old painted name band (letters left off), its loading doors.
    mb.box({c.x - hx - 0.15f, k + 26.0f, c.y - 50.0f}, {c.x - hx, k + 28.5f, c.y + 50.0f}, {0.92f, 0.88f, 0.78f}, Material::Plain);
    if (!far)
        for (float z = c.y - hz + 14.0f; z < c.y + hz - 12.0f; z += 14.0f)
            mb.box({c.x - hx - 0.12f, k, z}, {c.x - hx, k + 4.5f, z + 5.0f}, {0.24f, 0.26f, 0.27f}, Material::Metal);
    // Car parks at the north and south of the lot, trees along their edges.
    const float gapN = (c.y - hz - 11.0f) - (l.min.y + 4.0f), gapS = (l.max.y - 4.0f) - (c.y + hz + 11.0f);
    if (gapN > 12.0f)
        carPark(mb, {l.min.x + 4.0f, l.min.y + 4.0f}, {c.x - 22.0f, c.y - hz - 11.0f}, k, far);
    if (gapS > 12.0f)
        carPark(mb, {l.min.x + 4.0f, c.y + hz + 11.0f}, {c.x - 22.0f, l.max.y - 4.0f}, k, far);
    for (int i = 0; i < 8; ++i)
        for (const float z : {l.min.y + 3.0f, l.max.y - 3.0f})
            parkTree(mb, {c.x + 26.0f + float(i) * (l.max.x - 6.0f - c.x - 26.0f) / 7.0f, k, z}, hashOf(2002, i, int(z)), far);
}

void harborCenter(MeshBuilder& mb, const World& w, const LandmarkPlacement& l, float k, bool far)
{
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    const glm::vec3 glass{0.13f, 0.15f, 0.18f}, concrete{0.72f, 0.71f, 0.69f}, dark{0.08f, 0.09f, 0.1f};
    const float podium = 31.0f;
    // The podium: a broad concrete base with a band of glass each floor.
    mb.texture = surfaces().concreteWall;
    mb.box({c.x - 92.0f, k, c.y - 80.0f}, {c.x + 92.0f, k + podium, c.y + 80.0f}, concrete, Material::Facade);
    mb.texture = -1;
    // The winter garden on the water side: a five-floor glass hall (open to the waterfront walk).
    const float wSide = w.island().shoreDistance(c + glm::vec2(0.0f, 120.0f)) < w.island().shoreDistance(c - glm::vec2(0.0f, 120.0f)) ? 1.0f : -1.0f;
    mb.box({c.x - 45.0f, k, std::min(c.y + wSide * 80.0f, c.y + wSide * 102.0f)}, {c.x + 45.0f, k + podium, std::max(c.y + wSide * 80.0f, c.y + wSide * 102.0f)},
           {0.35f, 0.42f, 0.46f}, Material::Glass);
    const int seg = far ? 16 : 48;
    // The central tower, its elevator shafts riding up the outside, a dark band round the crown.
    const glm::vec3 base{c.x, k + podium, c.y};
    mb.cylinder(base, 28.5f, 222.0f - podium, glass, Material::Glass, seg);
    mb.cylinder(base + glm::vec3(0, 222.0f - podium - 14.0f, 0), 28.9f, 8.0f, dark, Material::Glass, seg, false, false);
    for (int i = 0; i < 4; ++i) {
        const float a = kPi * 0.25f + float(i) * kPi * 0.5f;
        mb.cylinder(base + glm::vec3(std::cos(a) * 29.0f, 0.0f, std::sin(a) * 29.0f), 5.5f, 222.0f - podium + 5.0f, glass * 1.15f, Material::Glass,
                    far ? 8 : 16);
    }
    mb.cylinder(glm::vec3(c.x, k + 222.0f, c.y), 6.0f, 2.5f, concrete, Material::Plain, 16);
    mb.cylinder(glm::vec3(c.x, k + 224.5f, c.y), 0.6f, 4.0f, {0.6f, 0.6f, 0.62f}, Material::Metal, 6);
    // The four towers round it: eight-sided, each with its own shaft facing out.
    for (int i = 0; i < 4; ++i) {
        const float a = kPi * 0.25f + float(i) * kPi * 0.5f;
        const glm::vec2 d{std::cos(a), std::sin(a)};
        const glm::vec3 b{c.x + d.x * 64.0f, k + podium, c.y + d.y * 64.0f};
        mb.cylinder(b, 19.0f, 159.0f - podium, glass, Material::Glass, 8);
        mb.cylinder(b + glm::vec3(d.x * 19.0f, 0.0f, d.y * 19.0f), 4.0f, 159.0f - podium + 3.0f, glass * 1.15f, Material::Glass, far ? 8 : 12);
        mb.cylinder(b + glm::vec3(0, 159.0f - podium, 0), 12.0f, 1.5f, concrete, Material::Plain, 8);
    }
    // The glass walkway ringing the central tower on the podium's roof.
    if (!far)
        mb.cylinder(base, 36.0f, 4.0f, {0.4f, 0.48f, 0.52f}, Material::Glass, 32, false, true);
}

// Beacon Tower: after the Penobscot Building (1928), 172 m to the roof on an H-shaped plan, sheer
// for thirty floors then stepping back again and again, Indiana limestone on a granite base,
// a red beacon and globe on the mast (202 m) that glow at night.
void beaconTower(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    const glm::vec3 stone{1.42f, 1.36f, 1.25f}, granite{0.85f, 0.72f, 0.68f};
    mb.texture = surfaces().limestone;
    mb.box({c.x - 25.0f, k, c.y - 21.0f}, {c.x + 25.0f, k + 18.0f, c.y + 21.0f}, granite, Material::Facade);
    // The H: two wings joined by the middle, sheer to the thirtieth floor.
    mb.box({c.x - 24.0f, k + 18.0f, c.y - 20.0f}, {c.x - 9.0f, k + 118.0f, c.y + 20.0f}, stone, Material::Facade);
    mb.box({c.x + 9.0f, k + 18.0f, c.y - 20.0f}, {c.x + 24.0f, k + 118.0f, c.y + 20.0f}, stone, Material::Facade);
    mb.box({c.x - 9.0f, k + 18.0f, c.y - 13.0f}, {c.x + 9.0f, k + 118.0f, c.y + 13.0f}, stone, Material::Facade);
    // Then the setbacks, each a little narrower, up to the roof.
    const float steps[][3] = {{118, 134, 19}, {134, 147, 15}, {147, 158, 11.5f}, {158, 166, 8.5f}, {166, 172, 6.0f}};
    for (const auto& st : steps)
        mb.box({c.x - st[2], k + st[0], c.y - st[2] * 0.85f}, {c.x + st[2], k + st[1], c.y + st[2] * 0.85f}, stone * 1.02f, Material::Facade);
    mb.texture = -1;
    // The beacon: a lantern of red glass, the mast, and the red globe on top.
    mb.cylinder({c.x, k + 172.0f, c.y}, 3.6f, 7.0f, {2.6f, 0.25f, 0.18f}, Material::Emissive, far ? 8 : 16);
    mb.cylinder({c.x, k + 179.0f, c.y}, 0.5f, 21.0f, {0.55f, 0.55f, 0.57f}, Material::Metal, 6);
    mb.ellipsoid({c.x, k + 201.5f, c.y}, glm::vec3(1.6f), {3.2f, 0.25f, 0.18f}, Material::Emissive, 12, 8);
}

// Bankers' Hall: after the Guardian Building (1929), the "cathedral of finance": 151 m, orange brick
// with tile and terracotta over a six-floor granite base, crowned by two uneven spires, the taller
// seven floors over the other.
void bankersHall(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    const glm::vec3 brick{1.18f, 0.74f, 0.52f}, granite{0.6f, 0.34f, 0.3f}, tile{0.92f, 0.5f, 0.3f};
    mb.texture = surfaces().limestone;
    mb.box({c.x - 26.0f, k, c.y - 22.0f}, {c.x + 26.0f, k + 24.0f, c.y + 22.0f}, granite, Material::Facade);
    mb.texture = surfaces().brickRed;
    mb.box({c.x - 23.0f, k + 24.0f, c.y - 19.0f}, {c.x + 23.0f, k + 124.0f, c.y + 19.0f}, brick, Material::Facade);
    // Brick piers running up the faces between the window bays.
    if (!far)
        for (int i = -4; i <= 4; ++i)
            for (const glm::vec3& d : {kNorth, kSouth}) {
                const glm::vec3 r = kEast;
                const glm::vec3 p = glm::vec3(c.x, k + 24.0f, c.y) + d * 19.0f + r * (float(i) * 5.0f);
                mb.box(glm::min(p - r * 0.55f, p + r * 0.55f + d * 0.6f), glm::max(p - r * 0.55f, p + r * 0.55f + d * 0.6f) + glm::vec3(0, 100.0f, 0),
                       brick * 0.92f, Material::Plain);
            }
    // The taller spire on the east, the lower on the west, each with a tiled cap.
    mb.box({c.x + 1.0f, k + 124.0f, c.y - 13.0f}, {c.x + 21.0f, k + 151.0f, c.y + 13.0f}, brick, Material::Facade);
    mb.box({c.x - 21.0f, k + 124.0f, c.y - 11.0f}, {c.x - 4.0f, k + 128.0f, c.y + 11.0f}, brick, Material::Facade);
    mb.texture = -1;
    mb.loft({{{c.x + 11.0f, k + 151.0f, c.y}, 10.5f, 10.5f, tile}, {{c.x + 11.0f, k + 162.0f, c.y}, 7.0f, 7.0f, tile},
             {{c.x + 11.0f, k + 172.0f, c.y}, 0.4f, 0.4f, tile}},
            {1, 0, 0}, {0, 0, -1}, 8, Material::Plain, false, true);
    mb.loft({{{c.x - 12.5f, k + 128.0f, c.y}, 8.5f, 8.5f, tile}, {{c.x - 12.5f, k + 136.0f, c.y}, 5.5f, 5.5f, tile},
             {{c.x - 12.5f, k + 143.0f, c.y}, 0.4f, 0.4f, tile}},
            {1, 0, 0}, {0, 0, -1}, 8, Material::Plain, false, true);
    // The great tiled half-dome over the doors on the south front.
    if (!far)
        mb.ellipsoid({c.x, k + 12.0f, c.y + 21.6f}, {6.5f, 8.0f, 0.9f}, tile, Material::Plain, 16, 10);
}

// Spire Center: after One Detroit Center (1993), 185 m of granite and glass under a pair of
// neo-Gothic spires.
void spireCenter(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    const glm::vec3 granite{1.05f, 0.95f, 0.88f};
    mb.texture = surfaces().limestone;
    mb.box({c.x - 25.0f, k, c.y - 21.0f}, {c.x + 25.0f, k + 28.0f, c.y + 21.0f}, granite * 0.9f, Material::Facade);
    mb.box({c.x - 21.0f, k + 28.0f, c.y - 18.0f}, {c.x + 21.0f, k + 160.0f, c.y + 18.0f}, granite, Material::Facade);
    mb.box({c.x - 17.0f, k + 160.0f, c.y - 14.0f}, {c.x + 17.0f, k + 172.0f, c.y + 14.0f}, granite, Material::Facade);
    mb.texture = -1;
    // The twin spires: steep four-sided pyramids on square bases at the crown's two ends.
    for (float s : {-1.0f, 1.0f}) {
        const glm::vec3 b{c.x + s * 9.0f, k + 172.0f, c.y};
        mb.box(b - glm::vec3(5.5f, 0, 5.5f), b + glm::vec3(5.5f, 6.0f, 5.5f), granite, Material::Plain);
        mb.loft({{b + glm::vec3(0, 6.0f, 0), 7.8f, 7.8f, granite * 0.85f}, {b + glm::vec3(0, 19.0f, 0), 0.3f, 0.3f, granite * 0.85f}},
                {0.7071f, 0, 0.7071f}, {0.7071f, 0, -0.7071f}, 4, Material::Plain, false, true);
    }
}

// Gilded Building: after the Fisher Building (1928) in New Center: thirty floors of limestone,
// granite and marble, 130 m to its hipped roof of green tile (lit gold at night).
void gildedBuilding(MeshBuilder& mb, const LandmarkPlacement& l, float k, bool far)
{
    plaza(mb, l.min, l.max, k);
    const glm::vec2 c = (l.min + l.max) * 0.5f;
    const glm::vec3 stone{1.48f, 1.4f, 1.26f}, tile{0.3f, 0.52f, 0.36f}, gold{1.0f, 0.78f, 0.35f};
    mb.texture = surfaces().limestone;
    mb.box({c.x - 28.0f, k, c.y - 24.0f}, {c.x + 28.0f, k + 44.0f, c.y + 24.0f}, stone, Material::Facade);
    mb.box({c.x - 16.0f, k + 44.0f, c.y - 13.0f}, {c.x + 16.0f, k + 104.0f, c.y + 13.0f}, stone, Material::Facade);
    mb.box({c.x - 16.6f, k + 104.0f, c.y - 13.6f}, {c.x + 16.6f, k + 105.5f, c.y + 13.6f}, stone * 1.05f, Material::Plain);
    mb.texture = -1;
    taperedBox(mb, {c.x - 16.0f, c.y - 13.0f}, {c.x + 16.0f, c.y + 13.0f}, {c.x - 3.5f, c.y - 1.5f}, {c.x + 3.5f, c.y + 1.5f}, k + 105.5f, k + 130.0f,
               tile, Material::Plain);
    mb.cylinder({c.x, k + 130.0f, c.y}, 0.35f, 5.0f, gold, Material::Metal, 6);
    // Its floodlights: a warm glow along the roof's foot (seen at night).
    if (!far)
        mb.box({c.x - 16.8f, k + 105.5f, c.y - 13.8f}, {c.x + 16.8f, k + 105.9f, c.y + 13.8f}, gold * 1.6f, Material::Emissive);
}

void buildLandmark(MeshBuilder& mb, const World& w, const LandmarkPlacement& l, bool far)
{
    const float k = w.settings().kerbHeight;
    switch (l.id) {
    case LandmarkId::WheeliesTower: buildings::buildWheeliesTower(mb, w, l, far); break;
    case LandmarkId::MarinaPity: buildings::buildMarinaPity(mb, w, l, far); break;
    case LandmarkId::HandcuffTower: handcuffTower(mb, l, k, far); break;
    case LandmarkId::WrigglyBuilding: wrigglyBuilding(mb, l, k, far); break;
    case LandmarkId::TribulationTower: tribulationTower(mb, l, k, far); break;
    case LandmarkId::WashingtomeLibrary: library(mb, l, k, far); break;
    case LandmarkId::TheLegume: theLegume(mb, l, k, far); break;
    case LandmarkId::CourtlandFountain: courtlandFountain(mb, l, k, far); break;
    case LandmarkId::NavelPier: navelPier(mb, w, l, k, far); break;
    case LandmarkId::FieldMuseum: fieldMuseum(mb, l, k, far); break;
    case LandmarkId::SheddingAquarium: sheddingAquarium(mb, w, l, 0.05f, far); break;
    case LandmarkId::AddledPlanetarium: addledPlanetarium(mb, w, l, 0.05f, far); break;
    case LandmarkId::WrigglyField: wrigglyField(mb, l, k, far); break;
    case LandmarkId::ShoulderField: shoulderField(mb, l, k, far); break;
    case LandmarkId::KaskawPoint: nuclear::buildPlant(mb, w, l, far); break;
    case LandmarkId::RiverArch: riverArch(mb, w, l, k, far); break;
    case LandmarkId::OldCourthouse: oldCourthouse(mb, l, k, far); break;
    case LandmarkId::HarborCenter: harborCenter(mb, w, l, k, far); break;
    case LandmarkId::BeaconTower: beaconTower(mb, l, k, far); break;
    case LandmarkId::BankersHall: bankersHall(mb, l, k, far); break;
    case LandmarkId::SpireCenter: spireCenter(mb, l, k, far); break;
    case LandmarkId::GildedBuilding: gildedBuilding(mb, l, k, far); break;
    case LandmarkId::CircusPark: circusPark(mb, w, l, k, far); break;
    case LandmarkId::CentralStation: centralStation(mb, l, k, far); break;
    case LandmarkId::MarketSheds: marketSheds(mb, l, k, far); break;
    case LandmarkId::Ballpark: ballpark(mb, l, k, far); break;
    case LandmarkId::DomeStadium: domeStadium(mb, l, k, far); break;
    default: break;
    }
    mb.texture = -1;
}

} // namespace sandbox
