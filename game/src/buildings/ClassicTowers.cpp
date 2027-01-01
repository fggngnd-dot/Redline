#include "buildings/ClassicTowers.h"

#include "Surfaces.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <memory>
#include <mutex>
#include <tuple>
#include <redline/MeshBuilder.h>

namespace sandbox::buildings {

namespace {

using redline::Bounds;
using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;

constexpr float kPi = 3.14159265f;
constexpr float kSlab = 0.35f;
// The lift core (local to the core's middle): cars side by side, doors to the south (+Z).
constexpr float kCabHalfDepth = 1.3f;      // TowerLayout cabDepth 2.6
constexpr float kLandingFront = 1.57f;     // the landing doors' plane (1.495) + half their depth
constexpr float kLandingBack = 1.42f;
constexpr float kHoleBack = -1.5f;
constexpr float kCoreWall = 0.2f;

// ---- The towers ----------------------------------------------------------------------

// Handcuff: 24 x 30 at the street tapering to 14.5 x 19 at the roof (344 m, 100 floors of 3.44).
constexpr float kHcH = 344.0f, kHcFloor = 3.44f;
const glm::vec2 kHcBase{24.0f, 30.0f}, kHcTop{14.5f, 19.0f};
glm::vec2 hcHalf(float y) { return glm::mix(kHcBase, kHcTop, std::clamp(y / kHcH, 0.0f, 1.0f)); }

Storey hcStorey(const char* label, float y0, float y1, Skin skin)
{
    Storey s;
    s.label = label;
    s.y0 = y0;
    s.y1 = y1;
    s.lo0 = -hcHalf(y0);
    s.hi0 = hcHalf(y0);
    s.lo1 = -hcHalf(y1);
    s.hi1 = hcHalf(y1);
    s.slabLo = s.lo0;
    s.slabHi = s.hi0;
    s.skin = skin;
    return s;
}

Storey boxStorey(const char* label, float y0, float y1, glm::vec2 lo, glm::vec2 hi, Skin skin)
{
    Storey s;
    s.label = label;
    s.y0 = y0;
    s.y1 = y1;
    s.lo0 = s.lo1 = s.slabLo = lo;
    s.hi0 = s.hi1 = s.slabHi = hi;
    s.skin = skin;
    return s;
}

ClassicSpec makeSpec(LandmarkId id)
{
    const Surfaces& sf = surfaces();
    ClassicSpec c;
    c.id = id;
    switch (id) {
    case LandmarkId::HandcuffTower: {
        c.bankName = "Handcuff express";
        c.cars = 2;
        c.core = {0.0f, 0.0f};
        c.motion.maxSpeed = 9.1f; // 1,800 ft a minute, as the real observatory cars
        c.motion.accel = 1.0f;
        c.motion.jerk = 1.2f;
        c.motion.dwell = 8.0f;
        Storey lobby = hcStorey("Lobby", 0.02f, 7.0f, Skin::Glass);
        lobby.doors = {{2, -6.0f, 2.4f, 3.0f}, {2, 0.0f, 2.4f, 3.0f}, {2, 6.0f, 2.4f, 3.0f}, {0, 0.0f, 2.4f, 3.0f}};
        lobby.floorTexture = sf.marble;
        lobby.floorTint = {0.78f, 0.74f, 0.68f}; // travertine
        lobby.light = {1.0f, 0.9f, 0.76f};
        Storey sky = hcStorey("44  Sky lobby and pool", 43.0f * kHcFloor, 43.0f * kHcFloor + 5.2f, Skin::Glass);
        sky.floorTexture = sf.floorTiles;
        sky.floorTint = {0.95f, 0.95f, 0.93f};
        sky.light = {0.92f, 0.96f, 1.0f};
        Storey obs = hcStorey("94  Handcuff 94", 93.0f * kHcFloor, 94.0f * kHcFloor, Skin::Glass);
        obs.floorTexture = sf.floorTiles;
        obs.floorTint = {0.42f, 0.42f, 0.44f};
        obs.light = {0.95f, 0.95f, 1.0f};
        obs.openFace = 1; // the Lean: three units on the east side (interiors/TheLean)
        obs.openSpan = {-4.65f, 4.65f};
        Storey food = hcStorey("95  The Sigh-nature Room", 94.0f * kHcFloor + kSlab, 94.0f * kHcFloor + kSlab + 6.5f, Skin::Glass);
        food.floorTexture = sf.wood;
        food.floorTint = {0.55f, 0.4f, 0.3f};
        food.light = {1.0f, 0.78f, 0.55f};
        c.storeys = {lobby, sky, obs, food};
        break;
    }
    case LandmarkId::TribulationTower: {
        c.bankName = "Tribulation lifts";
        c.cars = 2;
        c.core = {0.0f, 0.0f};
        c.motion.maxSpeed = 4.0f;
        Storey hall = boxStorey("Hall of Words", 0.02f, 7.4f, {-24.0f, -24.0f}, {24.0f, 24.0f}, Skin::Stone);
        hall.doors = {{2, -6.0f, 2.2f, 4.4f}, {2, 0.0f, 2.6f, 5.0f}, {2, 6.0f, 2.2f, 4.4f}};
        hall.floorTexture = sf.marble;
        hall.floorTint = {0.9f, 0.86f, 0.78f};
        hall.light = {1.0f, 0.86f, 0.66f};
        Storey news = boxStorey("3  Newsroom", 7.4f + kSlab, 11.9f, {-24.0f, -24.0f}, {24.0f, 24.0f}, Skin::Stone);
        news.floorTexture = sf.wood;
        news.floorTint = {0.5f, 0.42f, 0.34f};
        news.light = {0.96f, 0.98f, 1.0f};
        Storey lantern;
        lantern.label = "The Lantern  (club)";
        lantern.y0 = 112.0f;
        lantern.y1 = 118.5f;
        lantern.skin = Skin::Octagon;
        lantern.octR0 = 11.0f;
        lantern.octR1 = 11.0f - 2.0f * 6.5f / 20.0f;
        lantern.lo0 = lantern.lo1 = {-11.0f, -11.0f};
        lantern.hi0 = lantern.hi1 = {11.0f, 11.0f};
        lantern.slabLo = {-16.0f, -16.0f};
        lantern.slabHi = {16.0f, 16.0f};
        lantern.floorTexture = sf.wood;
        lantern.floorTint = {0.45f, 0.3f, 0.2f};
        lantern.light = {1.0f, 0.8f, 0.56f};
        c.storeys = {hall, news, lantern};
        break;
    }
    case LandmarkId::WrigglyBuilding: {
        c.bankName = "Wriggly lift";
        c.cars = 1;
        c.core = {0.0f, 11.0f};
        c.motion.maxSpeed = 3.5f;
        Storey lobby = boxStorey("Lobby", 0.02f, 6.0f, {-22.0f, -4.0f}, {22.0f, 24.0f}, Skin::Stone);
        lobby.doors = {{2, -4.5f, 2.2f, 3.4f}, {2, 4.5f, 2.2f, 3.4f}};
        lobby.floorTexture = sf.marble;
        lobby.floorTint = {1.0f, 0.98f, 0.94f};
        lobby.light = {1.0f, 0.95f, 0.86f};
        Storey agency = boxStorey("11  Gumshoe & Pratt", 40.0f, 43.6f, {-22.0f, -4.0f}, {22.0f, 24.0f}, Skin::Stone);
        agency.floorTexture = sf.wood;
        agency.floorTint = {0.62f, 0.52f, 0.42f};
        agency.light = {1.0f, 0.97f, 0.92f};
        Storey clock = boxStorey("The clock room", 82.0f, 99.5f, {-8.5f, 2.5f}, {8.5f, 19.5f}, Skin::Blind);
        clock.slabLo = {-12.0f, 2.0f};
        clock.slabHi = {12.0f, 20.0f};
        clock.floorTexture = sf.wood;
        clock.floorTint = {0.5f, 0.42f, 0.34f};
        clock.light = {1.0f, 0.93f, 0.78f};
        c.storeys = {lobby, agency, clock};
        break;
    }
    default: break;
    }
    return c;
}

glm::vec3 stoneOf(LandmarkId id)
{
    return id == LandmarkId::WrigglyBuilding ? glm::vec3(1.25f, 1.24f, 1.2f) : glm::vec3(1.55f, 1.5f, 1.4f);
}

struct Ctx {
    MeshBuilder& mb;
    glm::vec2 c;
    float k;
    glm::vec3 P(float x, float y, float z) const { return {c.x + x, k + y, c.y + z}; }
    void box(glm::vec3 lo, glm::vec3 hi, const glm::vec3& col, Material m, bool skipBottom = true) const
    {
        mb.box(P(std::min(lo.x, hi.x), std::min(lo.y, hi.y), std::min(lo.z, hi.z)),
               P(std::max(lo.x, hi.x), std::max(lo.y, hi.y), std::max(lo.z, hi.z)), col, m, skipBottom);
    }
};

void quadFacing(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, const glm::vec3& n, const glm::vec3& col, Material m)
{
    if (glm::dot(glm::cross(b - a, c - a), n) < 0.0f)
        std::swap(b, d);
    mb.quad(a, b, c, d, col, m);
}

// A flat rectangle minus the hole, as up to four rects (local).
template <typename F>
void aroundHole(glm::vec2 lo, glm::vec2 hi, glm::vec2 hlo, glm::vec2 hhi, bool hole, F&& emit)
{
    if (!hole || hhi.x <= lo.x || hlo.x >= hi.x || hhi.y <= lo.y || hlo.y >= hi.y) {
        emit(lo, hi);
        return;
    }
    if (hlo.y > lo.y)
        emit(lo, glm::vec2(hi.x, hlo.y));
    if (hhi.y < hi.y)
        emit(glm::vec2(lo.x, hhi.y), hi);
    if (hlo.x > lo.x)
        emit(glm::vec2(lo.x, hlo.y), glm::vec2(hlo.x, hhi.y));
    if (hhi.x < hi.x)
        emit(glm::vec2(hhi.x, hlo.y), glm::vec2(hi.x, hhi.y));
}

// The faces of a storey's skin: from corner a to corner b (local, at y0 and y1), outward normal.
struct Face {
    glm::vec2 a0, b0, a1, b1;
    glm::vec2 out;
    int index;
};

std::vector<Face> faces(const Storey& s)
{
    const glm::vec2 l0 = s.lo0, h0 = s.hi0, l1 = s.lo1, h1 = s.hi1;
    return {
        {{l0.x, l0.y}, {h0.x, l0.y}, {l1.x, l1.y}, {h1.x, l1.y}, {0, -1}, 0},
        {{h0.x, l0.y}, {h0.x, h0.y}, {h1.x, l1.y}, {h1.x, h1.y}, {1, 0}, 1},
        {{h0.x, h0.y}, {l0.x, h0.y}, {h1.x, h1.y}, {l1.x, h1.y}, {0, 1}, 2},
        {{l0.x, h0.y}, {l0.x, l0.y}, {l1.x, h1.y}, {l1.x, l1.y}, {-1, 0}, 3},
    };
}

// Where along a face (0..1) the doors are: their spans.
std::vector<glm::vec2> doorSpans(const Storey& s, const Face& f)
{
    std::vector<glm::vec2> out;
    const float len = glm::length(f.b0 - f.a0);
    for (const LobbyDoor& d : s.doors) {
        if (d.face != f.index)
            continue;
        // The face runs a -> b; 'along' is in local x (N/S) or z (E/W).
        const glm::vec2 dir = (f.b0 - f.a0) / len;
        const glm::vec2 mid = f.index == 0 || f.index == 2 ? glm::vec2(d.along, f.a0.y) : glm::vec2(f.a0.x, d.along);
        const float t = glm::dot(mid - f.a0, dir);
        out.push_back({(t - d.width * 0.5f) / len, (t + d.width * 0.5f) / len});
    }
    return out;
}

const LobbyDoor* doorAt(const Storey& s, const Face& f, float t)
{
    const auto spans = doorSpans(s, f);
    for (size_t i = 0, j = 0; i < s.doors.size(); ++i)
        if (s.doors[i].face == f.index) {
            if (t >= spans[j].x && t <= spans[j].y)
                return &s.doors[i];
            ++j;
        }
    return nullptr;
}

// ---- The storeys ----------------------------------------------------------------------

struct Builder {
    const ClassicSpec& spec;
    Ctx c;
    MeshBuilder* glass = nullptr;          // see-through glass (classicGlass)
    std::vector<Bounds>* solids = nullptr; // glass you can't walk through (classicColliders)
    bool structure = true;                 // the chunk geometry (false: only glass/solids)

    glm::vec2 holeLo() const { return spec.core + glm::vec2(-float(spec.cars) * spec.carPitch * 0.5f - 0.05f, kHoleBack); }
    glm::vec2 holeHi() const { return spec.core + glm::vec2(float(spec.cars) * spec.carPitch * 0.5f + 0.05f, kLandingBack); }

    void solid(glm::vec3 lo, glm::vec3 hi)
    {
        if (!solids)
            return;
        Bounds b;
        b.include(c.P(lo.x, lo.y, lo.z));
        b.include(c.P(hi.x, hi.y, hi.z));
        solids->push_back(b);
    }
    // A pane both ways, between local points a and b (bottom) up to height y1.
    void pane(glm::vec2 a, glm::vec2 b, float y0, float y1, glm::vec2 a1, glm::vec2 b1, const glm::vec3& tint)
    {
        if (glass) {
            const glm::vec3 p0 = c.P(a.x, y0, a.y), p1 = c.P(b.x, y0, b.y), p2 = c.P(b1.x, y1, b1.y), p3 = c.P(a1.x, y1, a1.y);
            const glm::vec2 d = glm::normalize(b - a);
            const glm::vec3 n{d.y, 0.0f, -d.x};
            quadFacing(*glass, p0, p1, p2, p3, n, tint, Material::Glass);
            quadFacing(*glass, p0, p1, p2, p3, -n, tint, Material::Glass);
        }
        // Collision: thin boxes along it (a diagonal side as a run of short ones).
        const float len = glm::length(b - a);
        const int n = std::max(1, int(std::ceil(len / (std::abs(b.x - a.x) > 0.05f && std::abs(b.y - a.y) > 0.05f ? 0.6f : 1e9f))));
        for (int i = 0; i < n; ++i) {
            const glm::vec2 q0 = glm::mix(a, b, float(i) / float(n)), q1 = glm::mix(a, b, float(i + 1) / float(n));
            solid({std::min(q0.x, q1.x) - 0.08f, y0, std::min(q0.y, q1.y) - 0.08f}, {std::max(q0.x, q1.x) + 0.08f, y1, std::max(q0.y, q1.y) + 0.08f});
        }
    }

    void floorAndCeiling(const Storey& s, bool holeBelow, bool holeAbove, bool topStorey)
    {
        if (!structure)
            return;
        const Surfaces& sf = surfaces();
        const glm::vec2 hlo = holeLo(), hhi = holeHi();
        const glm::vec3 slabCol{0.55f, 0.55f, 0.56f};
        // The slab under the floor (the street level one is the plaza: just the finish).
        aroundHole(s.slabLo, s.slabHi, hlo, hhi, holeBelow, [&](glm::vec2 lo, glm::vec2 hi) {
            if (s.y0 > 0.5f)
                c.box({lo.x, s.y0 - kSlab, lo.y}, {hi.x, s.y0 - 0.01f, hi.y}, slabCol, Material::Concrete, false);
        });
        // The floor's finish over the skin's footprint (or the octagon's square).
        const glm::vec2 flo = s.skin == Skin::Octagon ? glm::vec2(-s.octR0) : glm::max(s.lo0, s.lo1);
        const glm::vec2 fhi = s.skin == Skin::Octagon ? glm::vec2(s.octR0) : glm::min(s.hi0, s.hi1);
        c.mb.texture = s.floorTexture;
        aroundHole(flo, fhi, hlo, hhi, holeBelow, [&](glm::vec2 lo, glm::vec2 hi) {
            c.mb.quadXZ(c.c.x + lo.x, c.c.y + lo.y, c.c.x + hi.x, c.c.y + hi.y, c.k + s.y0, s.floorTint, Material::Interior);
        });
        c.mb.texture = -1;
        // The ceiling: a slab over it, its underside plastered.
        if (s.skin == Skin::Octagon) {
            // The lantern's ceiling: an octagon fan, painted midnight blue with a gilt rim.
            const float r = s.octR1;
            const glm::vec3 mid = c.P(0.0f, s.y1, 0.0f);
            for (int i = 0; i < 8; ++i) {
                const float a0 = float(i) * kPi / 4.0f, a1 = float(i + 1) * kPi / 4.0f;
                const glm::vec3 p0 = c.P(std::cos(a0) * r, s.y1, std::sin(a0) * r), p1 = c.P(std::cos(a1) * r, s.y1, std::sin(a1) * r);
                // Painted midnight blue with gilt stars underneath; plain stone on top.
                c.mb.triangle(mid, p0, p1, glm::vec3(0.07f, 0.09f, 0.22f), Material::Interior);
                c.mb.triangle(mid, p1, p0, glm::vec3(0.5f), Material::Plain);
                for (int st = 0; st < 5; ++st) {
                    const float f = 0.2f + 0.15f * float(st), g = 0.25f + 0.1f * float((st * 3) % 5);
                    const glm::vec3 q = mid + (p0 - mid) * f * (1.0f - g) + (p1 - mid) * f * g - glm::vec3(0.0f, 0.01f, 0.0f);
                    const glm::vec3 e0 = glm::normalize(p0 - mid) * 0.09f, e1 = glm::normalize(p1 - mid) * 0.09f;
                    c.mb.triangle(q, q + e0, q + e1, glm::vec3(1.0f, 0.8f, 0.4f), Material::Emissive);
                    c.mb.triangle(q, q + e1, q + e0, glm::vec3(1.0f, 0.8f, 0.4f), Material::Emissive);
                }
            }
            return;
        }
        const glm::vec2 clo = glm::min(s.lo1, s.lo0), chi = glm::max(s.hi1, s.hi0);
        aroundHole(clo, chi, hlo, hhi, holeAbove, [&](glm::vec2 lo, glm::vec2 hi) {
            c.box({lo.x, s.y1, lo.y}, {hi.x, s.y1 + kSlab, hi.y}, slabCol, Material::Concrete, false);
        });
        c.mb.texture = sf.plaster;
        aroundHole(glm::max(s.lo0, s.lo1), glm::min(s.hi0, s.hi1), hlo, hhi, holeAbove, [&](glm::vec2 lo, glm::vec2 hi) {
            const float y = s.y1 - 0.005f;
            quadFacing(c.mb, c.P(lo.x, y, lo.y), c.P(hi.x, y, lo.y), c.P(hi.x, y, hi.y), c.P(lo.x, y, hi.y), {0, -1, 0},
                       glm::vec3(1.15f), Material::Interior);
        });
        c.mb.texture = -1;
        (void)topStorey;
    }

    void glassSkin(const Storey& s)
    {
        const glm::vec3 mullion{0.08f, 0.085f, 0.09f};
        const glm::vec3 tint{0.36f, 0.38f, 0.4f};
        for (const Face& f : faces(s)) {
            const float len = glm::length(f.b0 - f.a0);
            const int bays = std::max(1, int(std::round(len / 1.55f)));
            for (int i = 0; i < bays; ++i) {
                const float t0 = float(i) / float(bays), t1 = float(i + 1) / float(bays), tm = (t0 + t1) * 0.5f;
                const glm::vec2 a = glm::mix(f.a0, f.b0, t0), b = glm::mix(f.a0, f.b0, t1);
                const glm::vec2 a1 = glm::mix(f.a1, f.b1, t0), b1 = glm::mix(f.a1, f.b1, t1);
                const LobbyDoor* door = doorAt(s, f, tm);
                if (f.index == s.openFace) {
                    // The Lean's units fill the span: glass only either side of it, a mullion at each end.
                    auto alongOf = [&](glm::vec2 p) { return f.index == 0 || f.index == 2 ? p.x : p.y; };
                    const float pa = alongOf(a), pb = alongOf(b);
                    const float lo = std::min(pa, pb), hi = std::max(pa, pb);
                    if (hi > s.openSpan.x && lo < s.openSpan.y) {
                        auto at = [&](float v, glm::vec2 p0, glm::vec2 p1) { return glm::mix(p0, p1, (v - pa) / (pb - pa)); };
                        if (lo < s.openSpan.x) {
                            const float v = s.openSpan.x;
                            pane(pa < pb ? a : at(v, a, b), pa < pb ? at(v, a, b) : b, s.y0, s.y1, pa < pb ? a1 : at(v, a1, b1),
                                 pa < pb ? at(v, a1, b1) : b1, tint);
                        }
                        if (hi > s.openSpan.y) {
                            const float v = s.openSpan.y;
                            pane(pa < pb ? at(v, a, b) : a, pa < pb ? b : at(v, a, b), s.y0, s.y1, pa < pb ? at(v, a1, b1) : a1,
                                 pa < pb ? b1 : at(v, a1, b1), tint);
                        }
                        if (structure)
                            for (float v : {s.openSpan.x, s.openSpan.y})
                                if (v > lo && v < hi) {
                                    const glm::vec2 m = at(v, a, b) - f.out * 0.06f;
                                    c.box({m.x - 0.06f, s.y0, m.y - 0.06f}, {m.x + 0.06f, s.y1, m.y + 0.06f}, mullion, Material::Metal);
                                }
                        continue;
                    }
                }
                // The mullion at the bay's start (inside face, so the X braces stay outside).
                if (structure) {
                    const glm::vec2 m = glm::mix(a, a1, 0.5f) - f.out * 0.06f;
                    c.box({m.x - 0.05f, s.y0, m.y - 0.05f}, {m.x + 0.05f, s.y1, m.y + 0.05f}, mullion, Material::Metal);
                }
                if (door) {
                    // An open doorway in the glass, a steel frame and the glass over it.
                    const float h = door->height;
                    const glm::vec2 ah = glm::mix(a, a1, h / (s.y1 - s.y0)), bh = glm::mix(b, b1, h / (s.y1 - s.y0));
                    pane(ah, bh, s.y0 + h, s.y1, a1, b1, tint);
                    if (structure) {
                        const glm::vec2 lo = glm::min(a, b) - glm::abs(f.out) * 0.12f, hi = glm::max(a, b) + glm::abs(f.out) * 0.12f;
                        c.box({lo.x, s.y0 + h - 0.12f, lo.y}, {hi.x, s.y0 + h, hi.y}, mullion, Material::Metal);
                        // A black canopy over the street doors.
                        if (s.y0 < 1.0f) {
                            const glm::vec2 o0 = glm::min(a, b + f.out * 2.2f), o1 = glm::max(a, b + f.out * 2.2f);
                            c.box({o0.x, s.y0 + h + 0.2f, o0.y}, {o1.x, s.y0 + h + 0.45f, o1.y}, glm::vec3(0.06f), Material::Metal, false);
                        }
                    }
                    continue;
                }
                pane(a, b, s.y0, s.y1, a1, b1, tint);
            }
            // Kick plate and head: dark steel strips inside the glass.
            if (structure) {
                const glm::vec2 lo = glm::min(f.a0, f.b0) - glm::abs(f.out) * 0.08f, hi = glm::max(f.a0, f.b0) + glm::abs(f.out) * 0.02f;
                const auto spans = doorSpans(s, f);
                if (spans.empty())
                    c.box({lo.x, s.y0, lo.y}, {hi.x, s.y0 + 0.1f, hi.y}, mullion, Material::Metal);
                const glm::vec2 l1 = glm::min(f.a1, f.b1) - glm::abs(f.out) * 0.08f, h1 = glm::max(f.a1, f.b1) + glm::abs(f.out) * 0.08f;
                c.box({l1.x, s.y1 - 0.12f, l1.y}, {h1.x, s.y1 + kSlab + 0.05f, h1.y}, mullion, Material::Metal, false);
                c.box({lo.x, s.y0 - kSlab - 0.05f, lo.y}, {hi.x, s.y0, hi.y}, mullion, Material::Metal, false);
            }
        }
    }

    void stoneSkin(const Storey& s)
    {
        const Surfaces& sf = surfaces();
        const glm::vec3 stone = stoneOf(spec.id);
        const glm::vec3 tint{0.62f, 0.66f, 0.66f};
        const float sill = s.y0 < 1.0f ? 0.6f : 0.85f, head = std::min(1.1f, (s.y1 - s.y0) * 0.22f);
        for (const Face& f : faces(s)) {
            const float len = glm::length(f.b0 - f.a0);
            const int bays = std::max(1, int(std::round(len / 4.5f)));
            const glm::vec2 dir = (f.b0 - f.a0) / len;
            for (int i = 0; i <= bays; ++i) {
                const float t = float(i) / float(bays);
                const glm::vec2 p = glm::mix(f.a0, f.b0, t);
                // The pier: 0.9 wide, from 0.45 inside the face to just outside it.
                if (structure) {
                    const glm::vec2 q0 = p - dir * 0.45f - f.out * 0.45f, q1 = p + dir * 0.45f + f.out * 0.12f;
                    c.mb.texture = sf.limestone;
                    c.box({std::min(q0.x, q1.x), s.y0 - kSlab, std::min(q0.y, q1.y)}, {std::max(q0.x, q1.x), s.y1 + kSlab, std::max(q0.y, q1.y)},
                          stone, Material::Plain, false);
                    c.mb.texture = -1;
                }
                if (i == bays)
                    break;
                const float t1 = float(i + 1) / float(bays), tm = (t + t1) * 0.5f;
                const glm::vec2 a = p + dir * 0.45f, b = glm::mix(f.a0, f.b0, t1) - dir * 0.45f;
                const LobbyDoor* door = doorAt(s, f, tm);
                const float top = door ? s.y0 + door->height : s.y1 - head;
                if (structure) {
                    c.mb.texture = sf.limestone;
                    // Sill wall (none under a door), the head over the window or the portal.
                    const glm::vec2 w0 = glm::min(a, b) - glm::abs(f.out) * 0.4f, w1 = glm::max(a, b);
                    if (!door)
                        c.box({w0.x, s.y0 - kSlab, w0.y}, {w1.x, s.y0 + sill, w1.y}, stone, Material::Plain, false);
                    c.box({w0.x, top, w0.y}, {w1.x, s.y1 + kSlab, w1.y}, stone, Material::Plain, false);
                    c.mb.texture = -1;
                    if (door) {
                        // A gothic portal: a pointed hood over the opening, carved trim either side.
                        const glm::vec2 m = (a + b) * 0.5f + f.out * 0.1f;
                        const float half = glm::length(b - a) * 0.5f;
                        const glm::vec3 L = c.P(m.x - dir.x * half, top, m.y - dir.y * half), R = c.P(m.x + dir.x * half, top, m.y + dir.y * half);
                        const glm::vec3 apex = c.P(m.x, top + half * 1.1f, m.y);
                        const glm::vec3 n{f.out.x, 0.0f, f.out.y};
                        c.mb.triangle(L, R, apex, stone * 0.92f, Material::Plain);
                        if (glm::dot(glm::cross(R - L, apex - L), n) < 0.0f)
                            c.mb.triangle(R, L, apex, stone * 0.92f, Material::Plain);
                    }
                }
                const float bottom = door ? top : s.y0 + sill;
                if (door)
                    pane(a, b, top, s.y1 - head > top ? s.y1 - head : top, a, b, tint); // the transom over the doors
                else
                    pane(a - f.out * 0.2f, b - f.out * 0.2f, bottom, top, a - f.out * 0.2f, b - f.out * 0.2f, tint);
            }
        }
    }

    void blindSkin(const Storey& s)
    {
        if (!structure)
            return;
        const Surfaces& sf = surfaces();
        // Walls 0.3 thick inside the stage's face; plaster inside.
        for (const Face& f : faces(s)) {
            const glm::vec2 lo = glm::min(f.a0, f.b0) - glm::max(f.out, glm::vec2(0.0f)) * 0.3f + glm::max(-f.out, glm::vec2(0.0f)) * 0.0f;
            const glm::vec2 hi = glm::max(f.a0, f.b0) + glm::max(-f.out, glm::vec2(0.0f)) * 0.3f;
            c.mb.texture = sf.plaster;
            c.box({lo.x, s.y0 - kSlab, lo.y}, {hi.x, s.y1 + kSlab, hi.y}, glm::vec3(0.92f, 0.9f, 0.86f), Material::Interior, false);
            c.mb.texture = -1;
        }
    }

    void octagonSkin(const Storey& s)
    {
        const Surfaces& sf = surfaces();
        const glm::vec3 stone = stoneOf(spec.id);
        const glm::vec3 tint{0.7f, 0.62f, 0.46f}; // old amber leaded glass
        auto at = [&](int i, float y) {
            const float r = glm::mix(s.octR0, s.octR1, (y - s.y0) / (s.y1 - s.y0));
            const float a = float(i) * kPi / 4.0f;
            return glm::vec2(std::cos(a) * r, std::sin(a) * r);
        };
        for (int i = 0; i < 8; ++i) {
            const glm::vec2 a0 = at(i, s.y0), b0 = at(i + 1, s.y0), a1 = at(i, s.y1), b1 = at(i + 1, s.y1);
            const glm::vec2 mid = (a0 + b0) * 0.5f;
            const glm::vec2 out = glm::normalize(mid);
            const glm::vec3 n{out.x, 0.0f, out.y};
            if (structure) {
                // The corner shaft, then the sill and the head between them (two faces each).
                c.mb.texture = sf.limestone;
                const glm::vec2 k0 = a0 * 0.97f;
                c.mb.cylinder(c.P(k0.x, s.y0, k0.y), 0.55f, s.y1 - s.y0, stone, Material::Plain, 8, false, false);
                const float sill = 0.9f, headY = s.y1 - 1.6f;
                auto wall = [&](float y0, float y1) {
                    const glm::vec2 p = glm::mix(a0, a1, (y0 - s.y0) / (s.y1 - s.y0)), q = glm::mix(b0, b1, (y0 - s.y0) / (s.y1 - s.y0));
                    const glm::vec2 p1 = glm::mix(a0, a1, (y1 - s.y0) / (s.y1 - s.y0)), q1 = glm::mix(b0, b1, (y1 - s.y0) / (s.y1 - s.y0));
                    for (float side : {1.0f, -1.0f}) {
                        const glm::vec2 o = side > 0 ? out * 0.02f : -out * 0.3f;
                        quadFacing(c.mb, c.P(p.x + o.x, y0, p.y + o.y), c.P(q.x + o.x, y0, q.y + o.y), c.P(q1.x + o.x, y1, q1.y + o.y),
                                   c.P(p1.x + o.x, y1, p1.y + o.y), n * side, stone, side > 0 ? Material::Plain : Material::Interior);
                    }
                    solid({std::min(p.x, q.x) - 0.15f, y0, std::min(p.y, q.y) - 0.15f}, {std::max(p.x, q.x) + 0.15f, y1, std::max(p.y, q.y) + 0.15f});
                };
                wall(s.y0, s.y0 + sill);
                wall(headY, s.y1);
                c.mb.texture = -1;
                // The lancet: a pointed stone tympanum over the window, inside and out.
                const glm::vec2 l = glm::mix(a0, a1, (headY - s.y0) / (s.y1 - s.y0)), r = glm::mix(b0, b1, (headY - s.y0) / (s.y1 - s.y0));
                const glm::vec2 lm = glm::mix(l, r, 0.2f), rm = glm::mix(l, r, 0.8f), top = (l + r) * 0.5f;
                for (float side : {1.0f, -1.0f}) {
                    const glm::vec2 o = side > 0 ? out * 0.05f : -out * 0.33f;
                    const glm::vec3 A = c.P(l.x + o.x, headY, l.y + o.y), B = c.P(lm.x + o.x, headY, lm.y + o.y);
                    const glm::vec3 C = c.P(top.x + o.x, headY - 0.1f, top.y + o.y);
                    (void)C;
                    const glm::vec3 D = c.P(rm.x + o.x, headY, rm.y + o.y), E = c.P(r.x + o.x, headY, r.y + o.y);
                    const glm::vec3 Lo = c.P(l.x + o.x, headY - 1.2f, l.y + o.y), Ro = c.P(r.x + o.x, headY - 1.2f, r.y + o.y);
                    const glm::vec3 apex = c.P(top.x + o.x, headY, top.y + o.y);
                    // Two spandrels either side of the pointed arch.
                    for (auto [p0, p1, p2] : {std::tuple{A, Lo, B}, std::tuple{E, D, Ro}}) {
                        glm::vec3 q0 = p0, q1 = p1, q2 = p2;
                        (void)apex;
                        if (glm::dot(glm::cross(q1 - q0, q2 - q0), n * side) < 0.0f)
                            std::swap(q1, q2);
                        c.mb.triangle(q0, q1, q2, stone, side > 0 ? Material::Plain : Material::Interior);
                    }
                }
            }
            pane(a0 * 0.985f, b0 * 0.985f, s.y0 + 0.9f, s.y1 - 1.6f, glm::mix(a0, a1, (s.y1 - 1.6f - s.y0) / (s.y1 - s.y0)) * 0.985f,
                 glm::mix(b0, b1, (s.y1 - 1.6f - s.y0) / (s.y1 - s.y0)) * 0.985f, tint);
        }
    }

    // The lift core inside a storey: walls round the shafts, the doors' openings, call
    // buttons and the floor sign over each door.
    void core(const Storey& s)
    {
        if (!structure)
            return;
        const Surfaces& sf = surfaces();
        const glm::vec2 hlo = holeLo(), hhi = holeHi();
        const float y0 = s.y0, y1 = s.skin == Skin::Octagon ? s.y0 + 4.2f : s.skin == Skin::Blind ? s.y0 + 3.2f : s.y1;
        int tex = sf.marble;
        glm::vec3 col{0.86f, 0.84f, 0.8f};
        if (spec.id == LandmarkId::HandcuffTower) {
            tex = -1;
            col = {0.12f, 0.12f, 0.13f}; // black granite and steel, as the tower
        } else if (s.skin == Skin::Octagon || s.skin == Skin::Blind) {
            tex = sf.wood;
            col = {0.42f, 0.28f, 0.18f};
        }
        c.mb.texture = tex;
        const float w = kCoreWall;
        c.box({hlo.x - w, y0, hlo.y - w}, {hhi.x + w, y1, hlo.y}, col, Material::Interior);          // back
        c.box({hlo.x - w, y0, hlo.y}, {hlo.x, y1, kLandingFront + spec.core.y}, col, Material::Interior); // sides
        c.box({hhi.x, y0, hlo.y}, {hhi.x + w, y1, kLandingFront + spec.core.y}, col, Material::Interior);
        // The front: piers between the doors, a lintel over them.
        const float z0 = spec.core.y + kLandingBack, z1 = spec.core.y + kLandingFront;
        float x = hlo.x;
        for (int car = 0; car < spec.cars; ++car) {
            const float cx = spec.core.x + (float(car) - float(spec.cars - 1) * 0.5f) * spec.carPitch;
            c.box({x, y0, z0}, {cx - 0.7f, y1, z1}, col, Material::Interior);
            x = cx + 0.7f;
            c.box({cx - 0.7f, y0 + 2.4f, z0}, {cx + 0.7f, y1, z1}, col, Material::Interior);
        }
        c.box({x, y0, z0}, {hhi.x, y1, z1}, col, Material::Interior);
        c.mb.texture = -1;
        if (s.skin == Skin::Octagon) {
            // The lantern's core stops at the panelling; a wood cap closes it.
            c.box({hlo.x - w, y1, hlo.y - w}, {hhi.x + w, y1 + 0.2f, z1}, col, Material::Interior, false);
        }
        // Frames, the call buttons, the floor sign.
        const glm::vec3 brass{0.86f, 0.66f, 0.3f}, steel{0.6f, 0.6f, 0.6f};
        const glm::vec3 trim = spec.id == LandmarkId::HandcuffTower ? steel : brass;
        for (int car = 0; car < spec.cars; ++car) {
            const float cx = spec.core.x + (float(car) - float(spec.cars - 1) * 0.5f) * spec.carPitch;
            c.box({cx - 0.82f, y0, z1}, {cx - 0.7f, y0 + 2.52f, z1 + 0.04f}, trim, Material::Metal);
            c.box({cx + 0.7f, y0, z1}, {cx + 0.82f, y0 + 2.52f, z1 + 0.04f}, trim, Material::Metal);
            c.box({cx - 0.82f, y0 + 2.4f, z1}, {cx + 0.82f, y0 + 2.52f, z1 + 0.04f}, trim, Material::Metal);
            c.box({cx - 0.3f, y0 + 2.62f, z1}, {cx + 0.3f, y0 + 2.8f, z1 + 0.02f}, glm::vec3(1.0f, 0.55f, 0.15f), Material::Emissive);
        }
        c.box({x - 0.25f, y0 + 1.0f, z1}, {x - 0.13f, y0 + 1.25f, z1 + 0.03f}, glm::vec3(0.9f, 0.85f, 0.6f), Material::Emissive);
    }

    // A counter: a solid body and a top (local, on a storey's floor).
    void counter(const Storey& s, glm::vec2 lo, glm::vec2 hi, float h, const glm::vec3& body, const glm::vec3& top, int tex = -1)
    {
        if (!structure)
            return;
        c.mb.texture = tex;
        c.box({lo.x, s.y0, lo.y}, {hi.x, s.y0 + h - 0.05f, hi.y}, body, Material::Interior);
        c.mb.texture = -1;
        c.box({lo.x - 0.04f, s.y0 + h - 0.05f, lo.y - 0.04f}, {hi.x + 0.04f, s.y0 + h, hi.y + 0.04f}, top, Material::Interior);
    }

    // What each storey has built in: desks and bars, the pool, the clockwork.
    void extras(size_t i, const Storey& s)
    {
        const Surfaces& sf = surfaces();
        const glm::vec3 granite{0.1f, 0.1f, 0.11f}, walnut{0.28f, 0.17f, 0.1f}, brass{0.86f, 0.66f, 0.3f}, white{0.92f, 0.91f, 0.88f};
        switch (spec.id) {
        case LandmarkId::HandcuffTower:
            if (i == 0) {
                counter(s, {-15.0f, 16.0f}, {-9.0f, 17.1f}, 1.1f, granite, glm::vec3(0.6f)); // security
                counter(s, {9.0f, 16.0f}, {16.0f, 17.1f}, 1.1f, granite, glm::vec3(0.42f, 0.05f, 0.04f)); // Handcuff 94 tickets
            } else if (i == 1) {
                // The pool: a 25 m lap pool, a tiled rim you sit on, water to the knee.
                const float x0 = -15.6f, x1 = -5.4f, z0 = -16.6f, z1 = 9.6f, rim = 0.45f;
                if (structure) {
                    c.mb.texture = sf.floorTiles;
                    c.box({x0, s.y0, z0}, {x1, s.y0 + rim, z0 + 0.6f}, white, Material::Interior);
                    c.box({x0, s.y0, z1 - 0.6f}, {x1, s.y0 + rim, z1}, white, Material::Interior);
                    c.box({x0, s.y0, z0}, {x0 + 0.6f, s.y0 + rim, z1}, white, Material::Interior);
                    c.box({x1 - 0.6f, s.y0, z0}, {x1, s.y0 + rim, z1}, white, Material::Interior);
                    c.mb.quadXZ(c.c.x + x0 + 0.6f, c.c.y + z0 + 0.6f, c.c.x + x1 - 0.6f, c.c.y + z1 - 0.6f, c.k + s.y0 + 0.012f,
                                glm::vec3(0.3f, 0.62f, 0.8f), Material::Interior);
                    c.mb.texture = -1;
                    // Lane ropes' anchors and the black lane lines on the bottom.
                    for (int l = 1; l < 4; ++l) {
                        const float x = glm::mix(x0 + 0.6f, x1 - 0.6f, float(l) / 4.0f);
                        c.mb.quadXZ(c.c.x + x - 0.1f, c.c.y + z0 + 1.6f, c.c.x + x + 0.1f, c.c.y + z1 - 1.6f, c.k + s.y0 + 0.016f,
                                    glm::vec3(0.05f, 0.08f, 0.15f), Material::Interior);
                    }
                }
                if (glass) {
                    const float y = c.k + s.y0 + rim - 0.08f;
                    const glm::vec3 a = c.P(x0 + 0.6f, 0, z0 + 0.6f), b = c.P(x1 - 0.6f, 0, z1 - 0.6f);
                    for (float up : {1.0f, -1.0f})
                        quadFacing(*glass, {a.x, y, a.z}, {b.x, y, a.z}, {b.x, y, b.z}, {a.x, y, b.z}, {0, up, 0},
                                   glm::vec3(0.35f, 0.7f, 0.85f), Material::Glass);
                }
            } else if (i == 2) {
                counter(s, {-3.0f, -6.4f}, {3.0f, -5.6f}, 1.05f, glm::vec3(0.2f), glm::vec3(0.9f)); // the cafe
            } else if (i == 3) {
                counter(s, {-4.6f, -4.4f}, {4.6f, -3.5f}, 1.1f, walnut, brass, sf.wood); // the bar
            }
            break;
        case LandmarkId::TribulationTower:
            if (i == 0) {
                counter(s, {-4.0f, 8.0f}, {4.0f, 9.0f}, 1.1f, walnut, glm::vec3(0.25f, 0.2f, 0.16f), sf.wood); // the front desk
                counter(s, {14.0f, 16.0f}, {18.0f, 16.9f}, 1.0f, glm::vec3(0.15f, 0.25f, 0.18f), glm::vec3(0.7f)); // the newsstand
            }
            break;
        case LandmarkId::WrigglyBuilding:
            if (i == 0) {
                counter(s, {-3.2f, 17.0f}, {3.2f, 18.0f}, 1.1f, white, glm::vec3(0.12f), sf.marble);
            } else if (i == 2 && structure) {
                // The clock room: the core stops a storey up and carries the movement;
                // drive rods run out to the four dials, which glow through from outside.
                const glm::vec2 hlo = holeLo(), hhi = holeHi();
                const float top = s.y0 + 3.2f;
                c.box({hlo.x - kCoreWall, top, hlo.y - kCoreWall}, {hhi.x + kCoreWall, top + 0.25f, spec.core.y + kLandingFront}, walnut,
                      Material::Interior, false);
                const glm::vec3 iron{0.16f, 0.15f, 0.14f};
                // The movement's frame on the core's roof, up to the rods' height.
                for (float px : {-0.8f, 0.8f})
                    for (float pz : {-0.8f, 0.8f})
                        c.box({spec.core.x + px - 0.07f, top + 0.25f, spec.core.y + pz - 0.07f}, {spec.core.x + px + 0.07f, 91.4f, spec.core.y + pz + 0.07f},
                              iron, Material::Metal);
                for (float yy : {top + 0.9f, 89.0f, 91.3f})
                    c.box({spec.core.x - 0.87f, yy, spec.core.y - 0.87f}, {spec.core.x + 0.87f, yy + 0.1f, spec.core.y + 0.87f}, iron, Material::Metal);
                for (int g = 0; g < 4; ++g) {
                    const float y = top + 1.2f + float(g) * 1.3f;
                    c.mb.cylinder(c.P(spec.core.x + (g % 2 ? 0.95f : -0.95f), y, spec.core.y), 0.55f - 0.08f * float(g), 0.12f, brass,
                                  Material::Metal, 18);
                }
                c.mb.cylinder(c.P(spec.core.x, 91.4f, spec.core.y), 0.35f, 1.2f, brass, Material::Metal, 16);
                // Rods to the dials (centres at 92 m on each face).
                c.box({-8.2f, 91.94f, spec.core.y - 0.06f}, {8.2f, 92.06f, spec.core.y + 0.06f}, iron, Material::Metal);
                c.box({spec.core.x - 0.06f, 91.94f, 2.8f}, {spec.core.x + 0.06f, 92.06f, 19.2f}, iron, Material::Metal);
                // The dials from behind: frosted glass lit by day, hands seen backwards.
                const glm::vec3 dirs[4] = {{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {-1, 0, 0}};
                const glm::vec2 face[4] = {{0.0f, 2.5f + 0.31f}, {0.0f, 19.5f - 0.31f}, {8.5f - 0.31f, 11.0f}, {-8.5f + 0.31f, 11.0f}};
                for (int f = 0; f < 4; ++f) {
                    const glm::vec3 out = dirs[f];
                    const glm::vec3 centre = c.P(face[f].x, 92.0f, face[f].y);
                    const glm::vec3 right = glm::normalize(glm::cross(glm::vec3(0, 1, 0), -out));
                    const int seg = 32;
                    for (int k = 0; k < seg; ++k) {
                        const float a0 = 2.0f * kPi * float(k) / float(seg), a1 = 2.0f * kPi * float(k + 1) / float(seg);
                        const glm::vec3 p0 = centre + (right * std::cos(a0) + glm::vec3(0, std::sin(a0), 0)) * 5.0f;
                        const glm::vec3 p1 = centre + (right * std::cos(a1) + glm::vec3(0, std::sin(a1), 0)) * 5.0f;
                        glm::vec3 q1 = p0, q2 = p1;
                        if (glm::dot(glm::cross(q1 - centre, q2 - centre), -out) < 0.0f)
                            std::swap(q1, q2);
                        c.mb.triangle(centre, q1, q2, glm::vec3(0.5f, 0.48f, 0.42f), Material::Emissive);
                        // The iron ring round the dial.
                        const glm::vec3 r0 = centre + (right * std::cos(a0) + glm::vec3(0, std::sin(a0), 0)) * 5.25f - out * 0.02f;
                        const glm::vec3 r1 = centre + (right * std::cos(a1) + glm::vec3(0, std::sin(a1), 0)) * 5.25f - out * 0.02f;
                        const glm::vec3 m0 = p0 - out * 0.02f, m1 = p1 - out * 0.02f;
                        glm::vec3 a = m0, b = r0, cc = r1, dd = m1;
                        if (glm::dot(glm::cross(b - a, cc - a), -out) < 0.0f)
                            std::swap(b, dd);
                        c.mb.quad(a, b, cc, dd, iron, Material::Metal);
                    }
                    // Hands at ten past ten, from behind (mirrored), and the hour marks' shadows.
                    const glm::vec3 hc = centre - out * 0.05f;
                    for (const auto& [ang, len] : {std::pair{2.1f, 3.4f}, std::pair{0.6f, 4.3f}}) {
                        const glm::vec3 dir = -right * std::cos(ang) + glm::vec3(0, std::sin(ang), 0);
                        const glm::vec3 side = glm::cross(dir, out) * 0.18f;
                        glm::vec3 q[4] = {hc - side, hc + side, hc + side + dir * len, hc - side + dir * len};
                        if (glm::dot(glm::cross(q[1] - q[0], q[2] - q[0]), -out) < 0.0f)
                            std::swap(q[1], q[3]);
                        c.mb.quad(q[0], q[1], q[2], q[3], glm::vec3(0.04f), Material::Plain);
                    }
                    for (int m = 0; m < 12; ++m) {
                        const float a = 2.0f * kPi * float(m) / 12.0f;
                        const glm::vec3 p = centre + (right * std::cos(a) + glm::vec3(0, std::sin(a), 0)) * 4.4f - out * 0.03f;
                        const glm::vec3 u = (right * std::cos(a) + glm::vec3(0, std::sin(a), 0)) * 0.35f, v = glm::cross(u, out) * 0.25f;
                        glm::vec3 q[4] = {p - v, p + v, p + v + u, p - v + u};
                        if (glm::dot(glm::cross(q[1] - q[0], q[2] - q[0]), -out) < 0.0f)
                            std::swap(q[1], q[3]);
                        c.mb.quad(q[0], q[1], q[2], q[3], glm::vec3(0.08f), Material::Plain);
                    }
                }
                // A catwalk round the dials' height with a rail, reached by a steel stair.
                const glm::vec3 steel{0.3f, 0.3f, 0.32f};
                c.box({-8.2f, 88.5f, 2.8f}, {8.2f, 88.6f, 4.0f}, steel, Material::Metal, false);
                c.box({-8.2f, 88.5f, 18.0f}, {8.2f, 88.6f, 19.2f}, steel, Material::Metal, false);
                c.box({-8.2f, 88.5f, 4.0f}, {-7.0f, 88.6f, 18.0f}, steel, Material::Metal, false);
                c.box({7.0f, 88.5f, 4.0f}, {8.2f, 88.6f, 18.0f}, steel, Material::Metal, false);
                c.box({-7.0f, 89.5f, 17.96f}, {7.0f, 89.56f, 18.02f}, steel, Material::Metal);
                c.box({-7.04f, 89.5f, 4.0f}, {-6.98f, 89.56f, 18.0f}, steel, Material::Metal);
                c.box({6.98f, 89.5f, 4.0f}, {7.04f, 89.56f, 18.0f}, steel, Material::Metal);
                // The stair: 24 steel treads rising west to east along the north catwalk, from the floor up to it.
                const int steps = 24;
                for (int t = 0; t < steps; ++t) {
                    const float y = s.y0 + (88.6f - s.y0) * float(t + 1) / float(steps);
                    const float x = -6.8f + 0.3f + float(t) * 0.3f;
                    c.box({x - 0.3f, y - 0.06f, 4.05f}, {x, y, 5.05f}, steel, Material::Metal, false);
                }
            }
            break;
        default: break;
        }
    }

    void storeys()
    {
        const size_t n = spec.storeys.size();
        for (size_t i = 0; i < n; ++i) {
            const Storey& s = spec.storeys[i];
            floorAndCeiling(s, i > 0, i + 1 < n, i + 1 == n);
            switch (s.skin) {
            case Skin::Glass: glassSkin(s); break;
            case Skin::Stone: stoneSkin(s); break;
            case Skin::Blind: blindSkin(s); break;
            case Skin::Octagon: octagonSkin(s); break;
            }
            core(s);
            extras(i, s);
        }
    }
};

const ClassicSpec& specFor(LandmarkId id)
{
    static const ClassicSpec none;
    static std::mutex lock;
    static std::vector<std::unique_ptr<ClassicSpec>> specs;
    std::lock_guard<std::mutex> g(lock);
    for (auto& s : specs)
        if (s->id == id)
            return *s;
    if (!isClassicTower(id))
        return none;
    specs.push_back(std::make_unique<ClassicSpec>(makeSpec(id)));
    return *specs.back();
}

TowerLayout makeLayout(const World& world, LandmarkId id)
{
    TowerLayout L;
    const LandmarkPlacement* site = classicPlacement(world, id);
    if (!site)
        return L;
    const ClassicSpec& spec = classicSpec(id);
    L.frame.centre = (site->min + site->max) * 0.5f;
    L.frame.base = world.settings().kerbHeight;
    L.halfExtent = (site->max - site->min) * 0.5f;
    L.floorHeight = id == LandmarkId::HandcuffTower ? kHcFloor : 3.9f;
    L.glass = [&world, id] { return classicGlass(world, id); };
    BankSpec b;
    b.name = spec.bankName;
    for (size_t i = 0; i < spec.storeys.size(); ++i) {
        b.floors.push_back(int(i));
        b.labels.push_back(spec.storeys[i].label);
        b.heights.push_back(spec.storeys[i].y0);
    }
    b.cars = spec.cars;
    b.motion = spec.motion;
    L.banks.push_back(b);
    for (int car = 0; car < spec.cars; ++car) {
        ShaftSpec s;
        s.bank = 0;
        s.car = car;
        s.centre = L.frame.centre + spec.core + glm::vec2((float(car) - float(spec.cars - 1) * 0.5f) * spec.carPitch, 0.0f);
        s.doorSide = 1.0f;
        L.shafts.push_back(s);
    }
    for (const Storey& s : spec.storeys) {
        TowerRoom r;
        const glm::vec2 lo = s.skin == Skin::Octagon ? glm::vec2(-s.octR0) : glm::min(s.lo0, s.lo1);
        const glm::vec2 hi = s.skin == Skin::Octagon ? glm::vec2(s.octR0) : glm::max(s.hi0, s.hi1);
        r.box.include(L.frame.local(lo.x, s.y0, lo.y));
        r.box.include(L.frame.local(hi.x, s.y1, hi.y));
        r.light = s.light;
        r.daylit = s.skin != Skin::Blind;
        r.name = s.label;
        L.rooms.push_back(r);
    }
    return L;
}

} // namespace

bool isClassicTower(LandmarkId id)
{
    return id == LandmarkId::HandcuffTower || id == LandmarkId::TribulationTower || id == LandmarkId::WrigglyBuilding;
}

const ClassicSpec& classicSpec(LandmarkId id) { return specFor(id); }

const LandmarkPlacement* classicPlacement(const World& world, LandmarkId id)
{
    for (const LandmarkPlacement& l : world.landmarks())
        if (l.id == id)
            return &l;
    return nullptr;
}

const TowerLayout& classicLayout(const World& world, LandmarkId id)
{
    static std::mutex lock;
    static std::vector<std::tuple<const World*, LandmarkId, std::unique_ptr<TowerLayout>>> cache;
    std::lock_guard<std::mutex> g(lock);
    for (auto& [w, i, L] : cache)
        if (w == &world && i == id)
            return *L;
    auto L = std::make_unique<TowerLayout>(makeLayout(world, id));
    // Glass you can't walk through (the same walk as the glass mesh, without drawing).
    if (const LandmarkPlacement* site = classicPlacement(world, id)) {
        MeshBuilder scratch;
        Builder b{classicSpec(id), Ctx{scratch, (site->min + site->max) * 0.5f, world.settings().kerbHeight}};
        b.structure = false;
        b.solids = &L->glassSolids;
        b.storeys();
    }
    cache.emplace_back(&world, id, std::move(L));
    return *std::get<2>(cache.back());
}

std::vector<glm::vec2> classicGaps(LandmarkId id)
{
    std::vector<glm::vec2> gaps;
    for (const Storey& s : classicSpec(id).storeys) {
        // The octagon's floor is the tower's roof: its massing stops at the slab's underside.
        glm::vec2 g{s.y0 - kSlab, s.y1 + kSlab};
        if (!gaps.empty() && g.x <= gaps.back().y + 0.01f)
            gaps.back().y = std::max(gaps.back().y, g.y);
        else
            gaps.push_back(g);
    }
    return gaps;
}

void classicHole(LandmarkId id, glm::vec2& lo, glm::vec2& hi)
{
    const ClassicSpec& spec = classicSpec(id);
    lo = spec.core + glm::vec2(-float(spec.cars) * spec.carPitch * 0.5f - 0.05f, kHoleBack);
    hi = spec.core + glm::vec2(float(spec.cars) * spec.carPitch * 0.5f + 0.05f, kLandingBack);
}

void sidesExcept(MeshBuilder& mb, glm::vec2 lo0, glm::vec2 hi0, glm::vec2 lo1, glm::vec2 hi1, float y0, float y1,
                 const std::vector<glm::vec2>& gaps, float base, const glm::vec3& color, Material m)
{
    // The spans of [y0, y1] (world heights) outside every gap (heights above `base`).
    std::vector<glm::vec2> spans{{y0, y1}};
    for (const glm::vec2& g : gaps) {
        std::vector<glm::vec2> next;
        const float g0 = base + g.x, g1 = base + g.y;
        for (const glm::vec2& s : spans) {
            if (g1 <= s.x || g0 >= s.y) {
                next.push_back(s);
                continue;
            }
            if (g0 > s.x)
                next.push_back({s.x, g0});
            if (g1 < s.y)
                next.push_back({g1, s.y});
        }
        spans = next;
    }
    for (const glm::vec2& s : spans) {
        if (s.y - s.x < 0.01f)
            continue;
        const float t0 = (s.x - y0) / (y1 - y0), t1 = (s.y - y0) / (y1 - y0);
        const glm::vec2 l0 = glm::mix(lo0, lo1, t0), h0 = glm::mix(hi0, hi1, t0), l1 = glm::mix(lo0, lo1, t1), h1 = glm::mix(hi0, hi1, t1);
        const glm::vec3 b[4] = {{l0.x, s.x, l0.y}, {h0.x, s.x, l0.y}, {h0.x, s.x, h0.y}, {l0.x, s.x, h0.y}};
        const glm::vec3 t[4] = {{l1.x, s.y, l1.y}, {h1.x, s.y, l1.y}, {h1.x, s.y, h1.y}, {l1.x, s.y, h1.y}};
        mb.quad(b[1], b[0], t[0], t[1], color, m);
        mb.quad(b[2], b[1], t[1], t[2], color, m);
        mb.quad(b[3], b[2], t[2], t[3], color, m);
        mb.quad(b[0], b[3], t[3], t[0], color, m);
    }
}

void capWithHole(MeshBuilder& mb, glm::vec2 lo, glm::vec2 hi, float y, glm::vec2 holeLo, glm::vec2 holeHi, const glm::vec3& color,
                 Material m, bool up)
{
    aroundHole(lo, hi, holeLo, holeHi, true, [&](glm::vec2 a, glm::vec2 b) {
        quadFacing(mb, {a.x, y, a.y}, {b.x, y, a.y}, {b.x, y, b.y}, {a.x, y, b.y}, {0, up ? 1.0f : -1.0f, 0}, color, m);
    });
}

void buildClassicStoreys(MeshBuilder& mb, const World& world, const LandmarkPlacement& site)
{
    if (!isClassicTower(site.id))
        return;
    Builder b{classicSpec(site.id), Ctx{mb, (site.min + site.max) * 0.5f, world.settings().kerbHeight}};
    b.storeys();
    mb.texture = -1;
}

MeshData classicGlass(const World& world, LandmarkId id)
{
    MeshBuilder mb;
    const LandmarkPlacement* site = classicPlacement(world, id);
    if (!site)
        return std::move(mb.data());
    MeshBuilder scratch;
    Builder b{classicSpec(id), Ctx{scratch, (site->min + site->max) * 0.5f, world.settings().kerbHeight}};
    b.structure = false;
    b.glass = &mb;
    b.storeys();
    return std::move(mb.data());
}

void classicColliders(const World& world, LandmarkId id, std::vector<Bounds>& out)
{
    if (!classicPlacement(world, id))
        return;
    const TowerLayout& L = classicLayout(world, id);
    out.insert(out.end(), L.glassSolids.begin(), L.glassSolids.end());
}

} // namespace sandbox::buildings
