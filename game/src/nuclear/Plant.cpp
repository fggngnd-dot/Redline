#include "nuclear/Plant.h"

#include "GroundMeshes.h"
#include "ShyTown.h"
#include "Signs.h"
#include "Surfaces.h"
#include "WorldMeshes.h"
#include "destruction/HeroModels.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::nuclear {

using redline::Material;
using redline::MeshBuilder;

namespace {

constexpr float kPi = 3.14159265f;
const glm::vec3 kConcrete{0.78f, 0.77f, 0.74f};
const glm::vec3 kTowerConcrete{0.74f, 0.73f, 0.70f};
const glm::vec3 kDome{0.86f, 0.85f, 0.82f};
const glm::vec3 kCladding{0.55f, 0.62f, 0.68f}; // turbine hall siding, faded blue-grey
const glm::vec3 kSteel{0.45f, 0.46f, 0.47f};
const glm::vec3 kGravel{0.80f, 0.78f, 0.74f};

bool owns(glm::vec2 p, const glm::vec2* lo, const glm::vec2* hi)
{
    return !lo || (p.x >= lo->x && p.x < hi->x && p.y >= lo->y && p.y < hi->y);
}

// A straight square-section bar between two points.
void beam(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float r, const glm::vec3& color, Material m = Material::Metal)
{
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-3f)
        return;
    const glm::vec3 f = d / len;
    const glm::vec3 s = glm::normalize(glm::cross(f, std::abs(f.y) < 0.95f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
    const glm::vec3 u = glm::cross(s, f);
    const glm::vec3 c[4] = {s * r + u * r, -s * r + u * r, -s * r - u * r, s * r - u * r};
    for (int i = 0; i < 4; ++i) {
        const glm::vec3 p0 = c[i], p1 = c[(i + 1) % 4];
        mb.quad(a + p1, a + p0, b + p0, b + p1, color, m);
    }
}

// A hyperbolic cooling tower: a thin concrete shell on a ring of diagonal legs.
void coolingTower(MeshBuilder& mb, const PlantLayout& p, glm::vec2 c, bool far)
{
    const float g = p.ground;
    const int seg = far ? 14 : 56, levels = far ? 6 : 22;
    const float y0 = p.towerSkirt, H = p.towerHeight, ty = H * p.towerThroatAt;
    auto radius = [&](float y) {
        if (y < ty) {
            const float t = (ty - y) / (ty - y0);
            return p.towerThroatR + (p.towerBaseR - p.towerThroatR) * t * t;
        }
        const float t = (y - ty) / (H - ty);
        return p.towerThroatR + (p.towerTopR - p.towerThroatR) * t * t;
    };
    mb.texture = surfaces().concreteWall;
    for (int l = 0; l < levels; ++l) {
        const float ya = y0 + (H - y0) * float(l) / float(levels), yb = y0 + (H - y0) * float(l + 1) / float(levels);
        const float ra = radius(ya), rb = radius(yb);
        // Weathering: darker streaks low down and under the rim.
        const float shade = 0.9f + 0.1f * std::min(1.0f, (yb - y0) / 40.0f) - (l == levels - 1 ? 0.12f : 0.0f);
        for (int i = 0; i < seg; ++i) {
            const float a0 = 2.0f * kPi * float(i) / float(seg), a1 = 2.0f * kPi * float(i + 1) / float(seg);
            const glm::vec3 pa0{c.x + std::cos(a0) * ra, g + ya, c.y + std::sin(a0) * ra}, pa1{c.x + std::cos(a1) * ra, g + ya, c.y + std::sin(a1) * ra};
            const glm::vec3 pb0{c.x + std::cos(a0) * rb, g + yb, c.y + std::sin(a0) * rb}, pb1{c.x + std::cos(a1) * rb, g + yb, c.y + std::sin(a1) * rb};
            // (Wound so the outside faces out: it used to be the other way round,
            // which showed the dark inside skin from outside.)
            mb.quad(pa0, pb0, pb1, pa1, kTowerConcrete * shade, Material::Concrete); // outside
            if (!far)
                mb.quad(pa1, pb1, pb0, pa0, kTowerConcrete * 0.55f, Material::Concrete); // inside (seen from the top or the legs)
        }
    }
    // The rim's lip.
    if (!far)
        for (int i = 0; i < seg; ++i) {
            const float a0 = 2.0f * kPi * float(i) / float(seg), a1 = 2.0f * kPi * float(i + 1) / float(seg);
            const float r0 = p.towerTopR, r1 = p.towerTopR + 0.6f;
            mb.quad({c.x + std::cos(a0) * r0, g + H, c.y + std::sin(a0) * r0}, {c.x + std::cos(a1) * r0, g + H, c.y + std::sin(a1) * r0},
                    {c.x + std::cos(a1) * r1, g + H, c.y + std::sin(a1) * r1}, {c.x + std::cos(a0) * r1, g + H, c.y + std::sin(a0) * r1},
                    kTowerConcrete * 0.8f, Material::Concrete);
        }
    mb.texture = -1;
    // The legs: pairs of diagonal columns, crossing, all round the skirt.
    const float rLeg = radius(y0);
    const int legs = far ? 0 : 40;
    for (int i = 0; i < legs; ++i) {
        const float a = 2.0f * kPi * float(i) / float(legs), b = 2.0f * kPi * float(i + 1) / float(legs);
        const glm::vec3 foot{c.x + std::cos(a) * (rLeg + 1.0f), g, c.y + std::sin(a) * (rLeg + 1.0f)};
        const glm::vec3 top{c.x + std::cos(b) * rLeg, g + y0, c.y + std::sin(b) * rLeg};
        const glm::vec3 top2{c.x + std::cos(a - (b - a)) * rLeg, g + y0, c.y + std::sin(a - (b - a)) * rLeg};
        beam(mb, foot, top, 0.45f, kTowerConcrete * 0.8f, Material::Concrete);
        beam(mb, foot, top2, 0.45f, kTowerConcrete * 0.8f, Material::Concrete);
    }
    if (far) // the skirt reads as a dark band from afar
        mb.cylinder({c.x, g, c.y}, rLeg * 0.98f, y0, glm::vec3(0.18f), Material::Plain, 14, false, false);
    // The basin: dark water under the fill.
    mb.cylinder({c.x, g, c.y}, rLeg + 3.0f, 0.6f, kConcrete * 0.8f, Material::Concrete, far ? 14 : 48, false, true);
    if (!far) {
        mb.quadXZ(c.x - rLeg * 0.7f, c.y - rLeg * 0.7f, c.x + rLeg * 0.7f, c.y + rLeg * 0.7f, g + 0.62f, glm::vec3(0.12f, 0.14f, 0.15f),
                  Material::Plain);
        // The fill packs inside, seen through the legs: a dark ring.
        mb.cylinder({c.x, g + 1.0f, c.y}, rLeg - 2.0f, y0 - 2.0f, glm::vec3(0.22f, 0.22f, 0.21f), Material::Plain, 32, false, false);
    }
}

void containment(MeshBuilder& mb, const PlantLayout& p, glm::vec2 c, bool far)
{
    const float g = p.ground;
    mb.texture = surfaces().concreteWall;
    mb.cylinder({c.x, g, c.y}, p.containR, p.containH, kDome, Material::Concrete, far ? 14 : 48, false, false);
    mb.texture = -1;
    mb.ellipsoid({c.x, g + p.containH, c.y}, {p.containR, p.domeRise, p.containR}, kDome, Material::Concrete, far ? 14 : 40, far ? 6 : 14);
    if (!far) {
        // The tendon buttresses (three ribs) and the equipment hatch.
        for (int k = 0; k < 3; ++k) {
            const float a = 2.0f * kPi * float(k) / 3.0f + 0.4f;
            const glm::vec2 d{std::cos(a), std::sin(a)};
            const glm::vec2 q = c + d * (p.containR + 0.6f);
            mb.box({q.x - 1.2f, g, q.y - 1.2f}, {q.x + 1.2f, g + p.containH, q.y + 1.2f}, kDome * 0.95f, Material::Concrete);
        }
        mb.box({c.x - 4.0f, g, c.y - p.containR - 3.0f}, {c.x + 4.0f, g + 9.0f, c.y - p.containR + 1.0f}, kConcrete * 0.85f, Material::Concrete);
    }
}

void hall(MeshBuilder& mb, glm::vec2 c, glm::vec2 half, float g, float h, const glm::vec3& color, bool clad, bool far)
{
    mb.texture = clad ? surfaces().metal : surfaces().concreteWall;
    mb.box({c.x - half.x, g, c.y - half.y}, {c.x + half.x, g + h, c.y + half.y}, color, Material::Plain);
    mb.texture = surfaces().roofGravel;
    mb.quadXZ(c.x - half.x, c.y - half.y, c.x + half.x, c.y + half.y, g + h + 0.02f, glm::vec3(0.55f), Material::Plain);
    mb.texture = -1;
    if (far)
        return;
    // Parapet and a band of high windows.
    mb.box({c.x - half.x, g + h, c.y - half.y}, {c.x + half.x, g + h + 0.9f, c.y - half.y + 0.4f}, color * 0.9f, Material::Plain);
    mb.box({c.x - half.x, g + h, c.y + half.y - 0.4f}, {c.x + half.x, g + h + 0.9f, c.y + half.y}, color * 0.9f, Material::Plain);
    for (float s : {-1.0f, 1.0f}) {
        const float z = c.y + s * (half.y + 0.03f);
        const glm::vec3 a{c.x - half.x + 2.0f, g + h - 6.0f, z}, b{c.x + half.x - 2.0f, g + h - 6.0f, z};
        if (s > 0)
            mb.quad(a, b, b + glm::vec3(0, 3.5f, 0), a + glm::vec3(0, 3.5f, 0), glm::vec3(0.2f, 0.24f, 0.27f), Material::Glass);
        else
            mb.quad(b, a, a + glm::vec3(0, 3.5f, 0), b + glm::vec3(0, 3.5f, 0), glm::vec3(0.2f, 0.24f, 0.27f), Material::Glass);
    }
}

void fence(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, bool far)
{
    if (far)
        return;
    const float len = glm::length(b - a);
    const glm::vec3 d = (b - a) / len;
    const int posts = std::max(1, int(len / 3.0f));
    for (int i = 0; i <= posts; ++i) {
        const glm::vec3 q = a + d * (len * float(i) / float(posts));
        mb.box(q - glm::vec3(0.05f, 0.0f, 0.05f), q + glm::vec3(0.05f, 3.0f, 0.05f), kSteel, Material::Metal);
    }
    for (float y : {0.35f, 1.5f, 2.95f})
        beam(mb, a + glm::vec3(0, y, 0), b + glm::vec3(0, y, 0), 0.03f, kSteel);
    // Barbed wire / razor coil along the top.
    beam(mb, a + glm::vec3(0, 3.35f, 0), b + glm::vec3(0, 3.35f, 0), 0.12f, kSteel * 0.8f);
}

} // namespace

const LandmarkPlacement* plantPlacement(const World& world)
{
    for (const LandmarkPlacement& l : world.landmarks())
        if (l.id == LandmarkId::KaskawPoint)
            return &l;
    return nullptr;
}

PlantLayout plantLayout(const World& world)
{
    const LandmarkPlacement* l = plantPlacement(world);
    return l ? plantLayout(world, *l) : PlantLayout{};
}

PlantLayout plantLayout(const World& world, const LandmarkPlacement& l)
{
    PlantLayout p;
    p.valid = true;
    p.min = l.min + glm::vec2(4.0f);
    p.max = l.max - glm::vec2(4.0f);
    const glm::vec2 c = (p.min + p.max) * 0.5f;
    p.centre = c;
    p.ground = world.settings().kerbHeight;
    const float w = p.max.x - p.min.x;
    p.towers[0] = {c.x - w * 0.30f, c.y - 120.0f};
    p.towers[1] = {c.x - w * 0.30f, c.y + 120.0f};
    p.units[0] = {c.x + 30.0f, c.y - 85.0f};
    p.units[1] = {c.x + 30.0f, c.y + 85.0f};
    p.turbine[0] = {c.x + 125.0f, c.y - 85.0f};
    p.turbine[1] = {c.x + 125.0f, c.y + 85.0f};
    p.aux = {c.x + 30.0f, c.y};
    p.stack = {c.x - 12.0f, c.y};
    p.diesel = {c.x - 70.0f, c.y + 35.0f};
    p.switchyardMin = {c.x - 135.0f, c.y - 62.0f};
    p.switchyardMax = {c.x - 45.0f, c.y - 8.0f};
    p.gate = {c.x + 30.0f, p.max.y};
    p.gatehouse = {c.x + 50.0f, p.max.y - 10.0f};
    p.unit0 = {p.max.x - 62.0f, p.max.y - 62.0f};
    p.unit0Annex = p.unit0 + glm::vec2(-20.0f, 4.0f);
    return p;
}

glm::vec3 towerTop(const PlantLayout& p, int tower)
{
    const glm::vec2 c = p.towers[tower & 1];
    return {c.x, p.ground + p.towerHeight, c.y};
}

void buildPlant(MeshBuilder& mb, const World& world, const LandmarkPlacement& l, bool far, const glm::vec2* lo, const glm::vec2* hi)
{
    const PlantLayout p = plantLayout(world, l);
    const float g = p.ground;
    const Surfaces& sf = surfaces();
    // The ground: concrete roads and pads over gravel, the whole fenced site.
    {
        glm::vec2 a = l.min, b = l.max;
        if (lo) {
            a = glm::max(a, *lo);
            b = glm::min(b, *hi);
        }
        if (a.x < b.x && a.y < b.y) {
            mb.texture = sf.concrete;
            mb.box({a.x, 0.0f, a.y}, {b.x, g - 0.01f, b.y}, kGravel, Material::Concrete);
            mb.texture = sf.concrete;
            mb.quadXZ(a.x, a.y, b.x, b.y, g, kGravel, Material::Concrete);
            mb.texture = -1;
        }
    }
    auto pad = [&](glm::vec2 c, glm::vec2 half) {
        mb.texture = sf.concrete;
        mb.quadXZ(c.x - half.x, c.y - half.y, c.x + half.x, c.y + half.y, g + 0.03f, glm::vec3(0.85f), Material::Concrete);
        mb.texture = -1;
    };
    for (int i = 0; i < 2; ++i)
        if (owns(p.towers[i], lo, hi) && !lotRemoved(destruction::kHeroIdBase | uint64_t(1 + i))) // brought down: destruction/HeroSystem draws it
            coolingTower(mb, p, p.towers[i], far);
    for (int i = 0; i < 2; ++i) {
        if (owns(p.units[i], lo, hi)) {
            pad(p.units[i], glm::vec2(p.containR + 8.0f));
            containment(mb, p, p.units[i], far);
        }
        if (owns(p.turbine[i], lo, hi)) {
            pad(p.turbine[i], p.turbineHalf + glm::vec2(6.0f));
            hall(mb, p.turbine[i], p.turbineHalf, g, p.turbineH, kCladding, true, far);
            // The low switchgear wing and the big step-up transformers on the east side.
            hall(mb, p.turbine[i] + glm::vec2(0.0f, i == 0 ? -p.turbineHalf.y - 6.0f : p.turbineHalf.y + 6.0f), {p.turbineHalf.x * 0.6f, 6.0f}, g,
                 12.0f, kConcrete, false, far);
            for (int t = 0; t < 3; ++t) {
                const glm::vec2 q = p.turbine[i] + glm::vec2(p.turbineHalf.x + 9.0f, -12.0f + 12.0f * float(t));
                mb.box({q.x - 3.0f, g, q.y - 4.0f}, {q.x + 3.0f, g + 6.5f, q.y + 4.0f}, glm::vec3(0.36f, 0.40f, 0.36f), Material::Metal);
                if (!far)
                    for (int f = 0; f < 3; ++f)
                        mb.cylinder({q.x - 1.5f + 1.5f * float(f), g + 6.5f, q.y}, 0.35f, 3.2f, glm::vec3(0.55f, 0.42f, 0.3f), Material::Plain, 8);
            }
        }
    }
    if (owns(p.aux, lo, hi)) {
        pad(p.aux, p.auxHalf + glm::vec2(6.0f));
        hall(mb, p.aux, p.auxHalf, g, p.auxH, kConcrete, false, far);
        // The control room's bank of windows (the only ones in the building) and the logo.
        if (!far) {
            const float z = p.aux.y + p.auxHalf.y + 0.04f;
            mb.quad({p.aux.x - 12.0f, g + 9.0f, z}, {p.aux.x + 12.0f, g + 9.0f, z}, {p.aux.x + 12.0f, g + 12.0f, z}, {p.aux.x - 12.0f, g + 12.0f, z},
                    glm::vec3(0.25f, 0.3f, 0.33f), Material::Window);
            if (const SignRef* s = signNamed("Lakeshore Electric"))
                wallSign(mb, {p.aux.x, g + p.auxH - 5.0f, z + 0.05f}, {0, 0, 1}, 3.0f, *s, 30.0f);
        }
    }
    if (owns(p.stack, lo, hi) && !lotRemoved(destruction::kHeroIdBase | 3u)) {
        // The vent stack: concrete, with the aviation bands near the top.
        const float bandFrom = p.stackH - 18.0f;
        mb.cylinder({p.stack.x, g, p.stack.y}, p.stackR, bandFrom, kConcrete, Material::Concrete, far ? 8 : 20, false, false);
        for (int b = 0; b < 6; ++b)
            mb.cylinder({p.stack.x, g + bandFrom + 3.0f * float(b), p.stack.y}, p.stackR * 0.97f, 3.0f,
                        b % 2 ? glm::vec3(0.92f) : glm::vec3(0.78f, 0.12f, 0.1f), Material::Plain, far ? 8 : 20, false, b == 5);
        if (!far)
            mb.ellipsoid({p.stack.x, g + p.stackH + 0.4f, p.stack.y}, glm::vec3(0.35f), {1.0f, 0.1f, 0.05f}, Material::Emissive, 8, 6);
    }
    if (owns(p.diesel, lo, hi)) {
        pad(p.diesel, p.dieselHalf + glm::vec2(5.0f));
        hall(mb, p.diesel, p.dieselHalf, g, p.dieselH, kConcrete * 0.95f, false, far);
        for (int d = 0; d < 4; ++d) {
            const glm::vec2 q{p.diesel.x - p.dieselHalf.x + 6.0f + 12.0f * float(d), p.diesel.y};
            mb.cylinder({q.x, g + p.dieselH, q.y}, 0.55f, 5.0f, glm::vec3(0.3f, 0.28f, 0.26f), Material::Metal, far ? 6 : 12);
        }
        // Their fuel oil tank.
        mb.cylinder({p.diesel.x + p.dieselHalf.x + 10.0f, g, p.diesel.y}, 5.0f, 7.0f, glm::vec3(0.82f, 0.8f, 0.74f), Material::Metal, far ? 8 : 24);
    }
    if (owns((p.switchyardMin + p.switchyardMax) * 0.5f, lo, hi)) {
        const glm::vec2 a = p.switchyardMin, b = p.switchyardMax;
        mb.texture = sf.sand;
        mb.quadXZ(a.x, a.y, b.x, b.y, g + 0.04f, kGravel * 0.9f, Material::Plain);
        mb.texture = -1;
        // Gantries the lines come in on, and transformers / breakers under them.
        for (float x = a.x + 8.0f; x < b.x - 4.0f; x += 16.0f) {
            for (float z : {a.y + 6.0f, b.y - 6.0f})
                for (float s : {-5.0f, 5.0f}) {
                    if (far)
                        mb.box({x + s - 0.3f, g, z - 0.3f}, {x + s + 0.3f, g + 18.0f, z + 0.3f}, kSteel, Material::Metal);
                    else
                        beam(mb, {x + s, g, z}, {x + s, g + 18.0f, z}, 0.35f, kSteel);
                }
            if (!far) {
                beam(mb, {x - 5.0f, g + 18.0f, a.y + 6.0f}, {x - 5.0f, g + 18.0f, b.y - 6.0f}, 0.3f, kSteel);
                beam(mb, {x + 5.0f, g + 18.0f, a.y + 6.0f}, {x + 5.0f, g + 18.0f, b.y - 6.0f}, 0.3f, kSteel);
                for (float z = a.y + 14.0f; z < b.y - 10.0f; z += 10.0f) {
                    mb.box({x - 1.6f, g, z - 1.2f}, {x + 1.6f, g + 3.2f, z + 1.2f}, glm::vec3(0.4f, 0.43f, 0.4f), Material::Metal);
                    mb.cylinder({x, g + 3.2f, z}, 0.25f, 2.5f, glm::vec3(0.6f, 0.45f, 0.32f), Material::Plain, 8);
                }
            }
        }
        fence(mb, {a.x, g, a.y}, {b.x, g, a.y}, far);
        fence(mb, {b.x, g, a.y}, {b.x, g, b.y}, far);
        fence(mb, {b.x, g, b.y}, {a.x, g, b.y}, far);
        fence(mb, {a.x, g, b.y}, {a.x, g, a.y}, far);
    }
    if (owns(p.gatehouse, lo, hi)) {
        hall(mb, p.gatehouse, {6.0f, 4.0f}, g, 4.0f, kConcrete, false, far);
        if (!far) {
            // Barrier arm, the warning sign.
            mb.box({p.gate.x - p.gateHalf, g + 1.0f, p.gate.y - 2.0f}, {p.gate.x + p.gateHalf, g + 1.15f, p.gate.y - 1.85f}, {0.9f, 0.15f, 0.1f},
                   Material::Plain);
            if (const SignRef* s = signNamed("KASKAW POINT NUCLEAR GENERATING STATION")) {
                const glm::vec2 q = p.gate + glm::vec2(-p.gateHalf - 18.0f, 6.0f);
                mb.box({q.x - 9.0f, g, q.y - 0.4f}, {q.x + 9.0f, g + 1.0f, q.y + 0.4f}, glm::vec3(0.6f, 0.58f, 0.55f), Material::Concrete);
                wallSign(mb, {q.x, g + 2.2f, q.y + 0.45f}, {0, 0, 1}, 2.0f, *s, 17.0f);
                mb.box({q.x - 9.0f, g + 1.0f, q.y - 0.3f}, {q.x + 9.0f, g + 3.4f, q.y + 0.4f}, glm::vec3(0.94f), Material::Plain);
            }
            if (const SignRef* s = signNamed("PROTECTED AREA - AUTHORIZED PERSONNEL ONLY"))
                wallSign(mb, {p.gate.x + p.gateHalf + 6.0f, g + 2.0f, p.gate.y + 0.2f}, {0, 0, 1}, 0.9f, *s, 7.0f);
        }
    }
    // The outer fence, owned piece by piece by whichever chunk holds its middle; the gate gap in the south side.
    {
        const glm::vec2 a = p.min, b = p.max;
        const float step = 39.0f;
        auto run = [&](glm::vec2 from, glm::vec2 to) {
            const float len = glm::length(to - from);
            const int n = std::max(1, int(std::ceil(len / step)));
            for (int i = 0; i < n; ++i) {
                const glm::vec2 s = from + (to - from) * (float(i) / float(n)), e = from + (to - from) * (float(i + 1) / float(n));
                const glm::vec2 m = (s + e) * 0.5f;
                if (!owns(m, lo, hi))
                    continue;
                if (std::abs(s.y - p.gate.y) < 0.5f && std::abs(e.y - p.gate.y) < 0.5f) {
                    // Leave the gate open.
                    const float x0 = std::min(s.x, e.x), x1 = std::max(s.x, e.x);
                    const float g0 = p.gate.x - p.gateHalf, g1 = p.gate.x + p.gateHalf;
                    if (x1 > g0 && x0 < g1) {
                        if (x0 < g0)
                            fence(mb, {x0, g, s.y}, {g0, g, s.y}, far);
                        if (x1 > g1)
                            fence(mb, {g1, g, s.y}, {x1, g, s.y}, far);
                        continue;
                    }
                }
                fence(mb, {s.x, g, s.y}, {e.x, g, e.y}, far);
            }
        };
        run({a.x, a.y}, {b.x, a.y});
        run({b.x, a.y}, {b.x, b.y});
        run({b.x, b.y}, {a.x, b.y});
        run({a.x, b.y}, {a.x, a.y});
    }
}

redline::MeshData buildUnit0(const PlantLayout& p, int state)
{
    MeshBuilder mb;
    const float g = p.ground;
    const glm::vec2 c = p.unit0;
    const glm::vec3 old{0.62f, 0.6f, 0.55f}; // 1950s concrete, stained
    mb.texture = surfaces().concreteWall;
    if (state == 0) {
        mb.cylinder({c.x, g, c.y}, p.unit0R, p.unit0H, old, Material::Concrete, 36, false, false);
        mb.texture = -1;
        mb.ellipsoid({c.x, g + p.unit0H, c.y}, {p.unit0R, p.unit0DomeRise, p.unit0R}, old * 0.95f, Material::Concrete, 32, 12);
    } else {
        // Blown out: the dome gone, the wall torn down to a ragged ring, the steel showing.
        const int seg = 36;
        for (int i = 0; i < seg; ++i) {
            const float a0 = 2.0f * kPi * float(i) / float(seg), a1 = 2.0f * kPi * float(i + 1) / float(seg);
            const float h0 = p.unit0H * (0.45f + 0.4f * std::abs(std::sin(float(i) * 1.7f))), h1 = p.unit0H * (0.45f + 0.4f * std::abs(std::sin(float(i + 1) * 1.7f)));
            const glm::vec3 b0{c.x + std::cos(a0) * p.unit0R, g, c.y + std::sin(a0) * p.unit0R}, b1{c.x + std::cos(a1) * p.unit0R, g, c.y + std::sin(a1) * p.unit0R};
            mb.quad(b0, b0 + glm::vec3(0, h0, 0), b1 + glm::vec3(0, h1, 0), b1, old * 0.6f, Material::Concrete);
            mb.quad(b1, b1 + glm::vec3(0, h1, 0), b0 + glm::vec3(0, h0, 0), b0, glm::vec3(0.12f), Material::Concrete);
            if (i % 3 == 0)
                beam(mb, b0 + glm::vec3(0, h0, 0), b0 + glm::vec3(0, h0 + 3.0f, 0) + glm::vec3(std::cos(a0), 0, std::sin(a0)) * 1.5f, 0.08f, kSteel * 0.6f);
        }
        mb.texture = -1;
        // Inside: the scorched operating floor heaped with the roof that came down
        // on it (no glow: the core is deep in its vessel, under all of this).
        mb.quadXZ(c.x - p.unit0R, c.y - p.unit0R, c.x + p.unit0R, c.y + p.unit0R, g + 3.0f, glm::vec3(0.08f), Material::Plain);
        for (int r = 0; r < 9; ++r) {
            const float a = float(r) * 0.7f, d = p.unit0R * 0.55f * std::abs(std::sin(float(r) * 1.9f));
            const glm::vec3 q{c.x + std::cos(a) * d, g + 3.0f, c.y + std::sin(a) * d};
            const float s = 1.2f + 1.6f * std::abs(std::cos(float(r) * 0.9f));
            mb.box(q - glm::vec3(s, 0.0f, s * 0.7f), q + glm::vec3(s, s * 0.6f, s * 0.7f), old * 0.45f, Material::Concrete);
        }
        // Rubble heaped round the base.
        for (int r = 0; r < 14; ++r) {
            const float a = float(r) * 0.45f;
            const float d = p.unit0R + 2.0f + 6.0f * std::abs(std::sin(float(r) * 2.3f));
            const glm::vec3 q{c.x + std::cos(a) * d, g, c.y + std::sin(a) * d};
            const float s = 0.8f + 1.4f * std::abs(std::cos(float(r) * 1.3f));
            mb.box(q - glm::vec3(s, 0.0f, s * 0.8f), q + glm::vec3(s, s * 0.9f, s * 0.8f), old * 0.55f, Material::Concrete);
        }
    }
    mb.texture = surfaces().concreteWall;
    // The annex: a windowless box with a steel door, rust running from the roof.
    const glm::vec2 a = p.unit0Annex;
    const float ah = state == 0 ? p.unit0AnnexH : p.unit0AnnexH * 0.7f;
    mb.box({a.x - p.unit0AnnexHalf.x, g, a.y - p.unit0AnnexHalf.y}, {a.x + p.unit0AnnexHalf.x, g + ah, a.y + p.unit0AnnexHalf.y}, old * 0.9f,
           Material::Concrete);
    mb.texture = -1;
    mb.box({a.x - 1.2f, g, a.y + p.unit0AnnexHalf.y}, {a.x + 1.2f, g + 2.4f, a.y + p.unit0AnnexHalf.y + 0.1f}, glm::vec3(0.3f, 0.2f, 0.15f),
           Material::Metal);
    // Its own fence (always standing).
    const glm::vec2 lo = c - p.unit0FenceHalf, hi = c + p.unit0FenceHalf;
    fence(mb, {lo.x, g, lo.y}, {hi.x, g, lo.y}, false);
    fence(mb, {hi.x, g, lo.y}, {hi.x, g, hi.y}, false);
    fence(mb, {hi.x, g, hi.y}, {c.x + 4.0f, g, hi.y}, false);
    fence(mb, {c.x - 4.0f, g, hi.y}, {lo.x, g, hi.y}, false);
    fence(mb, {lo.x, g, hi.y}, {lo.x, g, lo.y}, false);
    return mb.data();
}

void unit0Colliders(const PlantLayout& p, std::vector<redline::Bounds>& out)
{
    const float g = p.ground;
    const glm::vec2 c = p.unit0;
    const float r = p.unit0R * 0.92f;
    auto box = [&](glm::vec3 a, glm::vec3 b) {
        redline::Bounds bb;
        bb.include(a);
        bb.include(b);
        out.push_back(bb);
    };
    box({c.x - r, g, c.y - r}, {c.x + r, g + p.unit0H, c.y + r});
    const glm::vec2 a = p.unit0Annex;
    box({a.x - p.unit0AnnexHalf.x, g, a.y - p.unit0AnnexHalf.y}, {a.x + p.unit0AnnexHalf.x, g + p.unit0AnnexH * 0.7f, a.y + p.unit0AnnexHalf.y});
    const glm::vec2 lo = c - p.unit0FenceHalf, hi = c + p.unit0FenceHalf;
    box({lo.x, g, lo.y - 0.05f}, {hi.x, g + 3.0f, lo.y + 0.05f});
    box({hi.x - 0.05f, g, lo.y}, {hi.x + 0.05f, g + 3.0f, hi.y});
    box({lo.x - 0.05f, g, lo.y}, {lo.x + 0.05f, g + 3.0f, hi.y});
    box({c.x + 4.0f, g, hi.y - 0.05f}, {hi.x, g + 3.0f, hi.y + 0.05f});
    box({lo.x, g, hi.y - 0.05f}, {c.x - 4.0f, g + 3.0f, hi.y + 0.05f});
}

} // namespace sandbox::nuclear
