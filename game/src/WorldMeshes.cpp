#include "WorldMeshes.h"
#include "Random.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <redline/MeshBuilder.h>

using redline::Material;
using redline::MeshBuilder;

namespace sandbox {

namespace {

// Colours are sRGB (what you'd pick in a paint program).
const glm::vec3 kAsphalt{0.21f, 0.21f, 0.22f};
const glm::vec3 kSidewalk{0.66f, 0.65f, 0.62f};
const glm::vec3 kMarkingWhite{0.86f, 0.86f, 0.84f};
const glm::vec3 kMarkingYellow{0.90f, 0.70f, 0.18f};
const glm::vec3 kRoofTar{0.30f, 0.30f, 0.32f};
const glm::vec3 kMetal{0.42f, 0.43f, 0.45f};
const glm::vec3 kTrunk{0.36f, 0.26f, 0.18f};
const glm::vec3 kGrass{0.36f, 0.55f, 0.24f};
const glm::vec3 kCountryGrass{0.45f, 0.50f, 0.33f};
const glm::vec3 kSoil{0.30f, 0.23f, 0.17f};

const glm::vec3 kFacadeColors[] = {
    {0.58f, 0.32f, 0.24f}, // brick
    {0.80f, 0.72f, 0.56f}, // sandstone
    {0.72f, 0.72f, 0.70f}, // concrete
    {0.88f, 0.85f, 0.75f}, // cream
    {0.40f, 0.40f, 0.43f}, // charcoal
    {0.76f, 0.47f, 0.34f}, // terracotta
    {0.55f, 0.76f, 0.73f}, // seafoam (coastal city pastels)
    {0.92f, 0.70f, 0.67f}, // salmon pink
    {0.95f, 0.90f, 0.80f}, // white stucco
};
const glm::vec3 kHouseColors[] = {
    {0.93f, 0.90f, 0.82f}, {0.75f, 0.84f, 0.88f}, {0.95f, 0.86f, 0.62f}, {0.80f, 0.88f, 0.76f},
    {0.88f, 0.76f, 0.72f}, {0.70f, 0.66f, 0.60f},
};
const glm::vec3 kRoofColors[] = {{0.35f, 0.22f, 0.18f}, {0.25f, 0.26f, 0.29f}, {0.45f, 0.30f, 0.22f}, {0.30f, 0.34f, 0.30f}};
const glm::vec3 kGlassTints[] = {
    {0.45f, 0.62f, 0.75f}, // blue
    {0.50f, 0.62f, 0.55f}, // green
    {0.62f, 0.52f, 0.42f}, // bronze
    {0.55f, 0.58f, 0.62f}, // grey
};
const glm::vec3 kCarColors[] = {
    {0.75f, 0.10f, 0.10f}, {0.92f, 0.92f, 0.90f}, {0.10f, 0.10f, 0.12f}, {0.20f, 0.30f, 0.62f},
    {0.62f, 0.64f, 0.66f}, {0.95f, 0.78f, 0.15f}, {0.10f, 0.45f, 0.40f}, {0.85f, 0.45f, 0.70f},
};
const glm::vec3 kFieldColors[] = {
    {0.45f, 0.50f, 0.33f}, // pasture
    {0.72f, 0.64f, 0.38f}, // wheat
    {0.42f, 0.33f, 0.24f}, // ploughed soil
    {0.40f, 0.56f, 0.28f}, // green crops
};

template <typename T, size_t N>
const T& pick(Random& rng, const T (&items)[N])
{
    return items[rng.next() % N];
}

glm::vec3 vary(Random& rng, glm::vec3 c, float amount)
{
    return glm::clamp(c * rng.range(1.0f - amount, 1.0f + amount), glm::vec3(0.0f), glm::vec3(1.0f));
}

float noise2(glm::vec2 p, uint64_t seed)
{
    const glm::vec2 i = glm::floor(p), f = p - i;
    auto corner = [&](float dx, float dz) {
        return float(hashOf(seed, int64_t(i.x + dx), int64_t(i.y + dz)) >> 40) / float(1 << 24);
    };
    const glm::vec2 u = f * f * (3.0f - 2.0f * f);
    return glm::mix(glm::mix(corner(0, 0), corner(1, 0), u.x), glm::mix(corner(0, 1), corner(1, 1), u.x), u.y);
}

// A flat rectangle facing down (ceilings).
void quadXZDown(MeshBuilder& mb, float x0, float z0, float x1, float z1, float y, const glm::vec3& c, Material m)
{
    mb.quad({x0, y, z0}, {x1, y, z0}, {x1, y, z1}, {x0, y, z1}, c, m);
}

// A vertical rectangle between two ground points, facing `normal` (XZ).
void wallQuad(MeshBuilder& mb, glm::vec2 p0, glm::vec2 p1, float y0, float y1, glm::vec2 normal, const glm::vec3& c,
              Material m)
{
    const glm::vec2 d = p1 - p0;
    if (glm::dot(glm::vec2(-d.y, d.x), normal) < 0.0f)
        std::swap(p0, p1);
    mb.quad({p0.x, y0, p0.y}, {p1.x, y0, p1.y}, {p1.x, y1, p1.y}, {p0.x, y1, p0.y}, c, m);
}

// A wall from p0 to p1 with a doorway (centred at `door`, 0..1 along the wall).
void wallWithDoor(MeshBuilder& mb, glm::vec2 p0, glm::vec2 p1, float y0, float y1, glm::vec2 normal, float door,
                  float doorW, float doorH, const glm::vec3& c, Material m)
{
    const float len = glm::length(p1 - p0);
    const glm::vec2 dir = (p1 - p0) / len;
    const float a = door * len - doorW * 0.5f, b = door * len + doorW * 0.5f;
    wallQuad(mb, p0, p0 + dir * a, y0, y1, normal, c, m);
    wallQuad(mb, p0 + dir * b, p1, y0, y1, normal, c, m);
    wallQuad(mb, p0 + dir * a, p0 + dir * b, y0 + doorH, y1, normal, c, m);
}

// A road segment's frame: "along" runs with traffic, "across" runs kerb to kerb.
struct RoadFrame {
    bool alongX;
    float centre; // across-coordinate of the centre line

    void rect(MeshBuilder& mb, float a0, float a1, float c0, float c1, float y, const glm::vec3& color,
              Material m) const
    {
        if (a0 > a1) std::swap(a0, a1);
        if (c0 > c1) std::swap(c0, c1);
        if (alongX)
            mb.quadXZ(a0, centre + c0, a1, centre + c1, y, color, m);
        else
            mb.quadXZ(centre + c0, a0, centre + c1, a1, y, color, m);
    }

    void box(MeshBuilder& mb, float a0, float a1, float c0, float c1, float y0, float y1, const glm::vec3& color,
             Material m) const
    {
        if (a0 > a1) std::swap(a0, a1);
        if (c0 > c1) std::swap(c0, c1);
        if (alongX)
            mb.box({a0, y0, centre + c0}, {a1, y1, centre + c1}, color, m);
        else
            mb.box({centre + c0, y0, a0}, {centre + c1, y1, a1}, color, m);
    }
};

void parkedCar(MeshBuilder& mb, const RoadFrame& f, float a, float c, Random& rng)
{
    const glm::vec3 paint = pick(rng, kCarColors);
    const float len = rng.range(4.1f, 4.8f), wid = 1.8f;
    f.box(mb, a - len * 0.45f, a + len * 0.45f, c - wid * 0.45f, c + wid * 0.45f, 0.0f, 0.42f, {0.06f, 0.06f, 0.07f},
          Material::Plain); // tyres / underside
    f.box(mb, a - len * 0.5f, a + len * 0.5f, c - wid * 0.5f, c + wid * 0.5f, 0.38f, 1.0f, paint, Material::Plain);
    const float cabinShift = rng.range(-0.3f, 0.1f) * len;
    f.box(mb, a + cabinShift - len * 0.24f, a + cabinShift + len * 0.24f, c - wid * 0.42f, c + wid * 0.42f, 1.0f,
          1.45f, {0.16f, 0.2f, 0.25f}, Material::Glass);
}

// Lane markings, crosswalks and parked cars for one road between two intersections.
void roadMarkings(MeshBuilder& mb, const RoadFrame& f, float a0, float a1, bool town, const WorldSettings& s,
                  Random& rng)
{
    constexpr float y = 0.03f; // just above the asphalt
    const float half = s.laneWidth * 2.0f;
    const float side = f.alongX ? 1.0f : -1.0f; // traffic drives on the right

    // Double yellow centre line.
    f.rect(mb, a0 + 4.5f, a1 - 4.5f, 0.08f, 0.2f, y, kMarkingYellow, Material::Plain);
    f.rect(mb, a0 + 4.5f, a1 - 4.5f, -0.2f, -0.08f, y, kMarkingYellow, Material::Plain);

    // Dashed lane dividers.
    for (float a = a0 + 6.0f; a + 3.0f < a1 - 5.0f; a += 9.0f) {
        f.rect(mb, a, a + 3.0f, s.laneWidth - 0.07f, s.laneWidth + 0.07f, y, kMarkingWhite, Material::Plain);
        f.rect(mb, a, a + 3.0f, -s.laneWidth - 0.07f, -s.laneWidth + 0.07f, y, kMarkingWhite, Material::Plain);
    }
    if (!town)
        return; // country roads: no crossings or parking

    for (float c = -half + 0.4f; c + 0.55f <= half - 0.3f; c += 1.1f) {
        f.rect(mb, a0 + 0.6f, a0 + 3.4f, c, c + 0.55f, y, kMarkingWhite, Material::Plain);
        f.rect(mb, a1 - 3.4f, a1 - 0.6f, c, c + 0.55f, y, kMarkingWhite, Material::Plain);
    }
    f.rect(mb, a1 - 4.3f, a1 - 3.9f, side * 0.3f, side * half, y, kMarkingWhite, Material::Plain);
    f.rect(mb, a0 + 3.9f, a0 + 4.3f, -side * 0.3f, -side * half, y, kMarkingWhite, Material::Plain);

    const float kerbLane = s.laneWidth * 1.5f;
    for (float a = a0 + 10.0f; a < a1 - 10.0f; a += 6.5f) {
        if (rng.chance(0.3f)) parkedCar(mb, f, a, kerbLane, rng);
        if (rng.chance(0.3f)) parkedCar(mb, f, a + 3.0f, -kerbLane, rng);
    }
}

void tree(MeshBuilder& mb, glm::vec3 base, Random& rng, bool far)
{
    const float h = rng.range(2.2f, 3.0f);
    const glm::vec3 leaf = vary(rng, {0.28f, 0.48f, 0.20f}, 0.2f);
    const float r = rng.range(1.2f, 1.7f);
    if (far) { // one box is plenty from a distance
        mb.box(base + glm::vec3(-r, h - 0.3f, -r), base + glm::vec3(r, h + 2.6f, r), leaf, Material::Foliage);
        return;
    }
    mb.box(base + glm::vec3(-0.16f, 0, -0.16f), base + glm::vec3(0.16f, h, 0.16f), kTrunk, Material::Plain);
    mb.box(base + glm::vec3(-r, h - 0.3f, -r), base + glm::vec3(r, h + 1.8f, r), leaf, Material::Foliage);
    const float r2 = r * 0.65f;
    mb.box(base + glm::vec3(-r2, h + 1.8f, -r2), base + glm::vec3(r2, h + 2.8f, r2), leaf, Material::Foliage);
}

// out = direction toward the road.
void streetLamp(MeshBuilder& mb, glm::vec3 base, glm::vec3 out)
{
    constexpr float h = 7.0f;
    mb.box(base + glm::vec3(-0.25f, 0, -0.25f), base + glm::vec3(0.25f, 0.4f, 0.25f), kMetal, Material::Plain);
    mb.box(base + glm::vec3(-0.09f, 0, -0.09f), base + glm::vec3(0.09f, h, 0.09f), kMetal, Material::Plain);
    const glm::vec3 tip = base + out * 2.2f + glm::vec3(0, h - 0.2f, 0);
    const glm::vec3 lo = glm::min(base + glm::vec3(0, h - 0.25f, 0), tip), hi = glm::max(base + glm::vec3(0, h - 0.1f, 0), tip);
    mb.box(lo - glm::vec3(0.06f, 0, 0.06f), hi + glm::vec3(0.06f, 0, 0.06f), kMetal, Material::Plain);
    mb.box(tip + glm::vec3(-0.35f, -0.2f, -0.35f), tip + glm::vec3(0.35f, 0.0f, 0.35f), {1.0f, 0.95f, 0.8f},
           Material::Emissive);
}

// ---- Shops ------------------------------------------------------------------

constexpr float kShopHeight = 4.2f;  // ground floor, floor to the slab above
constexpr float kWall = 0.3f;
constexpr float kDoorW = 2.2f, kDoorH = 2.9f;

// The room inside a shop, in its own coordinates: u runs along the front wall,
// v runs from the front wall to the back. Converts boxes to world space.
struct Room {
    glm::vec2 corner;  // world X/Z of the front-left inside corner
    glm::vec2 uDir, vDir;
    float width, depth, floorY;

    glm::vec2 at(float u, float v) const { return corner + uDir * u + vDir * v; }
    void box(MeshBuilder& mb, float u0, float u1, float v0, float v1, float y0, float y1, const glm::vec3& c,
             Material m = Material::Interior) const
    {
        const glm::vec2 a = at(u0, v0), b = at(u1, v1);
        mb.box({std::min(a.x, b.x), floorY + y0, std::min(a.y, b.y)}, {std::max(a.x, b.x), floorY + y1, std::max(a.y, b.y)},
               c, m, /*skipBottom=*/false);
    }
};

Room shopRoom(const Lot& lot, float baseY)
{
    const float x0 = lot.x0 + kWall, x1 = lot.x1 - kWall, z0 = lot.z0 + kWall, z1 = lot.z1 - kWall;
    switch (lot.facing) {
    case 0: return {{x0, z0}, {1, 0}, {0, 1}, x1 - x0, z1 - z0, baseY};   // door on -Z
    case 1: return {{x1, z1}, {-1, 0}, {0, -1}, x1 - x0, z1 - z0, baseY}; // door on +Z
    case 2: return {{x0, z1}, {0, -1}, {1, 0}, z1 - z0, x1 - x0, baseY};  // door on -X
    default: return {{x1, z0}, {0, 1}, {-1, 0}, z1 - z0, x1 - x0, baseY}; // door on +X
    }
}

glm::vec3 shopSignColor(ShopKind k)
{
    switch (k) {
    case ShopKind::CornerStore: return {0.2f, 0.85f, 0.35f};
    case ShopKind::Diner: return {1.0f, 0.25f, 0.3f};
    default: return {0.95f, 0.55f, 0.95f};
    }
}

// The ground floor of a shop: walls with a real doorway, inside walls, floor
// and ceiling. Part of the detailed layer, so the doorway is never a fake.
void shopShell(MeshBuilder& mb, const Lot& lot, float baseY, const glm::vec3& facade)
{
    const float y0 = baseY, y1 = baseY + kShopHeight;
    const glm::vec2 c00{lot.x0, lot.z0}, c10{lot.x1, lot.z0}, c01{lot.x0, lot.z1}, c11{lot.x1, lot.z1};
    const glm::vec2 i00 = c00 + glm::vec2(kWall), i11 = c11 - glm::vec2(kWall);
    const glm::vec2 i10{i11.x, i00.y}, i01{i00.x, i11.y};
    const glm::vec3 wallIn{0.86f, 0.83f, 0.76f};

    struct Side { glm::vec2 a, b, ia, ib, n; };
    const Side sides[4] = {
        {c00, c10, i00, i10, {0, -1}},
        {c01, c11, i01, i11, {0, 1}},
        {c00, c01, i00, i01, {-1, 0}},
        {c10, c11, i10, i11, {1, 0}},
    };
    for (int i = 0; i < 4; ++i) {
        const Side& s = sides[i];
        if (i == lot.facing) {
            wallWithDoor(mb, s.a, s.b, y0, y1, s.n, 0.5f, kDoorW, kDoorH, facade, Material::Facade);
            wallWithDoor(mb, s.ia, s.ib, y0, y1, -s.n, 0.5f, kDoorW, kDoorH, wallIn, Material::Interior);
        } else {
            wallQuad(mb, s.a, s.b, y0, y1, s.n, facade, Material::Facade);
            wallQuad(mb, s.ia, s.ib, y0, y1, -s.n, wallIn, Material::Interior);
        }
    }

    const Room room = shopRoom(lot, baseY);
    // Door reveals: the thickness of the wall around the opening.
    const float du0 = room.width * 0.5f - kDoorW * 0.5f, du1 = room.width * 0.5f + kDoorW * 0.5f;
    const glm::vec2 outer = -room.vDir * kWall;
    const glm::vec2 l0 = room.at(du0, 0), r0 = room.at(du1, 0);
    wallQuad(mb, l0, l0 + outer, y0, y0 + kDoorH, room.uDir, facade * 0.8f, Material::Plain);
    wallQuad(mb, r0, r0 + outer, y0, y0 + kDoorH, -room.uDir, facade * 0.8f, Material::Plain);
    {
        const glm::vec2 a = glm::min(l0 + outer, r0), b = glm::max(l0 + outer, r0);
        quadXZDown(mb, a.x, a.y, b.x, b.y, y0 + kDoorH, facade * 0.8f, Material::Plain);
    }

    // Floor and ceiling.
    const glm::vec3 floorColor = lot.shop == ShopKind::Diner ? glm::vec3(0.75f, 0.72f, 0.68f)
                                 : lot.shop == ShopKind::Clothing ? glm::vec3(0.55f, 0.40f, 0.28f)
                                                                  : glm::vec3(0.82f, 0.82f, 0.80f);
    mb.quadXZ(i00.x, i00.y, i11.x, i11.y, y0 + 0.02f, floorColor, Material::Interior);
    quadXZDown(mb, i00.x, i00.y, i11.x, i11.y, y1 - 0.25f, {0.92f, 0.92f, 0.9f}, Material::Interior);
    // Threshold under the door, so you step from the sidewalk onto the shop floor.
    {
        const glm::vec2 a = glm::min(l0 + outer, r0), b = glm::max(l0 + outer, r0);
        mb.quadXZ(a.x, a.y, b.x, b.y, y0 + 0.02f, {0.3f, 0.3f, 0.3f}, Material::Plain);
    }

    // Lit sign above the door, and a dark doormat outside.
    const glm::vec2 signA = room.at(du0 - 1.6f, -kWall), signB = room.at(du1 + 1.6f, -kWall - 0.25f);
    mb.box({std::min(signA.x, signB.x), y0 + 3.15f, std::min(signA.y, signB.y)},
           {std::max(signA.x, signB.x), y0 + 3.85f, std::max(signA.y, signB.y)}, shopSignColor(lot.shop),
           Material::Emissive);
}

// Fittings inside a shop: shelves, counters, booths, lights. Its own layer,
// only loaded within ~150 m, because you can't see it from further away.
void shopInterior(MeshBuilder& mb, const Lot& lot, float baseY)
{
    const Room r = shopRoom(lot, baseY);
    Random rng(hashOf(lot.seed, 9));
    const glm::vec3 wood{0.45f, 0.30f, 0.20f}, white{0.9f, 0.9f, 0.88f}, steel{0.6f, 0.62f, 0.64f};
    const float ceiling = kShopHeight - 0.25f;

    // Ceiling light panels.
    for (float v = 2.0f; v < r.depth - 1.0f; v += 3.2f)
        for (float u = 2.0f; u < r.width - 1.0f; u += 3.2f)
            r.box(mb, u - 0.6f, u + 0.6f, v - 0.3f, v + 0.3f, ceiling - 0.04f, ceiling, {1.0f, 0.97f, 0.9f},
                  Material::Emissive);

    const float doorU0 = r.width * 0.5f - kDoorW * 0.5f - 0.6f;

    switch (lot.shop) {
    case ShopKind::CornerStore: {
        // Checkout counter by the door, a cigarette rack behind it.
        r.box(mb, 0.4f, doorU0, 1.6f, 2.4f, 0.0f, 1.0f, wood);
        r.box(mb, 0.3f, doorU0 + 0.1f, 1.55f, 2.45f, 1.0f, 1.05f, {0.15f, 0.15f, 0.16f});
        r.box(mb, 0.4f, doorU0 - 0.4f, 3.6f, 4.0f, 0.0f, 2.2f, {0.25f, 0.2f, 0.18f});
        // Aisles of shelves with stock on them.
        for (float u = r.width * 0.5f + kDoorW * 0.5f + 1.0f; u < r.width - 1.6f; u += 2.6f) {
            float v0 = 3.2f;
            while (v0 < r.depth - 3.5f) {
                const float v1 = std::min(r.depth - 2.8f, v0 + 6.0f);
                r.box(mb, u, u + 0.9f, v0, v1, 0.0f, 0.1f, steel);
                r.box(mb, u + 0.4f, u + 0.5f, v0, v1, 0.1f, 1.8f, steel);
                for (float y = 0.35f; y < 1.7f; y += 0.45f)
                    for (float v = v0 + 0.1f; v < v1 - 0.4f; v += rng.range(0.35f, 0.7f)) {
                        const glm::vec3 c = pick(rng, kCarColors);
                        r.box(mb, u + 0.05f, u + 0.85f, v, v + 0.3f, y, y + rng.range(0.2f, 0.35f), c);
                    }
                v0 = v1 + 1.5f; // a gap to walk across
            }
        }
        // Fridges along the back wall: glowing glass doors.
        r.box(mb, 0.5f, r.width - 0.5f, r.depth - 0.9f, r.depth, 0.0f, 2.3f, white);
        for (float u = 0.7f; u + 1.0f < r.width - 0.5f; u += 1.15f)
            r.box(mb, u, u + 1.0f, r.depth - 0.95f, r.depth - 0.9f, 0.2f, 2.1f, {0.22f, 0.30f, 0.36f},
                  Material::Emissive);
        break;
    }
    case ShopKind::Diner: {
        // Long counter with stools down one side.
        const float cu = r.width - 2.4f;
        r.box(mb, cu, cu + 0.8f, 3.0f, r.depth - 1.0f, 0.0f, 1.05f, {0.75f, 0.2f, 0.2f});
        r.box(mb, cu - 0.1f, cu + 0.9f, 2.9f, r.depth - 0.9f, 1.05f, 1.1f, white);
        r.box(mb, r.width - 0.6f, r.width, 3.0f, r.depth - 1.0f, 0.0f, 2.0f, steel); // kitchen pass
        for (float v = 3.5f; v < r.depth - 1.5f; v += 1.1f) {
            r.box(mb, cu - 0.75f, cu - 0.35f, v - 0.2f, v + 0.2f, 0.0f, 0.7f, steel);
            r.box(mb, cu - 0.8f, cu - 0.3f, v - 0.25f, v + 0.25f, 0.7f, 0.78f, {0.75f, 0.2f, 0.2f});
        }
        // Booths along the other wall: table between two benches.
        for (float v = 2.5f; v + 2.6f < r.depth - 0.5f; v += 2.8f) {
            r.box(mb, 0.0f, 1.6f, v, v + 0.5f, 0.0f, 1.2f, {0.6f, 0.12f, 0.14f});
            r.box(mb, 0.0f, 1.6f, v + 2.1f, v + 2.6f, 0.0f, 1.2f, {0.6f, 0.12f, 0.14f});
            r.box(mb, 0.0f, 1.4f, v + 0.8f, v + 1.8f, 0.72f, 0.78f, white);
            r.box(mb, 0.6f, 0.8f, v + 1.2f, v + 1.4f, 0.0f, 0.72f, steel);
        }
        break;
    }
    default: { // Clothing
        r.box(mb, 0.4f, doorU0, 1.8f, 2.6f, 0.0f, 1.0f, {0.2f, 0.2f, 0.22f});
        for (float v = 3.5f; v < r.depth - 1.5f; v += 2.4f)
            for (float u = 1.0f; u + 2.0f < r.width - 0.8f; u += 3.2f) {
                r.box(mb, u, u + 2.0f, v, v + 0.06f, 1.5f, 1.56f, steel); // rail
                r.box(mb, u, u + 0.06f, v, v + 0.06f, 0.0f, 1.5f, steel);
                r.box(mb, u + 1.94f, u + 2.0f, v, v + 0.06f, 0.0f, 1.5f, steel);
                for (float x = u + 0.1f; x < u + 1.9f; x += 0.12f) {
                    const glm::vec3 c = vary(rng, pick(rng, kHouseColors), 0.5f);
                    r.box(mb, x, x + 0.08f, v - 0.25f, v + 0.31f, 0.55f, 1.45f, c);
                }
            }
        // Mannequins in the window.
        for (float u : {1.2f, r.width - 1.2f}) {
            r.box(mb, u - 0.25f, u + 0.25f, 0.8f, 1.2f, 0.0f, 0.1f, steel);
            r.box(mb, u - 0.2f, u + 0.2f, 0.9f, 1.1f, 0.9f, 1.6f, pick(rng, kCarColors));
            r.box(mb, u - 0.1f, u + 0.1f, 0.92f, 1.08f, 1.6f, 1.85f, white);
        }
        break;
    }
    }
}

// ---- Buildings ----------------------------------------------------------------

void house(MeshBuilder& mb, const Lot& lot, float baseY, bool far)
{
    Random rng(lot.seed);
    const glm::vec3 wall = vary(rng, pick(rng, kHouseColors), 0.06f);
    const glm::vec3 roof = pick(rng, kRoofColors);
    const int floors = rng.range(1, 2);
    // Houses don't fill the lot: a yard all round.
    const float inset = rng.range(1.0f, 3.0f);
    const float x0 = lot.x0 + inset, x1 = lot.x1 - inset, z0 = lot.z0 + inset, z1 = lot.z1 - inset;
    const float top = baseY + float(floors) * 3.0f + 0.4f;
    mb.box({x0, baseY, z0}, {x1, top, z1}, wall, Material::Facade);

    // Pitched roof, ridge along the longer side.
    const float overhang = 0.4f;
    const float rh = std::min(x1 - x0, z1 - z0) * 0.35f;
    const float ax0 = x0 - overhang, ax1 = x1 + overhang, az0 = z0 - overhang, az1 = z1 + overhang;
    if (x1 - x0 >= z1 - z0) {
        const float zm = (z0 + z1) * 0.5f;
        mb.quad({ax0, top, az1}, {ax1, top, az1}, {ax1, top + rh, zm}, {ax0, top + rh, zm}, roof, Material::Plain);
        mb.quad({ax1, top, az0}, {ax0, top, az0}, {ax0, top + rh, zm}, {ax1, top + rh, zm}, roof, Material::Plain);
        mb.triangle({x0, top, z1}, {x0, top + rh, zm}, {x0, top, z0}, wall, Material::Plain);
        mb.triangle({x1, top, z0}, {x1, top + rh, zm}, {x1, top, z1}, wall, Material::Plain);
    } else {
        const float xm = (x0 + x1) * 0.5f;
        mb.quad({ax1, top, az1}, {ax1, top, az0}, {xm, top + rh, az0}, {xm, top + rh, az1}, roof, Material::Plain);
        mb.quad({ax0, top, az0}, {ax0, top, az1}, {xm, top + rh, az1}, {xm, top + rh, az0}, roof, Material::Plain);
        mb.triangle({x0, top, z0}, {xm, top + rh, z0}, {x1, top, z0}, wall, Material::Plain);
        mb.triangle({x1, top, z1}, {xm, top + rh, z1}, {x0, top, z1}, wall, Material::Plain);
    }
    if (far)
        return;
    // Lawn around it and a chimney.
    mb.quadXZ(lot.x0, lot.z0, lot.x1, lot.z1, baseY + 0.03f, vary(rng, kGrass, 0.1f), Material::Foliage);
    const float cx = rng.range(x0 + 0.5f, x1 - 1.3f), cz = rng.range(z0 + 0.5f, z1 - 1.3f);
    mb.box({cx, top, cz}, {cx + 0.8f, top + rh + 1.0f, cz + 0.8f}, {0.45f, 0.30f, 0.25f}, Material::Plain);
}

void building(MeshBuilder& mb, const Lot& lot, float baseY, float density, bool far)
{
    Random rng(lot.seed);
    // Taller toward downtown, with the occasional tower out of place.
    const float tall = rng.unit();
    int floors = 1 + rng.range(1, 3) + int(std::pow(tall, 2.2f) * 45.0f * density * density);
    if (density > 0.55f && rng.chance(0.04f)) floors += rng.range(10, 25);
    if (lot.shop != ShopKind::None) floors = std::max(floors, 2);
    const float floorH = 3.4f;
    const float height = float(floors) * floorH + 1.0f;
    const float x0 = lot.x0, z0 = lot.z0, x1 = lot.x1, z1 = lot.z1;
    const float footprint = std::min(x1 - x0, z1 - z0);

    bool glass = floors >= 14 && rng.chance(0.55f);
    if (lot.shop != ShopKind::None) glass = false;
    const glm::vec3 color = glass ? pick(rng, kGlassTints) : vary(rng, pick(rng, kFacadeColors), 0.08f);
    const Material mat = glass ? Material::Glass : Material::Facade;

    if (lot.shop != ShopKind::None && !far) {
        shopShell(mb, lot, baseY, color);
        mb.box({x0, baseY + kShopHeight, z0}, {x1, baseY + height, z1}, color, mat);
    } else {
        mb.box({x0, baseY, z0}, {x1, baseY + height, z1}, color, mat);
    }
    float roofY = baseY + height;
    glm::vec2 rmin{x0, z0}, rmax{x1, z1};

    // Stepped-back upper tiers on tall buildings.
    if (floors >= 12 && footprint > 14.0f && rng.chance(0.55f)) {
        const int tiers = rng.range(1, 2);
        for (int t = 0; t < tiers; ++t) {
            const glm::vec2 size = rmax - rmin;
            rmin += size * rng.range(0.1f, 0.22f);
            rmax -= size * rng.range(0.1f, 0.22f);
            const float extra = float(rng.range(3, std::max(4, floors / 3))) * floorH;
            mb.box({rmin.x, roofY, rmin.y}, {rmax.x, roofY + extra, rmax.y}, color, mat);
            roofY += extra;
        }
    }

    mb.quadXZ(rmin.x + 0.3f, rmin.y + 0.3f, rmax.x - 0.3f, rmax.y - 0.3f, roofY + 0.06f, kRoofTar, Material::Plain);
    if (far)
        return; // the rest is too small to see from far away

    const glm::vec3 parapet = color * 0.8f;
    const float py = roofY + 0.9f;
    mb.box({rmin.x, roofY, rmin.y}, {rmax.x, py, rmin.y + 0.3f}, parapet, Material::Plain);
    mb.box({rmin.x, roofY, rmax.y - 0.3f}, {rmax.x, py, rmax.y}, parapet, Material::Plain);
    mb.box({rmin.x, roofY, rmin.y + 0.3f}, {rmin.x + 0.3f, py, rmax.y - 0.3f}, parapet, Material::Plain);
    mb.box({rmax.x - 0.3f, roofY, rmin.y + 0.3f}, {rmax.x, py, rmax.y - 0.3f}, parapet, Material::Plain);

    const glm::vec2 rs = rmax - rmin;
    if (rs.x > 6.0f && rs.y > 6.0f) {
        const int units = rng.range(1, 4);
        for (int i = 0; i < units; ++i) {
            const float ux = rng.range(rmin.x + 1.0f, rmax.x - 3.0f), uz = rng.range(rmin.y + 1.0f, rmax.y - 3.0f);
            const float w = rng.range(1.0f, 2.2f), d = rng.range(1.0f, 2.2f), h = rng.range(0.8f, 1.6f);
            mb.box({ux, roofY, uz}, {ux + w, roofY + h, uz + d}, kMetal, Material::Plain);
        }
        if (rng.chance(0.5f)) {
            const float ux = rng.range(rmin.x + 1.0f, rmax.x - 5.0f), uz = rng.range(rmin.y + 1.0f, rmax.y - 5.0f);
            mb.box({ux, roofY, uz}, {ux + 4.0f, roofY + 3.2f, uz + 4.0f}, parapet, Material::Plain);
        }
    }
    if (floors >= 25 && rng.chance(0.6f)) {
        const glm::vec2 c = (rmin + rmax) * 0.5f;
        mb.box({c.x - 0.2f, roofY, c.y - 0.2f}, {c.x + 0.2f, roofY + rng.range(8.0f, 22.0f), c.y + 0.2f}, kMetal,
               Material::Plain);
    }
}

// ---- Blocks -------------------------------------------------------------------

void sidewalkProps(MeshBuilder& mb, const BlockPlan& b, float k, Random& rng)
{
    struct Edge { glm::vec3 start, dir, out; float length; };
    const Edge edges[] = {
        {{b.x0, k, b.z0}, {1, 0, 0}, {0, 0, -1}, b.x1 - b.x0},
        {{b.x1, k, b.z1}, {-1, 0, 0}, {0, 0, 1}, b.x1 - b.x0},
        {{b.x0, k, b.z1}, {0, 0, -1}, {-1, 0, 0}, b.z1 - b.z0},
        {{b.x1, k, b.z0}, {0, 0, 1}, {1, 0, 0}, b.z1 - b.z0},
    };
    for (const Edge& e : edges) {
        for (float t = 9.0f; t < e.length - 8.0f; t += 22.0f) {
            streetLamp(mb, e.start + e.dir * t - e.out * 0.6f, e.out);
            const glm::vec3 treeBase = e.start + e.dir * (t + 11.0f) - e.out * 1.6f;
            if (t + 11.0f < e.length - 8.0f && rng.chance(0.75f)) {
                mb.quadXZ(treeBase.x - 0.7f, treeBase.z - 0.7f, treeBase.x + 0.7f, treeBase.z + 0.7f, k + 0.03f, kSoil,
                          Material::Foliage);
                tree(mb, treeBase, rng, false);
            }
        }
    }
}

void townBlock(MeshBuilder& mb, const BlockPlan& b, const WorldSettings& s, bool far)
{
    const float k = s.kerbHeight;
    mb.box({b.x0, 0.0f, b.z0}, {b.x1, k, b.z1}, kSidewalk, Material::Concrete);
    Random props(hashOf(b.seed, 3));
    if (!far)
        sidewalkProps(mb, b, k, props);

    const float sw = s.sidewalkWidth;
    const float ix0 = b.x0 + sw, iz0 = b.z0 + sw, ix1 = b.x1 - sw, iz1 = b.z1 - sw;
    if (b.kind == BlockKind::Park) {
        mb.quadXZ(ix0, iz0, ix1, iz1, k + 0.03f, kGrass, Material::Foliage);
        const float cx = (ix0 + ix1) * 0.5f, cz = (iz0 + iz1) * 0.5f;
        if (!far) {
            mb.quadXZ(cx - 1.5f, iz0, cx + 1.5f, iz1, k + 0.06f, kSidewalk, Material::Concrete);
            mb.quadXZ(ix0, cz - 1.5f, ix1, cz + 1.5f, k + 0.07f, kSidewalk, Material::Concrete);
        }
        Random trees(hashOf(b.seed, 4));
        for (int i = 0; i < 18; ++i) {
            const glm::vec3 p{trees.range(ix0 + 3.0f, ix1 - 3.0f), k, trees.range(iz0 + 3.0f, iz1 - 3.0f)};
            if (std::abs(p.x - cx) > 3.5f && std::abs(p.z - cz) > 3.5f)
                tree(mb, p, trees, far);
        }
        return;
    }
    if (b.density < 0.3f && !far) // suburbs: grass between the houses
        mb.quadXZ(ix0, iz0, ix1, iz1, k + 0.02f, vary(props, kGrass, 0.1f), Material::Foliage);
    for (const Lot& lot : b.lots) {
        if (lot.house)
            house(mb, lot, k, far);
        else
            building(mb, lot, k, b.density, far);
    }
}

void ruralBlock(MeshBuilder& mb, const BlockPlan& b, uint64_t worldSeed, bool far)
{
    Random rng(b.seed);
    const glm::vec2 mid{(b.x0 + b.x1) * 0.5f, (b.z0 + b.z1) * 0.5f};
    const float forest = noise2(mid / 600.0f, worldSeed + 31);
    const glm::vec3 field = forest > 0.5f ? kCountryGrass : vary(rng, pick(rng, kFieldColors), 0.06f);
    mb.quadXZ(b.x0, b.z0, b.x1, b.z1, 0.0f, field, Material::Foliage);

    // Woods where the forest noise is high, a few lone trees elsewhere.
    const int trees = forest > 0.5f ? int((forest - 0.5f) * 180.0f) : rng.range(0, 3);
    for (int i = 0; i < trees; ++i) {
        const glm::vec3 p{rng.range(b.x0 + 2.0f, b.x1 - 2.0f), 0.0f, rng.range(b.z0 + 2.0f, b.z1 - 2.0f)};
        Random tr(hashOf(b.seed, 40, i));
        tree(mb, p, tr, far);
    }

    // The odd farm: a house and a red barn.
    Random farm(hashOf(b.seed, 41));
    if (forest < 0.5f && farm.chance(0.07f)) {
        Lot home{b.x0 + 6.0f, b.z0 + 6.0f, b.x0 + 20.0f, b.z0 + 18.0f, hashOf(b.seed, 42)};
        home.house = true;
        house(mb, home, 0.0f, far);
        const float bx = farm.range(b.x0 + 28.0f, b.x1 - 22.0f), bz = farm.range(b.z0 + 24.0f, b.z1 - 20.0f);
        const glm::vec3 red{0.55f, 0.16f, 0.12f};
        mb.box({bx, 0.0f, bz}, {bx + 16.0f, 6.0f, bz + 12.0f}, red, Material::Plain);
        mb.quad({bx - 0.4f, 6.0f, bz + 12.4f}, {bx + 16.4f, 6.0f, bz + 12.4f}, {bx + 16.4f, 9.5f, bz + 6.0f},
                {bx - 0.4f, 9.5f, bz + 6.0f}, {0.3f, 0.3f, 0.32f}, Material::Plain);
        mb.quad({bx + 16.4f, 6.0f, bz - 0.4f}, {bx - 0.4f, 6.0f, bz - 0.4f}, {bx - 0.4f, 9.5f, bz + 6.0f},
                {bx + 16.4f, 9.5f, bz + 6.0f}, {0.3f, 0.3f, 0.32f}, Material::Plain);
        mb.triangle({bx, 6.0f, bz + 12.0f}, {bx, 9.5f, bz + 6.0f}, {bx, 6.0f, bz}, red, Material::Plain);
        mb.triangle({bx + 16.0f, 6.0f, bz}, {bx + 16.0f, 9.5f, bz + 6.0f}, {bx + 16.0f, 6.0f, bz + 12.0f}, red,
                    Material::Plain);
    }
}

// The ground strips beside a block: road if there is one, otherwise grass.
void cellRoads(MeshBuilder& mb, const World& w, int bx, int bz, bool far)
{
    const WorldSettings& s = w.settings();
    const float rw = w.roadWidth(), pitch = w.pitch();
    const float cx = w.origin().x + float(bx) * pitch, cz = w.origin().y + float(bz) * pitch;

    // Intersection square at the cell's low corner.
    mb.quadXZ(cx, cz, cx + rw, cz + rw, 0.0f, w.intersection(bx, bz) ? kAsphalt : kCountryGrass,
              w.intersection(bx, bz) ? Material::Asphalt : Material::Foliage);

    // Road running along X on the low-Z side of the block.
    const bool hasX = w.roadAlongX(bx, bz);
    mb.quadXZ(cx + rw, cz, cx + pitch, cz + rw, 0.0f, hasX ? kAsphalt : kCountryGrass,
              hasX ? Material::Asphalt : Material::Foliage);
    // Road running along Z on the low-X side.
    const bool hasZ = w.roadAlongZ(bx, bz);
    mb.quadXZ(cx, cz + rw, cx + rw, cz + pitch, 0.0f, hasZ ? kAsphalt : kCountryGrass,
              hasZ ? Material::Asphalt : Material::Foliage);

    if (far)
        return;
    if (hasX) {
        Random rng(hashOf(s.seed, 2, 0, bx, bz));
        const bool town = w.isUrban(bx, bz) || w.isUrban(bx, bz - 1);
        roadMarkings(mb, RoadFrame{true, cz + rw * 0.5f}, cx + rw, cx + pitch, town, s, rng);
    }
    if (hasZ) {
        Random rng(hashOf(s.seed, 2, 1, bx, bz));
        const bool town = w.isUrban(bx, bz) || w.isUrban(bx - 1, bz);
        roadMarkings(mb, RoadFrame{false, cx + rw * 0.5f}, cz + rw, cz + pitch, town, s, rng);
    }
}

} // namespace

redline::MeshData buildChunk(const World& world, int chunkX, int chunkZ, int layer)
{
    MeshBuilder mb;
    const int per = world.settings().blocksPerChunk;
    const bool far = layer == LayerFar;
    for (int dz = 0; dz < per; ++dz)
        for (int dx = 0; dx < per; ++dx) {
            const int bx = chunkX * per + dx, bz = chunkZ * per + dz;
            const BlockPlan plan = world.planBlock(bx, bz);
            if (layer == LayerInteriors) {
                for (const Lot& lot : plan.lots)
                    if (lot.shop != ShopKind::None)
                        shopInterior(mb, lot, world.settings().kerbHeight);
                continue;
            }
            cellRoads(mb, world, bx, bz, far);
            if (plan.kind == BlockKind::Rural)
                ruralBlock(mb, plan, world.settings().seed, far);
            else
                townBlock(mb, plan, world.settings(), far);
        }
    return std::move(mb.data());
}

redline::MeshData buildChunkCollision(const World& world, int chunkX, int chunkZ)
{
    redline::MeshData out;
    out.origin = {world.origin().x + float(chunkX) * world.chunkSize(), 0.0f,
                  world.origin().y + float(chunkZ) * world.chunkSize()};
    for (int layer : {int(LayerDetailed), int(LayerInteriors)}) {
        redline::MeshData d = buildChunk(world, chunkX, chunkZ, layer);
        for (size_t i = 0; i + 2 < d.indices.size(); i += 3) {
            const redline::Vertex* v[3] = {&d.vertices[d.indices[i]], &d.vertices[d.indices[i + 1]], &d.vertices[d.indices[i + 2]]};
            const auto mat = redline::Material(int(v[0]->material + 0.5f));
            if (mat == redline::Material::Emissive)
                continue;
            if (mat == redline::Material::Foliage && std::min({v[0]->position.y, v[1]->position.y, v[2]->position.y}) > 1.0f)
                continue; // leaves overhead
            const auto base = uint32_t(out.vertices.size());
            for (const redline::Vertex* p : v) {
                redline::Vertex c = *p;
                c.position = p->position + d.origin - out.origin;
                out.vertices.push_back(c);
                out.bounds.include(p->position + d.origin);
            }
            out.indices.insert(out.indices.end(), {base, base + 1, base + 2});
        }
    }
    return out;
}

redline::MeshData buildOuterGround(const World& world)
{
    MeshBuilder mb;
    const float lo = world.origin().x, hi = lo + world.sizeMetres(), far = 12000.0f;
    const glm::vec3 c = kCountryGrass;
    mb.quadXZ(-far, -far, far, lo, 0.0f, c, Material::Foliage); // south strip (full width)
    mb.quadXZ(-far, hi, far, far, 0.0f, c, Material::Foliage);  // north strip
    mb.quadXZ(-far, lo, lo, hi, 0.0f, c, Material::Foliage);    // west
    mb.quadXZ(hi, lo, far, hi, 0.0f, c, Material::Foliage);     // east
    return std::move(mb.data());
}

} // namespace sandbox
