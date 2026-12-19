#include "destruction/HeroModels.h"

#include "Surfaces.h"

#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>

namespace sandbox::destruction {

using redline::Material;
using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kG = 9.81f;

// Kaskaw Point's towers and stack (nuclear/Plant.h's PlantLayout defaults).
constexpr float kTowerBaseR = 62.0f, kTowerThroatR = 36.0f, kTowerTopR = 39.0f, kTowerH = 150.0f, kTowerThroatAt = 0.78f, kTowerSkirt = 10.0f;
constexpr float kPlantStackR = 2.6f, kPlantStackH = 76.0f;
// An old brick chimney (Chicago's are 40-60 m, tapered, a corbelled cap).
constexpr float kChimneyBaseR = 3.0f, kChimneyTopR = 1.7f, kChimneyH = 52.0f;
// A steel water tower ("tin man": four legs, a tank on top).
constexpr float kWaterLegHalf = 5.0f, kWaterTankBottom = 27.0f, kWaterTankR = 6.5f, kWaterTankH = 8.0f, kWaterRoofRise = 3.2f;

const glm::vec3 kTowerConcrete{0.72f, 0.71f, 0.68f};
const glm::vec3 kStackConcrete{0.66f, 0.65f, 0.62f};
const glm::vec3 kChimneyBrick{0.48f, 0.27f, 0.2f};
const glm::vec3 kTankSteel{0.62f, 0.7f, 0.72f};
const glm::vec3 kLegSteel{0.46f, 0.5f, 0.52f};

float towerRadius(float y)
{
    const float ty = kTowerH * kTowerThroatAt;
    if (y < ty) {
        const float t = (ty - y) / (ty - kTowerSkirt);
        return kTowerThroatR + (kTowerBaseR - kTowerThroatR) * t * t;
    }
    const float t = (y - ty) / (kTowerH - ty);
    return kTowerThroatR + (kTowerTopR - kTowerThroatR) * t * t;
}

// A convex piece from its 8 corners, indexed by bits: 1 = the far side
// along the first axis, 2 = the upper side, 4 = the outer side.
ConvexCell hexCell(const glm::vec3 c[8])
{
    static const int faces[6][4] = {{0, 2, 6, 4}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 1, 3, 2}, {4, 5, 7, 6}};
    glm::vec3 mid(0.0f), lo(1e9f), hi(-1e9f);
    for (int i = 0; i < 8; ++i) {
        mid += c[i] * 0.125f;
        lo = glm::min(lo, c[i]);
        hi = glm::max(hi, c[i]);
    }
    std::vector<Plane> planes;
    for (const auto& f : faces) {
        glm::vec3 n(0.0f), centre(0.0f);
        for (int k = 0; k < 4; ++k) { // Newell's normal
            const glm::vec3 a = c[f[k]], b = c[f[(k + 1) % 4]];
            n += glm::vec3((a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y));
            centre += a * 0.25f;
        }
        if (glm::length(n) < 1e-8f)
            continue;
        n = glm::normalize(n);
        if (glm::dot(n, centre - mid) < 0.0f)
            n = -n;
        float d = -1e9f; // through the outermost corner of that face: the piece holds all its corners
        for (int k = 0; k < 4; ++k)
            d = std::max(d, glm::dot(n, c[f[k]]));
        planes.push_back({n, d, int(planes.size())});
    }
    return ConvexCell::fromPlanes(planes, lo - glm::vec3(0.1f), hi + glm::vec3(0.1f));
}

// A square-section beam from a to b.
ConvexCell beamCell(const glm::vec3& a, const glm::vec3& b, float half)
{
    const glm::vec3 axis = glm::normalize(b - a);
    const glm::vec3 side = glm::normalize(glm::cross(axis, std::abs(axis.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0)));
    const glm::vec3 up = glm::cross(side, axis);
    glm::vec3 c[8];
    for (int i = 0; i < 8; ++i)
        c[i] = ((i & 1) ? b : a) + side * ((i & 2) ? half : -half) + up * ((i & 4) ? half : -half);
    return hexCell(c);
}

// A curved wall piece of a round structure: angles a0..a1, heights y0..y1,
// radius r(y) on the outside, `thick` inwards.
ConvexCell ringPanel(float a0, float a1, float y0, float y1, float r0, float r1, float thick)
{
    glm::vec3 c[8];
    for (int i = 0; i < 8; ++i) {
        const float a = (i & 1) ? a1 : a0;
        const float y = (i & 2) ? y1 : y0;
        const float r = ((i & 2) ? r1 : r0) - ((i & 4) ? 0.0f : thick);
        c[i] = {std::cos(a) * r, y, std::sin(a) * r};
    }
    return hexCell(c);
}

struct Rng {
    uint32_t s;
    float next()
    {
        s = s * 1664525u + 1013904223u;
        return float(s >> 8) / float(1u << 24);
    }
    float range(float a, float b) { return a + (b - a) * next(); }
};

} // namespace

const char* heroName(HeroKind k)
{
    switch (k) {
    case HeroKind::CoolingTower: return "cooling tower";
    case HeroKind::PlantStack: return "vent stack";
    case HeroKind::Smokestack: return "smokestack";
    case HeroKind::WaterTower: return "water tower";
    default: return "?";
    }
}

const char* heroFile(HeroKind k)
{
    switch (k) {
    case HeroKind::CoolingTower: return "collapses/cooling_tower.hero";
    case HeroKind::PlantStack: return "collapses/vent_stack.hero";
    case HeroKind::Smokestack: return "collapses/smokestack.hero";
    case HeroKind::WaterTower: return "collapses/water_tower.hero";
    default: return "";
    }
}

float heroHeight(HeroKind k)
{
    switch (k) {
    case HeroKind::CoolingTower: return kTowerH;
    case HeroKind::PlantStack: return kPlantStackH;
    case HeroKind::Smokestack: return kChimneyH + 1.2f;
    case HeroKind::WaterTower: return kWaterTankBottom + kWaterTankH + kWaterRoofRise + 1.0f;
    default: return 10.0f;
    }
}

float heroRadius(HeroKind k)
{
    switch (k) {
    case HeroKind::CoolingTower: return kTowerBaseR + 2.0f;
    case HeroKind::PlantStack: return kPlantStackR;
    case HeroKind::Smokestack: return kChimneyBaseR + 0.6f;
    case HeroKind::WaterTower: return kWaterTankR + 0.5f;
    default: return 5.0f;
    }
}

HeroModel heroModel(HeroKind k)
{
    HeroModel m;
    auto add = [&](ConvexCell c, glm::vec3 colour, StructMat mat) {
        if (c.empty() || c.volume() < 1e-4f)
            return;
        m.cells.push_back(std::move(c));
        m.colours.push_back(colour);
        m.mats.push_back(mat);
    };
    switch (k) {
    case HeroKind::CoolingTower: {
        // The shell: 16 courses of 36 panels (each ~6 x 9 m of 0.6 m concrete), the legs under it.
        const int rings = 16, segs = 36;
        for (int l = 0; l < rings; ++l) {
            const float ya = kTowerSkirt + (kTowerH - kTowerSkirt) * float(l) / float(rings);
            const float yb = kTowerSkirt + (kTowerH - kTowerSkirt) * float(l + 1) / float(rings);
            const float shade = 0.9f + 0.1f * std::min(1.0f, (yb - kTowerSkirt) / 40.0f) - (l == rings - 1 ? 0.12f : 0.0f);
            const float twist = (l % 2) ? 0.5f : 0.0f; // courses staggered like the pour joints
            for (int i = 0; i < segs; ++i) {
                const float a0 = 2.0f * kPi * (float(i) + twist) / float(segs), a1 = 2.0f * kPi * (float(i + 1) + twist) / float(segs);
                add(ringPanel(a0, a1, ya, yb, towerRadius(ya), towerRadius(yb), 0.6f), kTowerConcrete * shade, StructMat::Concrete);
            }
        }
        const float rLeg = towerRadius(kTowerSkirt);
        const int legs = 40;
        for (int i = 0; i < legs; ++i) {
            const float a = 2.0f * kPi * float(i) / float(legs), b = 2.0f * kPi * float(i + 1) / float(legs);
            const glm::vec3 foot{std::cos(a) * (rLeg + 1.0f), 0.0f, std::sin(a) * (rLeg + 1.0f)};
            const glm::vec3 top{std::cos(b) * rLeg, kTowerSkirt - 0.05f, std::sin(b) * rLeg};
            const glm::vec3 top2{std::cos(a - (b - a)) * rLeg, kTowerSkirt - 0.05f, std::sin(a - (b - a)) * rLeg};
            add(beamCell(foot, top, 0.45f), kTowerConcrete * 0.8f, StructMat::Concrete);
            add(beamCell(foot, top2, 0.45f), kTowerConcrete * 0.8f, StructMat::Concrete);
        }
        break;
    }
    case HeroKind::PlantStack:
    case HeroKind::Smokestack: {
        const bool plant = k == HeroKind::PlantStack;
        const float H = plant ? kPlantStackH : kChimneyH, r0 = plant ? kPlantStackR : kChimneyBaseR, r1 = plant ? kPlantStackR : kChimneyTopR;
        const float course = plant ? 2.0f : 1.6f, thick = plant ? 0.45f : 0.55f;
        const int segs = 6;
        const int rings = int(std::round(H / course));
        for (int l = 0; l < rings; ++l) {
            const float ya = H * float(l) / float(rings), yb = H * float(l + 1) / float(rings);
            const float ra = r0 + (r1 - r0) * ya / H, rb = r0 + (r1 - r0) * yb / H;
            glm::vec3 colour = plant ? kStackConcrete : kChimneyBrick * (0.92f + 0.08f * float((l * 7) % 3) / 2.0f);
            StructMat mat = plant ? StructMat::Concrete : StructMat::Brick;
            if (plant && ya > H - 18.0f) // the aviation bands
                colour = int((ya - (H - 18.0f)) / 3.0f) % 2 ? glm::vec3(0.92f) : glm::vec3(0.78f, 0.12f, 0.1f);
            if (!plant && ya > H - 4.5f && ya < H - 2.5f) // a pale band of stone near the top
                colour = glm::vec3(0.75f, 0.72f, 0.66f);
            const float twist = (l % 2) ? 0.5f : 0.0f;
            for (int i = 0; i < segs; ++i) {
                const float a0 = 2.0f * kPi * (float(i) + twist) / float(segs), a1 = 2.0f * kPi * (float(i + 1) + twist) / float(segs);
                add(ringPanel(a0, a1, ya, yb, ra, rb, thick), colour, mat);
            }
        }
        if (!plant) // the corbelled cap
            for (int i = 0; i < segs; ++i) {
                const float a0 = 2.0f * kPi * float(i) / float(segs), a1 = 2.0f * kPi * float(i + 1) / float(segs);
                add(ringPanel(a0, a1, H, H + 1.2f, r1 + 0.35f, r1 + 0.35f, 0.8f), kChimneyBrick * 0.8f, StructMat::Brick);
            }
        break;
    }
    case HeroKind::WaterTower: {
        // Legs: four, raked in a little, each in 6 lengths; cross bracing between them at 3 levels.
        const glm::vec2 corners[4] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        auto legAt = [&](int c, float y) {
            const float half = kWaterLegHalf - 1.2f * y / kWaterTankBottom;
            return glm::vec3(corners[c].x * half, y, corners[c].y * half);
        };
        for (int c = 0; c < 4; ++c)
            for (int s = 0; s < 6; ++s)
                add(beamCell(legAt(c, kWaterTankBottom * float(s) / 6.0f), legAt(c, kWaterTankBottom * float(s + 1) / 6.0f - 0.02f), 0.28f), kLegSteel,
                    StructMat::Roof);
        for (int lvl = 1; lvl <= 3; ++lvl) {
            const float y = kWaterTankBottom * float(lvl) / 4.0f;
            for (int c = 0; c < 4; ++c) {
                const glm::vec3 a = legAt(c, y), b = legAt((c + 1) % 4, y);
                const glm::vec3 d = glm::normalize(b - a) * 0.35f;
                add(beamCell(a + d, b - d, 0.1f), kLegSteel, StructMat::Roof);
            }
        }
        // The riser pipe up the middle.
        for (int s = 0; s < 4; ++s)
            add(beamCell({0.0f, kWaterTankBottom * float(s) / 4.0f, 0.0f}, {0.0f, kWaterTankBottom * float(s + 1) / 4.0f - 0.02f, 0.0f}, 0.5f), kLegSteel,
                StructMat::Roof);
        // The tank: a bowl underneath, the drum, the conical roof.
        const int segs = 12;
        for (int i = 0; i < segs; ++i) {
            const float a0 = 2.0f * kPi * float(i) / float(segs), a1 = 2.0f * kPi * float(i + 1) / float(segs);
            add(ringPanel(a0, a1, kWaterTankBottom - 2.2f, kWaterTankBottom, 1.2f, kWaterTankR, 0.3f), kTankSteel * 0.85f, StructMat::Roof);
            for (int r = 0; r < 3; ++r) {
                const float y0 = kWaterTankBottom + kWaterTankH * float(r) / 3.0f, y1 = kWaterTankBottom + kWaterTankH * float(r + 1) / 3.0f;
                add(ringPanel(a0, a1, y0, y1, kWaterTankR, kWaterTankR, 0.25f), kTankSteel * (r == 1 ? 1.0f : 0.95f), StructMat::Roof);
            }
            add(ringPanel(a0, a1, kWaterTankBottom + kWaterTankH, kWaterTankBottom + kWaterTankH + kWaterRoofRise, kWaterTankR + 0.2f, 0.6f, 0.25f),
                kTankSteel * 0.8f, StructMat::Roof);
        }
        break;
    }
    default: break;
    }
    return m;
}

// ---- The bake ----------------------------------------------------------------

namespace {

struct Bakery {
    HeroKind kind;
    Rng rng;
    redline::physics::PhysicsWorld world;
    std::vector<ConvexCell> cells;
    std::vector<glm::vec3> rest;      // each piece's centre at rest (model frame)
    std::vector<int> group;           // >= 0: moving with that group; -1: free (a body); -2: gone
    std::vector<JPH::BodyID> body;
    std::vector<JPH::Ref<JPH::Shape>> shape;
    std::vector<float> mass, minY;    // mass; the piece's lowest corner relative to its centre at rest
    std::vector<std::vector<HeroKey>> tracks;
    std::vector<HeroBakeEvent> events;
    float t = 0.0f;
    // Per group: where it is now (a rigid motion of the rest pose).
    struct Group {
        glm::vec3 pivot{0.0f};
        glm::vec3 drop{0.0f};
        float angle = 0.0f, rate = 0.0f; // about +Z, falling toward +X (negative turns)
        bool active = true;
    };
    std::vector<Group> groups;
    // Land events gathered over a short window.
    glm::vec3 landSum{0.0f};
    float landMass = 0.0f, landWindow = 0.0f;

    explicit Bakery(HeroKind k, uint32_t seed) : kind(k), rng{seed * 2654435761u + 17u}, world(redline::physics::PhysicsSettings{8192, 16384, 16384, 0}) {}

    glm::mat4 frame(const Group& g) const
    {
        glm::mat4 m(1.0f);
        m = glm::translate(m, g.drop + g.pivot);
        m = glm::rotate(m, -g.angle, glm::vec3(0, 0, 1));
        m = glm::translate(m, -g.pivot);
        return m;
    }

    void setup(const HeroModel& model)
    {
        cells = model.cells;
        const size_t n = cells.size();
        rest.resize(n);
        group.assign(n, 0);
        body.assign(n, JPH::BodyID());
        shape.resize(n);
        mass.resize(n);
        minY.resize(n);
        tracks.resize(n);
        for (size_t i = 0; i < n; ++i) {
            rest[i] = cells[i].centroid();
            JPH::Array<JPH::Vec3> pts;
            float lowest = 1e9f;
            for (const glm::vec3& p : cells[i].corners()) {
                glm::vec3 d = p - rest[i];
                lowest = std::min(lowest, d.y);
                const float len = glm::length(d);
                if (len > 0.08f)
                    d *= (len - 0.02f) / len;
                pts.push_back(toJolt(d));
            }
            minY[i] = lowest;
            JPH::ConvexHullShapeSettings hs(pts, 0.02f);
            JPH::ShapeSettings::ShapeResult r = hs.Create();
            if (r.IsValid())
                shape[i] = r.Get();
            else {
                glm::vec3 lo, hi;
                cells[i].bounds(lo, hi);
                shape[i] = new JPH::BoxShape(toJolt(glm::max((hi - lo) * 0.5f, glm::vec3(0.06f))), 0.01f);
            }
            mass[i] = std::max(20.0f, cells[i].volume() * materialInfo(model.mats[i]).density);
        }
        // The ground (generous: debris rolls a long way off a 150 m tower).
        world.addStatic(new JPH::BoxShape(JPH::Vec3(600.0f, 5.0f, 600.0f)), {0.0f, -5.0f, 0.0f});
    }

    void release(size_t i, const glm::mat4& m, const glm::mat4& mPrev, float dt, const glm::vec3& kick, float spin)
    {
        if (group[i] < 0)
            return;
        const glm::vec3 p = glm::vec3(m * glm::vec4(rest[i], 1.0f));
        const glm::vec3 pPrev = glm::vec3(mPrev * glm::vec4(rest[i], 1.0f));
        const glm::quat q = glm::quat_cast(glm::mat3(m));
        const glm::vec3 v = (p - pPrev) / dt + kick;
        const float w = -(groups[size_t(group[i])].rate);
        body[i] = world.addDynamic(shape[i].GetPtr(), p, q, mass[i], 0.7f, 0.05f);
        world.bodies().SetLinearAndAngularVelocity(
            body[i], toJolt(v), toJolt(glm::vec3(0.0f, 0.0f, w) + glm::vec3(rng.range(-spin, spin), rng.range(-spin, spin), rng.range(-spin, spin))));
        group[i] = -1;
    }

    // Pose of a piece right now.
    HeroKey pose(size_t i)
    {
        if (group[i] >= 0) {
            const glm::mat4 m = frame(groups[size_t(group[i])]);
            return {glm::vec3(m * glm::vec4(rest[i], 1.0f)), glm::normalize(glm::quat_cast(glm::mat3(m)))};
        }
        if (group[i] == -1) {
            JPH::RVec3 pos;
            JPH::Quat rot;
            world.bodies().GetPositionAndRotation(body[i], pos, rot);
            return {toGlm(JPH::Vec3(pos)), toGlm(rot)};
        }
        return {glm::vec3(rest[i].x, -50.0f, rest[i].z), glm::quat(1, 0, 0, 0)};
    }

    void land(const glm::vec3& at, float kg)
    {
        landSum += at * kg;
        landMass += kg;
    }
    void flushLand(float dt, bool force = false)
    {
        landWindow += dt;
        if ((landWindow >= 0.2f || force) && landMass > 0.0f) {
            events.push_back({t, HeroBakeEvent::Kind::Land, landSum / landMass, landMass});
            landSum = glm::vec3(0.0f);
            landMass = 0.0f;
            landWindow = 0.0f;
        } else if (landWindow >= 0.2f) {
            landWindow = 0.0f;
        }
    }
};

} // namespace

HeroBake bakeHero(HeroKind k, uint32_t seed, std::string* log)
{
    const auto started = std::chrono::steady_clock::now();
    Bakery b(k, seed);
    const HeroModel model = heroModel(k);
    b.setup(model);
    const size_t n = b.cells.size();
    const float dt = 1.0f / 120.0f, fps = 20.0f;
    const float H = heroHeight(k);
    float tMax = 0.0f;

    // The director: what gives way first, and how.
    std::vector<int> cut; // pieces blown out by the charges at the start
    float breakAngle = 0.0f, breakHeight = 0.0f;
    bool broken = false;
    switch (k) {
    case HeroKind::CoolingTower: {
        tMax = 28.0f;
        b.groups.push_back({{-kTowerBaseR, 0.0f, 0.0f}});
        for (size_t i = 0; i < n; ++i)
            if (b.rest[i].y < kTowerSkirt) {
                const float a = std::atan2(b.rest[i].z, b.rest[i].x);
                if (std::abs(a) < 0.9f) // the charges: a third of the legs, on the +X side
                    cut.push_back(int(i));
            }
        b.events.push_back({0.0f, HeroBakeEvent::Kind::Crack, {kTowerBaseR, 3.0f, 0.0f}, 40.0f});
        b.events.push_back({0.4f, HeroBakeEvent::Kind::Groan, {0.0f, 40.0f, 0.0f}, 120.0f});
        break;
    }
    case HeroKind::PlantStack:
    case HeroKind::Smokestack: {
        tMax = 20.0f;
        const float r0 = k == HeroKind::PlantStack ? kPlantStackR : kChimneyBaseR;
        b.groups.push_back({{r0, 0.0f, 0.0f}});
        b.groups[0].angle = 0.004f;
        b.groups[0].rate = 0.02f;
        breakAngle = b.rng.range(0.42f, 0.7f); // 24-40 degrees
        breakHeight = H * b.rng.range(0.38f, 0.55f);
        for (size_t i = 0; i < n; ++i) // the cut: the bottom courses on the +X side
            if (b.rest[i].y < 2.2f && b.rest[i].x > 0.0f)
                cut.push_back(int(i));
        b.events.push_back({0.0f, HeroBakeEvent::Kind::Crack, {r0, 1.0f, 0.0f}, 8.0f});
        b.events.push_back({0.6f, HeroBakeEvent::Kind::Groan, {0.0f, H * 0.5f, 0.0f}, H});
        break;
    }
    case HeroKind::WaterTower: {
        tMax = 16.0f;
        b.groups.push_back({{-kWaterLegHalf, 0.0f, 0.0f}});
        b.groups[0].angle = 0.01f;
        b.groups[0].rate = 0.03f;
        for (size_t i = 0; i < n; ++i) // the +X legs' bottom lengths buckle
            if (b.rest[i].y < kWaterTankBottom / 6.0f && b.rest[i].x > 2.0f)
                cut.push_back(int(i));
        b.events.push_back({0.0f, HeroBakeEvent::Kind::Crack, {kWaterLegHalf, 2.0f, 0.0f}, 6.0f});
        b.events.push_back({0.3f, HeroBakeEvent::Kind::Groan, {0.0f, kWaterTankBottom, 0.0f}, 20.0f});
        break;
    }
    default: break;
    }
    const glm::mat4 identity(1.0f);
    for (int i : cut) // blown out: thrown clear in the direction of the fall
        b.release(size_t(i), identity, identity, dt,
                  glm::vec3(b.rng.range(3.0f, 9.0f), b.rng.range(1.0f, 5.0f), b.rng.range(-3.0f, 3.0f)), 4.0f);

    const int frames = int(tMax * fps) + 1;
    int frame = 0;
    float crush = 0.8f; // the rubble rising under a cooling tower
    float releasedMass = 0.0f, totalMass = 0.0f;
    for (float m : b.mass)
        totalMass += m;
    bool collapseSaid = false;
    float brokeAt = -1.0f; // a stack's top breaking free in the air
    std::vector<glm::mat4> prev(b.groups.size());
    for (size_t g = 0; g < b.groups.size(); ++g)
        prev[g] = b.frame(b.groups[g]);
    const int steps = int(tMax / dt);
    for (int s = 0; s <= steps; ++s) {
        b.t = float(s) * dt;
        // Record.
        if (b.t + 1e-4f >= float(frame) / fps && frame < frames) {
            for (size_t i = 0; i < n; ++i)
                b.tracks[i].push_back(b.pose(i));
            ++frame;
        }
        // Move the groups.
        for (size_t g = 0; g < b.groups.size(); ++g) {
            Bakery::Group& G = b.groups[g];
            prev[g] = b.frame(G);
            if (!G.active)
                continue;
            switch (k) {
            case HeroKind::CoolingTower: {
                // Sinks at ~0.7 g (the shell crushing under it soaks up the rest) and leans toward the cut.
                const float tt = std::max(0.0f, b.t - 0.25f);
                G.drop.y = -0.5f * 0.7f * kG * tt * tt;
                G.angle = std::min(0.16f, 0.5f * 0.05f * tt * tt);
                G.rate = tt < 2.5f ? 0.05f * tt : 0.0f;
                break;
            }
            case HeroKind::PlantStack:
            case HeroKind::Smokestack: {
                // A tall rod tipping on its foot: angular acceleration 3g/(2L) sin(theta).
                const float L = g == 0 ? (broken ? breakHeight : H) : H;
                G.rate += 1.5f * kG / L * std::sin(G.angle) * dt;
                G.angle += G.rate * dt;
                G.angle = std::min(G.angle, kPi * 0.5f);
                break;
            }
            case HeroKind::WaterTower: {
                // Top-heavy: the tank's weight about the far feet (a point mass at its height), the bent legs sagging.
                const float h = kWaterTankBottom + kWaterTankH * 0.5f;
                G.rate += kG / h * std::sin(G.angle + 0.15f) * dt;
                G.angle += G.rate * dt;
                G.angle = std::min(G.angle, kPi * 0.5f);
                G.drop.y = -std::min(3.0f, 2.0f * G.angle);
                break;
            }
            default: break;
            }
        }
        // A chimney breaks in the air: everything above the break flies free.
        if ((k == HeroKind::Smokestack || k == HeroKind::PlantStack) && !broken && b.groups[0].angle >= breakAngle) {
            broken = true;
            const glm::mat4 m = b.frame(b.groups[0]);
            glm::vec3 at(0.0f);
            for (size_t i = 0; i < n; ++i)
                if (b.group[i] == 0 && b.rest[i].y > breakHeight) {
                    b.release(i, m, prev[0], dt, glm::vec3(b.rng.range(-0.5f, 0.5f), b.rng.range(-0.5f, 0.5f), b.rng.range(-0.6f, 0.6f)), 0.3f);
                    releasedMass += b.mass[i]; // (it lands within a second or so)
                    at = glm::vec3(m * glm::vec4(0.0f, breakHeight, 0.0f, 1.0f));
                }
            b.events.push_back({b.t, HeroBakeEvent::Kind::Crack, at, 12.0f});
            brokeAt = b.t;
        }
        // Release what meets the ground (or the rubble).
        int movingInGroups = 0;
        for (size_t g = 0; g < b.groups.size(); ++g) {
            const glm::mat4 m = b.frame(b.groups[g]);
            for (size_t i = 0; i < n; ++i) {
                if (b.group[i] != int(g))
                    continue;
                const glm::vec3 p = glm::vec3(m * glm::vec4(b.rest[i], 1.0f));
                const float low = p.y + b.minY[i];
                float limit = 0.25f;
                glm::vec3 kick(0.0f);
                float spin = 0.6f;
                if (k == HeroKind::CoolingTower) {
                    limit = crush;
                    const glm::vec2 out = glm::normalize(glm::vec2(p.x, p.z) + glm::vec2(1e-3f));
                    kick = glm::vec3(out.x, 0.0f, out.y) * b.rng.range(1.0f, 5.0f) + glm::vec3(0.0f, b.rng.range(0.0f, 2.0f), 0.0f);
                    spin = 1.5f;
                    // The shell tears ahead of the front now and then: panels peel off a little above it.
                    if (b.t > 2.0f && low < crush + 14.0f && b.rng.next() < 0.004f)
                        limit = 1e9f;
                } else if (k == HeroKind::WaterTower && b.rest[i].y > kWaterTankBottom - 2.5f) {
                    // The tank bursts where it lands: plates thrown out with the water.
                    const glm::vec3 d = glm::normalize(p - glm::vec3(m * glm::vec4(0.0f, kWaterTankBottom + kWaterTankH * 0.5f, 0.0f, 1.0f)));
                    kick = d * b.rng.range(2.0f, 6.0f);
                    spin = 2.0f;
                }
                if (low < limit) {
                    b.release(i, m, prev[g], dt, kick, spin);
                    releasedMass += b.mass[i];
                    b.land(p, b.mass[i]);
                    if (k == HeroKind::WaterTower && b.rest[i].y > kWaterTankBottom && b.events.back().kind != HeroBakeEvent::Kind::Splash)
                        b.events.push_back({b.t, HeroBakeEvent::Kind::Splash, glm::vec3(p.x, 0.0f, p.z), 16.0f});
                } else {
                    ++movingInGroups;
                }
            }
            if (movingInGroups == 0)
                b.groups[g].active = false;
        }
        if (k == HeroKind::CoolingTower)
            crush = 0.8f + 9.0f * releasedMass / totalMass; // the pile under it
        if (!collapseSaid && releasedMass > totalMass * 0.25f && (brokeAt < 0.0f || b.t > brokeAt + 1.2f)) {
            collapseSaid = true;
            b.events.push_back({b.t, HeroBakeEvent::Kind::Collapse, {k == HeroKind::CoolingTower ? 0.0f : H * 0.5f, 0.0f, 0.0f},
                                k == HeroKind::CoolingTower ? 2.0f * kTowerBaseR : H * 0.6f});
        }
        b.flushLand(dt);
        b.world.step(dt);
    }
    b.flushLand(dt, true);

    HeroBake out;
    out.fps = fps;
    out.frames = frame;
    out.pieces.resize(n);
    for (size_t i = 0; i < n; ++i) {
        HeroPiece& p = out.pieces[i];
        for (const Face& f : b.cells[i].faces) {
            Face local;
            for (const glm::vec3& v : f.points)
                local.points.push_back(v - b.rest[i]);
            p.faces.push_back(std::move(local));
        }
        p.colour = model.colours[i];
        p.mat = model.mats[i];
        p.mass = b.mass[i];
        // Trim each track once the piece has stopped for good (within 1 cm and a degree of where it ends).
        std::vector<HeroKey>& t = b.tracks[i];
        size_t last = t.size();
        while (last > 1) {
            const HeroKey& a = t[last - 2];
            const HeroKey& z = t.back();
            if (glm::length(a.position - z.position) > 0.01f || std::abs(glm::dot(a.rotation, z.rotation)) < 0.99996f)
                break;
            --last;
        }
        t.resize(last);
        out.tracks.push_back(t);
    }
    std::sort(b.events.begin(), b.events.end(), [](const HeroBakeEvent& a, const HeroBakeEvent& c) { return a.time < c.time; });
    out.events = b.events;
    if (log) {
        size_t keys = 0;
        float settled = 0.0f;
        for (const auto& t : out.tracks) {
            keys += t.size();
            settled = std::max(settled, float(t.size()) / fps);
        }
        char line[200];
        std::snprintf(line, sizeof line, "%s: %zu pieces, %zu keys, %zu events, all at rest after %.1f s (baked in %.1f s)", heroName(k), n, keys,
                      out.events.size(), settled,
                      std::chrono::duration<float>(std::chrono::steady_clock::now() - started).count());
        *log = line;
    }
    return out;
}

// ---- Intact (for the kinds the game draws itself) ---------------------------------

HeroSkin heroSkin(StructMat mat, const glm::vec3& colour)
{
    HeroSkin s;
    const Surfaces& tex = surfaces();
    switch (mat) {
    case StructMat::Brick:
        s.texture = tex.brickFactory;
        // Painted bands (the white and red at the top) stay flat colour.
        if (glm::distance(colour, kChimneyBrick) < 0.12f)
            s.tint = glm::clamp(colour / kChimneyBrick, 0.7f, 1.2f);
        else
            s.texture = -1, s.tint = colour;
        break;
    case StructMat::Roof: // the water tower's steel
        s.texture = tex.metal;
        s.tint = colour * 1.6f;
        s.material = Material::Metal;
        break;
    default:
        s.texture = tex.concreteWall;
        s.tint = colour * glm::vec3(0.94f, 0.96f, 1.0f); // the photo runs warm: cool it to the plant's grey
        break;
    }
    return s;
}

void buildHeroIntact(redline::MeshBuilder& mb, HeroKind k)
{
    const HeroModel m = heroModel(k);
    for (size_t i = 0; i < m.cells.size(); ++i) {
        const HeroSkin skin = heroSkin(m.mats[i], m.colours[i]);
        mb.texture = skin.texture;
        for (const Face& f : m.cells[i].faces) {
            if (f.points.size() < 3)
                continue;
            for (size_t v = 1; v + 1 < f.points.size(); ++v)
                mb.triangle(f.points[0], f.points[v], f.points[v + 1], skin.tint, skin.material);
        }
    }
    mb.texture = -1;
    if (k == HeroKind::Smokestack || k == HeroKind::WaterTower) // a red aviation light on top
        mb.ellipsoid({0.0f, heroHeight(k) + 0.3f, 0.0f}, glm::vec3(0.3f), {1.0f, 0.1f, 0.05f}, Material::Emissive, 8, 6);
}

void heroColliders(HeroKind k, std::vector<std::pair<glm::vec3, glm::vec3>>& out)
{
    switch (k) {
    case HeroKind::Smokestack:
        out.push_back({{0.0f, kChimneyH * 0.5f, 0.0f}, {kChimneyBaseR * 0.85f, kChimneyH * 0.5f, kChimneyBaseR * 0.85f}});
        break;
    case HeroKind::WaterTower:
        for (int c = 0; c < 4; ++c) {
            const float x = (c & 1) ? kWaterLegHalf - 0.6f : -kWaterLegHalf + 0.6f, z = (c & 2) ? kWaterLegHalf - 0.6f : -kWaterLegHalf + 0.6f;
            out.push_back({{x, kWaterTankBottom * 0.5f, z}, {0.4f, kWaterTankBottom * 0.5f, 0.4f}});
        }
        out.push_back({{0.0f, kWaterTankBottom * 0.5f, 0.0f}, {0.5f, kWaterTankBottom * 0.5f, 0.5f}});
        out.push_back({{0.0f, kWaterTankBottom + kWaterTankH * 0.5f, 0.0f}, {kWaterTankR * 0.85f, kWaterTankH * 0.5f + 1.0f, kWaterTankR * 0.85f}});
        break;
    default: break;
    }
}

} // namespace sandbox::destruction
