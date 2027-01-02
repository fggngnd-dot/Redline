#include "ShyTown.h"
#include "WorldMeshes.h"
#include "springfield/HouseSurfaces.h"
#include "springfield/Square.h"
#include "springfield/StreetDressing.h"
#include "springfield/Houses.h"
#include "destruction/Craters.h"
#include "destruction/Facades.h"
#include "fuel/Forecourt.h"
#include "schools/ShutSchools.h"
#include "nuclear/Plant.h"
#include "PowerLines.h"
#include "IndustrialYards.h"
#include "PeriodStreets.h"
#include "power/Yard.h"
#include "Foliage.h"
#include "trees/Rocks.h"
#include "trees/TreeSpots.h"
#include "GroundMeshes.h"
#include "Landmarks.h"
#include "Signs.h"
#include "springfield/ShopSigns.h"
#include "Random.h"
#include "StreetProps.h"
#include "props/StreetKit.h"
#include "wild/WildCountry.h"
#include "Surfaces.h"
#include "places/PlaceDesign.h"
#include "buildings/WheeliesTower.h"
#include "roads/RoadMeshes.h"
#include "roads/RoadNetwork.h"
#include "coast/CoastFeatures.h"
#include "airport/Airport.h"
#include "buildings/Buildings.h"
#include "buildings/Catalog.h"
#include "buildings/FacadeKit.h"
#include "buildings/KitField.h"
#include "buildings/Collection.h"
#include "interiors/Interiors.h"
#include "weather/Felled.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <array>
#include <utility>
#include <cmath>
#include <glm/glm.hpp>
#include <redline/MeshBuilder.h>
#include "coast/CoastHouses.h"

using redline::Material;
using redline::MeshBuilder;

namespace sandbox {

namespace {

// Colours are sRGB (what you'd pick in a paint program).
const glm::vec3 kAsphalt{1.0f, 1.0f, 1.0f}; // the asphalt texture has the colour
const glm::vec3 kSidewalk{1.0f, 1.0f, 1.0f}; // the pavement texture has the colour
const glm::vec3 kMarkingWhite{0.86f, 0.86f, 0.84f};
const glm::vec3 kMarkingYellow{0.90f, 0.70f, 0.18f};
const glm::vec3 kRoofTar{0.30f, 0.30f, 0.32f};
const glm::vec3 kMetal{0.42f, 0.43f, 0.45f};
const glm::vec3 kTrunk{0.36f, 0.26f, 0.18f};
const glm::vec3 kGrass{kLawnTint[0], kLawnTint[1], kLawnTint[2]}; // turns the brown grass photo green
const glm::vec3 kCountryGrass{1.05f, 1.0f, 0.85f}; // tints the grass texture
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
// Bright colours for packaging and clothes on shop shelves.
const glm::vec3 kGoodsColors[] = {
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

// Set while a chunk is built for physics: undergrowth you walk through is left out.
thread_local bool g_buildingCollision = false;
// Building the middle detail level (LayerMid): buildings use their far shapes.
thread_local bool g_midDetail = false;


// Set while streetTreesForBlock lists a block's trees: tree() notes each one instead of building it.
thread_local std::vector<StreetTreeSite>* g_treeSink = nullptr;

void tree(MeshBuilder& mb, glm::vec3 base, Random& rng, bool far, bool simple = false)
{
    // A street tree at real size (Foliage.cpp): 7-10 m, a bark trunk that
    // forks into limbs, and a crown of cut-out leaf cards.
    const uint64_t seed = (uint64_t(rng.next()) << 32) | rng.next();
    const float size = simple ? 0.9f : 1.0f;
    if (g_treeSink) {
        g_treeSink->push_back({base, seed, size, treeKey(base)});
        return;
    }
    if (anyFelled() && felled(FelledKind::Tree, treeKey(base))) {
        // A storm brought it down (weather/StormDamage draws it lying where
        // it fell): the stump, its top torn ragged, is left.
        if (!far) {
            Random st(seed ^ 0x5707);
            const float r = 0.17f * size, h = st.range(0.35f, 1.1f);
            mb.texture = -1;
            mb.cylinder(base - glm::vec3(0, 0.1f, 0), r, h + 0.1f, {0.3f, 0.25f, 0.19f}, Material::Plain, 9);
            mb.cylinder(base + glm::vec3(0, h, 0), r * 0.92f, 0.03f, {0.62f, 0.52f, 0.38f}, Material::Plain, 9); // pale broken wood
        }
        return;
    }
    broadleafTree(mb, base, seed, size, far, simple);
}

// One side of a building, in its own coordinates: u runs along the wall
// (left to right seen from the street), v is height above the ground, d is
// distance out from the wall (negative = into the building).
struct Side {
    glm::vec3 origin;  // world position of u = 0, v = 0, d = 0
    glm::vec3 t, n;    // along the wall, and out of it
    float length = 0.0f;

    glm::vec3 at(float u, float v, float d = 0.0f) const { return origin + t * u + glm::vec3(0, v, 0) + n * d; }

    // A rectangle facing out of the wall.
    void rect(MeshBuilder& mb, float u0, float u1, float v0, float v1, float d, const glm::vec3& c, Material m) const
    {
        if (u1 - u0 < 1e-3f || v1 - v0 < 1e-3f)
            return;
        mb.quad(at(u0, v0, d), at(u1, v0, d), at(u1, v1, d), at(u0, v1, d), c, m);
    }
    // A box in wall coordinates (walls are axis-aligned, so it's an ordinary box).
    void box(MeshBuilder& mb, float u0, float u1, float v0, float v1, float d0, float d1, const glm::vec3& c, Material m,
             bool bottom = true) const
    {
        const glm::vec3 a = at(u0, v0, d0), b = at(u1, v1, d1);
        mb.box(glm::min(a, b), glm::max(a, b), c, m, !bottom);
    }
};

// A quad whose corners may come in either order: turned to face `facing`.
void quadFacing(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 facing,
                const glm::vec3& color, Material m)
{
    if (glm::dot(glm::cross(b - a, c - a), facing) < 0.0f)
        std::swap(b, d);
    mb.quad(a, b, c, d, color, m);
}

// The four sides of a lot's footprint (or a tier's), each facing out.
std::array<Side, 4> sidesOf(glm::vec2 lo, glm::vec2 hi, float y)
{
    const glm::vec3 up(0, 1, 0);
    std::array<Side, 4> out;
    auto make = [&](glm::vec3 n, glm::vec3 a, float len) {
        Side s;
        s.n = n;
        s.t = glm::cross(up, n);
        s.origin = a;
        s.length = len;
        return s;
    };
    const float w = hi.x - lo.x, d = hi.y - lo.y;
    out[0] = make({0, 0, -1}, {hi.x, y, lo.y}, w); // facing -Z: runs from +X to -X
    out[1] = make({0, 0, 1}, {lo.x, y, hi.y}, w);  // facing +Z: runs from -X to +X
    out[2] = make({-1, 0, 0}, {lo.x, y, lo.y}, d); // facing -X: runs from -Z to +Z
    out[3] = make({1, 0, 0}, {hi.x, y, hi.y}, d);  // facing +X: runs from +Z to -Z
    return out;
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

// The name over a shop: one of its year's own in Springfield's past, else one of the game's brands of its year.
const SignRef& shopSign(SignKind kind, uint64_t seed, int year, float z, bool inSpringfield)
{
    if (inSpringfield && springfield::shopYear(year))
        if (const SignRef* s = signNamed(springfield::shopFor(kind, seed, year, z).brand.name))
            return *s;
    return signFor(kind, seed, year); // Shy Town's: each year letters its own (Signs.cpp)
}

SignKind signKind(ShopKind k) { return k == ShopKind::Diner ? SignKind::Food : k == ShopKind::Clothing ? SignKind::Clothing : SignKind::Store; }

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
void shopShell(MeshBuilder& mb, const Lot& lot, float baseY, int wallTexture, const glm::vec3& facade)
{
    const Surfaces& sf = surfaces();
    const float y0 = baseY, y1 = baseY + kShopHeight;
    const glm::vec2 c00{lot.x0, lot.z0}, c10{lot.x1, lot.z0}, c01{lot.x0, lot.z1}, c11{lot.x1, lot.z1};
    const glm::vec2 i00 = c00 + glm::vec2(kWall), i11 = c11 - glm::vec2(kWall);
    const glm::vec2 i10{i11.x, i00.y}, i01{i00.x, i11.y};
    const glm::vec3 wallIn{1.3f, 1.25f, 1.15f}; // tints the plaster texture: freshly painted

    struct ShellSide { glm::vec2 a, b, ia, ib, n; };
    const ShellSide sides[4] = {
        {c00, c10, i00, i10, {0, -1}},
        {c01, c11, i01, i11, {0, 1}},
        {c00, c01, i00, i01, {-1, 0}},
        {c10, c11, i10, i11, {1, 0}},
    };
    for (int i = 0; i < 4; ++i) {
        const ShellSide& s = sides[i];
        if (i == lot.facing) {
            // Shop front: display windows either side of the door, a bulkhead under them.
            const Side f = sidesOf({lot.x0, lot.z0}, {lot.x1, lot.z1}, y0)[size_t(i)];
            const float d0 = f.length * 0.5f - kDoorW * 0.5f, d1 = f.length * 0.5f + kDoorW * 0.5f;
            mb.texture = wallTexture;
            f.rect(mb, 0.0f, f.length, kDoorH, kShopHeight, 0.0f, facade, Material::Plain);
            Random glassRng(hashOf(lot.seed, 95));
            for (const auto& [w0, w1] : {std::pair{0.0f, d0}, std::pair{d1, f.length}}) {
                const float a = w0 + 0.6f, b = w1 - 0.6f;
                mb.texture = wallTexture;
                if (b - a < 0.8f) {
                    f.rect(mb, w0, w1, 0.0f, kDoorH, 0.0f, facade, Material::Plain);
                    continue;
                }
                f.rect(mb, w0, a, 0.0f, kDoorH, 0.0f, facade, Material::Plain);
                f.rect(mb, b, w1, 0.0f, kDoorH, 0.0f, facade, Material::Plain);
                f.rect(mb, a, b, 0.0f, 0.6f, 0.0f, facade, Material::Plain);
                f.rect(mb, a, b, kDoorH - 0.25f, kDoorH, 0.0f, facade, Material::Plain);
                const float g0 = 0.6f, g1 = kDoorH - 0.25f, depth = 0.15f;
                quadFacing(mb, f.at(a, g0, 0), f.at(a, g1, 0), f.at(a, g1, -depth), f.at(a, g0, -depth), f.t, facade, Material::Plain);
                quadFacing(mb, f.at(b, g0, 0), f.at(b, g1, 0), f.at(b, g1, -depth), f.at(b, g0, -depth), -f.t, facade, Material::Plain);
                quadFacing(mb, f.at(a, g1, 0), f.at(b, g1, 0), f.at(b, g1, -depth), f.at(a, g1, -depth), {0, -1, 0}, facade, Material::Plain);
                mb.texture = sf.plaster;
                quadFacing(mb, f.at(a, g0, 0), f.at(b, g0, 0), f.at(b, g0, -depth), f.at(a, g0, -depth), {0, 1, 0}, glm::vec3(0.8f), Material::Plain);
                mb.texture = -1;
                const glm::vec3 roomInfo{buildings::roomCode(buildings::Room::Shop, glassRng.unit()), (b - a) / 4.0f, (g1 - g0) / 4.0f};
                const size_t first = mb.vertexCount();
                f.rect(mb, a, b, g0, g1, -depth, roomInfo, Material::Window);
                const glm::vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
                for (size_t k = 0; k < 4; ++k)
                    mb.data().vertices[first + k].uv = uvs[k];
                const glm::vec3 frame{0.08f, 0.08f, 0.09f};
                f.box(mb, a, b, g0, g0 + 0.05f, -depth, -depth + 0.05f, frame, Material::Plain);
                f.box(mb, a, b, g1 - 0.05f, g1, -depth, -depth + 0.05f, frame, Material::Plain);
                for (float m = a; m <= b + 0.01f; m += std::max(0.8f, (b - a) / std::max(1.0f, std::round((b - a) / 1.8f))))
                    f.box(mb, std::min(m, b - 0.05f), std::min(m, b - 0.05f) + 0.05f, g0, g1, -depth, -depth + 0.05f, frame, Material::Plain);
            }
            mb.texture = sf.plaster;
            wallWithDoor(mb, s.ia, s.ib, y0, y1, -s.n, 0.5f, kDoorW, kDoorH, wallIn, Material::Interior);
        } else {
            mb.texture = wallTexture;
            wallQuad(mb, s.a, s.b, y0, y1, s.n, facade, Material::Plain);
            mb.texture = sf.plaster;
            wallQuad(mb, s.ia, s.ib, y0, y1, -s.n, wallIn, Material::Interior);
        }
    }

    const Room room = shopRoom(lot, baseY);
    // Door reveals: the thickness of the wall around the opening.
    const float du0 = room.width * 0.5f - kDoorW * 0.5f, du1 = room.width * 0.5f + kDoorW * 0.5f;
    const glm::vec2 outer = -room.vDir * kWall;
    mb.texture = wallTexture;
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
    mb.texture = lot.shop == ShopKind::Diner ? sf.floorTiles : lot.shop == ShopKind::Clothing ? sf.wood : sf.linoleum;
    mb.quadXZ(i00.x, i00.y, i11.x, i11.y, y0 + 0.02f, lot.shop == ShopKind::Clothing ? glm::vec3(1.0f) : floorColor * 1.15f,
              Material::Interior);
    mb.texture = sf.plaster; // a smooth painted ceiling
    quadXZDown(mb, i00.x, i00.y, i11.x, i11.y, y1 - 0.25f, {1.5f, 1.5f, 1.45f}, Material::Interior);
    mb.texture = sf.concrete;
    // Threshold under the door, so you step from the sidewalk onto the shop floor.
    {
        const glm::vec2 a = glm::min(l0 + outer, r0), b = glm::max(l0 + outer, r0);
        mb.quadXZ(a.x, a.y, b.x, b.y, y0 + 0.02f, {0.5f, 0.5f, 0.5f}, Material::Plain);
    }
    mb.texture = -1;

    // Lit sign above the door, and a dark doormat outside.
    const glm::vec2 signA = room.at(du0 - 1.6f, -kWall), signB = room.at(du1 + 1.6f, -kWall - 0.25f);
    mb.box({std::min(signA.x, signB.x), y0 + 3.15f, std::min(signA.y, signB.y)},
           {std::max(signA.x, signB.x), y0 + 3.85f, std::max(signA.y, signB.y)}, shopSignColor(lot.shop) * 0.25f,
           Material::Plain);
    {
        // The brand's name on the sign's face (lit at night by the sign shader).
        const SignKind kind = signKind(lot.shop);
        const glm::vec2 c = room.at(room.width * 0.5f, -kWall - 0.26f);
        const glm::vec2 out = -room.vDir;
        wallSign(mb, {c.x, y0 + 3.5f, c.y}, {out.x, 0.0f, out.y}, 0.58f, shopSign(kind, lot.seed, lot.year, c.y, lot.springfield), kDoorW + 3.0f);
    }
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
                        const glm::vec3 c = pick(rng, kGoodsColors);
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
            r.box(mb, u - 0.2f, u + 0.2f, 0.9f, 1.1f, 0.9f, 1.6f, pick(rng, kGoodsColors));
            r.box(mb, u - 0.1f, u + 0.1f, 0.92f, 1.08f, 1.6f, 1.85f, white);
        }
        break;
    }
    }
}

// ---- Building facades ---------------------------------------------------------
//
// Up close, every building is built for real: window openings with depth,
// frames, glass with a room behind it, stone sills and lintels, a belt course
// over the ground floor, a bracketed cornice and parapet on top, storefronts
// at street level. Far away, the same building is a textured box whose
// windows the shader paints on (cheap, and you can't tell at that distance).

constexpr float kFloorH = 3.4f;   // floor to floor, upper floors
constexpr float kGroundH = 4.2f;  // the taller ground floor (shops, lobbies)

enum class Style { RedBrick, DarkBrick, FactoryBrick, YellowBrick, Limestone, Plaster, Concrete, Clapboard, Count };

struct FacadeLook {
    Style style;
    int wall = -1;          // texture of the walls
    int trim = -1;          // sills, lintels, cornice
    glm::vec3 tint{1.0f};   // multiplies the wall texture
    glm::vec3 frame{0.9f};  // window frame paint
    glm::vec3 trimTint{1.0f};
    float bay = 3.0f;       // window spacing
    float windowW = 1.3f, windowH = 1.9f;
    bool lintels = true;
    bool cornice = true;
    bool fireEscape = false;
    int storefront = 0;     // 0 none, 1 glass, 2 roll-down shutters
    int year = 0;           // the lot's: past years have shops of their own (springfield/ShopSigns.h), period shopfronts
    bool springfield = false; // Springfield's lot: its own shops of the year
    buildings::Room room = buildings::Room::Flat; // what's behind the windows
    // Windows below this height (world y) have a real room behind them
    // (interiors/): their glass gives way to it close up (room code + 8).
    float realTop = -1.0e9f;
    glm::vec2 realMin{0.0f}, realMax{0.0f}; // ... and in this part of the footprint (world x/z)
    // The window code's +8 (a real room behind it, interiors/) for a window at `p` (its sill's middle).
    float realCode(const glm::vec3& p) const
    {
        return p.y < realTop && p.x > realMin.x - 0.6f && p.x < realMax.x + 0.6f && p.z > realMin.y - 0.6f && p.z < realMax.y + 0.6f
                   ? 8.0f
                   : 0.0f;
    }
    bool blind = false;                 // no windows over the ground floor
    const char* sign = nullptr;         // over the shop windows (nullptr: any brand)
    glm::vec3 band{-1.0f};              // the sign band's paint (negative: any)
};

// Everything about a building's shape that both the near and far versions
// must agree on (so nothing jumps when one replaces the other).
struct Massing {
    int floors = 1;
    float height = 0.0f;
    bool glass = false;
    glm::vec3 color{1.0f};
    struct Tier { glm::vec2 min, max; float y0, y1; };
    std::vector<Tier> tiers; // the main block, then any stepped-back upper parts
    float roofY = 0.0f;
    glm::vec2 roofMin{0.0f}, roofMax{0.0f};
};

FacadeLook lookFor(const Lot& lot, const buildings::BuildingInfo& info, float density)
{
    using buildings::Facade;
    using buildings::Use;
    Random rng(hashOf(lot.seed, 77));
    // The material used to be rolled here: still draw those numbers, so the
    // rest of each building's look (tints, frames, window rhythm) keeps its seed.
    if (rng.unit() >= 0.12f + 0.35f * density)
        (void)rng.unit();
    const Surfaces& s = surfaces();
    FacadeLook f;
    // The catalog picked the material from the building's use and district.
    switch (info.facade) {
    case Facade::RedBrick: f.style = Style::RedBrick; break;
    case Facade::DarkBrick: f.style = Style::DarkBrick; break;
    case Facade::FactoryBrick: f.style = Style::FactoryBrick; break;
    case Facade::YellowBrick: f.style = Style::YellowBrick; break;
    case Facade::Limestone: f.style = Style::Limestone; break;
    case Facade::Plaster: f.style = Style::Plaster; break;
    default: f.style = Style::Concrete; break;
    }
    // The wooden city (before the 1872 fire limits, ShyTown.h): two buildings in three were
    // balloon frame under clapboard; brick and stone mostly downtown. Own dice.
    if (shytown::woodenLot(lot.year, lot.seed, density))
        f.style = Style::Clapboard;
    else if (shytown::woodenCity(lot.year) && (f.style == Style::Concrete || f.style == Style::Plaster))
        f.style = Random(hashOf(lot.seed, 1872)).chance(0.6f) ? Style::RedBrick : Style::Limestone;
    f.room = info.room;
    f.year = lot.year;
    f.springfield = lot.springfield;
    switch (f.style) {
    case Style::RedBrick: f.wall = s.brickRed; break;
    case Style::DarkBrick: f.wall = s.brickDark; break;
    case Style::FactoryBrick: f.wall = s.brickFactory; break;
    case Style::YellowBrick: f.wall = s.brickYellow; break;
    case Style::Limestone: f.wall = s.limestone; break;
    case Style::Plaster: f.wall = s.plaster; break;
    case Style::Clapboard: f.wall = s.clapboard; break;
    default: f.wall = s.concreteWall; break;
    }
    // Before the 1960s a city's stone or cast-stone fronts were cut blocks laid in courses with their joints
    // showing (Lemont limestone and Bedford stone in Shy Town), not a weathered slab or poured concrete.
    if (lot.year != 0 && lot.year < 1960 && !lot.springfield && (f.style == Style::Limestone || f.style == Style::Concrete) && s.ashlar >= 0)
        f.wall = s.ashlar;
    // Trim (sills, lintels, cornices) is pale cast stone; the sandstone
    // texture is a dark, weathered stone, so it is tinted up when used for walls.
    f.trim = f.style == Style::Concrete ? s.concrete : s.plaster;
    f.trimTint = f.style == Style::Concrete ? glm::vec3(1.0f) : glm::vec3(0.86f, 0.82f, 0.74f);
    if (f.style == Style::Plaster) {
        const glm::vec3 pastel[] = {{0.95f, 0.9f, 0.8f}, {0.85f, 0.88f, 0.9f}, {0.95f, 0.85f, 0.75f}, {0.82f, 0.9f, 0.82f}};
        f.tint = pastel[rng.next() % 4];
    } else if (f.style == Style::Clapboard) {
        // White lead, cream, stone grey, buff, a red oxide, or the bare boards gone grey.
        const glm::vec3 paint[] = {{1.5f, 1.48f, 1.4f}, {1.45f, 1.35f, 1.1f}, {1.15f, 1.15f, 1.12f}, {1.4f, 1.22f, 0.9f}, {0.95f, 0.5f, 0.4f}, {0.85f, 0.85f, 0.82f}};
        f.tint = paint[rng.next() % 6];
    } else {
        f.tint = glm::vec3(rng.range(0.9f, 1.08f));
    }
    if (f.style == Style::Limestone && f.wall != s.ashlar) // (the cut blocks are pale already)
        f.tint *= 1.7f;
    const glm::vec3 frames[] = {{0.92f, 0.92f, 0.9f}, {0.07f, 0.07f, 0.08f}, {0.1f, 0.2f, 0.15f},
                                {0.32f, 0.2f, 0.12f}, {0.45f, 0.38f, 0.28f}};
    f.frame = frames[rng.next() % 5];
    f.bay = rng.range(2.7f, 3.5f);
    f.windowW = std::min(f.bay - 0.9f, rng.range(1.0f, 1.6f));
    f.windowH = rng.range(1.7f, 2.1f);
    f.lintels = f.style != Style::Concrete && f.style != Style::Plaster && f.style != Style::Clapboard;
    f.cornice = f.style != Style::Concrete || rng.chance(0.3f);
    const bool brickish = f.style == Style::RedBrick || f.style == Style::DarkBrick || f.style == Style::FactoryBrick ||
                          f.style == Style::YellowBrick;
    f.fireEscape = brickish && rng.chance(0.45f);
    f.storefront = rng.chance(0.55f) ? (rng.chance(0.25f) ? 2 : 1) : 0;
    switch (info.use) {
    case Use::TwoFlat:
        f.storefront = 0; // flats from the ground up
        f.fireEscape = false;
        break;
    case Use::Greystone:
        // Stone fronts: tall windows under heavy lintels, a deep cornice.
        f.storefront = 0;
        f.fireEscape = false;
        f.lintels = true;
        f.cornice = true;
        f.windowW = std::min(f.bay - 0.8f, 1.25f);
        f.windowH = 2.15f;
        f.frame = {0.92f, 0.92f, 0.9f};
        break;
    case Use::MixedUse:
        f.storefront = rng.chance(0.2f) ? 2 : 1; // the shops under the flats
        break;
    case Use::Office:
    case Use::Hotel:
        f.storefront = 1; // a glass lobby
        f.fireEscape = false;
        break;
    case Use::Loft:
    case Use::Warehouse:
        // Big steel factory sash, dark frames, no shopfronts.
        f.storefront = 0;
        f.windowW = f.bay - 0.6f;
        f.windowH = info.use == Use::Loft ? 2.3f : 1.9f;
        f.frame = {0.07f, 0.07f, 0.08f};
        f.lintels = brickish;
        f.fireEscape = info.use == Use::Loft && brickish;
        break;
    default:
        break;
    }
    // Before the malls, downtown Springfield and Commercial Street were shops at the pavement nearly all the way.
    if (lot.year > 0 && lot.year < 1970 && (density >= 0.45f || (lot.springfield && springfield::onCommercialStreet(lot.z0)))) {
        const bool stock = info.use == Use::Warehouse || info.use == Use::Loft;
        if (Random(hashOf(lot.seed, 1955)).chance(stock ? 0.75f : 0.92f))
            f.storefront = 1;
    }

    // Painted steel roll-down shutters are a later look: a past year's shops show their windows.
    if (lot.year != 0 && lot.year < 1960 && f.storefront == 2)
        f.storefront = 1;
    if (f.style == Style::Clapboard)
        f.fireEscape = false;
    if (lot.front != Front::None) { // one of the square's own buildings, as it was
        const springfield::FrontLook own = springfield::frontLook(lot);
        f.tint = own.tint;
        if (own.glazed && springfield::houseSurfaces().terraCotta >= 0) {
            f.wall = f.trim = springfield::houseSurfaces().terraCotta;
        } else if (springfield::houseSurfaces().paint >= 0) {
            f.trim = springfield::houseSurfaces().paint;
            if (own.stucco)
                f.wall = f.trim;
        }
        f.trimTint = own.trim;
        f.frame = own.frame;
        f.band = own.band;
        f.bay = own.bay;
        f.windowW = own.windowW;
        f.windowH = own.windowH;
        f.cornice = own.cornice;
        f.blind = own.blind;
        f.sign = own.sign;
        f.storefront = 1;
        f.fireEscape = false;
    }
    return f;
}

// The first rolls of a lot's own random stream: how tall, and glass or not.
// (The catalog asks too, so it runs them the same way.)
void rollShape(Random& rng, const Lot& lot, float density, int& floors, bool& glass)
{
    const float tall = rng.unit();
    floors = 1 + rng.range(1, 3) + int(std::pow(tall, 2.2f) * 45.0f * density * density);
    if (density > 0.55f && rng.chance(0.04f)) floors += rng.range(10, 25);
    if (lot.shop != ShopKind::None) floors = std::max(floors, 2);
    if (lot.lowRise) floors = std::min(floors, 3);
    if (lot.maxFloors > 0) floors = std::min(floors, lot.maxFloors);
    if (shytown::woodenLot(lot.year, lot.seed, density)) floors = std::min(floors, 3); // a balloon frame: two or three storeys
    else if (shytown::businessCore(lot.year, density) && lot.front == Front::None)
        floors = std::max(floors, 4 + int(hashOf(lot.seed, 1870) % 2u)); // the core's business blocks: four and five storeys
    glass = floors >= 14 && rng.chance(0.55f);
    if (lot.masonry) glass = false;
    if (lot.shop != ShopKind::None) glass = false;
    if (lot.front != Front::None) floors = springfield::frontLook(lot).floors;
}

Massing massingFor(const Lot& lot, float baseY, float density)
{
    // Same random sequence as the original city, so streets keep their skyline.
    Random rng(lot.seed);
    Massing m;
    rollShape(rng, lot, density, m.floors, m.glass);
    m.height = kGroundH + float(m.floors - 1) * kFloorH + 0.6f;
    const float footprint = std::min(lot.x1 - lot.x0, lot.z1 - lot.z0);
    m.color = pick(rng, kGlassTints);

    float roofY = baseY + m.height;
    glm::vec2 rmin{lot.x0, lot.z0}, rmax{lot.x1, lot.z1};
    m.tiers.push_back({rmin, rmax, baseY, roofY});
    // Under the 1923 zoning every tall building steps back above its cornice (ShyTown.h).
    const bool setbacks = shytown::setbacksIn(lot.year) && m.floors >= 14;
    if (lot.front == Front::None && m.floors >= 12 && footprint > 14.0f && (rng.chance(0.55f) || setbacks)) {
        const int tiers = rng.range(1, 2);
        for (int t = 0; t < tiers; ++t) {
            const glm::vec2 size = rmax - rmin;
            rmin += size * rng.range(0.1f, 0.22f);
            rmax -= size * rng.range(0.1f, 0.22f);
            const float extra = float(rng.range(3, std::max(4, m.floors / 3))) * kFloorH;
            m.tiers.push_back({rmin, rmax, roofY, roofY + extra});
            roofY += extra;
        }
    }
    m.roofY = roofY;
    m.roofMin = rmin;
    m.roofMax = rmax;
    return m;
}

// A window opening: reveals (the wall's thickness), the glass with a room
// behind it, and (optionally) frame, sash bar, sill and lintel.
void windowOpening(MeshBuilder& mb, const Side& s, float u0, float u1, float v0, float v1, const FacadeLook& f,
                   uint64_t seed, bool detailed)
{
    const float depth = detailed ? 0.2f : 0.12f;
    mb.texture = f.wall;
    // Reveals, facing into the opening.
    quadFacing(mb, s.at(u0, v0, 0), s.at(u0, v1, 0), s.at(u0, v1, -depth), s.at(u0, v0, -depth), s.t, f.tint, Material::Plain);
    quadFacing(mb, s.at(u1, v0, 0), s.at(u1, v1, 0), s.at(u1, v1, -depth), s.at(u1, v0, -depth), -s.t, f.tint, Material::Plain);
    quadFacing(mb, s.at(u0, v1, 0), s.at(u1, v1, 0), s.at(u1, v1, -depth), s.at(u0, v1, -depth), glm::vec3(0, -1, 0), f.tint * 0.9f, Material::Plain);
    quadFacing(mb, s.at(u0, v0, 0), s.at(u1, v0, 0), s.at(u1, v0, -depth), s.at(u0, v0, -depth), glm::vec3(0, 1, 0), f.tint, Material::Plain);

    // The glass: vertex colour carries (room seed, width / 4 m, height / 4 m) for the room shader.
    mb.texture = -1;
    Random r(seed);
    const glm::vec3 room{buildings::roomCode(f.room, r.unit()) + f.realCode(s.at((u0 + u1) * 0.5f, v0)), (u1 - u0) / 4.0f, (v1 - v0) / 4.0f};
    const size_t first = mb.vertexCount();
    s.rect(mb, u0, u1, v0, v1, -depth, room, Material::Window);
    auto& verts = mb.data().vertices;
    const glm::vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
    for (size_t k = 0; k < 4; ++k)
        verts[first + k].uv = uvs[k];

    if (!detailed)
        return;
    // Frame and a sash bar (the classic double-hung window). Only the faces
    // that can be seen: the frame's front and its inner lip (its outer sides
    // sit against the reveals and its back against the glass), the bars' front,
    // top and bottom. A third of the triangles of whole boxes.
    const float fw = 0.06f, fd = -depth + 0.05f, gd = -depth;
    mb.texture = -1;
    const glm::vec3 fc = f.frame;
    s.rect(mb, u0, u1, v0, v0 + fw, fd, fc, Material::Plain);
    s.rect(mb, u0, u1, v1 - fw, v1, fd, fc, Material::Plain);
    s.rect(mb, u0, u0 + fw, v0 + fw, v1 - fw, fd, fc, Material::Plain);
    s.rect(mb, u1 - fw, u1, v0 + fw, v1 - fw, fd, fc, Material::Plain);
    const float iu0 = u0 + fw, iu1 = u1 - fw, iv0 = v0 + fw, iv1 = v1 - fw;
    quadFacing(mb, s.at(iu0, iv0, fd), s.at(iu1, iv0, fd), s.at(iu1, iv0, gd), s.at(iu0, iv0, gd), glm::vec3(0, 1, 0), fc, Material::Plain);
    quadFacing(mb, s.at(iu0, iv1, fd), s.at(iu1, iv1, fd), s.at(iu1, iv1, gd), s.at(iu0, iv1, gd), glm::vec3(0, -1, 0), fc * 0.9f, Material::Plain);
    quadFacing(mb, s.at(iu0, iv0, fd), s.at(iu0, iv1, fd), s.at(iu0, iv1, gd), s.at(iu0, iv0, gd), s.t, fc, Material::Plain);
    quadFacing(mb, s.at(iu1, iv0, fd), s.at(iu1, iv1, fd), s.at(iu1, iv1, gd), s.at(iu1, iv0, gd), -s.t, fc, Material::Plain);
    const float mid = v0 + (v1 - v0) * 0.52f, m0 = mid - fw * 0.5f, m1 = mid + fw * 0.5f;
    s.rect(mb, iu0, iu1, m0, m1, fd, fc, Material::Plain);
    quadFacing(mb, s.at(iu0, m1, fd), s.at(iu1, m1, fd), s.at(iu1, m1, gd), s.at(iu0, m1, gd), glm::vec3(0, 1, 0), fc, Material::Plain);
    quadFacing(mb, s.at(iu0, m0, fd), s.at(iu1, m0, fd), s.at(iu1, m0, gd), s.at(iu0, m0, gd), glm::vec3(0, -1, 0), fc * 0.9f, Material::Plain);
    if (u1 - u0 > 1.45f) {
        const float c0 = (u0 + u1) * 0.5f - fw * 0.5f, c1 = (u0 + u1) * 0.5f + fw * 0.5f;
        s.rect(mb, c0, c1, iv0, iv1, fd, fc, Material::Plain);
        quadFacing(mb, s.at(c0, iv0, fd), s.at(c0, iv1, fd), s.at(c0, iv1, gd), s.at(c0, iv0, gd), -s.t, fc, Material::Plain);
        quadFacing(mb, s.at(c1, iv0, fd), s.at(c1, iv1, fd), s.at(c1, iv1, gd), s.at(c1, iv0, gd), s.t, fc, Material::Plain);
    }

    // Stone sill (sticks out, sloped look from a thin top) and lintel.
    mb.texture = f.trim;
    s.box(mb, u0 - 0.07f, u1 + 0.07f, v0 - 0.09f, v0, -0.02f, 0.06f, f.trimTint, Material::Plain);
    if (f.lintels)
        s.box(mb, u0 - 0.12f, u1 + 0.12f, v1, v1 + 0.24f, -0.005f, 0.025f, f.trimTint, Material::Plain);
    mb.texture = -1;
}

// One floor's band of wall with windows, from v0 to v1.
void windowBand(MeshBuilder& mb, const Side& s, float v0, float v1, const FacadeLook& f, uint64_t seed,
                bool detailed, float u0 = 0.0f, float u1 = -1.0f)
{
    if (u1 < 0.0f)
        u1 = s.length;
    const float len = u1 - u0;
    const int bays = std::max(1, int(std::round(len / f.bay)));
    const float bay = len / float(bays);
    const float w = std::min(f.windowW, bay - 0.5f);
    const float sill = v0 + 0.85f, head = std::min(sill + f.windowH, v1 - 0.35f);
    mb.texture = f.wall;
    if (w < 0.4f || head - sill < 0.6f) { // too narrow for windows: plain wall
        s.rect(mb, u0, u1, v0, v1, 0.0f, f.tint, Material::Plain);
        return;
    }
    s.rect(mb, u0, u1, v0, sill, 0.0f, f.tint, Material::Plain); // below the windows
    s.rect(mb, u0, u1, head, v1, 0.0f, f.tint, Material::Plain); // above
    float u = u0;
    for (int b = 0; b < bays; ++b) {
        const float c = u0 + bay * (float(b) + 0.5f);
        mb.texture = f.wall;
        s.rect(mb, u, c - w * 0.5f, sill, head, 0.0f, f.tint, Material::Plain); // pier
        windowOpening(mb, s, c - w * 0.5f, c + w * 0.5f, sill, head, f, hashOf(seed, b), detailed);
        u = c + w * 0.5f;
    }
    mb.texture = f.wall;
    s.rect(mb, u, u1, sill, head, 0.0f, f.tint, Material::Plain);
    mb.texture = -1;
}

// The street front of a shop in a past year (f.year, 1885-1959): a striped canvas
// awning on iron arms over the windows (1920s shops shaded their window
// displays from the sun), and on some a double-sided board hung out from the
// wall on an iron bracket so it reads from down the sidewalk. Own dice.
void periodShopfront(MeshBuilder& mb, const Side& s, float u0, float u1, float v0, const FacadeLook& f, uint64_t seed)
{
    Random rng(hashOf(seed, 1926));
    mb.texture = -1;
    const glm::vec3 up(0, 1, 0);
    const glm::vec3 iron{0.05f, 0.06f, 0.055f};
    if (f.year != 0 && f.year < 1890 && f.style != Style::Clapboard) {
        // A cast-iron front (the 1850s-80s business blocks'): slim fluted columns between the plate glass,
        // painted to pass for stone, with moulded capitals under the sign band.
        const glm::vec3 paint = rng.chance(0.5f) ? glm::vec3(0.62f, 0.6f, 0.55f) : glm::vec3(0.16f, 0.18f, 0.16f);
        const int bays = std::max(2, int(std::round((u1 - u0) / 2.1f)));
        for (int b = 0; b <= bays; ++b) {
            const float u = u0 + (u1 - u0) * float(b) / float(bays);
            s.box(mb, u - 0.11f, u + 0.11f, v0, v0 + 0.35f, 0.0f, 0.2f, paint * 0.9f, Material::Metal);          // the plinth
            s.box(mb, u - 0.08f, u + 0.08f, v0 + 0.35f, v0 + 2.75f, 0.0f, 0.16f, paint, Material::Metal);       // the shaft
            s.box(mb, u - 0.13f, u + 0.13f, v0 + 2.75f, v0 + 3.0f, 0.0f, 0.22f, paint * 1.05f, Material::Metal); // the capital
        }
    }
    if (rng.chance(0.9f)) {
        // Canvas: two colours in stripes, or one plain colour, faded by the sun.
        static const glm::vec3 kCanvas[][2] = {
            {{0.12f, 0.30f, 0.16f}, {0.78f, 0.75f, 0.66f}}, // green and cream
            {{0.48f, 0.10f, 0.08f}, {0.80f, 0.76f, 0.66f}}, // red and cream
            {{0.36f, 0.24f, 0.13f}, {0.74f, 0.64f, 0.44f}}, // brown and tan
            {{0.10f, 0.16f, 0.32f}, {0.78f, 0.76f, 0.70f}}, // navy and white
            {{0.20f, 0.26f, 0.18f}, {0.20f, 0.26f, 0.18f}}, // plain dark green
        };
        // The gaslight years' awnings were mostly plain duck canvas, buff or weathered brown, or a faded
        // narrow stripe (Lake Street, late 1860s): no bold red and white.
        static const glm::vec3 kDuck[][2] = {
            {{0.70f, 0.66f, 0.56f}, {0.70f, 0.66f, 0.56f}}, // unbleached duck
            {{0.62f, 0.55f, 0.42f}, {0.62f, 0.55f, 0.42f}}, // buff
            {{0.40f, 0.33f, 0.25f}, {0.40f, 0.33f, 0.25f}}, // weathered brown
            {{0.30f, 0.33f, 0.27f}, {0.30f, 0.33f, 0.27f}}, // faded dark green
            {{0.42f, 0.30f, 0.24f}, {0.68f, 0.63f, 0.53f}}, // a faded red-brown stripe on duck
            {{0.32f, 0.36f, 0.42f}, {0.68f, 0.65f, 0.57f}}, // a faded blue stripe on duck
        };
        const bool gaslit = f.year != 0 && f.year < 1890;
        const auto& pair = gaslit ? kDuck[size_t(rng.range(0, 5))] : kCanvas[size_t(rng.range(0, 4))];
        const float fade = gaslit ? rng.range(0.8f, 0.95f) : rng.range(0.85f, 1.05f);
        const float hi = v0 + 3.0f, lo = v0 + 2.45f, reach = rng.range(1.3f, 1.7f), stripe = 0.32f;
        int k = 0;
        for (float a = u0; a < u1 - 1e-3f; a += stripe, ++k) {
            const float b = std::min(a + stripe, u1);
            const glm::vec3 c = pair[k % 2] * fade;
            quadFacing(mb, s.at(a, hi, 0.1f), s.at(b, hi, 0.1f), s.at(b, lo, reach), s.at(a, lo, reach), s.n + up, c, Material::Plain);
            const glm::vec3 under(0.0f, -0.012f, 0.0f); // the canvas's underside, a hair below (no z-fighting)
            quadFacing(mb, s.at(a, hi, 0.1f) + under, s.at(b, hi, 0.1f) + under, s.at(b, lo, reach) + under, s.at(a, lo, reach) + under,
                       -s.n - up, c * 0.55f, Material::Plain);
            // The scalloped valance hanging from the front edge.
            const float drop = 0.24f + 0.04f * std::sin(float(k) * 3.14159f);
            quadFacing(mb, s.at(a, lo, reach), s.at(b, lo, reach), s.at(b, lo - drop, reach), s.at(a, lo - drop, reach), s.n, c, Material::Plain);
            quadFacing(mb, s.at(a, lo, reach - 0.01f), s.at(b, lo, reach - 0.01f), s.at(b, lo - drop, reach - 0.01f), s.at(a, lo - drop, reach - 0.01f),
                       -s.n, c * 0.55f, Material::Plain);
        }
        // Its iron arms at both ends, and the roller bar against the wall.
        for (const float a : {u0 + 0.05f, u1 - 0.05f}) {
            const glm::vec3 p = s.at(a, lo, reach), q = s.at(a, hi, 0.1f);
            mb.box(glm::min(p, q) - glm::vec3(0.015f), glm::max(p, q) + glm::vec3(0.015f), iron, Material::Metal);
        }
        s.box(mb, u0, u1, hi - 0.06f, hi + 0.06f, 0.02f, 0.14f, iron, Material::Metal);
    }
    if (rng.chance(0.45f)) {
        // A hanging sign on a bracket near one end, lettered on both faces.
        const float a = rng.chance(0.5f) ? u0 + 0.5f : u1 - 0.5f;
        const float y = v0 + 4.25f;
        s.box(mb, a - 0.025f, a + 0.025f, y + 0.36f, y + 0.42f, 0.0f, 1.75f, iron, Material::Metal); // the arm
        s.box(mb, a - 0.02f, a + 0.02f, y - 0.4f, y + 0.4f, 0.0f, 0.1f, iron, Material::Metal);      // its wall plate
        s.box(mb, a - 0.04f, a + 0.04f, y - 0.3f, y + 0.3f, 0.25f, 1.65f, glm::vec3(0.05f), Material::Plain); // the board
        const SignKind kind = f.room == buildings::Room::Shop ? SignKind::Store : SignKind::Street;
        const SignRef& sign = signFor(kind, hashOf(seed, 23), f.year);
        wallSign(mb, s.at(a + 0.045f, y, 0.95f), s.t, 0.5f, sign, 1.36f);
        wallSign(mb, s.at(a - 0.045f, y, 0.95f), -s.t, 0.5f, sign, 1.36f);
    }
}

// One dressed display window (a past year): a shallow box lined in painted
// board or drapery, stepped risers covered in cloth, and the goods set out on
// them (boxes, tins, bottles, bolts of cloth, hats on stands). Lit by the
// day and the street (a lit-room material blows out at night). Own dice.
void windowDisplay(MeshBuilder& mb, const Side& s, float a, float b, float y0, float y1, uint64_t seed)
{
    Random r(seed);
    mb.texture = -1;
    const float back = -0.95f;
    static const glm::vec3 kLining[] = {{0.24f, 0.06f, 0.05f}, {0.10f, 0.13f, 0.08f}, {0.20f, 0.14f, 0.09f}, {0.12f, 0.09f, 0.13f}, {0.06f, 0.06f, 0.07f}}; // velvet, baize, walnut, plum, black
    static const glm::vec3 kCloth[] = {{0.85f, 0.82f, 0.74f}, {0.30f, 0.08f, 0.08f}, {0.12f, 0.18f, 0.30f}, {0.70f, 0.62f, 0.42f}};
    const glm::vec3 lining = kLining[size_t(r.range(0, 4))], cloth = kCloth[size_t(r.range(0, 3))];
    // The box: back, sides, ceiling, floor.
    s.rect(mb, a, b, y0, y1, back, lining, Material::Plain);
    quadFacing(mb, s.at(a, y0, -0.12f), s.at(a, y1, -0.12f), s.at(a, y1, back), s.at(a, y0, back), s.t, lining * 0.8f, Material::Plain);
    quadFacing(mb, s.at(b, y0, -0.12f), s.at(b, y1, -0.12f), s.at(b, y1, back), s.at(b, y0, back), -s.t, lining * 0.8f, Material::Plain);
    quadFacing(mb, s.at(a, y1, -0.12f), s.at(b, y1, -0.12f), s.at(b, y1, back), s.at(a, y1, back), glm::vec3(0, -1, 0), glm::vec3(0.75f, 0.72f, 0.66f), Material::Plain);
    quadFacing(mb, s.at(a, y0, -0.12f), s.at(b, y0, -0.12f), s.at(b, y0, back), s.at(a, y0, back), glm::vec3(0, 1, 0), cloth * 0.9f, Material::Plain);
    // Two cloth-covered risers at the back.
    s.box(mb, a + 0.05f, b - 0.05f, y0, y0 + 0.18f, back, back + 0.5f, cloth, Material::Plain);
    s.box(mb, a + 0.05f, b - 0.05f, y0 + 0.18f, y0 + 0.36f, back, back + 0.25f, cloth * 0.92f, Material::Plain);
    // The goods: a row on each step and a few up front.
    const int kind = r.range(0, 3); // 0 boxes and tins, 1 bottles, 2 cloth and hats, 3 mixed
    auto goods = [&](float u, float y, float d) {
        const int k = kind == 3 ? r.range(0, 2) : kind;
        const glm::vec3 c = glm::vec3(r.range(0.12f, 0.6f), r.range(0.1f, 0.45f), r.range(0.08f, 0.38f)); // period inks and dyes
        if (k == 0) { // a box or a tin with a paper label
            const float w = r.range(0.09f, 0.18f), h = r.range(0.12f, 0.3f);
            s.box(mb, u - w, u + w, y, y + h, d - w, d + w, c, Material::Plain);
            s.box(mb, u - w - 0.002f, u + w + 0.002f, y + h * 0.3f, y + h * 0.7f, d - w - 0.002f, d + w + 0.002f, glm::vec3(0.86f, 0.82f, 0.7f), Material::Plain);
        } else if (k == 1) { // a bottle
            const glm::vec3 p = s.at(u, y, d);
            const float h = r.range(0.2f, 0.32f);
            mb.cylinder(p, 0.035f, h * 0.7f, c * 0.6f, Material::Plain, 8);
            mb.cylinder(p + glm::vec3(0, h * 0.7f, 0), 0.014f, h * 0.3f, c * 0.6f, Material::Plain, 6);
        } else { // a bolt of cloth lying down, or a hat on a stand
            const glm::vec3 p = s.at(u, y, d);
            if (r.chance(0.5f)) {
                s.box(mb, u - 0.16f, u + 0.16f, y, y + 0.08f, d - 0.12f, d + 0.12f, c, Material::Plain);
            } else {
                mb.cylinder(p, 0.01f, 0.28f, glm::vec3(0.1f), Material::Plain, 5);
                mb.ellipsoid(p + glm::vec3(0, 0.3f, 0), {0.15f, 0.025f, 0.15f}, c * 0.5f, Material::Plain, 12, 4); // brim
                mb.ellipsoid(p + glm::vec3(0, 0.35f, 0), {0.09f, 0.06f, 0.09f}, c * 0.5f, Material::Plain, 10, 6); // crown
            }
        }
    };
    for (float u = a + 0.2f; u < b - 0.15f; u += r.range(0.22f, 0.34f))
        goods(u, y0 + 0.36f, back + 0.13f);
    for (float u = a + 0.25f; u < b - 0.2f; u += r.range(0.28f, 0.42f))
        goods(u, y0 + 0.18f, back + 0.38f);
    for (float u = a + 0.35f; u < b - 0.3f; u += r.range(0.45f, 0.7f))
        goods(u, y0, back + 0.7f);
    // A card in the corner: the price or the maker.
    s.box(mb, a + 0.08f, a + 0.3f, y0, y0 + 0.16f, -0.3f, -0.28f, glm::vec3(0.9f, 0.88f, 0.8f), Material::Plain);
}
// A shop window front for a ground floor: stone base, big panes with
// mullions, a sign band, a recessed door. Or a closed roll-down shutter.
void storefront(MeshBuilder& mb, const Side& s, float v0, const FacadeLook& f, uint64_t seed)
{
    Random rng(seed);
    const float top = v0 + kGroundH;
    const float u0 = 0.45f, u1 = s.length - 0.45f;
    const Surfaces& sf = surfaces();
    // Piers at both ends, and wall over the sign band.
    mb.texture = f.wall;
    s.rect(mb, 0.0f, u0, v0, top, 0.0f, f.tint, Material::Plain);
    s.rect(mb, u1, s.length, v0, top, 0.0f, f.tint, Material::Plain);
    s.rect(mb, u0, u1, v0 + 3.55f, top, 0.0f, f.tint, Material::Plain);
    // Dark painted sign band.
    glm::vec3 band = glm::vec3(rng.range(0.05f, 0.25f), rng.range(0.05f, 0.2f), rng.range(0.05f, 0.2f));
    if (f.band.x >= 0.0f)
        band = f.band;
    mb.texture = sf.metal;
    s.box(mb, u0, u1, v0 + 3.0f, v0 + 3.55f, -0.02f, 0.08f, band, Material::Plain);
    mb.texture = -1;
    const SignRef* own = f.sign ? signNamed(f.sign) : nullptr;
    wallSign(mb, s.at((u0 + u1) * 0.5f, v0 + 3.275f, 0.085f), s.n, 0.46f, own ? *own : shopSign(SignKind::Street, hashOf(seed, 7), f.year, s.origin.z, f.springfield), u1 - u0 - 0.4f);
    // A past year's shops (before the 1960s' plain fronts): canvas awnings, hanging signs, dressed windows.
    const bool period = f.year != 0 && f.year < 1960;
    if (period)
        periodShopfront(mb, s, u0, u1, v0, f, seed);
    if (f.storefront == 2) { // closed for the day: roll-down shutter
        mb.texture = sf.shutter;
        s.rect(mb, u0, u1, v0, v0 + 3.0f, -0.1f, glm::vec3(rng.range(0.6f, 1.0f)), Material::Plain);
        s.box(mb, u0, u1, v0 + 2.7f, v0 + 3.0f, -0.1f, 0.05f, glm::vec3(0.5f), Material::Plain); // shutter box
        mb.texture = -1;
        return;
    }
    // Stone base under the glass.
    mb.texture = f.trim;
    s.box(mb, u0, u1, v0, v0 + 0.55f, -0.15f, 0.0f, f.trimTint * 0.9f, Material::Plain);
    // Panes between thin dark mullions; a door in one bay.
    const int panes = std::max(2, int((u1 - u0) / 2.4f));
    const float pw = (u1 - u0) / float(panes);
    const int door = rng.range(0, panes - 1);
    const glm::vec3 mullion{0.08f, 0.08f, 0.09f};
    for (int p = 0; p < panes; ++p) {
        const float a = u0 + pw * float(p), b = a + pw;
        if (p == door) {
            mb.texture = -1;
            s.rect(mb, a, b, v0 + 2.55f, v0 + 3.0f, -0.15f, mullion, Material::Plain); // over the door
            // A glass door, set back in a little vestibule.
            const glm::vec3 room{buildings::roomCode(buildings::Room::Shop, rng.unit()) + f.realCode(s.at((a + b) * 0.5f, v0)), (b - a) / 4.0f, 2.5f / 4.0f};
            const size_t first = mb.vertexCount();
            s.rect(mb, a + 0.1f, b - 0.1f, v0, v0 + 2.5f, -1.0f, room, Material::Window);
            auto& verts = mb.data().vertices;
            const glm::vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
            for (size_t k = 0; k < 4; ++k)
                verts[first + k].uv = uvs[k];
            mb.texture = f.wall;
            quadFacing(mb, s.at(a, v0, -0.15f), s.at(a, v0 + 2.55f, -0.15f), s.at(a, v0 + 2.55f, -1.0f), s.at(a, v0, -1.0f), s.t, f.tint, Material::Plain);
            quadFacing(mb, s.at(b, v0, -0.15f), s.at(b, v0 + 2.55f, -0.15f), s.at(b, v0 + 2.55f, -1.0f), s.at(b, v0, -1.0f), -s.t, f.tint, Material::Plain);
            quadFacing(mb, s.at(a, v0 + 2.55f, -0.15f), s.at(b, v0 + 2.55f, -0.15f), s.at(b, v0 + 2.55f, -1.0f), s.at(a, v0 + 2.55f, -1.0f), glm::vec3(0, -1, 0), f.tint, Material::Plain);
            mb.texture = sf.sidewalk;
            quadFacing(mb, s.at(a, v0 + 0.01f, 0.0f), s.at(b, v0 + 0.01f, 0.0f), s.at(b, v0 + 0.01f, -1.0f), s.at(a, v0 + 0.01f, -1.0f), glm::vec3(0, 1, 0), glm::vec3(0.8f), Material::Concrete);
            mb.texture = -1;
            s.box(mb, a + 0.1f, b - 0.1f, v0, v0 + 2.5f, -1.0f, -0.95f, mullion, Material::Plain); // door frame hint
            continue;
        }
        const glm::vec3 room{buildings::roomCode(f.room == buildings::Room::Flat ? buildings::Room::Shop : f.room, rng.unit()) + f.realCode(s.at((a + b) * 0.5f, v0)), (b - a) / 4.0f, 2.45f / 4.0f};
        const size_t first = mb.vertexCount();
        if (period) {
            // A dressed display window, closed at the back (shops then built them as shallow
            // lit boxes behind the plate glass), the shop seen over it through the transom.
            windowDisplay(mb, s, a + 0.03f, b - 0.03f, v0 + 0.55f, v0 + 2.25f, hashOf(seed, 31, p));
            s.rect(mb, a, b, v0 + 2.25f, v0 + 3.0f, -0.12f, glm::vec3(room.x, room.y, 0.75f / 4.0f), Material::Window);
            auto& tv = mb.data().vertices;
            const glm::vec2 tuv[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
            for (size_t k = 0; k < 4; ++k)
                tv[tv.size() - 4 + k].uv = tuv[k];
            mb.texture = -1;
            s.box(mb, a - 0.03f, a + 0.03f, v0 + 0.55f, v0 + 3.0f, -0.14f, -0.06f, mullion, Material::Plain);
            s.box(mb, b - 0.03f, b + 0.03f, v0 + 0.55f, v0 + 3.0f, -0.14f, -0.06f, mullion, Material::Plain);
            s.box(mb, a, b, v0 + 2.22f, v0 + 2.28f, -0.14f, -0.06f, mullion, Material::Plain); // transom bar
            continue;
        }
        s.rect(mb, a, b, v0 + 0.55f, v0 + 3.0f, -0.12f, room, Material::Window);
        auto& verts = mb.data().vertices;
        const glm::vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
        for (size_t k = 0; k < 4; ++k)
            verts[first + k].uv = uvs[k];
        mb.texture = -1;
        s.box(mb, a - 0.03f, a + 0.03f, v0 + 0.55f, v0 + 3.0f, -0.14f, -0.06f, mullion, Material::Plain);
        s.box(mb, b - 0.03f, b + 0.03f, v0 + 0.55f, v0 + 3.0f, -0.14f, -0.06f, mullion, Material::Plain);
        s.box(mb, a, b, v0 + 2.4f, v0 + 2.46f, -0.14f, -0.06f, mullion, Material::Plain); // transom bar
    }
    mb.texture = -1;
}

// The shops along a ground floor: one, or in the past a row of them eight metres or so wide, each with its own
// window, door and name, the way a long building was let.
int shopsAlong(const Side& s, const FacadeLook& f)
{
    return f.sign || f.storefront != 1 || f.year <= 0 || f.year >= 1970 ? 1 : std::max(1, int(std::round(s.length / 8.0f)));
}
Side shopPart(const Side& s, int part, int of)
{
    Side p = s;
    p.length = s.length / float(of);
    p.origin = s.at(p.length * float(part), 0.0f);
    return p;
}
uint64_t shopSeed(uint64_t wall, int part) { return part == 0 ? wall : hashOf(wall, 0x5409, part); }

// A painted sign board standing on the parapet of a business block before the 1890s (Lake Street, late
// 1860s): the firm's name in big letters on a board as long as the front, braced from behind.
void roofSign(MeshBuilder& mb, const Side& s, float y0, const FacadeLook& f, uint64_t seed)
{
    Random rng(seed);
    const float u0 = rng.range(0.2f, 0.6f), u1 = s.length - rng.range(0.2f, 0.6f);
    const float h = rng.range(1.0f, 1.6f);
    const bool light = rng.chance(0.6f); // white lead with black letters, or dark with gilt
    const glm::vec3 board = light ? glm::vec3(0.78f, 0.76f, 0.7f) : glm::vec3(0.07f, 0.07f, 0.08f);
    const glm::vec3 wood{0.22f, 0.17f, 0.12f};
    mb.texture = -1;
    s.box(mb, u0, u1, y0, y0 + h, -0.06f, 0.0f, board, Material::Plain);
    s.box(mb, u0 - 0.04f, u1 + 0.04f, y0 + h, y0 + h + 0.07f, -0.08f, 0.02f, board * 0.8f, Material::Plain); // the cap moulding
    for (float u = u0 + 0.3f; u < u1; u += 2.4f) { // posts and raking braces behind
        s.box(mb, u - 0.05f, u + 0.05f, y0 - 1.0f, y0 + h, -0.18f, -0.06f, wood, Material::Plain);
        s.box(mb, u - 0.04f, u + 0.04f, y0 - 1.0f, y0 + h * 0.7f, -1.1f, -0.18f, wood, Material::Plain);
    }
    const SignRef& sign = signFor(f.room == buildings::Room::Shop ? SignKind::Store : SignKind::Street, seed, f.year);
    wallSign(mb, s.at((u0 + u1) * 0.5f, y0 + h * 0.5f, 0.01f), s.n, h * 0.62f, sign, u1 - u0 - 0.3f);
}

// A flagpole on the parapet with the national flag standing out in the lake wind (37 stars in 1867-1877,
// too small to tell at this size: the blue canton and thirteen stripes are what read from the street).
void roofFlag(MeshBuilder& mb, const Side& s, float y0, int year)
{
    (void)year;
    mb.texture = -1;
    const float u = s.length * 0.5f;
    const glm::vec3 base = s.at(u, y0, -0.3f);
    const float pole = 6.0f;
    mb.box(base + glm::vec3(-0.05f, 0, -0.05f), base + glm::vec3(0.05f, pole, 0.05f), {0.78f, 0.76f, 0.72f}, Material::Plain);
    mb.ellipsoid(base + glm::vec3(0, pole + 0.08f, 0), glm::vec3(0.09f), {0.72f, 0.58f, 0.3f}, Material::Metal, 8, 6);
    // The fly runs along the wall, out from the pole; stripes from the top.
    const float fly = 2.6f, hoist = 1.37f, stripe = hoist / 13.0f;
    const glm::vec3 red{0.5f, 0.08f, 0.09f}, white{0.82f, 0.8f, 0.76f}, blue{0.1f, 0.12f, 0.3f};
    const float top = y0 + pole - 0.05f;
    for (int k = 0; k < 13; ++k) {
        const float a = top - stripe * float(k + 1), b = top - stripe * float(k);
        s.box(mb, u + 0.06f, u + 0.06f + fly, a, b, -0.32f, -0.28f, k % 2 == 0 ? red : white, Material::Plain, true);
    }
    s.box(mb, u + 0.06f, u + 0.06f + fly * 0.4f, top - stripe * 7.0f, top + 0.002f, -0.335f, -0.265f, blue, Material::Plain, true);
}

// Bracketed cornice and parapet along the top of a wall.
void cornice(MeshBuilder& mb, const Side& s, float roofY, const FacadeLook& f)
{
    mb.texture = f.trim;
    const glm::vec3 white = f.trimTint;
    if (f.cornice) {
        s.box(mb, -0.02f, s.length + 0.02f, roofY - 0.7f, roofY - 0.45f, 0.0f, 0.08f, white, Material::Plain); // frieze band
        s.box(mb, -0.3f, s.length + 0.3f, roofY - 0.05f, roofY + 0.22f, 0.0f, 0.42f, white, Material::Plain, true); // cornice
        s.box(mb, -0.18f, s.length + 0.18f, roofY - 0.18f, roofY - 0.05f, 0.0f, 0.3f, white, Material::Plain, true);
        for (float u = 0.4f; u < s.length - 0.2f; u += 0.95f) // brackets
            s.box(mb, u - 0.08f, u + 0.08f, roofY - 0.45f, roofY - 0.05f, 0.0f, 0.3f, white, Material::Plain, true);
    }
    // Parapet with a coping stone on top.
    mb.texture = f.wall;
    s.rect(mb, 0.0f, s.length, roofY, roofY + 0.9f, 0.0f, f.tint, Material::Plain);
    mb.texture = f.trim;
    s.box(mb, -0.03f, s.length + 0.03f, roofY + 0.9f, roofY + 1.0f, -0.32f, 0.04f, white, Material::Plain);
    mb.texture = -1;
}

// A fire escape climbing a brick building's street side: a landing with
// railings at each floor, stairs between them, a drop ladder at the bottom.
void fireEscape(MeshBuilder& mb, const Side& s, float u0, float groundTop, int floors)
{
    const glm::vec3 iron{0.07f, 0.07f, 0.075f};
    const float w = 4.6f, depth = 1.2f;
    const float u1 = u0 + w;
    mb.texture = surfaces().metal;
    for (int f = 0; f < floors; ++f) {
        const float y = groundTop + float(f) * kFloorH + 0.05f;
        s.box(mb, u0, u1, y - 0.06f, y, 0.0f, depth, iron, Material::Plain, true);           // grating
        s.box(mb, u0, u1, y + 0.95f, y + 1.0f, depth - 0.04f, depth, iron, Material::Plain); // top rail
        s.box(mb, u0, u1, y + 0.45f, y + 0.48f, depth - 0.04f, depth, iron, Material::Plain);
        for (float u = u0; u <= u1 + 0.01f; u += 0.115f)                                     // balusters
            s.box(mb, u, u + 0.015f, y, y + 0.95f, depth - 0.035f, depth - 0.02f, iron, Material::Plain);
        for (float side : {u0, u1 - 0.04f})
            s.box(mb, side, side + 0.04f, y, y + 1.0f, 0.0f, depth, iron, Material::Plain);
        // Brackets back to the wall.
        s.box(mb, u0 + 0.2f, u0 + 0.26f, y - 0.6f, y - 0.06f, 0.0f, 0.08f, iron, Material::Plain);
        s.box(mb, u1 - 0.26f, u1 - 0.2f, y - 0.6f, y - 0.06f, 0.0f, 0.08f, iron, Material::Plain);
        // Stairs up to the next landing, alternating direction.
        if (f + 1 < floors) {
            const bool right = f % 2 == 0;
            const float sa = right ? u0 + 0.5f : u1 - 0.5f, sb = right ? u1 - 1.3f : u0 + 1.3f;
            const int steps = 14;
            for (int k = 0; k < steps; ++k) {
                const float t = (float(k) + 0.5f) / float(steps);
                const float su = sa + (sb - sa) * t, sy = y + kFloorH * t;
                s.box(mb, su - 0.12f, su + 0.12f, sy - 0.03f, sy, 0.25f, 0.85f, iron, Material::Plain);
            }
            for (float d : {0.22f, 0.86f})
                for (int k = 0; k < steps; k += 2) { // stringers, as a chain of short pieces
                    const float t = float(k) / float(steps);
                    const float ua = sa + (sb - sa) * t, ub = sa + (sb - sa) * (t + 2.0f / float(steps));
                    const float ya = y + kFloorH * t;
                    s.box(mb, std::min(ua, ub), std::max(ua, ub), ya - 0.08f, ya + kFloorH * 2.0f / float(steps), d, d + 0.03f,
                          iron, Material::Plain);
                }
        }
    }
    // Drop ladder, hanging from the lowest landing.
    const float lu = u1 - 0.7f;
    for (float side : {lu - 0.22f, lu + 0.2f})
        s.box(mb, side, side + 0.03f, groundTop - 1.9f, groundTop, depth - 0.3f, depth - 0.25f, iron, Material::Plain);
    for (float y = groundTop - 1.8f; y < groundTop; y += 0.3f)
        s.box(mb, lu - 0.22f, lu + 0.23f, y, y + 0.025f, depth - 0.3f, depth - 0.27f, iron, Material::Plain);
    mb.texture = -1;
}

// coalCity: a year before rooftop air conditioning and smoke control (black tar
// roof, brick chimneys instead of plant boxes).
void rooftop(MeshBuilder& mb, const Massing& m, const FacadeLook& f, Random& rng, bool roofDoor = false, bool coalCity = false)
{
    const glm::vec2 rmin = m.roofMin, rmax = m.roofMax;
    const float roofY = m.roofY;
    const Surfaces& s = surfaces();
    mb.texture = s.roofGravel;
    mb.quadXZ(rmin.x + 0.2f, rmin.y + 0.2f, rmax.x - 0.2f, rmax.y - 0.2f, roofY + 0.06f,
              coalCity ? glm::vec3(0.32f, 0.31f, 0.3f) : glm::vec3(1.0f), Material::Plain);
    const glm::vec2 rs = rmax - rmin;
    mb.texture = s.metal;
    if (rs.x > 6.0f && rs.y > 6.0f) {
        const int units = rng.range(1, 4);
        for (int i = 0; i < units; ++i) {
            const float ux = rng.range(rmin.x + 1.0f, rmax.x - 3.0f), uz = rng.range(rmin.y + 1.0f, rmax.y - 3.0f);
            const float w = rng.range(1.0f, 2.2f), d = rng.range(1.0f, 2.2f), h = rng.range(0.8f, 1.6f);
            if (coalCity) { // a brick chimney with a sooted cap and flue pots
                mb.texture = f.wall;
                const float cw = std::max(w * 0.5f, 0.8f), cd = std::max(d * 0.45f, 0.6f), ch = h + 1.4f;
                mb.box({ux, roofY, uz}, {ux + cw, roofY + ch, uz + cd}, f.tint * 0.85f, Material::Plain);
                mb.texture = -1;
                mb.box({ux - 0.08f, roofY + ch, uz - 0.08f}, {ux + cw + 0.08f, roofY + ch + 0.18f, uz + cd + 0.08f},
                       glm::vec3(0.07f), Material::Plain);
                for (int k = 0; k < 2; ++k)
                    mb.cylinder({ux + cw * (0.3f + 0.4f * float(k)), roofY + ch + 0.18f, uz + cd * 0.5f}, 0.12f, 0.35f,
                                glm::vec3(0.42f, 0.24f, 0.16f), Material::Plain, 8);
                mb.texture = s.metal;
                continue;
            }
            mb.box({ux, roofY, uz}, {ux + w, roofY + h, uz + d}, glm::vec3(0.75f), Material::Plain);
        }
        if (rng.chance(0.5f) || roofDoor) { // stair / lift housing
            const float ux = rng.range(rmin.x + 1.0f, rmax.x - 5.0f), uz = rng.range(rmin.y + 1.0f, rmax.y - 5.0f);
            mb.texture = f.wall;
            mb.box({ux, roofY, uz}, {ux + 4.0f, roofY + 3.2f, uz + 4.0f}, f.tint, Material::Plain);
            mb.texture = s.roofGravel;
            mb.quadXZ(ux, uz, ux + 4.0f, uz + 4.0f, roofY + 3.21f, glm::vec3(0.8f), Material::Plain);
            if (roofDoor) {
                // The roof door (the RoofOnly access tier): steel, in a frame, a lamp over it.
                mb.texture = s.metal;
                mb.box({ux + 1.35f, roofY, uz - 0.12f}, {ux + 2.65f, roofY + 2.3f, uz + 0.02f}, glm::vec3(0.18f), Material::Plain);
                mb.box({ux + 1.45f, roofY + 0.05f, uz - 0.14f}, {ux + 2.55f, roofY + 2.2f, uz - 0.1f}, glm::vec3(0.42f, 0.44f, 0.42f), Material::Plain);
                mb.box({ux + 2.3f, roofY + 1.0f, uz - 0.2f}, {ux + 2.45f, roofY + 1.08f, uz - 0.14f}, glm::vec3(0.7f), Material::Plain);
                mb.box({ux + 1.85f, roofY + 2.45f, uz - 0.22f}, {ux + 2.15f, roofY + 2.62f, uz}, glm::vec3(1.0f, 0.92f, 0.7f), Material::Plain);
            }
        }
        // A wooden water tower on legs: a classic big-city rooftop.
        if (m.floors >= 5 && m.floors <= 16 && rng.chance(0.35f)) {
            const glm::vec3 c{rng.range(rmin.x + 3.0f, rmax.x - 3.0f), roofY, rng.range(rmin.y + 3.0f, rmax.y - 3.0f)};
            mb.texture = s.metal;
            for (float dx : {-1.3f, 1.3f})
                for (float dz : {-1.3f, 1.3f})
                    mb.box(c + glm::vec3(dx - 0.08f, 0, dz - 0.08f), c + glm::vec3(dx + 0.08f, 3.0f, dz + 0.08f),
                           glm::vec3(0.4f), Material::Plain);
            mb.texture = s.wood;
            mb.cylinder(c + glm::vec3(0, 3.0f, 0), 1.9f, 3.6f, glm::vec3(0.75f, 0.68f, 0.6f), Material::Plain, 20);
            mb.texture = s.metal;
            for (float y : {3.6f, 4.8f, 6.0f})
                mb.cylinder(c + glm::vec3(0, y, 0), 1.93f, 0.06f, glm::vec3(0.3f), Material::Plain, 20, false, false);
            // Conical roof.
            std::vector<redline::LoftRing> cone = {{c + glm::vec3(0, 6.6f, 0), 2.0f, 2.0f, glm::vec3(0.25f)},
                                                   {c + glm::vec3(0, 7.7f, 0), 0.05f, 0.05f, glm::vec3(0.25f)}};
            mb.loft(cone, {1, 0, 0}, {0, 0, -1}, 20, Material::Plain, true, false);
        }
    }
    if (m.floors >= 25 && rng.chance(0.6f)) {
        const glm::vec2 c = (rmin + rmax) * 0.5f;
        mb.box({c.x - 0.2f, roofY, c.y - 0.2f}, {c.x + 0.2f, roofY + rng.range(8.0f, 22.0f), c.y + 0.2f}, glm::vec3(0.6f),
               Material::Plain);
    }
    mb.texture = -1;
}

void house(MeshBuilder& mb, const Lot& lot, float baseY, bool far)
{
    if (lot.home != Home::None) {
        springfield::drawHouse(mb, lot, baseY, far ? 2 : g_midDetail ? 1 : 0, g_buildingCollision);
        return;
    }
    Random rng(lot.seed);
    const glm::vec3 wall = vary(rng, pick(rng, kHouseColors), 0.06f);
    const glm::vec3 roof = pick(rng, kRoofColors);
    const int floors = rng.range(1, 2);
    const float inset = rng.range(1.0f, 3.0f);
    const float x0 = lot.x0 + inset, x1 = lot.x1 - inset, z0 = lot.z0 + inset, z1 = lot.z1 - inset;
    const float top = baseY + float(floors) * 3.0f + 0.4f;
    const Surfaces& s = surfaces();
    Random look(hashOf(lot.seed, 78));
    const bool brick = look.chance(0.4f);
    const int wallTex = brick ? (look.chance(0.5f) ? s.brickRed : s.brickYellow) : s.plaster;
    const glm::vec3 tint = brick ? glm::vec3(1.0f) : wall;

    FacadeLook f;
    f.wall = wallTex;
    f.trim = s.limestone;
    f.tint = tint;
    f.frame = {0.95f, 0.95f, 0.93f};
    f.bay = 3.2f;
    f.windowW = 1.1f;
    f.windowH = 1.4f;
    f.lintels = brick;
    if (far) {
        mb.texture = wallTex;
        mb.box({x0, baseY, z0}, {x1, top, z1}, tint, Material::Plain);
    } else {
        // Walls with windows on every floor.
        const auto sides = sidesOf({x0, z0}, {x1, z1}, baseY);
        for (int i = 0; i < 4; ++i)
            for (int fl = 0; fl < floors; ++fl) {
                const float v0 = float(fl) * 3.0f, v1 = v0 + 3.0f + (fl + 1 == floors ? 0.4f : 0.0f);
                windowBand(mb, sides[size_t(i)], v0 + 0.0f, v1, f, hashOf(lot.seed, 90, i, fl), true);
            }
    }

    // Pitched roof (asphalt shingles), ridge along the longer side.
    mb.texture = s.asphalt;
    const float overhang = 0.4f;
    const float rh = std::min(x1 - x0, z1 - z0) * 0.35f;
    const float ax0 = x0 - overhang, ax1 = x1 + overhang, az0 = z0 - overhang, az1 = z1 + overhang;
    const glm::vec3 shingle = roof * 2.2f;
    if (x1 - x0 >= z1 - z0) {
        const float zm = (z0 + z1) * 0.5f;
        mb.quad({ax0, top, az1}, {ax1, top, az1}, {ax1, top + rh, zm}, {ax0, top + rh, zm}, shingle, Material::Plain);
        mb.quad({ax1, top, az0}, {ax0, top, az0}, {ax0, top + rh, zm}, {ax1, top + rh, zm}, shingle, Material::Plain);
        mb.texture = wallTex;
        mb.triangle({x0, top, z1}, {x0, top + rh, zm}, {x0, top, z0}, tint, Material::Plain);
        mb.triangle({x1, top, z0}, {x1, top + rh, zm}, {x1, top, z1}, tint, Material::Plain);
    } else {
        const float xm = (x0 + x1) * 0.5f;
        mb.quad({ax1, top, az1}, {ax1, top, az0}, {xm, top + rh, az0}, {xm, top + rh, az1}, shingle, Material::Plain);
        mb.quad({ax0, top, az0}, {ax0, top, az1}, {xm, top + rh, az1}, {xm, top + rh, az0}, shingle, Material::Plain);
        mb.texture = wallTex;
        mb.triangle({x0, top, z0}, {xm, top + rh, z0}, {x1, top, z0}, tint, Material::Plain);
        mb.triangle({x1, top, z1}, {xm, top + rh, z1}, {x0, top, z1}, tint, Material::Plain);
    }
    mb.texture = -1;
    if (far)
        return;
    mb.texture = s.grass;
    mb.quadXZ(lot.x0, lot.z0, lot.x1, lot.z1, baseY + 0.03f, glm::vec3(1.0f), Material::Foliage);
    mb.texture = s.brickRed;
    const float cx = rng.range(x0 + 0.5f, x1 - 1.3f), cz = rng.range(z0 + 0.5f, z1 - 1.3f);
    mb.box({cx, top, cz}, {cx + 0.8f, top + rh + 1.0f, cz + 0.8f}, glm::vec3(1.0f), Material::Plain);
    mb.texture = -1;
}

// ---- Office towers -------------------------------------------------------------
//
// Up close, a tower's skin is built for real, in one of three styles:
//   curtain wall: floor-to-ceiling glass between aluminium fins, dark glass
//                 spandrel bands at each floor;
//   ribbon:       bands of stone or concrete with strips of windows between;
//   frame:        a deep concrete grid of columns and floor slabs, glass set
//                 back inside it.
// Every pane is a window with an office behind it (interior mapping). A
// tall lobby, set back behind columns, sits at street level, and a parapet
// and a plant-room screen finish the top. Far away it's the shaded glass box.

// A pane of office glass with a room behind it. uSpan/vSpan: where this pane
// sits within its room (0..1), so one room can span several panes.
void officePane(MeshBuilder& mb, const Side& s, float u0, float u1, float v0, float v1, float d, float seed,
                glm::vec2 roomSize, glm::vec2 uSpan, glm::vec2 vSpan)
{
    const size_t first = mb.vertexCount();
    mb.texture = -1;
    s.rect(mb, u0, u1, v0, v1, d, {buildings::roomCode(buildings::Room::Office, seed), roomSize.x / 4.0f, roomSize.y / 4.0f}, Material::Window);
    auto& verts = mb.data().vertices;
    const glm::vec2 uvs[4] = {{uSpan.x, vSpan.y}, {uSpan.y, vSpan.y}, {uSpan.y, vSpan.x}, {uSpan.x, vSpan.x}};
    for (size_t k = 0; k < 4; ++k)
        verts[first + k].uv = uvs[k];
}

enum class TowerStyle { CurtainWall, Ribbon, Frame };

void towerSide(MeshBuilder& mb, const Side& s, float y0, float y1, TowerStyle style, const glm::vec3& metal,
               const glm::vec3& stone, int stoneTex, uint64_t seed)
{
    const Surfaces& sf = surfaces();
    Random rng(seed);
    const float len = s.length;
    if (len < 1.0f || y1 - y0 < 1.0f)
        return;
    const int floors = std::max(1, int(std::round((y1 - y0) / kFloorH)));
    const float fh = (y1 - y0) / float(floors);

    if (style == TowerStyle::CurtainWall) {
        const int n = std::max(1, int(std::round(len / 1.55f)));
        const float mod = len / float(n);
        const float spandrel = 1.0f;
        for (int fl = 0; fl < floors; ++fl) {
            const float yf = y0 + float(fl) * fh;
            // Spandrel: dark glass hiding the floor slab.
            mb.texture = -1;
            s.rect(mb, 0.0f, len, yf, yf + spandrel, 0.0f, glm::vec3(0.05f), Material::CarGlass);
            const float roomSeed = Random(hashOf(seed, fl)).unit();
            for (int i = 0; i < n; i += 2) {
                const int span = std::min(2, n - i);
                for (int k = 0; k < span; ++k) {
                    const float u0 = float(i + k) * mod, u1 = u0 + mod;
                    officePane(mb, s, u0, u1, yf + spandrel, yf + fh, -0.04f, std::fmod(roomSeed + float(i) * 0.137f, 1.0f),
                               {mod * float(span), fh - spandrel}, {float(k) / float(span), float(k + 1) / float(span)}, {0.0f, 1.0f});
                }
            }
            // Transom at the floor line.
            mb.texture = sf.metal;
            s.box(mb, 0.0f, len, yf - 0.04f, yf + 0.04f, -0.04f, 0.06f, metal, Material::Plain);
        }
        // Vertical fins, every module, deeper every third.
        mb.texture = sf.metal;
        for (int i = 0; i <= n; ++i) {
            const float u = float(i) * mod;
            const float depth = (i % 3 == 0) ? 0.32f : 0.14f;
            s.box(mb, u - 0.05f, u + 0.05f, y0, y1, -0.04f, depth, metal, Material::Plain);
        }
    } else if (style == TowerStyle::Ribbon) {
        const int n = std::max(1, int(std::round(len / 3.0f)));
        const float mod = len / float(n);
        const float band = 1.25f;
        for (int fl = 0; fl < floors; ++fl) {
            const float yf = y0 + float(fl) * fh;
            mb.texture = stoneTex;
            s.box(mb, -0.12f, len + 0.12f, yf, yf + band, -0.1f, 0.12f, stone, Material::Plain);
            const float roomSeed = Random(hashOf(seed, fl, 7)).unit();
            for (int i = 0; i < n; ++i) {
                const float u0 = float(i) * mod, u1 = u0 + mod;
                officePane(mb, s, u0, u1, yf + band, yf + fh, -0.12f, std::fmod(roomSeed + float(i) * 0.31f, 1.0f),
                           {mod, fh - band}, {0.0f, 1.0f}, {0.0f, 1.0f});
                mb.texture = sf.metal;
                s.box(mb, u0 - 0.035f, u0 + 0.035f, yf + band, yf + fh, -0.12f, -0.04f, metal, Material::Plain);
            }
        }
    } else { // Frame
        const int bays = std::max(1, int(std::round(len / 4.6f)));
        const float bay = len / float(bays);
        const float colW = 0.7f, slab = 0.55f;
        for (int fl = 0; fl < floors; ++fl) {
            const float yf = y0 + float(fl) * fh;
            mb.texture = stoneTex;
            s.box(mb, 0.0f, len, yf, yf + slab, -0.3f, 0.35f, stone, Material::Plain); // slab edge
            // Underside of the slab edge's overhang is part of the box.
            const float roomSeed = Random(hashOf(seed, fl, 9)).unit();
            for (int b = 0; b < bays; ++b) {
                const float u0 = float(b) * bay + colW * 0.5f, u1 = float(b + 1) * bay - colW * 0.5f;
                // Two panes per bay, one room.
                const float um = (u0 + u1) * 0.5f;
                const float sd = std::fmod(roomSeed + float(b) * 0.21f, 1.0f);
                officePane(mb, s, u0, um, yf + slab, yf + fh, -0.3f, sd, {u1 - u0, fh - slab}, {0.0f, 0.5f}, {0.0f, 1.0f});
                officePane(mb, s, um, u1, yf + slab, yf + fh, -0.3f, sd, {u1 - u0, fh - slab}, {0.5f, 1.0f}, {0.0f, 1.0f});
                mb.texture = sf.metal;
                s.box(mb, um - 0.04f, um + 0.04f, yf + slab, yf + fh, -0.3f, -0.22f, metal, Material::Plain);
                // Sill under the glass.
                mb.texture = stoneTex;
                s.box(mb, u0, u1, yf + slab, yf + slab + 0.08f, -0.3f, -0.1f, stone * 0.95f, Material::Plain);
            }
        }
        // Columns, full height, standing proud of the slabs.
        mb.texture = stoneTex;
        for (int b = 0; b <= bays; ++b) {
            const float u = float(b) * bay;
            s.box(mb, std::max(0.0f, u - colW * 0.5f) - (b == 0 ? 0.3f : 0.0f), std::min(len, u + colW * 0.5f) + (b == bays ? 0.3f : 0.0f),
                  y0, y1, -0.3f, 0.5f, stone, Material::Plain);
        }
    }
    mb.texture = -1;
}

// The street level of a tower: a tall glass lobby set back behind a row of
// columns, with a soffit overhead.
void towerLobby(MeshBuilder& mb, const Side& s, float y0, float y1, const glm::vec3& stone, int stoneTex,
                const glm::vec3& metal, bool entrance, uint64_t seed)
{
    const Surfaces& sf = surfaces();
    const float len = s.length;
    const float back = 1.6f;
    const int bays = std::max(1, int(std::round(len / 6.0f)));
    const float bay = len / float(bays);
    Random rng(seed);
    // Glass wall, set back.
    const int panes = std::max(1, int(std::round(len / 2.0f)));
    const float pw = len / float(panes);
    for (int i = 0; i < panes; ++i) {
        const float u0 = float(i) * pw;
        officePane(mb, s, u0, u0 + pw, y0 + 0.15f, y1 - 0.3f, -back, rng.unit(), {pw, y1 - y0}, {0.0f, 1.0f}, {0.0f, 1.0f});
        mb.texture = sf.metal;
        s.box(mb, u0 - 0.04f, u0 + 0.04f, y0, y1 - 0.3f, -back, -back + 0.1f, metal, Material::Plain);
    }
    mb.texture = sf.metal;
    s.box(mb, 0.0f, len, y1 - 0.35f, y1 - 0.25f, -back, -back + 0.1f, metal, Material::Plain);
    // The ends of the recess, the soffit (lit at night by its downlights) and the floor.
    mb.texture = stoneTex;
    quadFacing(mb, s.at(0, y0, 0), s.at(0, y1, 0), s.at(0, y1, -back), s.at(0, y0, -back), s.t, stone, Material::Plain);
    quadFacing(mb, s.at(len, y0, 0), s.at(len, y1, 0), s.at(len, y1, -back), s.at(len, y0, -back), -s.t, stone, Material::Plain);
    quadFacing(mb, s.at(0, y1, 0), s.at(len, y1, 0), s.at(len, y1, -back), s.at(0, y1, -back), glm::vec3(0, -1, 0),
               glm::vec3(0.8f), Material::Plain);
    mb.texture = sf.marble;
    quadFacing(mb, s.at(0, y0 + 0.02f, 0.3f), s.at(len, y0 + 0.02f, 0.3f), s.at(len, y0 + 0.02f, -back), s.at(0, y0 + 0.02f, -back),
               glm::vec3(0, 1, 0), glm::vec3(0.9f), Material::Plain);
    // Columns on the building line.
    mb.texture = stoneTex;
    for (int b = 0; b <= bays; ++b) {
        const float u = float(b) * bay;
        s.box(mb, std::max(0.0f, u - 0.45f), std::min(len, u + 0.45f), y0, y1, -0.45f, 0.25f, stone, Material::Plain);
    }
    // A band of stone over the lobby.
    s.box(mb, -0.05f, len + 0.05f, y1 - 0.02f, y1 + 0.9f, -0.05f, 0.3f, stone, Material::Plain);
    // A canopy over the main door.
    if (entrance) {
        const float mid = len * 0.5f;
        mb.texture = sf.metal;
        s.box(mb, mid - 3.5f, mid + 3.5f, y0 + 3.6f, y0 + 3.9f, 0.0f, 2.8f, metal * 0.7f, Material::Plain);
        mb.texture = -1;
        s.rect(mb, mid - 3.3f, mid + 3.3f, y0 + 3.85f, y0 + 3.9f, 2.81f, {1.0f, 0.92f, 0.8f}, Material::Emissive);
    }
    mb.texture = -1;
}

void glassTower(MeshBuilder& mb, const Lot& lot, const BlockPlan& block, const Massing& m, const FacadeLook& f, Random& rng)
{
    const Surfaces& sf = surfaces();
    Random look(hashOf(lot.seed, 131));
    const float r = look.unit();
    const TowerStyle style = r < 0.5f ? TowerStyle::CurtainWall : r < 0.75f ? TowerStyle::Ribbon : TowerStyle::Frame;
    const glm::vec3 metals[] = {{0.62f, 0.64f, 0.68f}, {0.16f, 0.13f, 0.1f}, {0.07f, 0.07f, 0.08f}, {0.85f, 0.85f, 0.83f}};
    glm::vec3 metal = metals[look.next() % 4];
    if (style == TowerStyle::CurtainWall && m.color.b > m.color.r + 0.1f && look.chance(0.5f))
        metal = metals[0]; // blue glass mostly goes with silver
    const bool concrete = look.chance(0.5f);
    const int stoneTex = concrete ? sf.concreteWall : sf.limestone;
    const glm::vec3 stone = concrete ? glm::vec3(look.range(0.95f, 1.1f)) : glm::vec3(1.5f, 1.45f, 1.35f) * look.range(0.9f, 1.05f);

    const float sw = 4.5f;
    const bool street[4] = {lot.z0 < block.z0 + sw + 0.5f || (lot.open & 1), lot.z1 > block.z1 - sw - 0.5f || (lot.open & 2), lot.x0 < block.x0 + sw + 0.5f || (lot.open & 4),
                            lot.x1 > block.x1 - sw - 0.5f || (lot.open & 8)};
    int firstStreet = -1;
    for (int i = 0; i < 4 && firstStreet < 0; ++i)
        if (street[i]) firstStreet = i;
    const float lobbyH = m.floors > 24 ? kGroundH + kFloorH : kGroundH + 1.2f;

    for (size_t ti = 0; ti < m.tiers.size(); ++ti) {
        const Massing::Tier& t = m.tiers[ti];
        const auto sides = sidesOf(t.min, t.max, 0.0f);
        const bool base = ti == 0;
        for (int i = 0; i < 4; ++i) {
            const Side& sd = sides[size_t(i)];
            float y0 = t.y0;
            if (base) {
                towerLobby(mb, sd, y0, y0 + lobbyH, stone, stoneTex, metal, i == firstStreet, hashOf(lot.seed, 140, i));
                y0 += lobbyH + 0.9f;
            }
            const float top = t.y1 - 1.4f; // parapet above
            towerSide(mb, sd, y0, top, style, metal, stone, stoneTex, hashOf(lot.seed, 141, ti, i));
            // Parapet: a band of metal panel (or stone) to the roof line.
            mb.texture = style == TowerStyle::CurtainWall ? sf.metal : stoneTex;
            sd.box(mb, -0.05f, sd.length + 0.05f, top, t.y1 + 0.6f, -0.3f, style == TowerStyle::Frame ? 0.5f : 0.2f,
                   style == TowerStyle::CurtainWall ? metal * 0.9f : stone, Material::Plain);
        }
        mb.texture = sf.roofGravel;
        mb.quadXZ(t.min.x + 0.3f, t.min.y + 0.3f, t.max.x - 0.3f, t.max.y - 0.3f, t.y1 + 0.06f, glm::vec3(1.0f), Material::Plain);
    }
    // Plant room behind a louvred screen on the top roof.
    const glm::vec2 rs = m.roofMax - m.roofMin;
    if (rs.x > 14.0f && rs.y > 14.0f) {
        const glm::vec2 c = (m.roofMin + m.roofMax) * 0.5f, h = rs * 0.28f;
        const float y = m.roofY, hh = look.range(4.0f, 7.0f);
        mb.texture = sf.shutter;
        mb.box({c.x - h.x, y, c.y - h.y}, {c.x + h.x, y + hh, c.y + h.y}, metal * 0.8f + glm::vec3(0.15f), Material::Plain);
        mb.texture = sf.roofGravel;
        mb.quadXZ(c.x - h.x, c.y - h.y, c.x + h.x, c.y + h.y, y + hh + 0.01f, glm::vec3(0.9f), Material::Plain);
    }
    mb.texture = -1;
    rooftop(mb, m, f, rng);
}

// The far version of a roof: a few cheap shapes that make the skyline's
// roofs read as real ones (plant, stair housings, water tanks, masts) and a
// cornice round the top of each tier, so the silhouettes aren't bare boxes.
void farRoofAndCornices(MeshBuilder& mb, const Massing& m, const glm::vec3& tint, bool glass, uint64_t seed, int year = 0)
{
    // Before rooftop air conditioning (1950s on), a roof carried chimneys, stair and
    // elevator houses and, on most mid-rises, a wooden water tank (year 0 = today).
    const bool coalCity = year != 0 && year < 1955;
    Random rng(hashOf(seed, 211));
    const Surfaces& s = surfaces();
    // (A coal city's copings were as sooted as its walls: no pale line round every roof seen from the air.)
    const glm::vec3 trim = glass ? glm::vec3(0.32f, 0.33f, 0.35f) : coalCity ? tint * 0.5f : tint * 0.82f + glm::vec3(0.08f);
    mb.texture = glass ? s.metal : -1;
    for (const Massing::Tier& t : m.tiers) {
        const float o = glass ? 0.12f : 0.3f, h = glass ? 0.9f : 0.7f;
        mb.box({t.min.x - o, t.y1 - h, t.min.y - o}, {t.max.x + o, t.y1 + 0.15f, t.max.y + o}, trim,
               glass ? Material::Metal : Material::Concrete, false);
    }
    const glm::vec2 rmin = m.roofMin, rmax = m.roofMax, rs = rmax - rmin;
    const float y = m.roofY;
    mb.texture = s.metal;
    if (rs.x > 7.0f && rs.y > 7.0f) {
        const int units = rng.range(2, 5);
        for (int i = 0; i < units; ++i) {
            const float ux = rng.range(rmin.x + 1.5f, rmax.x - 4.0f), uz = rng.range(rmin.y + 1.5f, rmax.y - 4.0f);
            const float w = rng.range(1.5f, 3.5f), d = rng.range(1.5f, 3.5f), h = rng.range(1.0f, 2.4f);
            if (coalCity) { // a brick chimney stack, sooted at the top
                mb.texture = -1;
                const float cw = w * 0.35f, cd = d * 0.35f, ch = h * 1.8f + 1.0f;
                mb.box({ux, y, uz}, {ux + cw, y + ch, uz + cd}, tint * 0.75f, Material::Concrete);
                mb.box({ux - 0.1f, y + ch, uz - 0.1f}, {ux + cw + 0.1f, y + ch + 0.25f, uz + cd + 0.1f}, glm::vec3(0.06f), Material::Plain);
                mb.texture = s.metal;
                continue;
            }
            mb.box({ux, y, uz}, {ux + w, y + h, uz + d}, glm::vec3(0.62f, 0.63f, 0.64f), Material::Plain);
        }
        if (rng.chance(0.6f)) {
            const float ux = rng.range(rmin.x + 1.0f, rmax.x - 6.0f), uz = rng.range(rmin.y + 1.0f, rmax.y - 6.0f);
            mb.texture = -1;
            mb.box({ux, y, uz}, {ux + 5.0f, y + 3.4f, uz + 4.0f}, tint * 0.9f, Material::Concrete);
            mb.texture = s.metal;
        }
        if (m.floors >= 5 && m.floors <= (coalCity ? 30 : 18) && rng.chance(coalCity ? 0.7f : 0.4f)) {
            const glm::vec3 c{rng.range(rmin.x + 3.0f, rmax.x - 3.0f), y, rng.range(rmin.y + 3.0f, rmax.y - 3.0f)};
            mb.box(c + glm::vec3(-1.4f, 0.0f, -1.4f), c + glm::vec3(1.4f, 3.0f, 1.4f), glm::vec3(0.25f), Material::Plain);
            mb.texture = s.wood;
            mb.cylinder(c + glm::vec3(0, 3.0f, 0), 1.9f, 3.6f, glm::vec3(0.72f, 0.64f, 0.56f), Material::Plain, 8);
            std::vector<redline::LoftRing> cone = {{c + glm::vec3(0, 6.6f, 0), 2.0f, 2.0f, glm::vec3(0.25f)},
                                                   {c + glm::vec3(0, 7.6f, 0), 0.05f, 0.05f, glm::vec3(0.25f)}};
            mb.loft(cone, {1, 0, 0}, {0, 0, -1}, 8, Material::Plain, true, false);
            mb.texture = s.metal;
        }
    }
    if (m.floors >= 22 && !coalCity && rng.chance(0.55f)) { // radio and TV masts
        const glm::vec2 c = (rmin + rmax) * 0.5f;
        const float h = rng.range(10.0f, 30.0f);
        mb.box({c.x - 0.35f, y, c.y - 0.35f}, {c.x + 0.35f, y + h, c.y + 0.35f}, glm::vec3(0.55f), Material::Metal);
        mb.box({c.x - 1.2f, y, c.y - 1.2f}, {c.x + 1.2f, y + 2.0f, c.y + 1.2f}, glm::vec3(0.4f), Material::Plain);
    }
    mb.texture = -1;
}

// A garage door or loading bay in a ground floor (the BackGarage access
// tier): wall round a tall opening, a roll-up door set back in it, a steel
// header and a pair of bollards.
void garageFront(MeshBuilder& mb, const Side& s, float v0, const FacadeLook& f, bool loading, uint64_t seed)
{
    const Surfaces& sf = surfaces();
    Random rng(seed);
    const float w = loading ? 4.2f : 3.2f, h = loading ? 3.7f : 2.9f, depth = 0.35f;
    const float c = std::clamp(s.length * rng.range(0.3f, 0.7f), w * 0.5f + 0.8f, s.length - w * 0.5f - 0.8f);
    const float a = c - w * 0.5f, b = c + w * 0.5f;
    const float top = v0 + kGroundH;
    mb.texture = f.wall;
    s.rect(mb, 0.0f, a, v0, top, 0.0f, f.tint, Material::Plain);
    s.rect(mb, b, s.length, v0, top, 0.0f, f.tint, Material::Plain);
    s.rect(mb, a, b, v0 + h, top, 0.0f, f.tint, Material::Plain);
    // Reveals.
    quadFacing(mb, s.at(a, v0, 0), s.at(a, v0 + h, 0), s.at(a, v0 + h, -depth), s.at(a, v0, -depth), s.t, f.tint, Material::Plain);
    quadFacing(mb, s.at(b, v0, 0), s.at(b, v0 + h, 0), s.at(b, v0 + h, -depth), s.at(b, v0, -depth), -s.t, f.tint, Material::Plain);
    // The roll-up door, painted.
    const glm::vec3 paint[] = {{0.55f, 0.56f, 0.55f}, {0.25f, 0.32f, 0.42f}, {0.48f, 0.16f, 0.12f}, {0.85f, 0.84f, 0.78f}};
    mb.texture = sf.shutter;
    s.rect(mb, a, b, v0, v0 + h, -depth, paint[rng.next() % 4], Material::Plain);
    // Steel header over the opening and the door's coil box.
    mb.texture = sf.metal;
    s.box(mb, a - 0.15f, b + 0.15f, v0 + h, v0 + h + 0.28f, 0.0f, 0.06f, glm::vec3(0.22f), Material::Plain);
    s.box(mb, a, b, v0 + h - 0.3f, v0 + h, -depth, -depth + 0.18f, glm::vec3(0.35f), Material::Plain);
    // Bollards either side (painted yellow at loading bays).
    const glm::vec3 bollard = loading ? glm::vec3(0.85f, 0.7f, 0.1f) : glm::vec3(0.3f);
    for (float u : {a - 0.35f, b + 0.35f})
        s.box(mb, u - 0.11f, u + 0.11f, v0, v0 + 1.0f, 0.15f, 0.37f, bollard, Material::Plain);
    mb.texture = -1;
}

// A Collection car's garage (buildings/Collection.h): the roll-up door rolled up into its coil box, and the room
// behind it, deep enough for the car, with its shelves, a pegboard and a bare bulb. Its faces are in the chunk's
// collision too, so the car drives out through the door. `door`: the middle of the door on the wall.
void garageOpen(MeshBuilder& mb, const Side& s, float v0, const FacadeLook& f, float depth, glm::vec2 door, uint64_t seed)
{
    const Surfaces& sf = surfaces();
    Random rng(seed);
    const float w = 3.8f, h = 3.1f, wall = 0.3f; // (Collection.cpp's kDoorW, kDoorH)
    const float c = glm::dot(glm::vec3(door.x, s.origin.y, door.y) - s.origin, s.t);
    const float a = c - w * 0.5f, b = c + w * 0.5f;
    const float top = v0 + kGroundH;
    const float ra = a - 0.7f, rb = b + 0.7f, rh = v0 + h + 0.45f, D = depth;
    mb.texture = f.wall;
    s.rect(mb, 0.0f, a, v0, top, 0.0f, f.tint, Material::Plain);
    s.rect(mb, b, s.length, v0, top, 0.0f, f.tint, Material::Plain);
    s.rect(mb, a, b, v0 + h, top, 0.0f, f.tint, Material::Plain);
    // The opening's reveals and soffit, through the wall.
    quadFacing(mb, s.at(a, v0, 0), s.at(a, v0 + h, 0), s.at(a, v0 + h, -wall), s.at(a, v0, -wall), s.t, f.tint, Material::Plain);
    quadFacing(mb, s.at(b, v0, 0), s.at(b, v0 + h, 0), s.at(b, v0 + h, -wall), s.at(b, v0, -wall), -s.t, f.tint, Material::Plain);
    quadFacing(mb, s.at(a, v0 + h, 0), s.at(b, v0 + h, 0), s.at(b, v0 + h, -wall), s.at(a, v0 + h, -wall), glm::vec3(0, -1, 0), f.tint,
               Material::Plain);
    // The room: painted block walls, a stained concrete floor, a plank ceiling on joists.
    const glm::vec3 paint = rng.chance(0.5f) ? glm::vec3(0.62f, 0.6f, 0.55f) : glm::vec3(0.5f, 0.56f, 0.52f);
    mb.texture = sf.concreteWall;
    s.rect(mb, ra, rb, v0, rh, -D, paint, Material::Plain); // back wall, facing the door
    quadFacing(mb, s.at(ra, v0, -wall), s.at(ra, rh, -wall), s.at(ra, rh, -D), s.at(ra, v0, -D), s.t, paint, Material::Plain);
    quadFacing(mb, s.at(rb, v0, -wall), s.at(rb, rh, -wall), s.at(rb, rh, -D), s.at(rb, v0, -D), -s.t, paint, Material::Plain);
    // The front wall seen from inside, round the door.
    quadFacing(mb, s.at(ra, v0, -wall), s.at(a, v0, -wall), s.at(a, rh, -wall), s.at(ra, rh, -wall), -s.n, paint, Material::Plain);
    quadFacing(mb, s.at(b, v0, -wall), s.at(rb, v0, -wall), s.at(rb, rh, -wall), s.at(b, rh, -wall), -s.n, paint, Material::Plain);
    quadFacing(mb, s.at(a, v0 + h, -wall), s.at(b, v0 + h, -wall), s.at(b, rh, -wall), s.at(a, rh, -wall), -s.n, paint, Material::Plain);
    // (A slab 4 cm up: the lot's own ground under the building can be lawn.)
    const float fy = v0 + 0.04f;
    mb.texture = sf.concrete;
    quadFacing(mb, s.at(ra, fy, -wall), s.at(rb, fy, -wall), s.at(rb, fy, -D), s.at(ra, fy, -D), glm::vec3(0, 1, 0),
               glm::vec3(0.55f, 0.54f, 0.52f), Material::Plain);
    quadFacing(mb, s.at(a, v0, 0.0f), s.at(b, v0, 0.0f), s.at(b, fy, 0.0f), s.at(a, fy, 0.0f), s.n, glm::vec3(0.5f), Material::Plain);
    s.box(mb, a, b, v0, fy, -wall, 0.0f, glm::vec3(0.5f), Material::Plain, false); // the sill through the wall
    // Oil where cars have stood for years.
    mb.texture = -1;
    quadFacing(mb, s.at(c - 0.6f, fy + 0.004f, -1.6f), s.at(c + 0.6f, fy + 0.004f, -1.6f), s.at(c + 0.6f, fy + 0.004f, -2.6f),
               s.at(c - 0.6f, fy + 0.004f, -2.6f), glm::vec3(0, 1, 0), glm::vec3(0.12f, 0.115f, 0.11f), Material::Plain);
    mb.texture = sf.wood;
    quadFacing(mb, s.at(ra, rh, -wall), s.at(rb, rh, -wall), s.at(rb, rh, -D), s.at(ra, rh, -D), glm::vec3(0, -1, 0),
               glm::vec3(0.42f, 0.36f, 0.3f), Material::Plain);
    for (float d = -wall - 0.6f; d > -D + 0.2f; d -= 0.6f)
        s.box(mb, ra, rb, rh - 0.18f, rh, d - 0.05f, d + 0.05f, glm::vec3(0.36f, 0.3f, 0.25f), Material::Plain, false);
    // Steel shelves high on one wall (clear of the car's mirrors), a pegboard of tools on the other.
    mb.texture = sf.metal;
    const float shelfAt = rng.chance(0.5f) ? ra : rb, dir = shelfAt == ra ? 1.0f : -1.0f;
    for (float y : {1.55f, 2.15f, 2.75f}) {
        const float u0 = shelfAt, u1 = shelfAt + dir * 0.42f;
        s.box(mb, std::min(u0, u1), std::max(u0, u1), v0 + y, v0 + y + 0.03f, -D + 0.3f, -wall - 0.4f, glm::vec3(0.3f, 0.32f, 0.33f),
              Material::Metal);
        // Cans, boxes and a spare tyre or two on them.
        for (float d = -wall - 0.7f; d > -D + 0.5f; d -= rng.range(0.35f, 0.7f)) {
            const float bw = rng.range(0.16f, 0.34f), bh = rng.range(0.12f, 0.32f);
            const float uu = shelfAt + dir * 0.21f;
            const glm::vec3 col = rng.chance(0.5f) ? glm::vec3(0.45f, 0.36f, 0.24f) : glm::vec3(rng.range(0.1f, 0.6f), 0.18f, 0.12f);
            s.box(mb, uu - bw * 0.5f, uu + bw * 0.5f, v0 + y + 0.03f, v0 + y + 0.03f + bh, d - 0.12f, d + 0.12f, col, Material::Plain);
        }
    }
    const float pegAt = shelfAt == ra ? rb : ra, pdir = -dir;
    mb.texture = sf.wood;
    {
        const float u0 = pegAt, u1 = pegAt + pdir * 0.02f;
        s.box(mb, std::min(u0, u1), std::max(u0, u1), v0 + 1.2f, v0 + 2.3f, -D + 0.6f, -D + 2.4f, glm::vec3(0.55f, 0.45f, 0.32f), Material::Plain);
        mb.texture = sf.metal;
        for (int k = 0; k < 7; ++k) {
            const float d = -D + 0.8f + 0.22f * float(k);
            const float u = pegAt + pdir * 0.035f;
            s.box(mb, std::min(pegAt, u), std::max(pegAt, u), v0 + 1.45f + 0.1f * float(k % 3), v0 + 1.85f + 0.12f * float(k % 2), d - 0.03f,
                  d + 0.03f, glm::vec3(0.2f), Material::Metal);
        }
    }
    // A bare bulb on its cord, lit.
    mb.texture = -1;
    s.box(mb, c - 0.006f, c + 0.006f, rh - 0.55f, rh, -D * 0.5f - 0.006f, -D * 0.5f + 0.006f, glm::vec3(0.05f), Material::Plain);
    s.box(mb, c - 0.05f, c + 0.05f, rh - 0.66f, rh - 0.55f, -D * 0.5f - 0.05f, -D * 0.5f + 0.05f, glm::vec3(1.0f, 0.86f, 0.6f), Material::Emissive);
    // The door, rolled up into its coil box under the header, its bottom rail showing; the steel header outside.
    mb.texture = sf.shutter;
    const glm::vec3 doorPaint[] = {{0.55f, 0.56f, 0.55f}, {0.25f, 0.32f, 0.42f}, {0.48f, 0.16f, 0.12f}, {0.85f, 0.84f, 0.78f}};
    s.rect(mb, a, b, v0 + h - 0.16f, v0 + h, -0.12f, doorPaint[rng.next() % 4], Material::Plain);
    mb.texture = sf.metal;
    s.box(mb, a - 0.15f, b + 0.15f, v0 + h, v0 + h + 0.28f, 0.0f, 0.06f, glm::vec3(0.22f), Material::Plain);
    s.box(mb, a, b, v0 + h - 0.02f, v0 + h + 0.4f, -wall - 0.45f, -wall, glm::vec3(0.35f), Material::Plain);
    for (float u : {a - 0.35f, b + 0.35f})
        s.box(mb, u - 0.11f, u + 0.11f, v0, v0 + 1.0f, 0.15f, 0.37f, glm::vec3(0.3f), Material::Plain);
    mb.texture = -1;
}

// Which sides of a building face a street, and what its ground floor has on them.
struct StreetSides {
    std::array<bool, 4> street{};
    int first = -1;  // the first one
    int garage = -1; // the side with a garage door or loading bay
    bool loading = false;
    bool collection = false; // the garage is a Collection car's, its door open (garageOpen)
    float collectionDepth = 0.0f;
    glm::vec2 collectionDoor{0.0f};
};
StreetSides streetSides(const Lot& lot, const BlockPlan& block, const buildings::BuildingInfo& info)
{
    const float sw = 4.5f;
    StreetSides s;
    s.street[0] = lot.z0 < block.z0 + sw + 0.5f || (lot.open & 1);
    s.street[1] = lot.z1 > block.z1 - sw - 0.5f || (lot.open & 2);
    s.street[2] = lot.x0 < block.x0 + sw + 0.5f || (lot.open & 4);
    s.street[3] = lot.x1 > block.x1 - sw - 0.5f || (lot.open & 8);
    for (int i = 0; i < 4 && s.first < 0; ++i)
        if (s.street[size_t(i)]) s.first = i;
    s.loading = info.use == buildings::Use::Warehouse || info.use == buildings::Use::Loft;
    if (info.access == buildings::Access::BackGarage)
        s.garage = s.loading ? s.first : info.sideStreet;
    // A Collection car's garage: its door, open, on its side (buildings/Collection.h).
    if (const int side = buildings::collectionGarageSide(lot.seed, &s.collectionDepth, &s.collectionDoor); side >= 0) {
        s.garage = side;
        s.loading = false;
        s.collection = true;
        s.street[size_t(side)] = true;
    }
    return s;
}

// ---- Buildings with real interiors (interiors/) -------------------------------

// The front ground floor of a building with a real interior, drawn to match
// its plan: the street doors where the plan puts them (open doorways: the
// doors themselves swing in InteriorSystem), with a stone step, a lamp and
// a transom; the rest windows, or a glass shopfront / lobby front.
void interiorFront(MeshBuilder& mb, const Side& s, float v0, const FacadeLook& f, const interiors::PlacedPlan& pp, uint64_t seed)
{
    const interiors::FloorPlan& plan = pp.plan;
    const Surfaces& sf = surfaces();
    const float top = v0 + kGroundH;
    struct Span { float a, b, h; };
    std::vector<Span> doors;
    for (const interiors::Door& d : plan.doors) {
        if (d.floor != 0 || d.b >= 0 || !d.alongU || d.line > 0.5f)
            continue;
        const glm::vec3 p0 = pp.frame.P(d.t0, 0.0f, 0.0f), p1 = pp.frame.P(d.t1, 0.0f, 0.0f);
        float a = glm::dot(p0 - s.origin, s.t), b = glm::dot(p1 - s.origin, s.t);
        if (a > b) std::swap(a, b);
        doors.push_back({a, b, d.height});
    }
    std::sort(doors.begin(), doors.end(), [](const Span& x, const Span& y) { return x.a < y.a; });
    const glm::vec3 mullion{0.08f, 0.08f, 0.09f};
    Random rng(seed);
    auto doorway = [&](const Span& d) {
        // Jambs come from the interior's door frame; here: the step, transom, lamp.
        const float th = v0 + d.h;
        mb.texture = -1;
        const glm::vec3 transom{buildings::roomCode(f.room, rng.unit()) + f.realCode(s.at((d.a + d.b) * 0.5f, v0)), (d.b - d.a) / 4.0f, 0.45f / 4.0f};
        const size_t first = mb.vertexCount();
        s.rect(mb, d.a + 0.05f, d.b - 0.05f, th + 0.08f, std::min(th + 0.55f, top - 0.4f), -0.12f, transom, Material::Window);
        auto& verts = mb.data().vertices;
        const glm::vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
        for (size_t k = 0; k < 4 && first + k < verts.size(); ++k)
            verts[first + k].uv = uvs[k];
        s.box(mb, d.a - 0.02f, d.b + 0.02f, th, th + 0.08f, -0.14f, -0.06f, f.frame, Material::Plain); // transom bar
        // A limestone step out onto the sidewalk.
        mb.texture = f.trim;
        s.box(mb, d.a - 0.25f, d.b + 0.25f, v0 - 0.02f, v0 + 0.012f, 0.0f, 0.45f, f.trimTint * 0.95f, Material::Plain);
        // A lantern beside the door.
        mb.texture = sf.metal;
        s.box(mb, d.b + 0.18f, d.b + 0.32f, v0 + 2.0f, v0 + 2.32f, 0.02f, 0.18f, glm::vec3(0.08f), Material::Plain);
        mb.texture = -1;
        s.box(mb, d.b + 0.2f, d.b + 0.3f, v0 + 2.04f, v0 + 2.28f, 0.03f, 0.17f, glm::vec3(1.0f, 0.82f, 0.55f), Material::Emissive);
        // The house number over the door.
        s.box(mb, (d.a + d.b) * 0.5f - 0.18f, (d.a + d.b) * 0.5f + 0.18f, std::min(th + 0.62f, top - 0.32f),
              std::min(th + 0.8f, top - 0.14f), 0.0f, 0.02f, glm::vec3(0.06f), Material::Plain);
    };
    if (f.storefront > 0) {
        // Glass lobby / shopfront: piers, sign band, stone base, panes, the doors.
        const float u0 = 0.45f, u1 = s.length - 0.45f;
        mb.texture = f.wall;
        s.rect(mb, 0.0f, u0, v0, top, 0.0f, f.tint, Material::Plain);
        s.rect(mb, u1, s.length, v0, top, 0.0f, f.tint, Material::Plain);
        s.rect(mb, u0, u1, v0 + 3.55f, top, 0.0f, f.tint, Material::Plain);
        const glm::vec3 band = glm::vec3(rng.range(0.05f, 0.25f), rng.range(0.05f, 0.2f), rng.range(0.05f, 0.2f));
        mb.texture = sf.metal;
        s.box(mb, u0, u1, v0 + 3.0f, v0 + 3.55f, -0.02f, 0.08f, band, Material::Plain);
        mb.texture = -1;
        wallSign(mb, s.at((u0 + u1) * 0.5f, v0 + 3.275f, 0.085f), s.n, 0.46f, signFor(SignKind::Street, hashOf(seed, 7)), u1 - u0 - 0.4f);
        float a = u0;
        auto glass = [&](float ga, float gb) {
            if (gb - ga < 0.05f)
                return;
            mb.texture = f.trim;
            s.box(mb, ga, gb, v0, v0 + 0.55f, -0.15f, 0.0f, f.trimTint * 0.9f, Material::Plain);
            const int panes = std::max(1, int((gb - ga) / 2.4f + 0.5f));
            const float pw = (gb - ga) / float(panes);
            for (int p = 0; p < panes; ++p) {
                const float pa = ga + pw * float(p), pb = pa + pw;
                mb.texture = -1;
                const glm::vec3 room{buildings::roomCode(f.room == buildings::Room::Flat ? buildings::Room::Shop : f.room, rng.unit()) +
                                         f.realCode(s.at((pa + pb) * 0.5f, v0)),
                                     (pb - pa) / 4.0f, 2.45f / 4.0f};
                const size_t first = mb.vertexCount();
                s.rect(mb, pa, pb, v0 + 0.55f, v0 + 3.0f, -0.12f, room, Material::Window);
                auto& verts = mb.data().vertices;
                const glm::vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
                for (size_t k = 0; k < 4; ++k)
                    verts[first + k].uv = uvs[k];
                s.box(mb, pa - 0.03f, pa + 0.03f, v0 + 0.55f, v0 + 3.0f, -0.14f, -0.06f, mullion, Material::Plain);
                s.box(mb, pb - 0.03f, pb + 0.03f, v0 + 0.55f, v0 + 3.0f, -0.14f, -0.06f, mullion, Material::Plain);
                s.box(mb, pa, pb, v0 + 2.4f, v0 + 2.46f, -0.14f, -0.06f, mullion, Material::Plain);
            }
        };
        for (const Span& d : doors) {
            glass(a, d.a - 0.08f);
            s.box(mb, d.a - 0.08f, d.a, v0, v0 + 3.0f, -0.14f, 0.0f, mullion, Material::Plain);
            s.box(mb, d.b, d.b + 0.08f, v0, v0 + 3.0f, -0.14f, 0.0f, mullion, Material::Plain);
            // Over the door: a glass transom up to the sign band.
            mb.texture = -1;
            const glm::vec3 room{buildings::roomCode(buildings::Room::Shop, rng.unit()) + f.realCode(s.at((d.a + d.b) * 0.5f, v0)), (d.b - d.a) / 4.0f, 0.5f / 4.0f};
            const size_t first = mb.vertexCount();
            s.rect(mb, d.a, d.b, v0 + d.h + 0.06f, v0 + 3.0f, -0.12f, room, Material::Window);
            auto& verts = mb.data().vertices;
            const glm::vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
            for (size_t k = 0; k < 4; ++k)
                verts[first + k].uv = uvs[k];
            s.box(mb, d.a, d.b, v0 + d.h, v0 + d.h + 0.06f, -0.14f, 0.0f, mullion, Material::Plain);
            a = d.b + 0.08f;
        }
        glass(a, u1);
        mb.texture = -1;
        return;
    }
    // Windows in bays, the door in its own bay.
    const int bays = std::max(1, int(std::round(s.length / f.bay)));
    const float bay = s.length / float(bays);
    const float w = std::min(f.windowW, bay - 0.5f);
    const float sill = v0 + 0.85f, head = std::min(sill + f.windowH, top - 0.35f);
    float u = 0.0f;
    mb.texture = f.wall;
    for (int b = 0; b < bays; ++b) {
        const float c = bay * (float(b) + 0.5f);
        const float ba = bay * float(b), bb = ba + bay;
        const Span* door = nullptr;
        for (const Span& d : doors)
            if (d.a < bb && d.b > ba)
                door = &d;
        mb.texture = f.wall;
        if (door) {
            const float da = std::max(door->a, ba), db = std::min(door->b, bb);
            s.rect(mb, u, da, v0, top, 0.0f, f.tint, Material::Plain);
            s.rect(mb, da, db, v0 + door->h, top, 0.0f, f.tint, Material::Plain);
            u = db;
            if (door->a >= ba - 0.01f)
                doorway(*door);
            continue;
        }
        if (w < 0.4f || head - sill < 0.6f) {
            s.rect(mb, u, bb, v0, top, 0.0f, f.tint, Material::Plain);
            u = bb;
            continue;
        }
        s.rect(mb, u, c - w * 0.5f, v0, top, 0.0f, f.tint, Material::Plain); // pier
        s.rect(mb, c - w * 0.5f, c + w * 0.5f, v0, sill, 0.0f, f.tint, Material::Plain);
        s.rect(mb, c - w * 0.5f, c + w * 0.5f, head, top, 0.0f, f.tint, Material::Plain);
        windowOpening(mb, s, c - w * 0.5f, c + w * 0.5f, sill, head, f, hashOf(seed, 92, b), true);
        u = c + w * 0.5f;
    }
    mb.texture = f.wall;
    s.rect(mb, u, s.length, v0, top, 0.0f, f.tint, Material::Plain);
    mb.texture = -1;
}

} // namespace

bool interiorShell(const BlockPlan& block, const Lot& lot, float baseY, const buildings::BuildingInfo& info,
                   interiors::Shell& shell, int& facing)
{
    if (block.kind != BlockKind::Urban || lot.shop != ShopKind::None || lot.house || lot.place != PlaceId::None || lot.utility ||
        lot.fuel)
        return false;
    const float density = block.density;
    const Massing m = massingFor(lot, baseY, density);
    if (m.glass)
        return false;
    FacadeLook f = lookFor(lot, info, density);
    if (m.floors >= 10) {
        f.windowW = f.bay - 0.75f;
        f.windowH = 2.25f;
    }
    // The same street sides building() takes (open lot sides count).
    const StreetSides faces = streetSides(lot, block, info);
    const std::array<bool, 4>& street = faces.street;
    const int firstStreet = faces.first;
    if (firstStreet < 0)
        return false;
    facing = firstStreet;
    // The same rolls building() makes: which neighbour-side floors get windows.
    Random rng(hashOf(lot.seed, 79));
    const Massing::Tier& t = m.tiers.front();
    const auto sides = sidesOf(t.min, t.max, 0.0f);
    shell = interiors::Shell{};
    shell.groundH = kGroundH;
    shell.floorH = kFloorH;
    shell.floors = m.floors;
    shell.windowW = f.windowW;
    shell.windowH = f.windowH;
    shell.sill = 0.85f;
    shell.headroom = 0.35f;
    for (int i = 0; i < 4; ++i) {
        // World side i -> plan side.
        int ps = 0;
        for (int k = 0; k < 4; ++k)
            if (interiors::worldSide(facing, k) == i)
                ps = k;
        const Side& s = sides[size_t(i)];
        const int bays = std::max(1, int(std::round(s.length / f.bay)));
        const float bay = s.length / float(bays);
        const float w = std::min(f.windowW, bay - 0.5f);
        shell.bays[ps] = bays;
        shell.street[ps] = street[i];
        uint32_t mask = 0;
        // Ground floor: the front gets the interior's own frontage; other street sides a shopfront or windows.
        const float gSill = 0.85f, gHead = std::min(gSill + f.windowH, kGroundH - 0.35f);
        const bool bandOk = w >= 0.4f && gHead - gSill >= 0.6f;
        if (street[i]) {
            if (f.storefront == 1 || (i == facing && f.storefront > 0))
                shell.storefront[ps] = true;
            else if (f.storefront == 0 && bandOk)
                mask |= 1u;
        }
        float v = t.y0 + kGroundH;
        const float wallTop = t.y1;
        int floorIndex = 1;
        while (v + kFloorH <= wallTop + 0.01f) {
            const float v1 = (v + 2.0f * kFloorH > wallTop + 0.01f) ? wallTop : v + kFloorH;
            const bool has = street[i] || rng.chance(0.85f);
            const float sill = v + 0.85f, head = std::min(sill + f.windowH, v1 - 0.35f);
            if (has && w >= 0.4f && head - sill >= 0.6f && floorIndex < 32)
                mask |= 1u << floorIndex;
            v = v1;
            ++floorIndex;
        }
        shell.windows[ps] = mask;
    }
    shell.W = (facing <= 1) ? lot.x1 - lot.x0 : lot.z1 - lot.z0;
    shell.D = (facing <= 1) ? lot.z1 - lot.z0 : lot.x1 - lot.x0;
    return true;
}

namespace {

// The roof of a frame building in the wooden city (shytown::woodenLot): a pitched
// roof of weathered shingles, its ridge running back from the street with the
// gable to the street, and on a shop (and some others) a square false front
// standing up in front of the gable, the frontier main street's look. Own dice.
void woodenRoof(MeshBuilder& mb, const Lot& lot, const BlockPlan& block, const Massing& m, const FacadeLook& f, bool far)
{
    Random rng(hashOf(lot.seed, 1872));
    const Surfaces& sf = surfaces();
    const glm::vec2 lo = m.roofMin, hi = m.roofMax;
    const bool ridgeZ = hi.y - lo.y >= hi.x - lo.x; // ridge along the lot's long way
    const float span = ridgeZ ? hi.x - lo.x : hi.y - lo.y;
    const float y0 = m.roofY, rise = span * rng.range(0.28f, 0.42f), eave = 0.35f;
    const glm::vec3 shingle = glm::vec3(0.42f, 0.37f, 0.32f) * rng.range(0.75f, 1.0f);
    // The street end: the short side on a street, if either is.
    const float sw = 4.5f;
    const bool lowStreet = ridgeZ ? lot.z0 < block.z0 + sw + 0.5f : lot.x0 < block.x0 + sw + 0.5f;
    const bool highStreet = ridgeZ ? lot.z1 > block.z1 - sw - 0.5f : lot.x1 > block.x1 - sw - 0.5f;
    const bool falseFront = (lowStreet || highStreet) && (lot.shop != ShopKind::None || rng.chance(0.45f));
    // Corners in roof space: u across the ridge, v along it.
    auto P = [&](float u, float v, float y) { return ridgeZ ? glm::vec3(u, y, v) : glm::vec3(v, y, u); };
    const float u0 = (ridgeZ ? lo.x : lo.y) - eave, u1 = (ridgeZ ? hi.x : hi.y) + eave, uc = (u0 + u1) * 0.5f;
    const float v0 = (ridgeZ ? lo.y : lo.x) - eave * 0.5f, v1 = (ridgeZ ? hi.y : hi.x) + eave * 0.5f;
    const float yr = y0 + rise, ye = y0 - eave * rise / (span * 0.5f);
    mb.texture = sf.planks;
    for (const int side : {0, 1}) { // the two slopes, both faces
        const float ue = side ? u1 : u0;
        glm::vec3 a = P(ue, v0, ye), b = P(ue, v1, ye), c = P(uc, v1, yr), d = P(uc, v0, yr);
        const glm::vec3 n = glm::cross(b - a, d - a);
        if (n.y < 0.0f)
            std::swap(a, b), std::swap(c, d);
        mb.quad(a, b, c, d, shingle, Material::Plain);
        mb.quad(b, a, d, c, shingle * 0.5f, Material::Plain);
    }
    // The gable ends: board walls up to the ridge.
    mb.texture = f.wall;
    for (const int end : {0, 1}) {
        const float v = end ? (ridgeZ ? hi.y : hi.x) : (ridgeZ ? lo.y : lo.x);
        const glm::vec3 a = P(u0 + eave, v, y0), b = P(u1 - eave, v, y0), c = P(uc, v, yr - 0.05f);
        mb.triangle(a, b, c, f.tint, Material::Plain);
        mb.triangle(b, a, c, f.tint, Material::Plain);
    }
    if (!falseFront)
        return;
    // The false front: a flat board wall squared off above the ridge, a cornice board on top.
    const bool high = highStreet && (!lowStreet || rng.chance(0.5f));
    const float v = high ? (ridgeZ ? hi.y : hi.x) + 0.02f : (ridgeZ ? lo.y : lo.x) - 0.02f;
    const float top = yr + rng.range(0.3f, 0.9f), w0 = u0 + eave, w1 = u1 - eave;
    for (const float dv : {0.0f, high ? 0.12f : -0.12f}) { // its face and back
        glm::vec3 a = P(w0, v + dv, y0 - 0.02f), b = P(w1, v + dv, y0 - 0.02f), c = P(w1, v + dv, top), d = P(w0, v + dv, top);
        mb.quad(a, b, c, d, f.tint, Material::Plain);
        mb.quad(b, a, d, c, f.tint, Material::Plain);
    }
    mb.texture = -1;
    const glm::vec3 lo3 = glm::min(P(w0 - 0.12f, v - 0.2f, top), P(w1 + 0.12f, v + 0.2f, top + 0.18f));
    const glm::vec3 hi3 = glm::max(P(w0 - 0.12f, v - 0.2f, top), P(w1 + 0.12f, v + 0.2f, top + 0.18f));
    mb.box(lo3, hi3, f.trimTint * 0.8f, Material::Plain); // the cornice board
    (void)far;
}

// ---- The facade kit (buildings/FacadeKit.h) ------------------------------------------------------
//
// Round 1 of the buildings rebuild: an ordinary walk-up, shop block, loft or office up to nine
// storeys is put together entirely from pieces modelled in Blender (tools/buildings/make_facade_kit.py):
// its walls bay by bay with their windows, the ground floor's shop fronts and doors, the corbelled
// frieze, cornice, parapet and coping, the fire escape, downspouts, the roof deck and everything on
// it. This code only chooses pieces, places and stretches them, and paints them with the building's
// own textures. Far away (the mid and far layers) the building is still its textured box for now.

// Can this building be built from the kit? (Today's city; the past years, Springfield's square,
// high-rises, glass towers, wooden frames and shop lots with their own shells keep their own code.)
bool kitEligible(const Lot& lot, const Massing& m, const FacadeLook& f, bool wooden)
{
    return buildings::facadeKitOn() && !g_buildingCollision && !g_midDetail && !m.glass && m.floors >= 2 &&
           m.floors <= 9 && m.tiers.size() == 1 && !wooden && lot.front == Front::None && lot.shop == ShopKind::None &&
           lot.year == 0 && !lot.springfield && f.style != Style::Clapboard;
}

buildings::KitPaint kitPaintFor(const FacadeLook& f)
{
    const Surfaces& s = surfaces();
    buildings::KitPaint p;
    p.trimTexture = f.trim;
    p.trim = f.trimTint;
    p.brickTexture = f.wall;
    p.brick = f.tint;
    p.ironTexture = s.metal;
    p.iron = {0.07f, 0.07f, 0.075f};
    p.frame = f.frame;
    p.metalTexture = s.concrete; // galvanised sheet: a faint mottle, no tread plate
    p.metal = {0.66f, 0.67f, 0.68f};
    p.woodTexture = s.wood;
    p.wood = {0.42f, 0.44f, 0.48f}; // the wood set is orange: tinted to weathered cedar
    return p;
}

// Which upper-floor bay a building uses (its whole front alike, as built), and its ground-floor bay.
struct KitStyle {
    buildings::KitPiece bay = buildings::KitPiece::BayArch, bayAc = buildings::KitPiece::BayArchAc;
    bool ac = false;          // window air conditioners in some flats
    bool metalCornice = true; // pressed metal (brick walk-ups) or stone (stone fronts, offices)
    bool corbel = true;       // a corbel table in the frieze
    bool quoins = false;      // dressed stone corners
    bool rustic = false;      // banded rustication on the plain ground-floor walls (stone fronts)
};

KitStyle kitStyleFor(const FacadeLook& f, const buildings::BuildingInfo& info, uint64_t seed)
{
    using buildings::KitPiece;
    using buildings::Use;
    KitStyle k;
    Random r(hashOf(seed, 0x4B17));
    const bool stone = f.style == Style::Limestone || f.style == Style::Concrete || f.style == Style::Plaster;
    k.metalCornice = !stone && r.chance(0.8f);
    k.corbel = !stone;
    if (info.use == Use::Warehouse || (info.use == Use::Loft && r.chance(0.6f))) {
        k.bay = k.bayAc = KitPiece::BaySteel;
        k.metalCornice = false;
    } else if (info.use == Use::Loft || info.use == Use::Office || info.use == Use::Hotel) {
        k.bay = k.bayAc = r.chance(0.6f) ? KitPiece::BayChicago : KitPiece::BayLintel;
        k.metalCornice = false;
    } else if (info.use == Use::Greystone || f.style == Style::Limestone) {
        k.bay = k.bayAc = KitPiece::BayCap;
    } else if (stone) {
        k.bay = k.bayAc = KitPiece::BayLintel;
    } else {
        const float u = r.unit();
        if (u < 0.35f) {
            k.bay = KitPiece::BayArch;
            k.bayAc = KitPiece::BayArchAc;
        } else if (u < 0.5f) {
            k.bay = k.bayAc = KitPiece::BayArch3;
        } else if (u < 0.7f) {
            k.bay = k.bayAc = KitPiece::BayLintel;
        } else {
            k.bay = KitPiece::BaySoldier;
            k.bayAc = KitPiece::BaySoldierAc;
        }
    }
    k.ac = f.room == buildings::Room::Flat && k.bayAc != k.bay;
    k.quoins = info.use != Use::Warehouse && r.chance(stone ? 0.35f : 0.5f);
    k.rustic = stone && r.chance(0.6f);
    return k;
}

// Lays one floor's band of bay modules along a side (u from 0 to its length).
void kitBand(MeshBuilder& mb, const Side& s, float y, buildings::KitPiece bay, buildings::KitPiece bayAc, bool ac,
             const FacadeLook& f, buildings::KitPaint paint, uint64_t seed, float height = 0.0f)
{
    const float design = buildings::kitWidth(bay);
    const int n = std::max(1, int(std::round(s.length / design)));
    const float w = s.length / float(n);
    for (int b = 0; b < n; ++b) {
        const float c = w * (float(b) + 0.5f);
        Random r(hashOf(seed, b));
        paint.room = buildings::roomCode(f.room, r.unit()) + f.realCode(s.at(c, y + 1.0f));
        paint.roomGlow = 0.8f; // a little of the sky in the glass, not all room
        const buildings::KitPiece piece = ac && r.chance(0.14f) ? bayAc : bay;
        buildings::placeKit(mb, piece, s.at(c, y, 0.0f), s.t, s.n, w, paint, {}, height);
    }
}

// The ground floor's storefronts, the same shops (how many, where, their names) the old fronts had
// (shopsAlong, shopPart, shopSeed: the neon, the interiors and the map read them too). Each shop: a pier at
// each end, display bays either side of a recessed entry, its fascia in the brand's colour with the name in
// channel letters; some under a striped awning; a closed one (storefront 2) behind its roll-down shutter.
void kitShopfronts(MeshBuilder& mb, const Side& s, float y, const FacadeLook& f, buildings::KitPaint paint, uint64_t wallSeed)
{
    using buildings::KitPiece;
    const float pier = buildings::kitWidth(KitPiece::ShopPier), entry = buildings::kitWidth(KitPiece::ShopEntry);
    // Shopfront joinery: the classic dark greens, oxblood, black, bronze, navy, cream.
    const glm::vec3 paints[] = {{0.06f, 0.16f, 0.1f}, {0.28f, 0.06f, 0.05f}, {0.05f, 0.05f, 0.055f},
                                {0.2f, 0.14f, 0.08f}, {0.08f, 0.12f, 0.2f}, {0.75f, 0.73f, 0.68f}};
    const glm::vec3 canvas[] = {{0.5f, 0.07f, 0.06f}, {0.08f, 0.26f, 0.14f}, {0.1f, 0.14f, 0.32f}, {0.55f, 0.4f, 0.08f},
                                {0.15f, 0.15f, 0.16f}};
    const int n = shopsAlong(s, f);
    for (int part = 0; part < n; ++part) {
        const Side ps = shopPart(s, part, n);
        const uint64_t seed = shopSeed(wallSeed, part);
        Random sr(hashOf(seed, 0x5F00));
        buildings::KitPaint sp = paint;
        sp.frame = paints[sr.next() % 6];
        sp.dark = sp.frame * 0.55f;
        sp.roomGlow = 0.32f; // the room shader's shop is a lit box: through plate glass in daylight it read white
        const SignRef* own = f.sign ? signNamed(f.sign) : nullptr;
        const SignRef& sign = own ? *own : shopSign(SignKind::Street, hashOf(seed, 7), f.year, s.origin.z, f.springfield);
        glm::vec3 ground, letters;
        if (signColours(sign, ground, letters)) {
            // A pale brand ground reads as a painted board; the letters keep the brand's colour.
            sp.signBoard = ground;
            sp.letters = letters;
        } else {
            sp.signBoard = sp.frame;
            sp.letters = {0.85f, 0.7f, 0.35f}; // gilded
        }
        const float a = pier, b = ps.length - pier;
        buildings::placeKit(mb, KitPiece::ShopPier, ps.at(pier * 0.5f, y), ps.t, ps.n, pier, sp);
        buildings::placeKit(mb, KitPiece::ShopPier, ps.at(ps.length - pier * 0.5f, y), ps.t, ps.n, pier, sp);
        if (b - a < 1.0f)
            continue;
        if (f.storefront == 2) { // closed for the day
            sp.metal = glm::vec3(sr.range(0.95f, 1.2f)); // galvanised slats, pale (the curl and its AO darken them)
            buildings::placeKit(mb, KitPiece::ShopShutter, ps.at((a + b) * 0.5f, y), ps.t, ps.n, b - a, sp);
        } else {
            const float glass = b - a - entry;
            const int bays = std::max(1, int(std::round(glass / 2.4f)));
            const float bw = glass / float(bays);
            const int entryAt = sr.chance(0.5f) ? bays / 2 : (sr.chance(0.5f) ? 0 : bays);
            float u = a;
            for (int i = 0; i <= bays; ++i) {
                if (i == entryAt) {
                    sp.room = buildings::roomCode(buildings::Room::Shop, sr.unit()) + f.realCode(ps.at(u + entry * 0.5f, y + 1.0f));
                    buildings::placeKit(mb, KitPiece::ShopEntry, ps.at(u + entry * 0.5f, y), ps.t, ps.n, entry, sp);
                    u += entry;
                }
                if (i < bays) {
                    sp.room = buildings::roomCode(f.room == buildings::Room::Flat ? buildings::Room::Shop : f.room, sr.unit()) +
                              f.realCode(ps.at(u + bw * 0.5f, y + 1.0f));
                    buildings::placeKit(mb, KitPiece::ShopDisplay, ps.at(u + bw * 0.5f, y), ps.t, ps.n, bw, sp);
                    u += bw;
                }
            }
            if (sr.chance(0.45f)) {
                sp.canvas = canvas[sr.next() % 5];
                sp.canvas2 = sr.chance(0.6f) ? glm::vec3(0.86f, 0.84f, 0.78f) : sp.canvas;
                buildings::placeKit(mb, KitPiece::ShopAwning, ps.at((a + b) * 0.5f, y), ps.t, ps.n, b - a, sp);
            }
        }
        // The name in channel letters on the fascia (FacadeKit: from the sign font); the printed sign if the
        // kit has no letters.
        const glm::vec3 board = ps.at(ps.length * 0.5f, y + 3.42f, 0.1f);
        if (!sign.name || !*sign.name || !buildings::kitLetters(mb, sign.name, board, ps.t, ps.n, 0.36f, b - a - 0.5f, sp))
            wallSign(mb, ps.at(ps.length * 0.5f, y + 3.42f, 0.105f), ps.n, 0.42f, sign, std::max(1.0f, b - a - 0.6f));
    }
}

// A garage or loading door in a ground floor, as garageFront places it (same draws), from the kit: the
// door module, and wall (with its base course) either side.
void kitGarage(MeshBuilder& mb, const Side& s, float v0, const FacadeLook& f, buildings::KitPaint paint, bool loading,
               uint64_t seed, bool plinth)
{
    using buildings::KitPiece;
    Random rng(seed);
    const float w = loading ? 4.2f : 3.2f;
    const float c = std::clamp(s.length * rng.range(0.3f, 0.7f), w * 0.5f + 0.8f, s.length - w * 0.5f - 0.8f);
    const KitPiece piece = loading ? KitPiece::Loading : KitPiece::Garage;
    const float mw = std::min(buildings::kitWidth(piece), std::min(c, s.length - c) * 2.0f);
    const float a = c - mw * 0.5f, b = c + mw * 0.5f;
    const glm::vec3 doors[] = {{0.55f, 0.56f, 0.55f}, {0.25f, 0.32f, 0.42f}, {0.48f, 0.16f, 0.12f}, {0.85f, 0.84f, 0.78f}};
    buildings::KitPaint dp = paint;
    dp.metal = glm::min(doors[rng.next() % 4] * 1.4f, glm::vec3(1.1f)); // (painted steel, in the reveal's shade)
    dp.safety = loading ? glm::vec3(0.85f, 0.68f, 0.1f) : glm::vec3(0.32f);
    buildings::placeKit(mb, piece, s.at(c, v0), s.t, s.n, mw, dp);
    if (a > 0.05f) {
        buildings::kitRun(mb, KitPiece::WallGround, s.at(0.0f, v0), s.t, s.n, a, paint, false);
        if (plinth)
            buildings::kitRun(mb, KitPiece::Plinth, s.at(0.0f, v0), s.t, s.n, a, paint, false);
    }
    if (s.length - b > 0.05f) {
        buildings::kitRun(mb, KitPiece::WallGround, s.at(b, v0), s.t, s.n, s.length - b, paint, false);
        if (plinth)
            buildings::kitRun(mb, KitPiece::Plinth, s.at(b, v0), s.t, s.n, s.length - b, paint, false);
    }
}

// The walk-up's ground floor: its street door in one bay, raised windows in the rest.
void kitGroundFlats(MeshBuilder& mb, const Side& s, float y, const FacadeLook& f, buildings::KitPaint paint, uint64_t seed,
                    bool door)
{
    using buildings::KitPiece;
    const int n = std::max(1, int(std::round(s.length / 3.0f)));
    const float w = s.length / float(n);
    const int doorAt = door ? int(hashOf(seed, 5) % uint64_t(n)) : -1;
    for (int b = 0; b < n; ++b) {
        const float c = w * (float(b) + 0.5f);
        Random r(hashOf(seed, b));
        paint.room = buildings::roomCode(f.room, r.unit()) + f.realCode(s.at(c, y + 1.0f));
        buildings::placeKit(mb, b == doorAt ? KitPiece::GroundEntry : KitPiece::GroundWindow, s.at(c, y), s.t, s.n, w, paint);
    }
}

// What stands on a flat roof, placed so nothing overlaps and nothing sits on the parapet.
void kitRoof(MeshBuilder& mb, const Lot& lot, const Massing& m, const FacadeLook& f, const buildings::KitPaint& paint,
             bool roofDoor, bool residential)
{
    using buildings::KitPiece;
    const glm::vec2 lo = m.roofMin, hi = m.roofMax, size = hi - lo, c = (lo + hi) * 0.5f;
    const float y = m.roofY;
    buildings::KitPaint deck = paint; // the membrane: the roofing photo, pale
    deck.metalTexture = surfaces().roofGravel;
    deck.metal = glm::vec3(1.0f);
    buildings::placeKit(mb, KitPiece::RoofDeck, {c.x, y + 0.02f, c.y}, {1, 0, 0}, {0, 0, 1}, size.x - 0.66f, deck, {}, 0.0f,
                        size.y - 0.66f);
    Random r(hashOf(lot.seed, 0x400F));
    struct Spot { glm::vec2 p; float r; };
    std::vector<Spot> taken;
    auto place = [&](KitPiece piece, float radius, int tries = 14) {
        for (int t = 0; t < tries; ++t) {
            const glm::vec2 p{r.range(lo.x + 0.6f + radius, hi.x - 0.6f - radius), r.range(lo.y + 0.6f + radius, hi.y - 0.6f - radius)};
            if (hi.x - lo.x < 2.0f * radius + 1.2f || hi.y - lo.y < 2.0f * radius + 1.2f)
                return false;
            bool clear = true;
            for (const Spot& s : taken)
                if (glm::length(s.p - p) < s.r + radius + 0.4f)
                    clear = false;
            if (!clear)
                continue;
            taken.push_back({p, radius});
            static const glm::vec3 axes[4] = {{1, 0, 0}, {0, 0, 1}, {-1, 0, 0}, {0, 0, -1}};
            const int a = int(r.next() % 4u);
            const glm::vec3 right = axes[a];
            buildings::placeKit(mb, piece, {p.x, y + 0.03f, p.y}, right, glm::cross(right, glm::vec3(0, 1, 0)), 0.0f, paint);
            return true;
        }
        return false;
    };
    const float area = size.x * size.y;
    if (roofDoor || (area > 120.0f && r.chance(0.6f)))
        place(KitPiece::StairBulkhead, 2.5f);
    else
        place(KitPiece::RoofHatch, 0.9f);
    if (m.floors >= 5 && r.chance(0.35f))
        place(KitPiece::WaterTank, 2.3f);
    if (residential) {
        const int condensers = 1 + int(area / 90.0f) + int(r.next() % 3u);
        for (int i = 0; i < condensers; ++i)
            place(KitPiece::Condenser, 0.65f);
    } else {
        const int units = 1 + int(area / 160.0f) + int(r.next() % 2u);
        for (int i = 0; i < units; ++i)
            place(KitPiece::RoofUnit, 1.6f);
    }
    for (int i = int(r.next() % 3u); i > 0; --i)
        place(KitPiece::ExhaustFan, 0.45f);
    for (int i = 2 + int(r.next() % 4u); i > 0; --i)
        place(KitPiece::VentStack, 0.25f);
    if (r.chance(0.5f))
        place(KitPiece::Gooseneck, 0.4f);
    if (f.style != Style::Concrete && r.chance(0.55f))
        for (int i = 1 + int(r.next() % 2u); i > 0; --i)
            place(KitPiece::Chimney, 0.6f);
    if (r.chance(0.35f))
        place(KitPiece::Skylight, 1.1f);
    if (residential && r.chance(0.4f))
        place(KitPiece::SatDish, 0.5f);
}

// The whole building from the kit. Returns false (and draws nothing) if it isn't one the kit builds.
bool kitBuilding(MeshBuilder& mb, const Lot& lot, const BlockPlan& block, float baseY, const Massing& m, FacadeLook& f,
                 const buildings::BuildingInfo& info, bool wooden)
{
    using buildings::KitPiece;
    if (!kitEligible(lot, m, f, wooden))
        return false;
    const StreetSides faces = streetSides(lot, block, info);
    const bool roofAccess = info.access == buildings::Access::RoofOnly;
    if (roofAccess && f.style != Style::Limestone && f.style != Style::Concrete && f.style != Style::Plaster)
        f.fireEscape = true;
    interiors::PlacedPlan inner;
    const bool realInside = info.access == buildings::Access::Interior && interiors::planForLot(block, lot, baseY, inner);
    if (realInside) {
        f.realTop = baseY + inner.plan.floorY(inner.plan.floors) - 0.05f;
        const glm::vec3 a = inner.frame.P(0.0f, 0.0f, 0.0f), b = inner.frame.P(inner.plan.shell.W, inner.plan.shell.D, 0.0f);
        f.realMin = {std::min(a.x, b.x), std::min(a.z, b.z)};
        f.realMax = {std::max(a.x, b.x), std::max(a.z, b.z)};
    }
    const buildings::KitPaint paint = kitPaintFor(f);
    const KitStyle style = kitStyleFor(f, info, lot.seed);
    const bool residential = f.room == buildings::Room::Flat;
    const Massing::Tier& t = m.tiers[0];
    const auto sides = sidesOf(t.min, t.max, 0.0f);
    const float roofY = t.y1;
    const float topBand = roofY - 0.6f;
    for (int i = 0; i < 4; ++i) {
        const Side& s = sides[size_t(i)];
        const bool street = faces.street[size_t(i)];
        const uint64_t seed = hashOf(lot.seed, 0x4B00, i);
        // Ground floor.
        float v = baseY;
        if (i == faces.garage && faces.collection)
            garageOpen(mb, s, v, f, faces.collectionDepth, faces.collectionDoor, hashOf(lot.seed, 95, i));
        else if (i == faces.garage && s.length > 7.5f)
            kitGarage(mb, s, v, f, paint, faces.loading, hashOf(lot.seed, 95, i), true);
        else if (realInside && i == inner.frame.facing)
            interiorFront(mb, s, v, f, inner, hashOf(lot.seed, 91, i)); // the real plan's doors (next round: from the kit)
        else if (street && f.storefront > 0)
            kitShopfronts(mb, s, v, f, paint, hashOf(lot.seed, 91, i));
        else if (street)
            kitGroundFlats(mb, s, v, f, paint, seed, i == faces.first);
        else
            buildings::kitRun(mb, style.rustic ? KitPiece::WallGroundRustic : KitPiece::WallGround, s.at(0.0f, v), s.t, s.n,
                              s.length, paint, false);
        // The base course where the wall meets the sidewalk (shop fronts have their own plinths, garage
        // walls theirs either side of the door).
        const bool shopSide = street && f.storefront > 0 && !(i == faces.garage && s.length > 7.5f) && !(realInside && i == inner.frame.facing);
        if (!shopSide && !(i == faces.garage && s.length > 7.5f) && !(i == faces.garage && faces.collection))
            buildings::kitRun(mb, KitPiece::Plinth, s.at(0.0f, v), s.t, s.n, s.length, paint, true);
        if (style.quoins) // dressed corners up every floor, at this wall's right-hand end
            for (float q = v + kGroundH; q + kFloorH <= topBand + 0.01f; q += kFloorH)
                buildings::placeKit(mb, KitPiece::Quoin, s.at(s.length, q), s.t, s.n, 0.0f, paint, {}, kFloorH);
        v += kGroundH;
        if (street)
            buildings::kitRun(mb, KitPiece::Belt, s.at(0.0f, v), s.t, s.n, s.length, paint, true);
        // Upper floors: street sides all windows; the others mostly, as light wells and side yards allow.
        for (int floor = 1; v + kFloorH <= topBand + 0.01f; ++floor, v += kFloorH) {
            const uint64_t fs = hashOf(seed, floor);
            if (f.blind || (!street && Random(fs).chance(0.35f)))
                buildings::kitRun(mb, KitPiece::WallFloor, s.at(0.0f, v), s.t, s.n, s.length, paint, false);
            else
                kitBand(mb, s, v, style.bay, style.bayAc, style.ac, f, paint, fs);
        }
        if (v < topBand - 0.01f) // any odd height left (a lot's own floor count) as plain wall
            buildings::kitRun(mb, KitPiece::WallFloor, s.at(0.0f, v), s.t, s.n, s.length, paint, false, 0.0f, 0, topBand - v);
        // Frieze, cornice, parapet and coping.
        buildings::kitRun(mb, street && style.corbel ? KitPiece::Frieze : KitPiece::FriezePlain, s.at(0.0f, topBand), s.t, s.n,
                          s.length, paint, false);
        if (street) {
            buildings::kitRun(mb, style.metalCornice ? KitPiece::CorniceMetal : KitPiece::CorniceStone, s.at(0.0f, roofY), s.t,
                              s.n, s.length, paint, true);
            if (style.metalCornice)
                for (float u : {0.18f, s.length - 0.18f})
                    buildings::placeKit(mb, KitPiece::CorniceMetalEnd, s.at(u, roofY), s.t, s.n, 0.0f, paint);
        }
        buildings::kitRun(mb, KitPiece::Parapet, s.at(0.0f, roofY), s.t, s.n, s.length, paint, false);
        buildings::kitRun(mb, KitPiece::Coping, s.at(0.0f, roofY + 0.9f), s.t, s.n, s.length, paint, true);
        // A downspout at the back corners.
        if (!street && s.length > 6.0f)
            buildings::placeKit(mb, KitPiece::Downspout, s.at(0.45f, baseY), s.t, s.n, 0.0f, paint, {}, roofY + 0.3f - baseY);
        // The fire escape.
        if (street && f.fireEscape && m.floors >= 3 && i == faces.first && s.length > 9.0f) {
            const float u0 = s.length * 0.5f - 2.3f;
            for (int k = 0; k < m.floors - 1; ++k) {
                const float y = baseY + kGroundH + float(k) * kFloorH + 0.05f;
                buildings::placeKit(mb, KitPiece::FireLanding, s.at(u0, y), s.t, s.n, 0.0f, paint);
                if (k + 2 < m.floors)
                    buildings::placeKit(mb, k % 2 == 0 ? KitPiece::FireStairRight : KitPiece::FireStairLeft, s.at(u0, y), s.t, s.n,
                                        0.0f, paint);
            }
            buildings::placeKit(mb, KitPiece::FireLadder, s.at(u0 + 3.9f, baseY + kGroundH + 0.05f), s.t, s.n, 0.0f, paint);
        }
    }
    kitRoof(mb, lot, m, f, paint, roofAccess, residential);
    mb.texture = -1;
    return true;
}

void building(MeshBuilder& mb, const Lot& lot, const BlockPlan& block, float baseY, float density, bool far)
{
    far = far || g_midDetail; // a few blocks away the window geometry is a few pixels: the shader paints it
    const Massing m = massingFor(lot, baseY, density);
    const buildings::BuildingInfo info = buildings::catalogEntry(block, lot);
    FacadeLook f = lookFor(lot, info, density);
    // The coal city (lot.year, 0 = today): until smoke control in the 1950s, soot from
    // every stove, furnace and locomotive darkened the brick and stone downtown, and
    // flat roofs were black tar and gravel, not today's white membrane.

    f.year = lot.year;
    const bool wooden = shytown::woodenLot(lot.year, lot.seed, density) && f.style == Style::Clapboard && lot.front == Front::None;
    const bool coalCity = lot.year != 0 && lot.year < 1955;
    if (coalCity)
        f.tint *= block.density > 0.6f ? 0.72f : 0.84f;
    const glm::vec3 roofTint = coalCity ? glm::vec3(0.32f, 0.31f, 0.3f) : glm::vec3(1.0f);
    const bool highRise = m.floors >= 10 && lot.front == Front::None;
    if (highRise) {
        // High-rises: bigger windows between strong vertical piers, which
        // carry the eye up the whole height (the classic big-city tower).
        f.windowW = f.bay - 0.75f;
        f.windowH = 2.25f;
        f.fireEscape = false;
    }
    Random rng(hashOf(lot.seed, 79));

    if (!far && kitBuilding(mb, lot, block, baseY, m, f, info, wooden))
        return;
    if (m.glass && !far) {
        glassTower(mb, lot, block, m, f, rng);
        return;
    }
    if (m.glass) { // far away: the shader draws the curtain wall on a box
        for (const Massing::Tier& t : m.tiers)
            mb.box({t.min.x, t.y0, t.min.y}, {t.max.x, t.y1, t.max.y}, m.color, Material::Glass);
        mb.texture = surfaces().roofGravel;
        mb.quadXZ(m.roofMin.x + 0.3f, m.roofMin.y + 0.3f, m.roofMax.x - 0.3f, m.roofMax.y - 0.3f, m.roofY + 0.06f,
                  glm::vec3(1.0f), Material::Plain);
        mb.texture = -1;
        if (!far)
            rooftop(mb, m, f, rng);
        else
            farRoofAndCornices(mb, m, m.color, true, lot.seed);
        return;
    }

    if (far) {
        // A textured box; the shader paints the windows.
        mb.texture = f.wall;
        for (const Massing::Tier& t : m.tiers)
            mb.box({t.min.x, t.y0, t.min.y}, {t.max.x, t.y1, t.max.y}, f.tint, Material::Facade);
        mb.texture = surfaces().roofGravel;
        mb.quadXZ(m.roofMin.x + 0.3f, m.roofMin.y + 0.3f, m.roofMax.x - 0.3f, m.roofMax.y - 0.3f, m.roofY + 0.06f,
                  roofTint, Material::Plain);
        if (coalCity) // tar on every tier's top, the setback ledges too (over the cornice boxes, whose tops read as pale stone)
            for (const Massing::Tier& t : m.tiers)
                mb.quadXZ(t.min.x + 0.35f, t.min.y + 0.35f, t.max.x - 0.35f, t.max.y - 0.35f, t.y1 + 0.17f, roofTint, Material::Plain);
        mb.texture = -1;
        if (wooden)
            woodenRoof(mb, lot, block, m, f, true);
        else
            farRoofAndCornices(mb, m, f.tint, false, lot.seed, lot.year);
        if (lot.front != Front::None)
            springfield::drawFront(mb, lot, baseY, m.roofY, true, false);
        return;
    }

    // Which sides face a street (the block's edge), and which face neighbours.
    const StreetSides faces = streetSides(lot, block, info);
    const std::array<bool, 4>& street = faces.street;
    const int firstStreet = faces.first;
    // The access tier shows on the outside: a garage door or loading bay where
    // you can drive in, a fire escape (and a roof door) where you can get up top.
    const int garageSide = faces.garage;
    const bool loading = faces.loading;
    const bool roofAccess = info.access == buildings::Access::RoofOnly;
    if (roofAccess && f.style != Style::Limestone && f.style != Style::Concrete && f.style != Style::Plaster)
        f.fireEscape = true;
    // A real interior (interiors/): its windows open onto real rooms close up,
    // and its front has the plan's street doors.
    interiors::PlacedPlan inner;
    const bool realInside = info.access == buildings::Access::Interior && interiors::planForLot(block, lot, baseY, inner);
    if (realInside) {
        f.realTop = baseY + inner.plan.floorY(inner.plan.floors) - 0.05f;
        const glm::vec3 a = inner.frame.P(0.0f, 0.0f, 0.0f), b = inner.frame.P(inner.plan.shell.W, inner.plan.shell.D, 0.0f);
        f.realMin = {std::min(a.x, b.x), std::min(a.z, b.z)};
        f.realMax = {std::max(a.x, b.x), std::max(a.z, b.z)};
    }
    if (lot.year != 0 && lot.year < 1880)
        f.fireEscape = false; // iron fire escapes came with the building codes after the fire

    for (size_t ti = 0; ti < m.tiers.size(); ++ti) {
        const Massing::Tier& t = m.tiers[ti];
        const auto sides = sidesOf(t.min, t.max, 0.0f);
        const bool base = ti == 0;
        const bool top = ti + 1 == m.tiers.size();
        for (int i = 0; i < 4; ++i) {
            const Side& s = sides[size_t(i)];
            const bool front = street[i] && base;
            const bool detailed = street[i] || !base;
            float v = t.y0;
            if (base) {
                // Ground floor.
                const bool shopSide = lot.shop != ShopKind::None;
                if (i == garageSide && faces.collection && !shopSide) {
                    garageOpen(mb, s, v, f, faces.collectionDepth, faces.collectionDoor, hashOf(lot.seed, 95, i));
                } else if (i == garageSide && !shopSide && s.length > 7.5f) {
                    garageFront(mb, s, v, f, loading, hashOf(lot.seed, 95, i));
                } else if (shopSide) {
                    // shopShell builds the shop's own walls and door at ground level.
                } else if (realInside && i == inner.frame.facing) {
                    interiorFront(mb, s, v, f, inner, hashOf(lot.seed, 91, i));
                } else if (front && f.storefront > 0) {
                    const int n = shopsAlong(s, f);
                    for (int part = 0; part < n; ++part)
                        storefront(mb, shopPart(s, part, n), v, f, shopSeed(hashOf(lot.seed, 91, i), part));
                } else {
                    mb.texture = f.wall;
                    if (front)
                        windowBand(mb, s, v, v + kGroundH, f, hashOf(lot.seed, 92, i), true);
                    else
                        s.rect(mb, 0.0f, s.length, v, v + kGroundH, 0.0f, f.tint, Material::Plain);
                }
                v += kGroundH;
                // Belt course over the ground floor.
                if (front) {
                    mb.texture = f.trim;
                    s.box(mb, -0.02f, s.length + 0.02f, v - 0.12f, v + 0.2f, 0.0f, 0.1f, f.trimTint, Material::Plain);
                }
            }
            // Upper floors.
            const float wallTop = t.y1;
            int floorIndex = 0;
            while (v + kFloorH <= wallTop + 0.01f) {
                const float v1 = (v + 2.0f * kFloorH > wallTop + 0.01f) ? wallTop : v + kFloorH;
                if (!f.blind && (street[i] || !base || rng.chance(0.85f)))
                    windowBand(mb, s, v, v1, f, hashOf(lot.seed, 93, i, ti, floorIndex), detailed && v - baseY < 45.0f);
                else {
                    mb.texture = f.wall;
                    s.rect(mb, 0.0f, s.length, v, v1, 0.0f, f.tint, Material::Plain);
                }
                v = v1;
                ++floorIndex;
            }
            if (v < wallTop - 0.01f) {
                mb.texture = f.wall;
                s.rect(mb, 0.0f, s.length, v, wallTop, 0.0f, f.tint, Material::Plain);
            }
            // A business block of the gaslight years lettered its trades right across the front, in the band
            // under each row of sills (Lake Street, late 1860s): one or two floors of a front carry a painted name.
            if (street[i] && base && f.style != Style::Clapboard && f.year != 0 && f.year < 1890 && s.length > 6.0f && detailed) {
                Random paint(hashOf(lot.seed, 1868, i));
                int painted = 0;
                for (float floorY = t.y0 + kGroundH; floorY + kFloorH <= wallTop + 0.01f && painted < 2; floorY += kFloorH)
                    if (paint.chance(0.4f)) {
                        const uint64_t name = hashOf(lot.seed, 1869, i, painted);
                        const SignKind kind = painted == 0 && f.room == buildings::Room::Shop ? SignKind::Store
                                              : name % 3 == 0                               ? SignKind::Clothing
                                                                                              : SignKind::Street;
                        wallSign(mb, s.at(s.length * 0.5f, floorY + 0.42f, 0.03f), s.n, 0.5f, signFor(kind, name, f.year),
                                 s.length - 1.2f);
                        ++painted;
                    }
            }
            if (highRise && detailed) {
                // Piers between the window columns, standing proud of the wall.
                const float pierFrom = base ? t.y0 + kGroundH : t.y0;
                const int bays = std::max(1, int(std::round(s.length / f.bay)));
                const float bay = s.length / float(bays);
                mb.texture = f.style == Style::Limestone || f.style == Style::Concrete ? f.wall : f.trim;
                const glm::vec3 pierTint = mb.texture == f.wall ? f.tint * 1.04f : f.trimTint;
                for (int b = 0; b <= bays; ++b) {
                    const float u = float(b) * bay;
                    const float half = (b == 0 || b == bays) ? 0.45f : 0.24f;
                    s.box(mb, std::max(-0.05f, u - half), std::min(s.length + 0.05f, u + half), pierFrom, wallTop, 0.0f,
                          (b == 0 || b == bays) ? 0.3f : 0.22f, pierTint, Material::Plain);
                }
            }
            // Top of this tier: cornice and parapet (on the roof edge), or a plain ledge.
            if (top || !base) {
                cornice(mb, s, wallTop, f);
                if (top && street[i] && detailed && f.style != Style::Clapboard && f.year != 0 && f.year < 1890 && s.length > 6.0f &&
                    Random(hashOf(lot.seed, 1866, i)).chance(0.55f))
                    roofSign(mb, s, wallTop + 1.0f, f, hashOf(lot.seed, 1867, i));
                else if (top && street[i] && detailed && f.style != Style::Clapboard && f.year != 0 && f.year < 1890 &&
                         Random(hashOf(lot.seed, 1870, i)).chance(0.3f))
                    roofFlag(mb, s, wallTop + 1.0f, f.year);
            } else {
                mb.texture = f.trim;
                s.box(mb, -0.05f, s.length + 0.05f, wallTop, wallTop + 0.9f, -0.3f, 0.05f, f.trimTint, Material::Plain);
            }
            if (front && f.fireEscape && m.floors >= 3 && m.floors <= 9 && s.length > 9.0f && i == firstStreet && lot.shop == ShopKind::None)
                fireEscape(mb, s, s.length * 0.5f - 2.3f, baseY + kGroundH, m.floors - 1);
        }
        // Roof of a lower tier (where the next tier steps back).
        if (!top) {
            mb.texture = surfaces().roofGravel;
            mb.quadXZ(t.min.x, t.min.y, t.max.x, t.max.y, t.y1 + 0.03f, roofTint, Material::Plain);
        }
    }
    if (wooden)
        woodenRoof(mb, lot, block, m, f, false);
    else
        rooftop(mb, m, f, rng, roofAccess, coalCity);
    if (lot.front != Front::None)
        springfield::drawFront(mb, lot, baseY, m.roofY, false, g_buildingCollision);
    if (lot.shop != ShopKind::None) {
        // The slab over the shop: the upper walls start there.
        shopShell(mb, lot, baseY, f.wall, f.tint);
    }
    mb.texture = -1;
}

// ---- Blocks -------------------------------------------------------------------

void sidewalkProps(MeshBuilder& mb, const BlockPlan& b, float k, Random& rng, bool globes, bool gas, int year, bool bulbs = true)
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
            // The lamp itself is a model drawn near the camera (StreetProps.cpp);
            // its glowing glass is part of the chunk, so it shines from far away.
            if (!bulbs) {
                // vvslov's lamps (props/StreetKit): their own lens glows, over the road on the arm.
            } else if (gas) // a lantern's small warm flame
                mb.ellipsoid(e.start + e.dir * t - e.out * 0.6f + glm::vec3(0, kStreetLampLightHeight, 0), glm::vec3(0.09f, 0.13f, 0.09f),
                             {0.55f, 0.36f, 0.16f}, Material::Emissive, 6, 4);
            else
                mb.ellipsoid(e.start + e.dir * t - e.out * 0.6f + glm::vec3(0, kStreetLampLightHeight, 0),
                             globes ? glm::vec3(0.2f, 0.28f, 0.2f) : glm::vec3(0.12f, 0.2f, 0.12f), {1.0f, 0.86f, 0.62f}, Material::Emissive,
                             globes ? 14 : 8, globes ? 9 : 5);
            const glm::vec3 treeBase = e.start + e.dir * (t + 11.0f) - e.out * 1.6f;
            // No trees at all on a past year's business streets (Lake Street in the 1860s, State Street in 1926: bare
            // walks from shopfront to kerb); the dice are still thrown, so the rest of the street keeps its look.
            const bool bareWalk = year != 0 && year < 1960 && b.density > 0.45f;
            if (t + 11.0f < e.length - 8.0f && rng.chance(bareWalk ? 0.0f : 0.75f)) {
                mb.quadXZ(treeBase.x - 0.7f, treeBase.z - 0.7f, treeBase.x + 0.7f, treeBase.z + 0.7f, k + 0.03f, kSoil,
                          Material::Foliage);
                tree(mb, treeBase, rng, false);
            }
        }
        // A past year's shops put their goods out on the walk: barrels, crates, sacks, produce, a newsstand.
        if (year != 0 && year < 1960 && b.density > 0.25f && b.district >= 0) // (Shy Town; Springfield dresses its own)
            for (float t = 3.0f; t < e.length - 5.0f; t += rng.range(6.0f, 13.0f))
                if (rng.chance(0.4f))
                    sidewalkGoods(mb, e.start + e.dir * t - e.out * 4.0f, e.dir, rng.next(), year);
        if (!gas)
            continue;
        // The horse city: hitching posts along the kerb, and a wagon left by some of them.
        for (float t = 4.0f; t < e.length - 4.0f; t += rng.range(4.5f, 8.0f)) {
            if (!rng.chance(0.45f))
                continue;
            const glm::vec3 kerb = e.start + e.dir * t - e.out * 0.25f; // (out points to the street)
            hitchingPost(mb, kerb);
            if (rng.chance(0.3f))
                parkedWagon(mb, glm::vec3(kerb.x, 0.0f, kerb.z) + e.out * 1.85f, e.dir * (rng.chance(0.5f) ? 1.0f : -1.0f), rng.next());
        }
    }
}

// A park block's trees, round its two crossing paths.
void parkTrees(MeshBuilder& mb, const BlockPlan& b, const WorldSettings& s, bool far)
{
    const float k = s.kerbHeight, sw = s.sidewalkWidth;
    const float ix0 = b.x0 + sw, iz0 = b.z0 + sw, ix1 = b.x1 - sw, iz1 = b.z1 - sw;
    const float cx = (ix0 + ix1) * 0.5f, cz = (iz0 + iz1) * 0.5f;
    Random trees(hashOf(b.seed, 4));
    for (int i = 0; i < 18; ++i) {
        const glm::vec3 p{trees.range(ix0 + 3.0f, ix1 - 3.0f), k, trees.range(iz0 + 3.0f, iz1 - 3.0f)};
        if (std::abs(p.x - cx) > 3.5f && std::abs(p.z - cz) > 3.5f)
            tree(mb, p, trees, far);
    }
}

void townBlock(MeshBuilder& mb, const BlockPlan& b, const WorldSettings& s, bool far)
{
    const float k = s.kerbHeight;
    const Surfaces& sf = surfaces();
    // Kerb stones round the edge, paving slabs on top.
    const bool planked = unpavedIn(s.year); // a timber kerb board under a plank walk
    mb.texture = planked ? sf.planks : sf.concrete;
    mb.box({b.x0, 0.0f, b.z0}, {b.x1, k - 0.01f, b.z1}, planked ? glm::vec3(0.55f, 0.5f, 0.45f) : glm::vec3(0.9f),
           planked ? Material::Plain : Material::Concrete);
    mb.texture = sidewalkSurface(s.year);
    mb.quadXZ(b.x0, b.z0, b.x1, b.z1, k, kSidewalk, Material::Concrete);
    Random props(hashOf(b.seed, 3));
    if (!far)
        sidewalkProps(mb, b, k, props, springfield::globeLamps(s.year), s.year != 0 && s.year < kElectricStreetLights, s.year, // any town's past year
                      !streetkit::lampsFor(s));
    // The lawns take the grass photo (kGrass only tints it). Set after the sidewalk props: their trees
    // leave the builder untextured, which drew every city lawn as a flat lime sheet.
    mb.texture = sf.grass;

    const float sw = s.sidewalkWidth;
    const float ix0 = b.x0 + sw, iz0 = b.z0 + sw, ix1 = b.x1 - sw, iz1 = b.z1 - sw;
    if (b.kind == BlockKind::Park) {
        mb.quadXZ(ix0, iz0, ix1, iz1, k + 0.03f, kGrass, Material::Foliage);
        const float cx = (ix0 + ix1) * 0.5f, cz = (iz0 + iz1) * 0.5f;
        mb.texture = sf.sidewalk;
        if (!far) {
            mb.quadXZ(cx - 1.5f, iz0, cx + 1.5f, iz1, k + 0.06f, kSidewalk, Material::Concrete);
            mb.quadXZ(ix0, cz - 1.5f, ix1, cz + 1.5f, k + 0.07f, kSidewalk, Material::Concrete);
        }
        mb.texture = -1;
        parkTrees(mb, b, s, far);
        return;
    }
    mb.texture = sf.grass;
    if (b.density < 0.3f && !far && b.coastTown == CoastTown::None) // suburbs: grass between the houses (island towns lay their own yards)
        mb.quadXZ(ix0, iz0, ix1, iz1, k + 0.02f, vary(props, kGrass, 0.1f), Material::Foliage);
    // Springfield's yards, each kept its own way (fescue and bluegrass, some thirsty, some gone to crabgrass), then
    // the drives, car parks and yard trees (World::townLots).
    if (!far)
        for (size_t i = 0; i < b.yards.size(); ++i) {
            Random keep(hashOf(b.seed, 0x1A3A, i));
            const glm::vec3 lawn = glm::mix(glm::vec3(0.50f, 0.66f, 0.36f), glm::vec3(0.78f, 0.74f, 0.46f), keep.unit() * keep.unit());
            const glm::vec4& y = b.yards[i];
            mb.quadXZ(y.x, y.y, y.z, y.w, k + 0.026f, lawn, Material::Foliage);
        }
    mb.texture = sf.concrete;
    for (const glm::vec4& d : b.drives)
        mb.quadXZ(d.x, d.y, d.z, d.w, k + 0.045f, glm::vec3(0.82f), Material::Concrete);
    for (const glm::vec4& p : b.parking) {
        mb.texture = sf.asphalt;
        mb.quadXZ(p.x, p.y, p.z, p.w, k + 0.03f, glm::vec3(0.75f), Material::Concrete);
        if (far)
            continue;
        // Two rows of stalls, 2.7 m wide and 5.5 deep (9 by 18 feet), along the longer side.
        mb.texture = -1;
        const bool alongX = p.z - p.x >= p.w - p.y;
        const float u0 = (alongX ? p.x : p.y) + 1.0f, u1 = (alongX ? p.z : p.w) - 1.0f;
        const float v0 = (alongX ? p.y : p.x) + 0.6f, v1 = (alongX ? p.w : p.z) - 0.6f;
        for (float u = u0; u < u1; u += 2.7f)
            for (int row = 0; row < 2 && v1 - v0 > 11.5f + 5.5f * float(row); ++row) {
                const float a = row == 0 ? v0 : v1 - 5.5f;
                alongX ? mb.quadXZ(u, a, u + 0.1f, a + 5.5f, k + 0.045f, glm::vec3(0.85f), Material::Concrete)
                       : mb.quadXZ(a, u, a + 5.5f, u + 0.1f, k + 0.045f, glm::vec3(0.85f), Material::Concrete);
            }
    }
    mb.texture = -1;
    springfield::drawPlaza(mb, b, k, far);
    if (!b.yardTrees.empty()) {
        Random yard(hashOf(b.seed, 0x7EE));
        for (const glm::vec2& t : b.yardTrees)
            tree(mb, {t.x, k, t.y}, yard, far, far);
    }
    for (const Shed& shed : b.sheds)
        springfield::drawGarage(mb, shed, k, far ? 2 : g_midDetail ? 1 : 0, g_buildingCollision);
    for (const Lot& lot : b.lots) {
        if (lot.utility && !far && s.town == Town::Springfield && springfield::onSquare(b.bx, b.bz))
            springfield::drawParkingBooth(mb, lot, k);
        if (lot.place != PlaceId::None || lot.utility)
            continue; // hand-built (places/, power/), added elsewhere
        if (lotRemoved(lot.seed))
            continue; // blown up or fallen down: destruction/ draws what's left
        if (lot.house && b.coastTown != CoastTown::None)
            coast::coastHouse(mb, b, lot, k, far);
        else if (lot.house)
            house(mb, lot, k, far);
        else if (isYardLot(b, lot))
            industrialYard(mb, b, lot, k, far, g_buildingCollision);
        else
            building(mb, lot, b, k, b.density, far);
    }
}

void windowPanesImpl(const BlockPlan& b, const Lot& lot, float baseY, std::vector<WindowPane>& out)
{
    out.clear();
    if (lot.place != PlaceId::None || lot.utility || lotRemoved(lot.seed) || isYardLot(b, lot))
        return;
    // Build it as the near city does (window geometry on), then keep the panes.
    const bool mid = g_midDetail;
    g_midDetail = false;
    MeshBuilder mb;
    buildings::setKitPanesOnly(true); // (the kit's pieces: only their glass; a blast's front walks hundreds of lots)
    if (lot.house)
        house(mb, lot, baseY, false);
    else
        building(mb, lot, b, baseY, b.density, false);
    buildings::setKitPanesOnly(false);
    g_midDetail = mid;
    const auto& v = mb.data().vertices;
    const float win = float(Material::Window);
    for (size_t i = 0; i + 3 < v.size();) {
        if (v[i].material != win || v[i + 1].material != win || v[i + 2].material != win || v[i + 3].material != win) {
            ++i;
            continue;
        }
        WindowPane p;
        for (int k = 0; k < 4; ++k)
            p.corner[k] = v[i + size_t(k)].position;
        const glm::vec3 n = glm::cross(p.corner[1] - p.corner[0], p.corner[3] - p.corner[0]);
        if (glm::length(n) > 1e-4f) {
            p.normal = glm::normalize(n);
            out.push_back(p);
        }
        i += 4;
    }
}

// Fields, woods and farms draped over the hills; pines up the mountains.
void ruralBlock(MeshBuilder& mb, const World& w, const BlockPlan& b, bool far)
{
    const glm::vec2 lo{b.x0, b.z0}, hi{b.x1, b.z1};
    naturalGround(mb, w, lo, hi, far);
    Random rng(b.seed);
    const uint64_t worldSeed = w.settings().seed;
    const glm::vec2 mid = (lo + hi) * 0.5f;
    const float forest = noise2(mid / 600.0f, worldSeed + 31);
    const float mountain = w.island().mountainAmount(mid);
    // Woods: thick in the forests, along the rivers and up the mountains
    // (see wild::forestCover and trees::wildTreeSpots), with a few trees
    // dotted over open fields.
    const wild::WildCountry& wildPlaces = wild::wildCountry(w);
    if (!far) {
        // The woods are drawn as copies of the tree library (trees/TreeField)
        // instead of being baked in here. For the chunk's collision: each
        // trunk, up to where the branches start.
        if (g_buildingCollision) {
            std::vector<trees::TreeSpot> spots;
            trees::wildTreeSpots(w, b, spots);
            mb.texture = -1;
            for (const trees::TreeSpot& t : spots)
                if (!(anyFelled() && felled(FelledKind::Tree, treeKey(t.base)))) // (blown down: StormDamage's own collider)
                mb.cylinder(t.base - glm::vec3(0, 0.2f, 0), t.trunkRadius * 1.15f, std::min(t.height * 0.55f, 6.0f) + 0.2f,
                            glm::vec3(1.0f), Material::Plain, 6, false, true);
            trees::appendRockCollision(mb, w, b); // boulders, slabs and crags (trees/Rocks)
        }
    }
    // Far off, the woods are TreeField's too: each far chunk's thinned woods
    // as one mesh of the trees' pictures (trees/Impostors).
    wild::wildBlockDetails(mb, w, b, far, g_buildingCollision);

    // The odd farm on flat land: a house and a red barn.
    Random farm(hashOf(b.seed, 41));
    if (forest < 0.5f && mountain < 0.05f && farm.chance(0.07f) && !wildPlaces.nearPoi(mid, 45.0f) &&
        !w.roads().blockOnCorridor(b.bx, b.bz, 4.0f)) {
        const float y = groundAt(w, mid);
        float lowest = y, highest = y;
        for (const glm::vec2& q : {lo, hi, glm::vec2(lo.x, hi.y), glm::vec2(hi.x, lo.y)}) {
            lowest = std::min(lowest, groundAt(w, q));
            highest = std::max(highest, groundAt(w, q));
        }
        if (lowest < 0.5f || highest - lowest > 4.0f)
            return;
        const float base = highest; // foundations reach down to the slope
        Lot home{b.x0 + 6.0f, b.z0 + 6.0f, b.x0 + 20.0f, b.z0 + 18.0f, hashOf(b.seed, 42)};
        home.house = true;
        if (w.settings().town == Town::Springfield) { // an old farmhouse, facing its lane
            home.home = Home::TPlan;
            home.built = 1895;
            home.year = int16_t(w.settings().year);
            home.facing = 0;
        }
        mb.texture = surfaces().concrete;
        mb.box({home.x0 - 0.5f, lowest - 0.3f, home.z0 - 0.5f}, {home.x1 + 0.5f, base, home.z1 + 0.5f}, glm::vec3(0.8f), Material::Concrete);
        mb.texture = -1;
        house(mb, home, base, far);
        const float bx = farm.range(b.x0 + 28.0f, b.x1 - 22.0f), bz = farm.range(b.z0 + 24.0f, b.z1 - 20.0f);
        const glm::vec3 red{0.55f, 0.16f, 0.12f};
        const float y0 = lowest - 0.3f, y1 = base + 6.0f, y2 = base + 9.5f;
        mb.box({bx, y0, bz}, {bx + 16.0f, y1, bz + 12.0f}, red, Material::Plain);
        mb.quad({bx - 0.4f, y1, bz + 12.4f}, {bx + 16.4f, y1, bz + 12.4f}, {bx + 16.4f, y2, bz + 6.0f},
                {bx - 0.4f, y2, bz + 6.0f}, {0.3f, 0.3f, 0.32f}, Material::Plain);
        mb.quad({bx + 16.4f, y1, bz - 0.4f}, {bx - 0.4f, y1, bz - 0.4f}, {bx - 0.4f, y2, bz + 6.0f},
                {bx + 16.4f, y2, bz + 6.0f}, {0.3f, 0.3f, 0.32f}, Material::Plain);
        mb.triangle({bx, y1, bz + 12.0f}, {bx, y2, bz + 6.0f}, {bx, y1, bz}, red, Material::Plain);
        mb.triangle({bx + 16.0f, y1, bz}, {bx + 16.0f, y2, bz + 6.0f}, {bx + 16.0f, y1, bz + 12.0f}, red, Material::Plain);
    }
}

// Shy Town's lakefront: a park strip with a path, trees, and sand down to the water.
void shoreTrees(MeshBuilder& mb, const World& w, const BlockPlan& b, bool far);

void shoreBlock(MeshBuilder& mb, const World& w, const BlockPlan& b, bool far)
{
    const glm::vec2 lo{b.x0, b.z0}, hi{b.x1, b.z1};
    naturalGround(mb, w, lo, hi, far);
    shoreTrees(mb, w, b, far);
}

void shoreTrees(MeshBuilder& mb, const World& w, const BlockPlan& b, bool far)
{
    Random rng(b.seed);
    const int trees = far ? 4 : 9;
    for (int i = 0; i < trees; ++i) {
        const glm::vec2 p{rng.range(b.x0 + 3.0f, b.x1 - 3.0f), rng.range(b.z0 + 3.0f, b.z1 - 3.0f)};
        const float h = groundAt(w, p);
        if (h < 1.2f || w.island().shoreDistance(p) < 25.0f || w.roads().onCorridor(p, 6.0f))
            continue; // keep the beach and Shore Parkway open
        Random tr(hashOf(b.seed, 50, i));
        tree(mb, {p.x, h - 0.1f, p.y}, tr, far);
    }
}

// River banks (and, in the city, the walled channel with its riverwalk).
void riverBlock(MeshBuilder& mb, const World& w, const BlockPlan& b, bool far)
{
    naturalGround(mb, w, {b.x0, b.z0}, {b.x1, b.z1}, far);
}

// Open water: only the shallow bed near shore needs ground (the sea floor
// further out is never seen through the water).
void waterBlock(MeshBuilder& mb, const World& w, const BlockPlan& b)
{
    TerrainOptions t;
    terrainPatch(mb, w, {b.x0, b.z0}, {b.x1, b.z1}, 4, 4, t);
}

// The ground strips beside a block are built by cellGround (GroundMeshes.cpp).

} // namespace

// Street lamps seen from afar: a glowing disc at each bulb (Material::LightSprite,
// lit only at night), so the city's streets show as strings of lights beyond
// where the lamps themselves are drawn.
void distantLampSprites(MeshBuilder& mb, const World& world, int bx, int bz)
{
    std::vector<StreetProp> props;
    streetPropsForBlock(world, bx, bz, props);
    auto& d = mb.data();
    for (const StreetProp& p : props) {
        if (p.kind != StreetPropKind::Lamp)
            continue;
        glm::vec3 c = p.position + glm::vec3(0.0f, kStreetLampLightHeight, 0.0f), aim;
        streetkit::lightAt(p, c, aim); // vvslov's lamp: its head, out over the road
        const uint32_t base = uint32_t(d.vertices.size());
        const glm::vec2 corners[4] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (const glm::vec2& uv : corners) {
            redline::Vertex v{};
            v.position = c;
            v.normal = {0.0f, 1.0f, 0.0f};
            v.color = {1.0f, 0.8f, 0.55f};
            v.material = float(Material::LightSprite);
            v.uv = uv;
            v.layer = -1.0f;
            d.vertices.push_back(v);
            d.bounds.include(c + glm::vec3(1.0f));
            d.bounds.include(c - glm::vec3(1.0f));
        }
        for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u})
            d.indices.push_back(base + k);
    }
}

HouseShape houseShape(const Lot& lot)
{
    if (lot.home != Home::None)
        return springfield::houseLook(lot).shape;
    // Same random draws as house().
    Random rng(lot.seed);
    (void)vary(rng, pick(rng, kHouseColors), 0.06f);
    (void)pick(rng, kRoofColors);
    HouseShape s;
    s.floors = rng.range(1, 2);
    const float inset = rng.range(1.0f, 3.0f);
    s.x0 = lot.x0 + inset, s.x1 = lot.x1 - inset, s.z0 = lot.z0 + inset, s.z1 = lot.z1 - inset;
    s.eaves = float(s.floors) * 3.0f + 0.4f;
    s.rise = std::min(s.x1 - s.x0, s.z1 - s.z0) * 0.35f;
    s.ridgeAlongX = s.x1 - s.x0 >= s.z1 - s.z0;
    return s;
}

LotShape lotShape(const Lot& lot, float density)
{
    Random rng(lot.seed);
    LotShape out;
    rollShape(rng, lot, density, out.floors, out.glass);
    return out;
}

redline::MeshData buildChunk(const World& world, int chunkX, int chunkZ, int layer)
{
    buildings::collectionSpots(world); // (the Collection's garages, open, before any building is drawn)
    MeshBuilder mb;
    const int per = world.settings().blocksPerChunk;
    const bool far = layer == LayerFar;
    g_midDetail = layer == LayerMid;
    // Kit pieces of the detailed layer as shared copies (buildings/KitField.h) instead of baked in,
    // unless a blast has cut bays out of a building here (the carving needs the real geometry).
    std::vector<buildings::KitPlacement> kitPlaced;
    bool recordKit = layer == LayerDetailed && !g_buildingCollision && buildings::kitInstancing();
    if (recordKit && world.anyWounds()) {
        const glm::vec2 lo = world.origin() + glm::vec2(float(chunkX), float(chunkZ)) * world.chunkSize();
        const glm::vec2 hi = lo + glm::vec2(world.chunkSize());
        if (const auto wounds = world.wounds())
            for (const FacadeWound& w : *wounds)
                if (w.centre.x > lo.x - 60.0f && w.centre.x < hi.x + 60.0f && w.centre.z > lo.y - 60.0f && w.centre.z < hi.y + 60.0f)
                    recordKit = false;
    }
    struct KitSinkOff {
        ~KitSinkOff()
        {
            buildings::setKitRecord(nullptr);
            buildings::setKitChunkBuilder(nullptr);
        }
    } kitSinkOff;
    if (recordKit) {
        buildings::setKitRecord(&kitPlaced);
        buildings::setKitChunkBuilder(&mb);
    }
    struct ResetMid {
        ~ResetMid() { g_midDetail = false; }
    } resetMid;
    for (int dz = 0; dz < per; ++dz)
        for (int dx = 0; dx < per; ++dx) {
            const int bx = chunkX * per + dx, bz = chunkZ * per + dz;
            const BlockPlan plan = world.planBlock(bx, bz);
            if (layer == LayerInteriors) {
                for (const Lot& lot : plan.lots) {
                    if (lot.shop != ShopKind::None)
                        shopInterior(mb, lot, world.settings().kerbHeight);
                    if (lot.place != PlaceId::None)
                        buildPlaceGeometry(mb, world, lot, LayerInteriors);
                    // Buildings with a real interior (interiors/): gone with the building when it comes down.
                    interiors::PlacedPlan inner;
                    if (plan.kind == BlockKind::Urban && !lotRemoved(lot.seed) &&
                        interiors::planForLot(plan, lot, world.settings().kerbHeight, inner))
                        interiors::buildInterior(mb, inner, g_buildingCollision);
                }
                if (plan.kind == BlockKind::Landmark)
                    for (const LandmarkPlacement& l : world.landmarks())
                        if (l.id == plan.landmark && l.anchorX == bx && l.anchorZ == bz)
                            buildings::buildBuildingInteriors(mb, world, l);
                continue;
            }
            cellGround(mb, world, bx, bz, far);
            // Close up, vvslov's poles are drawn as models (main, props/StreetKit): here only their wires.
            powerLinesForBlock(mb, world, bx, bz, far, g_buildingCollision, layer == LayerDetailed);
            world.coast().buildForBlock(mb, world, bx, bz, far);
            world.airport().buildForBlock(mb, bx, bz, far, g_buildingCollision);
            if ((layer == LayerMid || far) && !g_buildingCollision)
                distantLampSprites(mb, world, bx, bz);
            switch (plan.kind) {
            case BlockKind::Urban:
            case BlockKind::Park:
                townBlock(mb, plan, world.settings(), far);
                if (!far)
                    buildings::collectionDressing(mb, world, bx, bz); // the Collection's clue signs
                for (const Lot& lot : plan.lots)
                    if (lot.place != PlaceId::None)
                        buildPlaceGeometry(mb, world, lot, far ? LayerFar : LayerDetailed);
                break;
            case BlockKind::Rural: ruralBlock(mb, world, plan, far); break;
            case BlockKind::Shore: shoreBlock(mb, world, plan, far); break;
            case BlockKind::River: riverBlock(mb, world, plan, far); break;
            case BlockKind::Water: waterBlock(mb, world, plan); break;
            case BlockKind::Corridor: naturalGround(mb, world, {plan.x0, plan.z0}, {plan.x1, plan.z1}, far); break;
            case BlockKind::Landmark:
                for (const LandmarkPlacement& l : world.landmarks()) {
                    if (l.id != plan.landmark)
                        continue;
                    if (l.id == LandmarkId::KaskawPoint) {
                        // Too big for one chunk's collision: each block builds the parts standing on it
                        // (the block and the roads on its low sides).
                        const glm::vec2 lo = world.blockMin(bx, bz) - glm::vec2(world.roadWidth()) - glm::vec2(bx == l.bx0 ? 50.0f : 0.0f, bz == l.bz0 ? 50.0f : 0.0f);
                        const glm::vec2 hi = world.blockMin(bx, bz) + glm::vec2(world.settings().blockSize) +
                                             glm::vec2(bx == l.bx1 ? 50.0f : 0.0f, bz == l.bz1 ? 50.0f : 0.0f);
                        nuclear::buildPlant(mb, world, l, far, &lo, &hi);
                    } else if (l.anchorX == bx && l.anchorZ == bz) {
                        buildLandmark(mb, world, l, far);
                    }
                }
                break;
            }
        }
    if (recordKit)
        buildings::finishKitChunk(kitPlaced); // (the rare variants written in place: fewer draws)
    if (layer != LayerInteriors)
        roads::routeGeometry(mb, world, chunkX, chunkZ, layer, g_buildingCollision);
    if (layer != LayerInteriors && world.anyCraters()) {
        // Blast craters cut into the ground (destruction/Craters.h).
        const glm::vec2 lo = world.origin() + glm::vec2(float(chunkX), float(chunkZ)) * world.chunkSize();
        const auto craters = world.craters();
        if (craters)
            destruction::carveCraters(mb.data(), *craters, lo, lo + glm::vec2(world.chunkSize()), far, g_buildingCollision);
    }
    if (layer != LayerInteriors && world.anyWounds()) {
        // Bays blown out of framed buildings (destruction/Facades.h).
        const glm::vec2 lo = world.origin() + glm::vec2(float(chunkX), float(chunkZ)) * world.chunkSize();
        const auto wounds = world.wounds();
        if (wounds)
            destruction::carveWounds(mb.data(), *wounds, lo, lo + glm::vec2(world.chunkSize()), layer != LayerDetailed, g_buildingCollision);
    }
    if (layer == LayerDetailed && !g_buildingCollision && buildings::kitInstancing()) {
        buildings::setKitRecord(nullptr);
        buildings::publishKitChunk(chunkX, chunkZ, std::move(kitPlaced), recordKit);
    }
    return std::move(mb.data());
}

redline::MeshData buildChunkCollision(const World& world, int chunkX, int chunkZ)
{
    redline::MeshData out;
    out.origin = {world.origin().x + float(chunkX) * world.chunkSize(), 0.0f,
                  world.origin().y + float(chunkZ) * world.chunkSize()};
    for (int layer : {int(LayerDetailed), int(LayerInteriors)}) {
        g_buildingCollision = true;
        redline::MeshData d = buildChunk(world, chunkX, chunkZ, layer);
        g_buildingCollision = false;
        for (size_t i = 0; i + 2 < d.indices.size(); i += 3) {
            const redline::Vertex* v[3] = {&d.vertices[d.indices[i]], &d.vertices[d.indices[i + 1]], &d.vertices[d.indices[i + 2]]};
            const auto mat = redline::Material(int(v[0]->material + 0.5f));
            if (mat == redline::Material::Emissive || mat == redline::Material::Water)
                continue;
            if (mat == redline::Material::Foliage && std::min({v[0]->position.y, v[1]->position.y, v[2]->position.y}) > 1.0f)
                continue; // leaves overhead
            if (mat == redline::Material::Plain && std::max({v[0]->position.y, v[1]->position.y, v[2]->position.y}) < 0.1f &&
                std::abs(v[0]->normal.y) > 0.9f)
                continue; // paint on the road (lane lines, crosswalks): flat, and its edges would jolt tyres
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
    // Street furniture: a box round each lamp, hydrant, bench...
    const int per = world.settings().blocksPerChunk;
    std::vector<StreetProp> props;
    for (int dz = 0; dz < per; ++dz)
        for (int dx = 0; dx < per; ++dx)
            streetPropsForBlock(world, chunkX * per + dx, chunkZ * per + dz, props);
    // A building that's come down flattened whatever stood against its walls
    // (lamp posts, signs on the pavement): their colliders would otherwise
    // pin the falling floors in mid-air.
    std::vector<glm::vec4> fallen;
    for (int dz = -1; dz <= per && anyLotsRemoved(); ++dz)
        for (int dx = -1; dx <= per; ++dx)
            for (const Lot& lot : world.planBlock(chunkX * per + dx, chunkZ * per + dz).lots)
                if (lotRemoved(lot.seed))
                    fallen.push_back({lot.x0 - 0.6f, lot.z0 - 0.6f, lot.x1 + 0.6f, lot.z1 + 0.6f});
    MeshBuilder boxes;
    for (const StreetProp& p : props) {
        glm::vec3 lo, hi;
        if (!streetPropCollider(p, lo, hi) || streetPropKnocked(p))
            continue; // (knocked over: a loose body now, see destruction/PropKnocks)
        bool crushed = false;
        for (const glm::vec4& f : fallen)
            crushed = crushed || (hi.x > f.x && lo.x < f.z && hi.z > f.y && lo.z < f.w);
        if (!crushed)
            boxes.box(lo - out.origin, hi - out.origin, glm::vec3(1.0f), Material::Plain);
    }
    // Hand-built places: their furniture and windows as boxes.
    std::vector<redline::Bounds> placeBoxes;
    for (int dz = 0; dz < per; ++dz)
        for (int dx = 0; dx < per; ++dx)
            for (const Lot& lot : world.planBlock(chunkX * per + dx, chunkZ * per + dz).lots)
                placeColliders(world, lot, placeBoxes);
    // Sentinel Tower, Marina Towers: their glass and furniture, in the anchor block's chunk.
    buildings::buildingColliders(world, chunkX, chunkZ, placeBoxes);
    for (const redline::Bounds& b : placeBoxes)
        boxes.box(b.min - out.origin, b.max - out.origin, glm::vec3(1.0f), Material::Plain, false);
    // Substation yards whose middle is in this chunk: fence, control house, transformers (turned with the yard).
    for (const UtilitySite& site : world.utilitySites()) {
        const glm::vec3 o = power::yardToWorld(world, site, glm::vec3(0.0f));
        if (o.x < out.origin.x || o.x >= out.origin.x + world.chunkSize() || o.z < out.origin.z ||
            o.z >= out.origin.z + world.chunkSize())
            continue;
        std::vector<redline::Bounds> yard;
        power::yardColliders(world, site, yard);
        const glm::mat3 R = power::yardRotation(site);
        for (const redline::Bounds& b : yard) {
            const size_t first = boxes.vertexCount();
            boxes.box(b.min, b.max, glm::vec3(1.0f), Material::Plain, false);
            boxes.transformFrom(first, R, o - out.origin);
        }
    }
    // Gas stations: kiosk, canopy columns, pump islands, the propane cage and bulk tank fence.
    for (const FuelSite& site : world.fuelSites()) {
        const glm::vec3 o = fuel::forecourtToWorld(world, site, glm::vec3(0.0f));
        if (o.x < out.origin.x || o.x >= out.origin.x + world.chunkSize() || o.z < out.origin.z ||
            o.z >= out.origin.z + world.chunkSize())
            continue;
        std::vector<redline::Bounds> parts;
        fuel::forecourtColliders(site, parts);
        const glm::mat3 R = fuel::forecourtRotation(site);
        for (const redline::Bounds& b : parts) {
            const size_t first = boxes.vertexCount();
            boxes.box(b.min, b.max, glm::vec3(1.0f), Material::Plain, false);
            boxes.transformFrom(first, R, o - out.origin);
        }
    }
    // The shut schools and the scrapyards: buildings, fences, steps, the wrecks.
    auto siteBoxes = [&](glm::vec2 centre, float yaw, const std::vector<redline::Bounds>& parts) {
        const glm::vec3 o = schools::siteToWorld(world, centre, yaw, glm::vec3(0.0f));
        const glm::mat3 R = schools::siteRotation(yaw);
        for (const redline::Bounds& b : parts) {
            const size_t first = boxes.vertexCount();
            boxes.box(b.min, b.max, glm::vec3(1.0f), Material::Plain, false);
            boxes.transformFrom(first, R, o - out.origin);
        }
    };
    auto inChunk = [&](glm::vec2 c) {
        return c.x >= out.origin.x && c.x < out.origin.x + world.chunkSize() && c.y >= out.origin.z && c.y < out.origin.z + world.chunkSize();
    };
    for (const SchoolSite& site : world.schoolSites())
        if (inChunk(site.centre)) {
            std::vector<redline::Bounds> parts;
            schools::schoolColliders(site, parts);
            siteBoxes(site.centre, site.yaw, parts);
        }
    for (const ScrapSite& site : world.scrapSites())
        if (inChunk(site.centre)) {
            std::vector<redline::Bounds> parts;
            schools::scrapColliders(site, parts);
            siteBoxes(site.centre, site.yaw, parts);
        }
    // Unit 0 at Kaskaw Point (drawn by NuclearView, so not in the chunk's own mesh).
    if (const LandmarkPlacement* pl = nuclear::plantPlacement(world)) {
        const nuclear::PlantLayout p = nuclear::plantLayout(world, *pl);
        if (p.unit0.x >= out.origin.x && p.unit0.x < out.origin.x + world.chunkSize() && p.unit0.y >= out.origin.z &&
            p.unit0.y < out.origin.z + world.chunkSize()) {
            std::vector<redline::Bounds> parts;
            nuclear::unit0Colliders(p, parts);
            for (const redline::Bounds& b : parts)
                boxes.box(b.min - out.origin, b.max - out.origin, glm::vec3(1.0f), Material::Plain, false);
        }
    }
    for (const redline::Vertex& v : boxes.data().vertices) {
        out.vertices.push_back(v);
        out.bounds.include(v.position + out.origin);
    }
    const auto first = uint32_t(out.vertices.size() - boxes.data().vertices.size());
    for (uint32_t i : boxes.data().indices)
        out.indices.push_back(first + i);
    return out;
}

redline::MeshData buildSkylineTile(const World& world, int bx0, int bz0, int bx1, int bz1)
{
    // What a city looks like from kilometres away: every building as its
    // simple far shape (the shader paints the windows, lit at night), the
    // landmarks, and the street grid as flat paving, so the island's coarse
    // ground isn't seen through the city. No props, trees or markings.
    MeshBuilder mb;
    const WorldSettings& s = world.settings();
    const Surfaces& sf = surfaces();
    const float k = s.kerbHeight, rw = world.roadWidth(), pitch = world.pitch();
    const int maxBlock = world.blocksPerSide() - 1;
    for (int bz = std::max(bz0, 0); bz <= std::min(bz1, maxBlock); ++bz)
        for (int bx = std::max(bx0, 0); bx <= std::min(bx1, maxBlock); ++bx) {
            const BlockKind kind = world.blockKind(bx, bz);
            if (kind == BlockKind::Landmark) {
                const BlockPlan plan = world.planBlock(bx, bz);
                for (const LandmarkPlacement& l : world.landmarks())
                    if (l.id == plan.landmark && l.anchorX == bx && l.anchorZ == bz)
                        buildLandmark(mb, world, l, true);
                continue;
            }
            if (kind != BlockKind::Urban && kind != BlockKind::Park)
                continue;
            const BlockPlan b = world.planBlock(bx, bz);
            // The streets on the block's low sides (city streets are flat at y = 0).
            const glm::vec2 c = world.origin() + glm::vec2(float(bx), float(bz)) * pitch;
            mb.texture = roadSurface(s.year);
            // (A dirt street: the same dark trodden mud as GroundMeshes, without the asphalt shader.)
            const bool dirt = unpavedIn(s.year);
            const glm::vec3 tone = dirt ? kMudStreetTone : glm::vec3(1.0f);
            const Material road = dirt ? Material::Plain : Material::Asphalt;
            if (world.roadX(bx, bz) == RoadKind::Street)
                mb.quadXZ(c.x + rw, c.y, c.x + pitch, c.y + rw, 0.0f, tone, road);
            if (world.roadZ(bx, bz) == RoadKind::Street)
                mb.quadXZ(c.x, c.y + rw, c.x + rw, c.y + pitch, 0.0f, tone, road);
            if (world.intersectionKind(bx, bz) == RoadKind::Street)
                mb.quadXZ(c.x, c.y, c.x + rw, c.y + rw, 0.0f, tone, road);
            mb.texture = sidewalkSurface(s.year);
            mb.quadXZ(b.x0, b.z0, b.x1, b.z1, k, kSidewalk, Material::Concrete);
            mb.texture = -1;
            if (kind == BlockKind::Park) {
                const float sw = s.sidewalkWidth;
                mb.texture = sf.grass;
                mb.quadXZ(b.x0 + sw, b.z0 + sw, b.x1 - sw, b.z1 - sw, k + 0.03f, kGrass, Material::Foliage);
                mb.texture = -1;
                continue;
            }
            for (const Lot& lot : b.lots) {
                if (lot.utility)
                    continue; // a substation yard (power/PowerView draws it)
                if (lot.place != PlaceId::None)
                    buildPlaceGeometry(mb, world, lot, LayerFar);
                else if (lot.house && b.coastTown != CoastTown::None)
                    coast::coastHouse(mb, b, lot, k, true);
                else if (lot.house)
                    house(mb, lot, k, true);
                else
                    building(mb, lot, b, k, b.density, true);
            }
        }
    mb.texture = -1;
    redline::MeshData out = std::move(mb.data());
    if (!out.empty()) {
        const glm::vec2 o = world.origin() + glm::vec2(float(bx0), float(bz0)) * pitch;
        out.rebase({o.x, 0.0f, o.y});
    }
    return out;
}

void occluderShapes(const BlockPlan& block, float kerbHeight, std::vector<BuildingBox>& out)
{
    if (block.kind != BlockKind::Urban)
        return;
    constexpr float kInset = 0.6f; // window reveals and recesses go this deep at most
    for (const Lot& lot : block.lots) {
        if (lot.utility || lot.house || lot.place != PlaceId::None || isYardLot(block, lot) || lotRemoved(lot.seed))
            continue;
        const Massing m = massingFor(lot, 0.0f, block.density);
        auto add = [&](BuildingBox b) {
            if (b.max.x - b.min.x > 1.0f && b.max.y - b.min.y > 1.0f && b.y1 - b.y0 > 1.5f)
                out.push_back(b);
        };
        float bottom = 0.0f;
        interiors::PlacedPlan inner;
        if (interiors::planForLot(block, lot, kerbHeight, inner)) {
            // Real rooms behind the windows: you can see into them (not through).
            bottom = inner.plan.floorY(inner.plan.floors);
            const glm::vec3 a = inner.frame.P(0.0f, 0.0f, 0.0f), b = inner.frame.P(inner.plan.shell.W, inner.plan.shell.D, 0.0f);
            add({glm::vec2(std::min(a.x, b.x), std::min(a.z, b.z)) + kInset, glm::vec2(std::max(a.x, b.x), std::max(a.z, b.z)) - kInset,
                 kerbHeight, kerbHeight + bottom, true});
        }
        if (buildings::collectionGarageSide(lot.seed) >= 0) {
            // A Collection car's garage, its door open: you can see into the ground floor, not through it.
            bottom = kGroundH + 0.3f;
            add({glm::vec2(lot.x0, lot.z0) + kInset, glm::vec2(lot.x1, lot.z1) - kInset, kerbHeight, kerbHeight + kGroundH, true});
        } else if (lot.shop != ShopKind::None) {
            // You can see into the shop through its window, but not out the other side.
            bottom = kShopHeight + 0.3f;
            add({glm::vec2(lot.x0, lot.z0) + kInset, glm::vec2(lot.x1, lot.z1) - kInset, kerbHeight, kerbHeight + kShopHeight,
                 true});
        } else if (m.glass) {
            // The lobby's office glass (painted rooms, not see-through) is set back 1.6 m behind its columns.
            bottom = m.floors > 24 ? kGroundH + kFloorH : kGroundH + 1.2f;
            const Massing::Tier& t = m.tiers.front();
            add({t.min + (kInset + 1.6f), t.max - (kInset + 1.6f), kerbHeight, kerbHeight + bottom});
        }
        for (const Massing::Tier& t : m.tiers)
            add({t.min + kInset, t.max - kInset, std::max(t.y0, bottom) + kerbHeight, t.y1 - 0.3f + kerbHeight});
    }
}

void buildingShape(const Lot& lot, float density, std::vector<BuildingBox>& out, bool evenRemoved)
{
    if (lot.utility || lot.place != PlaceId::None || (lotRemoved(lot.seed) && !evenRemoved))
        return;
    if (lot.house) {
        const float inset = 1.5f;
        out.push_back({{lot.x0 + inset, lot.z0 + inset}, {lot.x1 - inset, lot.z1 - inset}, 0.0f, 7.0f});
        return;
    }
    const Massing m = massingFor(lot, 0.0f, density);
    for (const Massing::Tier& t : m.tiers)
        out.push_back({t.min, t.max, t.y0, t.y1});
}

} // namespace sandbox

// ---- Breakable buildings ----------------------------------------------------------
//
// The same building the city draws, as structural pieces (destruction/
// Structure.h): wall piers and the bits above and below each window, floor
// slabs, columns, an interior wall, the roof. Used only once a building is
// hit hard; until then the city's own baked mesh stands there.

#include "destruction/Structure.h"

#include <mutex>
#include <shared_mutex>
#include <unordered_set>

namespace sandbox {

namespace {

using destruction::Element;
using destruction::Plane;
using destruction::Skin;
using destruction::StructMat;
using destruction::ConvexCell;

struct WallLook {
    StructMat mat = StructMat::Brick;
    Skin outside, inside, edge;
    float bay = 3.0f, winW = 1.2f, winH = 1.6f, sill = 0.9f;
};

Element boxElement(glm::vec3 lo, glm::vec3 hi, StructMat mat, const std::vector<Skin>& skins, const Skin& core,
                   glm::vec3 cell, const char* role)
{
    Element e;
    e.shape = ConvexCell::box(lo, hi);
    e.mat = mat;
    e.skins = skins;
    e.core = core;
    e.cellSize = cell;
    e.role = role;
    return e;
}

// Where wallBand records its window openings while a breakable building's
// spec is being made (null otherwise).
thread_local std::vector<destruction::Opening>* g_openings = nullptr;

// One floor's band of an outside wall, cut into piers and the pieces above
// and below each window. alongX: the wall runs along X at z = c (else along Z
// at x = c); out = which way its outside faces (+1 / -1 on the other axis).
void wallBand(std::vector<Element>& out, bool alongX, float a0, float a1, float c, int outSign, float t, float y0,
              float y1, const WallLook& w, bool windows, const Skin& core)
{
    const float inner = c - float(outSign) * t;
    const float c0 = std::min(c, inner), c1 = std::max(c, inner);
    const int outTag = alongX ? (outSign > 0 ? 5 : 4) : (outSign > 0 ? 1 : 0);
    const int inTag = alongX ? (outSign > 0 ? 4 : 5) : (outSign > 0 ? 0 : 1);
    std::vector<Skin> skins(6, w.edge);
    skins[size_t(outTag)] = w.outside;
    skins[size_t(inTag)] = w.inside;
    const glm::vec3 cell = alongX ? glm::vec3(1.5f, 1.7f, 9.0f) : glm::vec3(9.0f, 1.7f, 1.5f);
    auto piece = [&](float p0, float p1, float q0, float q1, bool lintel = false) {
        if (p1 - p0 < 0.08f || q1 - q0 < 0.08f)
            return;
        const glm::vec3 lo = alongX ? glm::vec3(p0, q0, c0) : glm::vec3(c0, q0, p0);
        const glm::vec3 hi = alongX ? glm::vec3(p1, q1, c1) : glm::vec3(c1, q1, p1);
        const StructMat mat = w.mat;
        out.push_back(boxElement(lo, hi, mat, skins, core, lintel ? glm::vec3(9.0f) : cell, "wall"));
    };
    const float len = a1 - a0;
    const int n = windows ? int(std::floor(len / w.bay)) : 0;
    // Tall windows on a low storey: shorter, so it still has them.
    const float winH = std::min(w.winH, y1 - y0 - w.sill - 0.5f);
    if (n < 1 || winH < 0.8f) {
        piece(a0, a1, y0, y1);
        return;
    }
    const float step = len / float(n);
    float at = a0;
    const float ys = y0 + w.sill, yt = ys + winH;
    for (int i = 0; i < n; ++i) {
        const float mid = a0 + (float(i) + 0.5f) * step;
        const float w0 = mid - w.winW * 0.5f, w1 = mid + w.winW * 0.5f;
        // The lintel over it bears a little way into the piers each side
        // (so it rests on them rather than hanging off their sides).
        const float b = std::min(0.2f, (step - w.winW) * 0.25f);
        piece(at, w0 - b, y0, y1);     // pier
        piece(w0 - b, w0, y0, yt);     // jamb
        piece(w0, w1, y0, ys);         // under the window
        piece(w1, w1 + b, y0, yt);     // jamb
        piece(w0 - b, w1 + b, yt, y1, true); // the lintel, one piece
        if (g_openings) {
            destruction::Opening o;
            o.centre = alongX ? glm::vec3(mid, (ys + yt) * 0.5f, c) : glm::vec3(c, (ys + yt) * 0.5f, mid);
            o.out = alongX ? glm::vec3(0.0f, 0.0f, float(outSign)) : glm::vec3(float(outSign), 0.0f, 0.0f);
            o.size = {w.winW, winH};
            g_openings->push_back(o);
        }
        at = w1 + b;
    }
    piece(at, a1, y0, y1);
}

void slab(std::vector<Element>& out, glm::vec2 lo, glm::vec2 hi, float y0, float y1, StructMat mat, const Skin& top,
          const Skin& bottom, const Skin& edge, const Skin& core, float cell)
{
    std::vector<Skin> skins(6, edge);
    skins[2] = bottom;
    skins[3] = top;
    out.push_back(boxElement({lo.x, y0, lo.y}, {hi.x, y1, hi.y}, mat, skins, core, {cell, 9.0f, cell}, "slab"));
}

// A gable roof (and the attic under it) as two wedges, ridge along X or Z.
void gableRoof(std::vector<Element>& out, glm::vec2 lo, glm::vec2 hi, float top, float rh, const Skin& shingles,
               const Skin& gable, const Skin& underside, const Skin& core, bool ridgeX)
{
    for (int half = 0; half < 2; ++half) {
        std::vector<Plane> planes;
        Plane bottom{{0, -1, 0}, -top, 2};
        planes.push_back(bottom);
        glm::vec3 blo, bhi;
        if (ridgeX) {
            const float zm = (lo.y + hi.y) * 0.5f;
            planes.push_back({{-1, 0, 0}, -lo.x, 0});
            planes.push_back({{1, 0, 0}, hi.x, 1});
            if (half == 0) {
                const glm::vec3 n = glm::normalize(glm::vec3(0.0f, zm - lo.y, -rh));
                planes.push_back({n, glm::dot(n, glm::vec3(0.0f, top, lo.y)), 3});
                planes.push_back({{0, 0, 1}, zm, 5});
                blo = {lo.x, top, lo.y};
                bhi = {hi.x, top + rh, zm};
            } else {
                const glm::vec3 n = glm::normalize(glm::vec3(0.0f, hi.y - zm, rh));
                planes.push_back({n, glm::dot(n, glm::vec3(0.0f, top, hi.y)), 3});
                planes.push_back({{0, 0, -1}, -zm, 4});
                blo = {lo.x, top, zm};
                bhi = {hi.x, top + rh, hi.y};
            }
        } else {
            const float xm = (lo.x + hi.x) * 0.5f;
            planes.push_back({{0, 0, -1}, -lo.y, 4});
            planes.push_back({{0, 0, 1}, hi.y, 5});
            if (half == 0) {
                const glm::vec3 n = glm::normalize(glm::vec3(-rh, xm - lo.x, 0.0f));
                planes.push_back({n, glm::dot(n, glm::vec3(lo.x, top, 0.0f)), 3});
                planes.push_back({{1, 0, 0}, xm, 1});
                blo = {lo.x, top, lo.y};
                bhi = {xm, top + rh, hi.y};
            } else {
                const glm::vec3 n = glm::normalize(glm::vec3(rh, hi.x - xm, 0.0f));
                planes.push_back({n, glm::dot(n, glm::vec3(hi.x, top, 0.0f)), 3});
                planes.push_back({{-1, 0, 0}, -xm, 0});
                blo = {xm, top, lo.y};
                bhi = {hi.x, top + rh, hi.y};
            }
        }
        Element e;
        e.shape = ConvexCell::fromPlanes(planes, blo - 0.05f, bhi + 0.05f);
        e.mat = StructMat::Roof;
        e.skins = std::vector<Skin>(6, gable);
        e.skins[2] = underside;
        e.skins[3] = shingles;
        // The middle face is where the two halves meet (inside the attic).
        e.skins[ridgeX ? (half == 0 ? 5u : 4u) : (half == 0 ? 1u : 0u)] = core;
        e.core = core;
        e.cellSize = {2.6f, 9.0f, 2.6f};
        e.role = "roof";
        if (!e.shape.empty())
            out.push_back(std::move(e));
    }
}

std::shared_mutex g_removedMutex;
std::unordered_set<uint64_t> g_removed;

} // namespace

void streetTreesForBlock(const World& world, int bx, int bz, std::vector<StreetTreeSite>& out)
{
    out.clear();
    const BlockPlan plan = world.planBlock(bx, bz);
    std::vector<StreetTreeSite>* was = g_treeSink;
    g_treeSink = &out;
    MeshBuilder scratch; // (sidewalkProps also lays the lamps' glass: thrown away)
    if (plan.kind == BlockKind::Urban || plan.kind == BlockKind::Park) {
        Random props(hashOf(plan.seed, 3));
        {
            const int y = world.settings().year; // (the same props as the block's own mesh, so the trees stand where it put them)
            sidewalkProps(scratch, plan, world.settings().kerbHeight, props, false, y != 0 && y < kElectricStreetLights, y);
        }
        if (plan.kind == BlockKind::Park)
            parkTrees(scratch, plan, world.settings(), false);
    } else if (plan.kind == BlockKind::Shore) {
        shoreTrees(scratch, world, plan, false);
    }
    g_treeSink = was;
}

void setLotRemoved(uint64_t lotSeed, bool removed)
{
    std::unique_lock lock(g_removedMutex);
    if (removed)
        g_removed.insert(lotSeed);
    else
        g_removed.erase(lotSeed);
}

bool lotRemoved(uint64_t lotSeed)
{
    std::shared_lock lock(g_removedMutex);
    return !g_removed.empty() && g_removed.count(lotSeed) != 0;
}

bool anyLotsRemoved()
{
    std::shared_lock lock(g_removedMutex);
    return !g_removed.empty();
}

void clearRemovedLots()
{
    std::unique_lock lock(g_removedMutex);
    g_removed.clear();
}

void facadeBays(const BlockPlan& block, const Lot& lot, float baseY, std::vector<FacadeBay>& out)
{
    out.clear();
    if (lot.house || lot.place != PlaceId::None || lot.utility || lotRemoved(lot.seed) || isYardLot(block, lot))
        return;
    std::vector<WindowPane> panes;
    windowPanesImpl(block, lot, baseY, panes);
    if (panes.empty())
        return;
    const Massing m = massingFor(lot, baseY, block.density);
    const FacadeLook look = lookFor(lot, buildings::catalogEntry(block, lot), block.density);
    // Slab tops: the ground floor, then every upper floor.
    auto slabBelow = [&](float y, int& floor) {
        if (y < baseY + kGroundH) {
            floor = 0;
            return baseY;
        }
        floor = 1 + int(std::floor((y - baseY - kGroundH) / kFloorH));
        return baseY + kGroundH + float(floor - 1) * kFloorH;
    };
    for (size_t i = 0; i < panes.size(); ++i) {
        const WindowPane& p = panes[i];
        const glm::vec3 c = (p.corner[0] + p.corner[1] + p.corner[2] + p.corner[3]) * 0.25f;
        glm::vec3 right = p.corner[1] - p.corner[0];
        const float width = glm::length(right);
        if (width < 0.3f || std::abs(p.normal.y) > 0.3f)
            continue;
        right /= width;
        // The wall face the pane is set into: the side of the massing tier it looks out of.
        float face = 0.0f;
        bool found = false;
        float depth = 5.0f;
        for (const Massing::Tier& t : m.tiers) {
            if (c.y < t.y0 - 0.1f || c.y > t.y1 + 0.1f)
                continue;
            const bool alongX = std::abs(p.normal.z) > std::abs(p.normal.x);
            const float lo = alongX ? t.min.y : t.min.x, hi = alongX ? t.max.y : t.max.x;
            const float n = alongX ? p.normal.z : p.normal.x;
            const float here = alongX ? c.z : c.x;
            const float wall = n > 0.0f ? hi : lo;
            if (std::abs(here - wall) < 1.0f) {
                face = wall;
                found = true;
                depth = std::clamp((hi - lo) * 0.4f, 2.5f, 6.0f);
            }
        }
        if (!found)
            continue;
        int floor = 0;
        const float bottom = std::min({p.corner[0].y, p.corner[1].y, p.corner[2].y, p.corner[3].y});
        const float slab = slabBelow(bottom + 0.05f, floor);
        const float storey = floor == 0 ? kGroundH : kFloorH;
        FacadeBay b;
        b.pane = int(i);
        b.right = right;
        b.normal = p.normal;
        b.y0 = slab + 0.02f;
        b.y1 = slab + storey - 0.32f; // under the next slab
        b.floor = floor;
        b.storey = storey;
        b.depth = depth;
        b.glass = m.glass;
        b.shop = floor == 0 && lot.shop != ShopKind::None;
        b.wallTint = m.glass ? glm::vec3(0.7f, 0.72f, 0.75f) : look.tint;
        b.wallLayer = m.glass ? surfaces().concreteWall : look.wall;
        b.centre = c;
        if (std::abs(p.normal.z) > std::abs(p.normal.x))
            b.centre.z = face;
        else
            b.centre.x = face;
        b.centre.y = (b.y0 + b.y1) * 0.5f;
        // Into the piers either side, leaving a strip of each standing.
        float gap = 1e9f;
        for (size_t j = 0; j < panes.size(); ++j) {
            if (j == i || glm::dot(panes[j].normal, p.normal) < 0.99f)
                continue;
            const glm::vec3 o = (panes[j].corner[0] + panes[j].corner[1] + panes[j].corner[2] + panes[j].corner[3]) * 0.25f - c;
            if (std::abs(o.y) > 0.5f || std::abs(glm::dot(o, p.normal)) > 0.5f)
                continue;
            const float along = std::abs(glm::dot(o, right));
            if (along > 0.05f)
                gap = std::min(gap, along - width);
        }
        b.halfWidth = width * 0.5f + (gap < 1e8f ? std::clamp(gap * 0.32f, 0.0f, 0.5f) : 0.35f);
        out.push_back(b);
    }
}

bool framedBuilding(const BlockPlan& block, const Lot& lot)
{
    return block.kind == BlockKind::Urban && !lot.house && lot.place == PlaceId::None && !lot.utility && !isYardLot(block, lot);
}

void buildingMesh(const BlockPlan& block, const Lot& lot, float baseY, redline::MeshData& out)
{
    out = {};
    if (lot.place != PlaceId::None || lot.utility || lot.house || isYardLot(block, lot))
        return;
    const bool mid = g_midDetail;
    g_midDetail = false;
    MeshBuilder mb;
    building(mb, lot, block, baseY, block.density, false);
    g_midDetail = mid;
    out = std::move(mb.data());
}

void shopFronts(const BlockPlan& b, float baseY, std::vector<springfield::ShopFront>& out)
{
    if (b.kind != BlockKind::Urban)
        return;
    for (const Lot& lot : b.lots) {
        if (lot.place != PlaceId::None || lot.utility || lot.house || lotRemoved(lot.seed) || isYardLot(b, lot))
            continue;
        const Massing m = massingFor(lot, baseY, b.density);
        if (m.glass)
            continue;
        const buildings::BuildingInfo info = buildings::catalogEntry(b, lot);
        const FacadeLook f = lookFor(lot, info, b.density);
        const StreetSides faces = streetSides(lot, b, info);
        const Massing::Tier& t = m.tiers.front();
        const auto sides = sidesOf(t.min, t.max, baseY);
        const bool shop = lot.shop != ShopKind::None;
        for (int i = 0; i < 4; ++i) {
            const Side& s = sides[size_t(i)];
            if (shop ? i != lot.facing : !faces.street[size_t(i)] || f.storefront != 1 || (i == faces.garage && s.length > 7.5f))
                continue;
            const int n = shop ? 1 : shopsAlong(s, f);
            for (int part = 0; part < n; ++part) {
                const Side p = shopPart(s, part, n);
                springfield::ShopFront front;
                front.origin = p.origin;
                front.t = p.t;
                front.n = p.n;
                front.length = p.length;
                front.height = t.y1 - t.y0;
                front.kind = shop ? signKind(lot.shop) : SignKind::Street;
                front.seed = shop ? lot.seed : hashOf(shopSeed(hashOf(lot.seed, 91, i), part), 7); // as building() names them
                front.named = f.sign != nullptr;
                out.push_back(front);
            }
        }
    }
}

void windowPanes(const BlockPlan& block, const Lot& lot, float baseY, std::vector<WindowPane>& out)
{
    windowPanesImpl(block, lot, baseY, out);
}

bool breakableBuilding(const BlockPlan& block, const Lot& lot, float baseY, destruction::StructureSpec* out)
{
    if (block.kind != BlockKind::Urban || lot.utility || lot.place != PlaceId::None || isYardLot(block, lot))
        return false;
    const Surfaces& s = surfaces();
    Skin core;
    core.texture = s.concrete;
    core.tint = {0.62f, 0.58f, 0.54f};
    if (lot.house) {
        if (!out)
            return true;
        // Same random draws as house(), so the pieces match what was standing.
        Random rng(lot.seed);
        glm::vec3 wall = vary(rng, pick(rng, kHouseColors), 0.06f);
        glm::vec3 shingle = pick(rng, kRoofColors) * 2.2f;
        const HouseShape hs = houseShape(lot);
        int floors = hs.floors;
        float x0 = hs.x0, x1 = hs.x1, z0 = hs.z0, z1 = hs.z1;
        float floor0 = baseY, storeyH = 3.0f;
        float top = baseY + hs.eaves;
        Random look(hashOf(lot.seed, 78));
        bool brick = look.chance(0.4f);
        int wallTex = brick ? (look.chance(0.5f) ? s.brickRed : s.brickYellow) : s.plaster;
        glm::vec3 tint = brick ? glm::vec3(1.0f) : wall;
        int roofTex = s.asphalt;
        Skin ends{wallTex, tint, redline::Material::Plain}; // the walls in the gables
        const bool sgf = lot.home != Home::None;
        const springfield::HouseLook own = sgf ? springfield::houseLook(lot) : springfield::HouseLook{};
        if (sgf) {
            brick = own.masonryWall;
            wallTex = own.wallTex;
            tint = own.wall;
            roofTex = own.roofTex;
            shingle = own.roof;
            ends = {own.gableTex, own.gable, redline::Material::Plain};
        }
        const bool coastal = block.coastTown != CoastTown::None;
        if (coastal) {
            // An island town's own house (coast/CoastHouses): same shell, raised on its piers or pilings.
            const coast::CoastShell sh = coast::coastShell(block, lot, baseY);
            x0 = sh.lo.x, x1 = sh.hi.x, z0 = sh.lo.y, z1 = sh.hi.y;
            floors = sh.floors;
            floor0 = sh.floorY;
            storeyH = sh.storey;
            wall = sh.wall;
            tint = sh.wall;
            shingle = sh.roof;
            wallTex = sh.wallTex;
            brick = false;
            top = floor0 + float(floors) * storeyH + 0.4f;
            if (block.coastTown == CoastTown::Deadbolt) { // tin roofs
                roofTex = s.metal;
                shingle = glm::min(shingle * 1.5f, glm::vec3(1.0f));
            }
        }

        destruction::StructureSpec& spec = *out;
        spec = {};
        spec.id = lot.seed;
        spec.house = true;
        // About half the houses have engineered floor joists (newer builds
        // and remodels); the rest old sawn lumber.
        spec.engineered = Random(hashOf(lot.seed, 611)).chance(0.5f);
        g_openings = &spec.openings;
        spec.floors = floors;
        spec.baseY = baseY;
        spec.lo = {x0 - 1.0f, z0 - 1.0f};
        spec.hi = {x1 + 1.0f, z1 + 1.0f};
        WallLook w;
        w.mat = brick ? StructMat::Brick : StructMat::WoodFrame;
        w.outside = {wallTex, tint, redline::Material::Plain};
        w.inside = {s.plaster, glm::vec3(0.86f, 0.84f, 0.8f), redline::Material::Plain};
        w.edge = w.outside;
        w.bay = 3.2f;
        w.winW = 1.1f;
        w.winH = 1.4f;
        w.sill = 0.9f;
        const Skin woodCore{s.wood, glm::vec3(0.7f, 0.55f, 0.4f), redline::Material::Plain};
        const Skin wallCore = brick ? core : woodCore;
        const float t = brick ? 0.3f : 0.2f;
        // Platform framing: each storey's walls stand on the floor below,
        // and the next floor (or the ceiling) sits on top of the walls.
        for (int fl = 0; fl < floors; ++fl) {
            const float y0 = floor0 + float(fl) * storeyH;
            const float sy = fl + 1 == floors ? top : floor0 + float(fl + 1) * storeyH; // top of this storey's floor above
            const float y1 = sy - 0.25f;
            wallBand(spec.elements, true, x0, x1, z0, -1, t, y0, y1, w, true, wallCore);
            wallBand(spec.elements, true, x0, x1, z1, +1, t, y0, y1, w, true, wallCore);
            wallBand(spec.elements, false, z0 + t, z1 - t, x0, -1, t, y0, y1, w, true, wallCore);
            wallBand(spec.elements, false, z0 + t, z1 - t, x1, +1, t, y0, y1, w, true, wallCore);
            const Skin floorSkin{s.wood, glm::vec3(0.8f, 0.66f, 0.5f), redline::Material::Plain};
            const Skin ceiling{s.plaster, glm::vec3(0.9f), redline::Material::Plain};
            slab(spec.elements, {x0, z0}, {x1, z1}, y1, sy, StructMat::WoodFrame, floorSkin, ceiling, w.outside, woodCore, 2.4f);
            // A partition across the middle, with a doorway.
            const float ceilY = y1;
            const Skin partition{s.plaster, glm::vec3(0.88f, 0.86f, 0.82f), redline::Material::Plain};
            const std::vector<Skin> pskins(6, partition);
            if (x1 - x0 >= z1 - z0) {
                const float xm = (x0 + x1) * 0.5f, zm = (z0 + z1) * 0.5f;
                spec.elements.push_back(boxElement({xm - 0.06f, y0, z0 + t}, {xm + 0.06f, ceilY, zm - 0.5f}, StructMat::WoodFrame,
                                                   pskins, woodCore, {9.0f, 1.6f, 1.6f}, "partition"));
                spec.elements.push_back(boxElement({xm - 0.06f, y0, zm + 0.5f}, {xm + 0.06f, ceilY, z1 - t}, StructMat::WoodFrame,
                                                   pskins, woodCore, {9.0f, 1.6f, 1.6f}, "partition"));
                spec.elements.push_back(boxElement({xm - 0.06f, y0 + 2.1f, zm - 0.5f}, {xm + 0.06f, ceilY, zm + 0.5f},
                                                   StructMat::WoodFrame, pskins, woodCore, {9.0f, 9.0f, 9.0f}, "partition"));
            } else {
                const float zm = (z0 + z1) * 0.5f, xm = (x0 + x1) * 0.5f;
                spec.elements.push_back(boxElement({x0 + t, y0, zm - 0.06f}, {xm - 0.5f, ceilY, zm + 0.06f}, StructMat::WoodFrame,
                                                   pskins, woodCore, {1.6f, 1.6f, 9.0f}, "partition"));
                spec.elements.push_back(boxElement({xm + 0.5f, y0, zm - 0.06f}, {x1 - t, ceilY, zm + 0.06f}, StructMat::WoodFrame,
                                                   pskins, woodCore, {1.6f, 1.6f, 9.0f}, "partition"));
                spec.elements.push_back(boxElement({xm - 0.5f, y0 + 2.1f, zm - 0.06f}, {xm + 0.5f, ceilY, zm + 0.06f},
                                                   StructMat::WoodFrame, pskins, woodCore, {9.0f, 9.0f, 9.0f}, "partition"));
            }
        }
        const float rh = coastal ? std::min(x1 - x0, z1 - z0) * 0.35f : hs.rise;
        const Skin shingles{roofTex, shingle, redline::Material::Plain};
        const Skin gable = sgf ? ends : w.outside;
        const Skin attic{s.wood, glm::vec3(0.6f, 0.5f, 0.4f), redline::Material::Plain};
        gableRoof(spec.elements, {x0, z0}, {x1, z1}, top, rh, shingles, gable, attic, woodCore,
                  coastal ? x1 - x0 >= z1 - z0 : hs.ridgeAlongX);
        if (floor0 > baseY + 0.05f) {
            // Raised island houses: a deck on piers (Deadbolt, Dam Fine) or pilings (Kitty Squawk).
            const Skin pier{coastal && floor0 - baseY > 2.0f ? s.wood : s.concrete, glm::vec3(0.72f, 0.7f, 0.66f), redline::Material::Plain};
            const std::vector<Skin> pkins(6, pier);
            const StructMat pm = pier.texture == s.wood ? StructMat::WoodFrame : StructMat::Concrete;
            slab(spec.elements, {x0, z0}, {x1, z1}, floor0 - 0.25f, floor0, StructMat::WoodFrame, pier, pier, pier, woodCore, 2.4f);
            const int nx = std::max(2, int(std::ceil((x1 - x0) / 2.4f)) + 1), nz = std::max(2, int(std::ceil((z1 - z0) / 2.4f)) + 1);
            for (int i = 0; i < nx; ++i)
                for (int j = 0; j < nz; ++j) {
                    const float px = glm::mix(x0 + 0.2f, x1 - 0.2f, float(i) / float(nx - 1));
                    const float pz = glm::mix(z0 + 0.2f, z1 - 0.2f, float(j) / float(nz - 1));
                    spec.elements.push_back(boxElement({px - 0.15f, baseY, pz - 0.15f}, {px + 0.15f, floor0 - 0.25f, pz + 0.15f}, pm, pkins,
                                                       pm == StructMat::WoodFrame ? woodCore : core, {9.0f, 1.2f, 9.0f}, "pier"));
                }
        }
        if (coastal) {
            spec.topY = top + rh;
            g_openings = nullptr;
            return true;
        }
        // A brick chimney up the gable end.
        const Skin chimney{s.brickRed, glm::vec3(1.0f), redline::Material::Plain};
        const std::vector<Skin> cskins(6, chimney);
        if (sgf) {
            const glm::vec4 c = springfield::chimneyOf(lot, own);
            spec.elements.push_back(boxElement({c.x, baseY, c.y}, {c.z, top + rh + 0.55f, c.w}, StructMat::Brick, cskins, core,
                                               {9.0f, 1.4f, 9.0f}, "chimney"));
        } else if (x1 - x0 >= z1 - z0) {
            const float zc = (z0 + z1) * 0.5f + 1.2f;
            spec.elements.push_back(boxElement({x0 - 0.7f, baseY, zc - 0.4f}, {x0, top + rh + 0.6f, zc + 0.4f}, StructMat::Brick,
                                               cskins, core, {9.0f, 1.4f, 9.0f}, "chimney"));
        } else {
            const float xc = (x0 + x1) * 0.5f + 1.2f;
            spec.elements.push_back(boxElement({xc - 0.4f, baseY, z0 - 0.7f}, {xc + 0.4f, top + rh + 0.6f, z0}, StructMat::Brick,
                                               cskins, core, {9.0f, 1.4f, 9.0f}, "chimney"));
        }
        spec.topY = top + rh + 0.6f;
        g_openings = nullptr;
        return true;
    }

    // Low walk-ups: brick or concrete, up to four floors, one block shape.
    if (lot.shop != ShopKind::None)
        return false;
    const Massing m = massingFor(lot, baseY, block.density);
    if (m.glass || m.tiers.size() != 1 || m.floors > 4 || (lot.x1 - lot.x0) * (lot.z1 - lot.z0) > 900.0f)
        return false;
    if (!out)
        return true;
    const FacadeLook f = lookFor(lot, buildings::catalogEntry(block, lot), block.density);
    destruction::StructureSpec& spec = *out;
    g_openings = &spec.openings; // walk-ups: old-growth joists and brick (not engineered)
    spec = {};
    spec.id = lot.seed;
    spec.floors = m.floors;
    spec.baseY = baseY;
    spec.lo = {lot.x0 - 0.5f, lot.z0 - 0.5f};
    spec.hi = {lot.x1 + 0.5f, lot.z1 + 0.5f};
    spec.topY = baseY + m.height;
    WallLook w;
    // Greystones and other stone-fronted walk-ups are load-bearing brick behind a limestone face.
    w.mat = f.style == Style::Concrete ? StructMat::Concrete : f.style == Style::Clapboard ? StructMat::WoodFrame : StructMat::Brick;
    w.outside = {f.wall, f.tint, redline::Material::Plain};
    w.inside = {s.plaster, glm::vec3(0.85f, 0.84f, 0.8f), redline::Material::Plain};
    w.edge = w.outside;
    w.bay = f.bay;
    w.winW = f.windowW;
    w.winH = f.windowH;
    const float t = 0.35f;
    const float x0 = lot.x0, x1 = lot.x1, z0 = lot.z0, z1 = lot.z1;
    const Skin floorSkin{s.concrete, glm::vec3(0.75f), redline::Material::Plain};
    const Skin ceiling{s.plaster, glm::vec3(0.9f), redline::Material::Plain};
    const Skin gravel{s.roofGravel, glm::vec3(1.0f), redline::Material::Plain};
    const std::vector<Skin> colSkins(6, Skin{s.concrete, glm::vec3(0.8f), redline::Material::Plain});
    // Columns inside, about every 6 m, carrying the slabs.
    const int nx = std::max(1, int(std::lround((x1 - x0) / 6.0f)));
    const int nz = std::max(1, int(std::lround((z1 - z0) / 6.0f)));
    float y = baseY;
    for (int fl = 0; fl < m.floors; ++fl) {
        const float h = fl == 0 ? kGroundH : kFloorH;
        const float y0 = y, y1 = y + h;
        w.sill = fl == 0 ? 1.0f : 0.9f;
        // Walls up to the slab; the slab sits on them (and on the columns).
        wallBand(spec.elements, true, x0, x1, z0, -1, t, y0, y1 - 0.3f, w, true, core);
        wallBand(spec.elements, true, x0, x1, z1, +1, t, y0, y1 - 0.3f, w, true, core);
        wallBand(spec.elements, false, z0 + t, z1 - t, x0, -1, t, y0, y1 - 0.3f, w, true, core);
        wallBand(spec.elements, false, z0 + t, z1 - t, x1, +1, t, y0, y1 - 0.3f, w, true, core);
        const bool roofSlab = fl + 1 == m.floors;
        slab(spec.elements, {x0, z0}, {x1, z1}, y1 - 0.3f, y1, StructMat::Concrete, roofSlab ? gravel : floorSkin, ceiling, w.outside,
             core, 3.2f);
        for (int i = 1; i < nx; ++i)
            for (int j = 1; j < nz; ++j) {
                const float cx = x0 + (x1 - x0) * float(i) / float(nx), cz = z0 + (z1 - z0) * float(j) / float(nz);
                spec.elements.push_back(boxElement({cx - 0.22f, y0, cz - 0.22f}, {cx + 0.22f, y1 - 0.3f, cz + 0.22f},
                                                   StructMat::Concrete, colSkins, core, {9.0f, 1.8f, 9.0f}, "column"));
            }
        y = y1;
    }
    // The parapet round the roof.
    wallBand(spec.elements, true, x0, x1, z0, -1, t, y, baseY + m.height, w, false, core);
    wallBand(spec.elements, true, x0, x1, z1, +1, t, y, baseY + m.height, w, false, core);
    wallBand(spec.elements, false, z0 + t, z1 - t, x0, -1, t, y, baseY + m.height, w, false, core);
    wallBand(spec.elements, false, z0 + t, z1 - t, x1, +1, t, y, baseY + m.height, w, false, core);
    g_openings = nullptr;
    return true;
}

} // namespace sandbox
