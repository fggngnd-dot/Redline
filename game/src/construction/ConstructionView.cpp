#include "construction/ConstructionView.h"

#include "Surfaces.h"
#include "World.h"
#include "fuel/Forecourt.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::construction {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;
using redline::MeshInstance;

namespace {

const glm::vec3 kLumber{0.78f, 0.62f, 0.4f};     // fresh SPF studs
const glm::vec3 kOsb{0.7f, 0.56f, 0.36f};        // sheathing
const glm::vec3 kWrap{0.88f, 0.89f, 0.9f};       // house wrap
const glm::vec3 kDirt{0.36f, 0.28f, 0.2f};
const glm::vec3 kDirtDark{0.27f, 0.21f, 0.16f};
const glm::vec3 kConcreteNew{0.68f, 0.67f, 0.64f};
const glm::vec3 kRebar{0.35f, 0.2f, 0.12f};
const glm::vec3 kScaffold{0.6f, 0.6f, 0.62f};
const glm::vec3 kPlank{0.62f, 0.5f, 0.32f};
const glm::vec3 kScreen{0.1f, 0.24f, 0.14f};     // fence privacy screen
const glm::vec3 kNetting{0.18f, 0.32f, 0.5f};    // debris netting on scaffolding
const glm::vec3 kSteelRed{0.55f, 0.17f, 0.12f};  // primed steel
const glm::vec3 kOrange{0.9f, 0.42f, 0.08f};

// A stick between two points (square section).
void stick(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float t, const glm::vec3& c, Material m = Material::Plain)
{
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-3f)
        return;
    const glm::vec3 f = d / len;
    const glm::vec3 up = std::abs(f.y) < 0.95f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 s = glm::normalize(glm::cross(f, up)) * (t * 0.5f), u = glm::normalize(glm::cross(s, f)) * (t * 0.5f);
    const glm::vec3 p[8] = {a - s - u, a + s - u, a + s + u, a - s + u, b - s - u, b + s - u, b + s + u, b - s + u};
    mb.quad(p[0], p[1], p[5], p[4], c, m);
    mb.quad(p[1], p[2], p[6], p[5], c, m);
    mb.quad(p[2], p[3], p[7], p[6], c, m);
    mb.quad(p[3], p[0], p[4], p[7], c, m);
}

// A rectangle's outline, as four sides (corners counter-clockwise from -x,-z).
struct Rect {
    glm::vec2 c, h;
    glm::vec2 corner(int i) const
    {
        static const glm::vec2 k[4] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        return c + k[i & 3] * h;
    }
};

// Temporary fence: steel panels 3.5 m wide on block feet, green screen on
// them, with a gap for the gate on the side facing `gate`.
void fence(MeshBuilder& mb, const Rect& r, float y, glm::vec2 gate)
{
    const glm::vec2 toGate = gate - r.c;
    const int gateSide = std::abs(toGate.x) / std::max(r.h.x, 0.1f) > std::abs(toGate.y) / std::max(r.h.y, 0.1f) ? (toGate.x > 0 ? 1 : 3)
                                                                                                                : (toGate.y > 0 ? 2 : 0);
    for (int side = 0; side < 4; ++side) {
        const glm::vec2 a = r.corner(side), b = r.corner(side + 1);
        const float len = glm::length(b - a);
        const glm::vec2 dir = (b - a) / std::max(len, 1e-3f);
        const int panels = std::max(1, int(std::round(len / 3.5f)));
        const float pl = len / float(panels);
        for (int i = 0; i < panels; ++i) {
            const float s0 = float(i) * pl, s1 = s0 + pl;
            const float mid = (s0 + s1) * 0.5f;
            if (side == gateSide && std::abs(mid - len * 0.5f) < 4.0f)
                continue; // the gate: left open in the day
            const glm::vec2 p0 = a + dir * s0, p1 = a + dir * s1;
            const glm::vec3 q0(p0.x, y, p0.y), q1(p1.x, y, p1.y);
            stick(mb, q0, q0 + glm::vec3(0, 2.0f, 0), 0.04f, kScaffold, Material::Metal);
            stick(mb, q0 + glm::vec3(0, 2.0f, 0), q1 + glm::vec3(0, 2.0f, 0), 0.035f, kScaffold, Material::Metal);
            stick(mb, q0 + glm::vec3(0, 0.1f, 0), q1 + glm::vec3(0, 0.1f, 0), 0.035f, kScaffold, Material::Metal);
            // The screen, both faces.
            const glm::vec3 lo0 = q0 + glm::vec3(0, 0.15f, 0), lo1 = q1 + glm::vec3(0, 0.15f, 0);
            const glm::vec3 hi0 = q0 + glm::vec3(0, 1.95f, 0), hi1 = q1 + glm::vec3(0, 1.95f, 0);
            mb.quad(lo0, lo1, hi1, hi0, kScreen, Material::Plain);
            mb.quad(lo1, lo0, hi0, hi1, kScreen, Material::Plain);
            // Concrete feet.
            mb.box(q0 - glm::vec3(0.35f, 0.0f, 0.12f), q0 + glm::vec3(0.35f, 0.12f, 0.12f), kConcreteNew, Material::Concrete);
        }
    }
}

// Roll-off dumpster and porta-john just inside the gate.
void yardKit(MeshBuilder& mb, const Rect& r, float y, glm::vec2 gate, bool dumpster)
{
    glm::vec2 toGate = gate - r.c;
    const float l = glm::length(toGate);
    toGate = l > 1e-3f ? toGate / l : glm::vec2(0, 1);
    const glm::vec2 side(-toGate.y, toGate.x);
    const float reach = std::abs(toGate.x) > std::abs(toGate.y) ? r.h.x : r.h.y;
    const float span = std::abs(toGate.x) > std::abs(toGate.y) ? r.h.y : r.h.x;
    const glm::vec2 inGate = r.c + toGate * (reach - 2.0f);
    if (dumpster && span > 5.0f) {
        const glm::vec2 d = inGate + side * std::min(span - 3.5f, 6.0f) - toGate * 0.6f;
        const bool alongX = std::abs(toGate.y) > std::abs(toGate.x);
        const glm::vec3 half = alongX ? glm::vec3(3.0f, 0.0f, 1.2f) : glm::vec3(1.2f, 0.0f, 3.0f);
        const glm::vec3 c(d.x, y, d.y);
        mb.box(c - half, c + half + glm::vec3(0, 1.5f, 0), kOrange * 0.8f, Material::Metal);
        mb.box(c - half * 0.9f + glm::vec3(0, 1.0f, 0), c + half * 0.9f + glm::vec3(0, 1.62f, 0), glm::vec3(0.3f, 0.27f, 0.24f),
               Material::Plain); // what's in it
    }
    if (span > 3.0f) {
        const glm::vec2 j = inGate - side * std::min(span - 1.5f, 5.0f);
        const glm::vec3 c(j.x, y, j.y);
        mb.box(c - glm::vec3(0.6f, 0.0f, 0.6f), c + glm::vec3(0.6f, 2.3f, 0.6f), glm::vec3(0.12f, 0.3f, 0.65f), Material::Plain);
        mb.box(c - glm::vec3(0.65f, -2.3f, 0.65f), c + glm::vec3(0.65f, 2.4f, 0.65f), glm::vec3(0.85f), Material::Plain);
    }
}

// Pipe scaffolding against one face of a box: standards every 2.5 m, a lift
// every 2 m with planks, debris netting on the outside.
void scaffold(MeshBuilder& mb, glm::vec2 a, glm::vec2 b, glm::vec2 out, float y0, float top, bool netting)
{
    const float len = glm::length(b - a);
    const glm::vec2 dir = (b - a) / std::max(len, 1e-3f);
    const int bays = std::max(1, int(len / 2.5f));
    const float bay = len / float(bays);
    const int lifts = std::max(1, int((top - y0) / 2.0f));
    for (int k = 0; k <= bays; ++k) {
        const glm::vec2 p = a + dir * (float(k) * bay);
        for (float o : {0.3f, 1.3f}) {
            const glm::vec2 q = p + out * o;
            stick(mb, {q.x, y0, q.y}, {q.x, y0 + float(lifts) * 2.0f + 1.0f, q.y}, 0.05f, kScaffold, Material::Metal);
        }
    }
    for (int l = 1; l <= lifts; ++l) {
        const float yy = y0 + float(l) * 2.0f;
        for (float o : {0.3f, 1.3f}) {
            const glm::vec2 p0 = a + out * o, p1 = b + out * o;
            stick(mb, {p0.x, yy, p0.y}, {p1.x, yy, p1.y}, 0.05f, kScaffold, Material::Metal);
            stick(mb, {p0.x, yy + 1.0f, p0.y}, {p1.x, yy + 1.0f, p1.y}, 0.04f, kScaffold, Material::Metal); // guard rail
        }
        // Planks.
        const glm::vec2 p0 = a + out * 0.35f, p1 = b + out * 0.35f, p2 = b + out * 1.25f, p3 = a + out * 1.25f;
        mb.quad({p0.x, yy + 0.05f, p0.y}, {p3.x, yy + 0.05f, p3.y}, {p2.x, yy + 0.05f, p2.y}, {p1.x, yy + 0.05f, p1.y}, kPlank, Material::Plain);
        mb.quad({p0.x, yy + 0.05f, p0.y}, {p1.x, yy + 0.05f, p1.y}, {p2.x, yy + 0.05f, p2.y}, {p3.x, yy + 0.05f, p3.y}, kPlank, Material::Plain);
    }
    if (netting) {
        const glm::vec2 n0 = a + out * 1.38f, n1 = b + out * 1.38f;
        const float h = y0 + float(lifts) * 2.0f + 1.0f;
        mb.quad({n0.x, y0 + 0.2f, n0.y}, {n1.x, y0 + 0.2f, n1.y}, {n1.x, h, n1.y}, {n0.x, h, n0.y}, kNetting, Material::Plain);
        mb.quad({n1.x, y0 + 0.2f, n1.y}, {n0.x, y0 + 0.2f, n0.y}, {n0.x, h, n0.y}, {n1.x, h, n1.y}, kNetting, Material::Plain);
    }
}

// A storey of a timber frame: bottom and top plates, studs at 16 in (0.41 m),
// doubled at corners, a header over each window gap.
void studWalls(MeshBuilder& mb, const Rect& r, float y, float h)
{
    for (int side = 0; side < 4; ++side) {
        const glm::vec2 a = r.corner(side), b = r.corner(side + 1);
        const float len = glm::length(b - a);
        const glm::vec2 dir = (b - a) / std::max(len, 1e-3f);
        const glm::vec3 A(a.x, y, a.y), B(b.x, y, b.y);
        stick(mb, A + glm::vec3(0, 0.02f, 0), B + glm::vec3(0, 0.02f, 0), 0.06f, kLumber);
        stick(mb, A + glm::vec3(0, h - 0.04f, 0), B + glm::vec3(0, h - 0.04f, 0), 0.07f, kLumber);
        const int n = int(len / 0.41f);
        for (int i = 0; i <= n; ++i) {
            const float s = std::min(len, float(i) * 0.41f);
            const float u = s / len;
            // A window every ~3 m: studs cut short under a header.
            const float w = std::fmod(s + 1.0f, 3.2f);
            const bool window = w > 1.6f && w < 2.8f && s > 0.8f && s < len - 0.8f;
            const glm::vec2 p = a + dir * s;
            if (window) {
                stick(mb, {p.x, y, p.y}, {p.x, y + 0.9f, p.y}, 0.05f, kLumber);
                stick(mb, {p.x, y + h * 0.8f, p.y}, {p.x, y + h, p.y}, 0.05f, kLumber);
            } else {
                stick(mb, {p.x, y, p.y}, {p.x, y + h, p.y}, 0.05f, kLumber);
            }
            (void)u;
        }
    }
}

// Floor joists across the short way, with the subfloor on top once done.
void joists(MeshBuilder& mb, const Rect& r, float y, bool deck)
{
    const bool alongX = r.h.x < r.h.y; // span the short way
    const float len = alongX ? r.h.y * 2.0f : r.h.x * 2.0f;
    const int n = int(len / 0.41f);
    for (int i = 0; i <= n; ++i) {
        const float s = -len * 0.5f + float(i) * 0.41f;
        glm::vec3 a, b;
        if (alongX) {
            a = {r.c.x - r.h.x, y, r.c.y + s};
            b = {r.c.x + r.h.x, y, r.c.y + s};
        } else {
            a = {r.c.x + s, y, r.c.y - r.h.y};
            b = {r.c.x + s, y, r.c.y + r.h.y};
        }
        stick(mb, a, b, 0.08f, kLumber);
    }
    if (deck)
        mb.quadXZ(r.c.x - r.h.x, r.c.y - r.h.y, r.c.x + r.h.x, r.c.y + r.h.y, y + 0.06f, kOsb, Material::Plain);
}

// Gable roof trusses along the long way.
void trusses(MeshBuilder& mb, const Rect& r, float y, int count)
{
    const bool alongX = r.h.x >= r.h.y;
    const float len = alongX ? r.h.x * 2.0f : r.h.y * 2.0f, span = alongX ? r.h.y : r.h.x;
    const float rise = span * 0.6f;
    const int n = std::min(count, int(len / 0.61f));
    for (int i = 0; i <= n; ++i) {
        const float s = -len * 0.5f + float(i) * 0.61f;
        auto P = [&](float across, float up) {
            return alongX ? glm::vec3(r.c.x + s, y + up, r.c.y + across) : glm::vec3(r.c.x + across, y + up, r.c.y + s);
        };
        stick(mb, P(-span, 0), P(span, 0), 0.06f, kLumber);
        stick(mb, P(-span - 0.3f, -0.2f), P(0, rise), 0.06f, kLumber);
        stick(mb, P(span + 0.3f, -0.2f), P(0, rise), 0.06f, kLumber);
        stick(mb, P(-span * 0.5f, 0), P(0, rise), 0.04f, kLumber);
        stick(mb, P(span * 0.5f, 0), P(0, rise), 0.04f, kLumber);
    }
}

void footings(MeshBuilder& mb, const Rect& r, float y, float poured)
{
    // The excavation, the footing round the edge and the slab, as much as is poured.
    mb.quadXZ(r.c.x - r.h.x - 1.0f, r.c.y - r.h.y - 1.0f, r.c.x + r.h.x + 1.0f, r.c.y + r.h.y + 1.0f, y + 0.02f, kDirtDark, Material::Plain);
    for (int side = 0; side < 4; ++side) {
        const glm::vec2 a = r.corner(side), b = r.corner(side + 1);
        const glm::vec2 m = a + (b - a) * std::min(1.0f, poured * 1.5f);
        const glm::vec3 lo(std::min(a.x, m.x) - 0.25f, y, std::min(a.y, m.y) - 0.25f), hi(std::max(a.x, m.x) + 0.25f, y + 0.6f, std::max(a.y, m.y) + 0.25f);
        mb.box(lo, hi, kConcreteNew, Material::Concrete);
        // Rebar sticking up where it's still to be poured onto.
        const float len = glm::length(b - a);
        for (float s = 0.4f; s < len; s += 0.6f) {
            const glm::vec2 p = a + (b - a) * (s / len);
            stick(mb, {p.x, y + 0.5f, p.y}, {p.x, y + 1.1f, p.y}, 0.025f, kRebar, Material::Metal);
        }
    }
    if (poured > 0.6f) {
        mb.quadXZ(r.c.x - r.h.x, r.c.y - r.h.y, r.c.x + r.h.x, r.c.y + r.h.y, y + 0.35f, kConcreteNew, Material::Concrete);
    } else {
        // The slab's rebar mat on chairs, waiting for the pour, and the formwork round it.
        for (float x = r.c.x - r.h.x + 0.5f; x < r.c.x + r.h.x; x += 0.9f)
            stick(mb, {x, y + 0.25f, r.c.y - r.h.y + 0.3f}, {x, y + 0.25f, r.c.y + r.h.y - 0.3f}, 0.02f, kRebar, Material::Metal);
        for (float z = r.c.y - r.h.y + 0.5f; z < r.c.y + r.h.y; z += 0.9f)
            stick(mb, {r.c.x - r.h.x + 0.3f, y + 0.27f, z}, {r.c.x + r.h.x - 0.3f, y + 0.27f, z}, 0.02f, kRebar, Material::Metal);
        for (int side = 0; side < 4; ++side) {
            const glm::vec2 a = r.corner(side), b = r.corner(side + 1);
            const glm::vec2 out = glm::normalize(glm::vec2(-(b - a).y, (b - a).x)) * 0.32f;
            const glm::vec2 a2 = a + out, b2 = b + out;
            mb.quad({b2.x, y, b2.y}, {a2.x, y, a2.y}, {a2.x, y + 0.75f, a2.y}, {b2.x, y + 0.75f, b2.y}, kOsb, Material::Plain);
            mb.quad({a2.x, y, a2.y}, {b2.x, y, b2.y}, {b2.x, y + 0.75f, b2.y}, {a2.x, y + 0.75f, a2.y}, kOsb, Material::Plain);
        }
    }
}

// The spoil heap the excavator piles up while it digs (a low four-sided mound).
void spoil(MeshBuilder& mb, glm::vec2 c, float y, float r, float h)
{
    const glm::vec3 top(c.x, y + h, c.y);
    const glm::vec3 k[4] = {{c.x - r, y, c.y - r}, {c.x + r, y, c.y - r}, {c.x + r, y, c.y + r}, {c.x - r, y, c.y + r}};
    for (int i = 0; i < 4; ++i)
        mb.quad(k[(i + 1) % 4], k[i], top, top, kDirtDark, Material::Plain);
}

// A walk-up's frame: concrete columns on a grid and floor slabs, storey by storey.
void concreteFrame(MeshBuilder& mb, const Rect& r, float y, float storeyH, int storeys, bool walls)
{
    const int nx = std::max(2, int(r.h.x * 2.0f / 4.5f) + 1), nz = std::max(2, int(r.h.y * 2.0f / 4.5f) + 1);
    for (int f = 0; f < storeys; ++f) {
        const float y0 = y + float(f) * storeyH;
        for (int i = 0; i < nx; ++i)
            for (int j = 0; j < nz; ++j) {
                const float x = r.c.x - r.h.x + 0.3f + (r.h.x * 2.0f - 0.6f) * float(i) / float(nx - 1);
                const float z = r.c.y - r.h.y + 0.3f + (r.h.y * 2.0f - 0.6f) * float(j) / float(nz - 1);
                mb.box({x - 0.22f, y0, z - 0.22f}, {x + 0.22f, y0 + storeyH, z + 0.22f}, kConcreteNew, Material::Concrete);
            }
        mb.box({r.c.x - r.h.x, y0 + storeyH - 0.25f, r.c.y - r.h.y}, {r.c.x + r.h.x, y0 + storeyH, r.c.y + r.h.y}, kConcreteNew,
               Material::Concrete, false);
        if (walls) // block infill going up
            for (int side = 0; side < 4; ++side) {
                const glm::vec2 a = r.corner(side), b = r.corner(side + 1);
                const glm::vec3 lo(std::min(a.x, b.x) - 0.1f, y0, std::min(a.y, b.y) - 0.1f), hi(std::max(a.x, b.x) + 0.1f, y0 + storeyH * 0.55f,
                                                                                                std::max(a.y, b.y) + 0.1f);
                mb.box(lo, hi, glm::vec3(0.55f, 0.53f, 0.5f), Material::Concrete);
            }
    }
}

// A mobile-crane-free tower crane would be overkill for these: a hoist mast
// beside walk-ups being framed reads as the same thing from the street.
void hoist(MeshBuilder& mb, glm::vec2 at, float y, float top)
{
    for (int k = 0; k < 4; ++k) {
        const glm::vec2 o = at + glm::vec2((k & 1) ? 0.8f : -0.8f, (k & 2) ? 0.8f : -0.8f);
        stick(mb, {o.x, y, o.y}, {o.x, top + 3.0f, o.y}, 0.08f, glm::vec3(0.85f, 0.7f, 0.1f), Material::Metal);
    }
    for (float yy = y + 2.0f; yy < top + 3.0f; yy += 2.0f) {
        stick(mb, {at.x - 0.8f, yy, at.y - 0.8f}, {at.x + 0.8f, yy + 1.0f, at.y - 0.8f}, 0.05f, glm::vec3(0.85f, 0.7f, 0.1f), Material::Metal);
        stick(mb, {at.x - 0.8f, yy, at.y + 0.8f}, {at.x + 0.8f, yy + 1.0f, at.y + 0.8f}, 0.05f, glm::vec3(0.85f, 0.7f, 0.1f), Material::Metal);
    }
}

} // namespace

MeshData ConstructionView::siteMesh(const Site& s, const World& world)
{
    MeshBuilder mb;
    const float y = s.baseY;
    const Rect fenceRect{s.centre, s.halfSize};
    const Rect body{s.centre, s.halfSize - glm::vec2(1.5f)};
    const float p = s.progress();
    const float storeyH = s.house ? 2.9f : 3.3f;
    const int storeys = std::max(1, s.floors);

    if (s.kind == SiteKind::Span) {
        // A fallen span coming back: shoring and new steel climbing across the gap.
        const bool alongX = s.halfSize.x > s.halfSize.y;
        const float len = (alongX ? s.halfSize.x : s.halfSize.y) * 2.0f;
        const glm::vec2 along = alongX ? glm::vec2(1, 0) : glm::vec2(0, 1), across{-along.y, along.x};
        const bool el = s.house;
        const float top = s.topY, girderTop = el ? top : top - 0.8f, girderBot = el ? top - 0.8f : top - 2.1f;
        const float bed = el ? 0.0f : std::min(s.baseY, top - 3.0f);
        if (s.stage >= Stage::Foundation) {
            // Shoring towers every 10 m from the bed (or the street) up to the steel.
            for (float t = -len * 0.5f + 6.0f; t < len * 0.5f - 4.0f; t += 10.0f)
                for (float c : {-4.0f, 4.0f}) {
                    const glm::vec2 at = s.centre + along * t + across * c;
                    for (int q = 0; q < 4; ++q) {
                        const glm::vec2 o = at + glm::vec2((q & 1) ? 0.9f : -0.9f, (q & 2) ? 0.9f : -0.9f);
                        stick(mb, {o.x, bed, o.y}, {o.x, girderBot, o.y}, 0.1f, kScaffold, Material::Metal);
                    }
                    for (float yy = bed + 1.0f; yy < girderBot - 0.5f; yy += 1.6f)
                        stick(mb, {at.x - 0.9f, yy, at.y - 0.9f}, {at.x + 0.9f, yy + 1.4f, at.y + 0.9f}, 0.06f, kScaffold, Material::Metal);
                }
        }
        if (s.stage >= Stage::Frame) {
            // New girders, set from one end, primer red until they're painted.
            const float done = s.stage == Stage::Frame ? std::clamp(p, 0.05f, 1.0f) : 1.0f;
            const glm::vec3 primer{0.55f, 0.2f, 0.14f};
            for (float c : el ? std::vector<float>{-3.9f, -1.9f, 1.9f, 3.9f} : std::vector<float>{-4.5f, 0.0f, 4.5f}) {
                const glm::vec2 a = s.centre - along * (len * 0.5f) + across * c, b = a + along * (len * done);
                const glm::vec2 lo = glm::min(a, b) - glm::abs(across) * 0.2f, hi = glm::max(a, b) + glm::abs(across) * 0.2f;
                mb.box({lo.x, girderBot, lo.y}, {hi.x, girderTop, hi.y}, primer, Material::Plain, false);
            }
        }
        if (s.stage >= Stage::Enclosed && !el) {
            // Deck forms and rebar going on, then the pour.
            const glm::vec2 lo = s.centre - s.halfSize, hi = s.centre + s.halfSize;
            mb.box({lo.x, top - 0.8f, lo.y}, {hi.x, top - (s.stage >= Stage::Finishing ? 0.02f : 0.6f), hi.y},
                   s.stage >= Stage::Finishing ? glm::vec3(0.8f) : glm::vec3(0.55f, 0.45f, 0.35f), Material::Concrete, false);
        }
        return mb.data();
    }

    if (s.kind == SiteKind::Bridge) {
        // Shoring towers from the water up to the deck, barriers on it.
        const float deck = s.baseY;
        if (s.stage >= Stage::Frame) {
            const bool alongX = s.halfSize.x > s.halfSize.y;
            for (int k = -2; k <= 2; ++k) {
                const glm::vec2 at = s.centre + (alongX ? glm::vec2(float(k) * s.halfSize.x * 0.45f, 0.0f) : glm::vec2(0.0f, float(k) * s.halfSize.y * 0.45f));
                for (int q = 0; q < 4; ++q) {
                    const glm::vec2 o = at + glm::vec2((q & 1) ? 1.0f : -1.0f, (q & 2) ? 1.0f : -1.0f);
                    stick(mb, {o.x, deck - 9.0f, o.y}, {o.x, deck - 0.6f, o.y}, 0.12f, kScaffold, Material::Metal);
                }
                for (float yy = deck - 8.0f; yy < deck - 0.6f; yy += 1.5f)
                    stick(mb, {at.x - 1.0f, yy, at.y - 1.0f}, {at.x + 1.0f, yy + 1.2f, at.y + 1.0f}, 0.07f, kScaffold, Material::Metal);
            }
        }
        // Jersey barriers closing a lane on the deck.
        const bool alongX = s.halfSize.x > s.halfSize.y;
        const float len = alongX ? s.halfSize.x * 2.0f : s.halfSize.y * 2.0f;
        for (float t = -len * 0.5f; t < len * 0.5f; t += 3.1f) {
            const glm::vec2 c = s.centre + (alongX ? glm::vec2(t + 1.5f, s.halfSize.y) : glm::vec2(s.halfSize.x, t + 1.5f));
            const glm::vec3 h = alongX ? glm::vec3(1.5f, 0.0f, 0.3f) : glm::vec3(0.3f, 0.0f, 1.5f);
            mb.box(glm::vec3(c.x, deck, c.y) - h, glm::vec3(c.x, deck + 0.8f, c.y) + h, glm::vec3(0.75f, 0.74f, 0.7f), Material::Concrete);
        }
        return mb.data();
    }

    if (s.kind == SiteKind::GasStation) {
        const auto& sites = world.fuelSites();
        if (s.building >= sites.size())
            return mb.data();
        const FuelSite& site = sites[size_t(s.building)];
        const fuel::ForecourtLayout L = fuel::forecourtLayout(site);
        const glm::mat3 R = fuel::forecourtRotation(site);
        const glm::vec3 origin = fuel::forecourtToWorld(world, site, glm::vec3(0.0f));
        const size_t first = mb.vertexCount();
        MeshBuilder local;
        // In the forecourt's own frame, then turned into place.
        const Rect fr{{0.0f, 0.0f}, L.half + glm::vec2(0.5f)};
        if (s.stage >= Stage::Cleared && s.stage <= Stage::Frame)
            local.quadXZ(-L.half.x, -L.half.y, L.half.x, L.half.y, 0.03f, kDirt, Material::Plain);
        if (s.stage >= Stage::Debris)
            fence(local, fr, 0.0f, {0.0f, L.half.y + 10.0f});
        yardKit(local, fr, 0.0f, {0.0f, L.half.y + 10.0f}, s.stage <= Stage::Finishing);
        const glm::vec3 cmin = L.canopyMin, cmax = L.canopyMax;
        const Rect canopy{{(cmin.x + cmax.x) * 0.5f, (cmin.z + cmax.z) * 0.5f}, {(cmax.x - cmin.x) * 0.5f, (cmax.z - cmin.z) * 0.5f}};
        if (s.stage == Stage::Foundation || s.stage == Stage::Frame) {
            // Column footings under the canopy, then its steel.
            for (int i = 0; i < 4; ++i) {
                const glm::vec2 c = canopy.c + (canopy.corner(i) - canopy.c) * 0.7f;
                local.box({c.x - 0.6f, 0.0f, c.y - 0.6f}, {c.x + 0.6f, 0.3f, c.y + 0.6f}, kConcreteNew, Material::Concrete);
                if (s.stage == Stage::Foundation)
                    for (float dx : {-0.2f, 0.2f})
                        stick(local, {c.x + dx, 0.2f, c.y}, {c.x + dx, 1.2f, c.y}, 0.03f, kRebar, Material::Metal);
            }
        }
        if (s.stage == Stage::Frame) {
            const float h = cmin.y;
            for (int i = 0; i < 4; ++i) {
                const glm::vec2 c = canopy.c + (canopy.corner(i) - canopy.c) * 0.7f;
                stick(local, {c.x, 0.3f, c.y}, {c.x, h * std::min(1.0f, p * 2.0f + 0.3f), c.y}, 0.35f, kSteelRed, Material::Metal);
            }
            if (p > 0.35f)
                for (int side = 0; side < 4; ++side) {
                    const glm::vec2 a = canopy.corner(side), b = canopy.corner(side + 1);
                    stick(local, {a.x, h, a.y}, {b.x, h, b.y}, 0.4f, kSteelRed, Material::Metal);
                }
            // The kiosk's block walls going up course by course (window and door gaps left).
            const glm::vec3 k0 = L.kioskMin, k1 = L.kioskMax;
            const float wallTop = 0.3f + (k1.y - 0.8f) * std::min(1.0f, p * 1.4f);
            const glm::vec3 block{0.6f, 0.6f, 0.58f};
            local.box({k0.x, 0.0f, k0.z}, {k1.x, 0.3f, k1.z}, kConcreteNew, Material::Concrete); // its slab
            local.box({k0.x, 0.3f, k0.z}, {k0.x + 0.2f, wallTop, k1.z}, block, Material::Concrete);
            local.box({k1.x - 0.2f, 0.3f, k0.z}, {k1.x, wallTop, k1.z}, block, Material::Concrete);
            local.box({k0.x, 0.3f, k0.z}, {k1.x, wallTop, k0.z + 0.2f}, block, Material::Concrete);
            local.box({k0.x, 0.3f, k1.z - 0.2f}, {k0.x + 1.0f, wallTop, k1.z}, block, Material::Concrete);
            local.box({k1.x - 1.0f, 0.3f, k1.z - 0.2f}, {k1.x, wallTop, k1.z}, block, Material::Concrete);
            if (p > 0.6f)
                for (float t = -canopy.h.x; t <= canopy.h.x; t += 2.0f)
                    stick(local, {canopy.c.x + t, h + 0.2f, canopy.c.y - canopy.h.y}, {canopy.c.x + t, h + 0.2f, canopy.c.y + canopy.h.y}, 0.18f,
                          kSteelRed, Material::Metal);
        }
        mb.append(local.data(), R, origin);
        (void)first;
        return mb.data();
    }

    const bool fenced = s.stage != Stage::Done;
    if (fenced)
        fence(mb, fenceRect, y, s.gate);
    if (s.stage >= Stage::Fenced && s.stage <= Stage::Finishing)
        yardKit(mb, fenceRect, y, s.gate, true);

    if (s.kind == SiteKind::Hero) {
        // A tower going back up in the round: the heap's ground scraped, a ring
        // footing, then the shell slip-formed up with its working deck and a
        // hoist alongside, then scaffold round the finished top.
        const float r = s.halfSize.x - 4.0f, H = s.topY - y;
        const glm::vec3 base{s.centre.x, y, s.centre.y};
        if (s.stage >= Stage::Cleared && s.stage <= Stage::Foundation)
            mb.cylinder(base + glm::vec3(0.0f, 0.03f, 0.0f), r + 2.0f, 0.01f, kDirt, Material::Plain, 32, false, true);
        if (s.stage == Stage::Foundation)
            for (int k = 0; k < 24; ++k) {
                const float a = float(k) / 24.0f * 6.2831853f;
                if (float(k) / 24.0f > p)
                    break;
                const glm::vec2 q = s.centre + glm::vec2(std::cos(a), std::sin(a)) * r;
                mb.box({q.x - 1.2f, y, q.y - 1.2f}, {q.x + 1.2f, y + 0.8f, q.y + 1.2f}, kConcreteNew, Material::Concrete);
            }
        if (s.stage == Stage::Frame || s.stage == Stage::Enclosed) {
            const float up = s.stage == Stage::Frame ? std::max(0.05f, p) : 1.0f;
            const float top = y + H * up;
            // Tall shells (towers, chimneys) narrow as they rise.
            const float taper = H > 45.0f ? 0.62f : 1.0f;
            auto radiusAt = [&](float h) { return r * (1.0f + (taper - 1.0f) * h / H); };
            const int seg = 40, rings = 8;
            for (int l = 0; l < rings; ++l) {
                const float ha = H * up * float(l) / float(rings), hb = H * up * float(l + 1) / float(rings);
                const float ra = radiusAt(ha), rb = radiusAt(hb);
                for (int i = 0; i < seg; ++i) {
                    const float a0 = float(i) / float(seg) * 6.2831853f, a1 = float(i + 1) / float(seg) * 6.2831853f;
                    auto P = [&](float a, float rr, float hh) { return glm::vec3(s.centre.x + std::cos(a) * rr, y + hh, s.centre.y + std::sin(a) * rr); };
                    mb.quad(P(a0, ra, ha), P(a0, rb, hb), P(a1, rb, hb), P(a1, ra, ha), kConcreteNew, Material::Concrete);         // outside
                    mb.quad(P(a1, ra * 0.95f, ha), P(a1, rb * 0.95f, hb), P(a0, rb * 0.95f, hb), P(a0, ra * 0.95f, ha), kConcreteNew * 0.6f,
                            Material::Concrete); // inside
                }
            }
            // The slip-form deck at the top, rebar sticking out above it.
            const float rTop = radiusAt(H * up);
            mb.cylinder({base.x, top - 0.4f, base.z}, rTop + 1.6f, 1.6f, kScaffold, Material::Metal, 40, true, true);
            for (int k = 0; k < 32 && s.stage == Stage::Frame; ++k) {
                const float a = float(k) / 32.0f * 6.2831853f;
                const glm::vec3 q{s.centre.x + std::cos(a) * rTop * 0.97f, top, s.centre.y + std::sin(a) * rTop * 0.97f};
                mb.box(q - glm::vec3(0.04f, 0.0f, 0.04f), q + glm::vec3(0.04f, 1.6f, 0.04f), kRebar, Material::Metal);
            }
            hoist(mb, s.centre + glm::vec2(r + 2.5f, 0.0f), y, top);
        }
        if (s.stage == Stage::Finishing) {
            // Scaffold on the gate side while the last of it is done.
            const glm::vec2 out = glm::normalize(s.gate - s.centre + glm::vec2(0.001f));
            const glm::vec2 side(-out.y, out.x);
            const glm::vec2 c = s.centre + out * (r + 1.5f);
            scaffold(mb, c - side * std::min(r, 12.0f), c + side * std::min(r, 12.0f), out, y, std::min(s.topY, y + 30.0f), true);
        }
        (void)world;
        return mb.data();
    }

    const bool framed = s.kind == SiteKind::Rebuild || s.kind == SiteKind::NewBuild;
    if (framed && s.stage >= Stage::Cleared && s.stage <= Stage::Fenced)
        mb.quadXZ(body.c.x - body.h.x - 0.5f, body.c.y - body.h.y - 0.5f, body.c.x + body.h.x + 0.5f, body.c.y + body.h.y + 0.5f, y + 0.03f, kDirt,
                  Material::Plain);
    if (framed && s.stage == Stage::Foundation)
        footings(mb, body, y, p);
    if (framed && (s.stage == Stage::Cleared || s.stage == Stage::Foundation)) {
        // Dug out: the heap sits in the yard's far corner, away from the gate.
        const glm::vec2 away = fenceRect.c - glm::sign(s.gate - fenceRect.c) * (fenceRect.h - glm::vec2(2.2f));
        spoil(mb, away, y, 2.0f, s.stage == Stage::Cleared ? 0.8f : 1.6f);
    }
    if (framed && (s.stage == Stage::Frame || s.stage == Stage::Enclosed)) {
        footings(mb, body, y, 1.0f);
        const float slab = y + 0.4f;
        const float done = s.stage == Stage::Frame ? p : 1.0f;
        const float shell = s.stage == Stage::Enclosed ? p : 0.0f;
        if (s.house) {
            // Storey by storey: deck, walls, next deck; trusses last.
            const float per = 1.0f / float(storeys + 1);
            for (int f = 0; f < storeys; ++f) {
                const float base = slab + float(f) * storeyH;
                if (done > per * float(f)) {
                    joists(mb, body, base, true);
                    studWalls(mb, body, base + 0.1f, storeyH - 0.1f);
                }
            }
            if (done > per * float(storeys))
                trusses(mb, body, slab + float(storeys) * storeyH, int((done - per * float(storeys)) / per * 60.0f) + 2);
            if (shell > 0.0f) {
                // Sheathing up the walls, then wrap over it, as far as it's got.
                const float top = slab + float(storeys) * storeyH;
                const float h = std::min(1.0f, shell * 1.6f);
                const glm::vec3 c = shell > 0.5f ? kWrap : kOsb;
                for (int side = 0; side < 4; ++side) {
                    const glm::vec2 a = body.corner(side), b = body.corner(side + 1);
                    const glm::vec2 out = glm::normalize(glm::vec2(-(b - a).y, (b - a).x)) * 0.06f;
                    const glm::vec2 a2 = a + out, b2 = b + out;
                    mb.quad({b2.x, slab, b2.y}, {a2.x, slab, a2.y}, {a2.x, slab + (top - slab) * h, a2.y}, {b2.x, slab + (top - slab) * h, b2.y}, c,
                            Material::Plain);
                }
                if (shell > 0.6f) { // roof decking on the trusses
                    const bool alongX = body.h.x >= body.h.y;
                    const float span = alongX ? body.h.y : body.h.x, rise = span * 0.6f;
                    auto P = [&](float along, float across, float up) {
                        return alongX ? glm::vec3(body.c.x + along, top + up, body.c.y + across) : glm::vec3(body.c.x + across, top + up, body.c.y + along);
                    };
                    const float L = alongX ? body.h.x : body.h.y;
                    mb.quad(P(-L, -span - 0.3f, -0.2f), P(L, -span - 0.3f, -0.2f), P(L, 0, rise), P(-L, 0, rise), kOsb, Material::Plain);
                    mb.quad(P(L, span + 0.3f, -0.2f), P(-L, span + 0.3f, -0.2f), P(-L, 0, rise), P(L, 0, rise), kOsb, Material::Plain);
                }
            }
        } else {
            const int up = std::clamp(int(std::ceil(done * float(storeys))), 1, storeys);
            concreteFrame(mb, body, slab, storeyH, up, s.stage == Stage::Enclosed || done > 0.5f);
            hoist(mb, body.c + glm::vec2(body.h.x + 1.5f, 0.0f), y, slab + float(up) * storeyH);
            if (shell > 0.0f) {
                const float top = slab + float(storeys) * storeyH;
                for (int side = 0; side < 4; ++side) {
                    const glm::vec2 a = body.corner(side), b = body.corner(side + 1);
                    const glm::vec2 out = glm::normalize(glm::vec2(-(b - a).y, (b - a).x));
                    scaffold(mb, a, b, out, y, slab + (top - slab) * std::min(1.0f, shell * 1.5f + 0.3f), true);
                }
            }
        }
    }
    // Scaffolding on a building that's standing: a repair or renovation all
    // the way round while closing in, then on the street side while finishing;
    // a rebuild's last stage the same.
    const bool standingWork = s.kind == SiteKind::Repair || s.kind == SiteKind::Renovation;
    if ((standingWork && (s.stage == Stage::Enclosed || s.stage == Stage::Finishing)) || (framed && s.stage == Stage::Finishing)) {
        const float top = std::max(s.topY - 0.5f, y + 3.0f);
        const glm::vec2 toGate = s.gate - s.centre;
        for (int side = 0; side < 4; ++side) {
            const glm::vec2 a = body.corner(side), b = body.corner(side + 1);
            const glm::vec2 out = glm::normalize(glm::vec2(-(b - a).y, (b - a).x));
            const bool street = glm::dot(out, toGate) > 0.5f * glm::length(toGate);
            if (s.stage == Stage::Finishing && !street)
                continue;
            scaffold(mb, a, b, out, y, top, s.stage == Stage::Enclosed);
        }
    }
    (void)world;
    return mb.data();
}

void ConstructionView::draw(const ConstructionSystem& system, const World& world, const glm::vec3& viewPos, std::vector<MeshInstance>& out,
                            std::vector<redline::LocalLight>* lights, bool night)
{
    std::map<uint32_t, bool> seen;
    for (const Site& s : system.sites()) {
        const float d = glm::length(glm::vec2(viewPos.x, viewPos.z) - s.centre);
        if (d > 700.0f)
            continue;
        seen[s.id] = true;
        Built& b = m_built[s.id];
        const int step = int(s.progress() * 8.0f);
        if (!b.mesh || b.version != s.version || b.step != step) {
            const MeshData data = siteMesh(s, world);
            b.mesh = data.indices.empty() ? nullptr : std::make_unique<redline::Mesh>(data);
            b.version = s.version;
            b.step = step;
        }
        if (b.mesh)
            out.push_back({b.mesh.get(), glm::mat3(1.0f), glm::vec3(0.0f)});
        // A work light on a pole by the gate at night (sites are lit for security).
        if (night && lights && d < 250.0f && s.kind != SiteKind::Bridge)
            lights->push_back({{s.gate.x * 0.3f + s.centre.x * 0.7f, s.baseY + 5.0f, s.gate.y * 0.3f + s.centre.y * 0.7f}, 22.0f,
                               glm::vec3(1.0f, 0.85f, 0.6f) * 12.0f});
    }
    for (auto it = m_built.begin(); it != m_built.end();)
        it = seen.count(it->first) ? std::next(it) : m_built.erase(it);
}

} // namespace sandbox::construction
