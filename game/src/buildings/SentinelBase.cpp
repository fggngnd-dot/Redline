#include "buildings/SentinelBase.h"

#include "Foliage.h"
#include "Grass.h"
#include "Random.h"
#include "Surfaces.h"
#include "buildings/Catalog.h"
#include "buildings/TowerDraw.h"
#include "gear/GearProps.h"
#include "motion/Activities.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <redline/Image.h>
#include <redline/MeshBuilder.h>
#include <redline/Textures.h>

#include <array>
#include <functional>
#include <mutex>
#include <unordered_map>

namespace sandbox::buildings {

namespace {

using redline::Bounds;
using redline::Material;
using redline::MeshBuilder;
using namespace draw;

constexpr float kPi = 3.14159265f;
constexpr float kT = kHalfBase;      // the tower's faces
constexpr float kBay = kTube / 5.0f; // 15 ft column bays, as the tower's

const glm::vec3 kBlack{0.035f, 0.035f, 0.04f};      // black steel and anodised aluminium
const glm::vec3 kTerracottaDark{0.22f, 0.11f, 0.08f}; // storefront canopy frames
const glm::vec3 kOak{0.33f, 0.27f, 0.21f}; // honey white oak, where drawn untextured
const glm::vec3 kOakTex{0.86f, 0.84f, 0.84f}; // the tint on Surfaces::oak (pale white oak planks): a touch cooler than the photo
const glm::vec3 kTerrazzo{0.33f, 0.335f, 0.34f}; // pale grey terrazzo, drawn untextured (smooth)
const glm::vec3 kTravertine{0.86f, 0.8f, 0.68f};
const glm::vec3 kPolished{0.7f, 0.7f, 0.71f}; // the tint on Surfaces::polished for the hall's polished grey floors
const glm::vec3 kClear{0.80f, 0.88f, 0.90f};

std::vector<redline::LocalLight>* g_lamps = nullptr;
std::vector<redline::LocalLight>* g_dayLamps = nullptr;
std::vector<redline::LocalLight>* g_nightLamps = nullptr;

// A lamp (defined with the museum's pictures below; collected into TowerLayout::lamps).
void lamp(const Ctx& c, glm::vec3 at, glm::vec3 colour, float radius, glm::vec3 dir = glm::vec3(0.0f), float coneDeg = 0.0f,
          glm::vec3 half = glm::vec3(0.0f));

void officeWall(const Ctx& c, glm::vec2 a, glm::vec2 b, const glm::vec3& n, float y0, float y1, uint64_t seed);
void downlights(const Ctx& c, const Rect& r, float y, const std::vector<Rect>& holes, float floorY);

// ---- The plan (local metres) --------------------------------------------------------------

struct Plan {
    Rect south, west;  // the annex's two wings (the south wing takes the corner)
    Rect atrium;       // under the skylight, open from the street level up
    Rect atriumUpper;  // the void at levels 2 and 3 (a gallery runs along the tower's face)
    Rect opening;      // the hole in the street-level floor down to LL1
    Rect ll1, ll2;     // the basement levels
    Rect ticketHall;   // the Skydeck entrance hall (street level)
    float jackson0, jackson1; // the Jackson doors along the south face (x)
    float gust0, gust1;       // the gust wall along the south face (x)
};

Plan planFor(glm::vec2 lo, glm::vec2 hi)
{
    Plan p;
    const float x0 = lo.x + 4.0f, z1 = std::min(hi.y - 4.0f, kT + 27.0f);
    p.south = {x0, kT, 38.0f, z1};
    p.west = {x0, 12.0f, -kT, kT};
    p.atrium = {-22.0f, kT, 4.0f, kT + 22.86f};
    p.atriumUpper = {-22.0f, kT + 3.2f, 4.0f, kT + 22.86f};
    p.opening = {-15.0f, kT + 3.2f, -1.0f, kT + 10.6f}; // the well down to LL1: at the tower's end, under the gallery you look from (the long view runs south to the Jackson glass), as the real one
    p.ll1 = p.south;
    p.ll2 = {-kT, -kTube * 0.5f, kTube * 0.5f, z1 - 1.0f};
    p.ticketHall = {x0, kT + 1.5f, -24.0f, z1};
    p.jackson0 = -31.0f;
    p.jackson1 = -23.0f;
    p.gust0 = 6.0f;
    p.gust1 = 24.3f;
    return p;
}

// Stairs and escalators: a straight run along x or z from its top (at `top`, height yTop) down to
// its foot (height yFoot) in the direction `dir` (+1/-1 along its axis).
struct Run {
    bool alongZ;
    float top, dir;    // the top step's edge along the axis, and which way it goes down
    float a0, a1;      // across the axis
    float yTop, yFoot;
    enum Kind { Stair, Escalator, Timber, Lit } kind;
    int risers() const { return std::max(1, int(std::round((yTop - yFoot) / 0.172f))); }
    float length() const { return float(risers()) * 0.3f; }
    float foot() const { return top + dir * length(); }
    // The run's footprint (local x/z).
    Rect rect() const
    {
        const float b0 = std::min(top, foot()), b1 = std::max(top, foot());
        return alongZ ? Rect{a0, b0, a1, b1} : Rect{b0, a0, b1, a1};
    }
};

// The runs: A street -> LL1 and B LL1 -> LL2 (the Skydeck descent, by the ticket hall), C the food
// hall's escalators, D the timber stair to gallery 2, E the black steel stair to gallery 3.
std::vector<Run> runsFor(const Plan& p)
{
    std::vector<Run> r;
    r.push_back({true, p.south.z1 - 3.0f, -1.0f, -31.0f, -27.0f, 0.0f, kLL1, Run::Escalator});
    r.push_back({true, kT + 11.5f, -1.0f, -31.0f, -27.0f, kLL1, kLL2, Run::Escalator});
    r.push_back({true, kT + 3.8f, 1.0f, 10.0f, 13.6f, 0.0f, kLL1, Run::Escalator});
    r.push_back({true, p.atriumUpper.z1, -1.0f, -21.6f, -19.2f, kL2, 0.0f, Run::Timber}); // down from the south gallery, beside the bakery's pavilion
    r.push_back({true, kT + 5.5f, 1.0f, 5.0f, 8.0f, kL3, kL2, Run::Stair});
    return r;
}

// The Wacker grand stair: three flights between black piers, from the doors up to the reception
// gallery (lit glass risers), inside the west tube.
constexpr float kGalleryY = 4.04f;
// The Wacker flights start 3 m in from the doors (open floor before the first step, as the real
// lobby's), 24 risers up to the gallery.
constexpr float kStairFoot = -kT + 3.0f;
constexpr float kGalleryX0 = kStairFoot + 24 * 0.3f, kGalleryX1 = -14.0f;
const float kFlights[3][2] = {{-6.55f, -2.6f}, {-2.0f, 2.0f}, {2.6f, 6.55f}};

// ---- Helpers ----------------------------------------------------------------------------------

// A square beam between two points (local), w across.
void beam(const Ctx& c, glm::vec3 a, glm::vec3 b, float w, const glm::vec3& color, Material m)
{
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f)
        return;
    const glm::vec3 t = d / len;
    glm::vec3 u = std::abs(t.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
    const glm::vec3 s = glm::normalize(glm::cross(t, u));
    u = glm::cross(s, t);
    const float h = w * 0.5f;
    const glm::vec3 o[4] = {(s + u) * h, (-s + u) * h, (-s - u) * h, (s - u) * h};
    for (int k = 0; k < 4; ++k) {
        const glm::vec3 p0 = a + o[k], p1 = a + o[(k + 1) % 4], q0 = b + o[k], q1 = b + o[(k + 1) % 4];
        const glm::vec3 n = glm::normalize(o[k] + o[(k + 1) % 4]);
        quadFacing(c.mb, c.P(p0.x, p0.y, p0.z), c.P(p1.x, p1.y, p1.z), c.P(q1.x, q1.y, q1.z), c.P(q0.x, q0.y, q0.z), n, color, m);
    }
}

// A floor slab over a rectangle minus holes: top surface, an underside 0.3 m down, and the
// slab's edge round each hole.
void slab(const Ctx& c, const Rect& r, float y, const std::vector<Rect>& holes, int tex, const glm::vec3& top, int ceilTex,
          const glm::vec3& under, bool drawUnder = true, Material topMaterial = Material::Interior)
{
    std::vector<Rect> cells;
    subtractRects(r, holes, cells);
    for (const Rect& k : cells) {
        c.mb.texture = tex;
        floorQuad(c, k.x0, k.z0, k.x1, k.z1, y, top, topMaterial);
        if (drawUnder) {
            c.mb.texture = ceilTex;
            floorQuad(c, k.x0, k.z0, k.x1, k.z1, y - 0.3f, under, Material::Interior, true);
        }
    }
    c.mb.texture = -1;
    for (const Rect& h : holes) {
        const Rect e{std::max(h.x0, r.x0), std::max(h.z0, r.z0), std::min(h.x1, r.x1), std::min(h.z1, r.z1)};
        if (e.x1 <= e.x0 || e.z1 <= e.z0)
            continue;
        const glm::vec3 edge = kBlack * 2.0f;
        wallQuad(c, {e.x0, e.z0}, {e.x1, e.z0}, y - 0.3f, y, {0, 0, 1}, edge, Material::Interior);
        wallQuad(c, {e.x0, e.z1}, {e.x1, e.z1}, y - 0.3f, y, {0, 0, -1}, edge, Material::Interior);
        wallQuad(c, {e.x0, e.z0}, {e.x0, e.z1}, y - 0.3f, y, {1, 0, 0}, edge, Material::Interior);
        wallQuad(c, {e.x1, e.z0}, {e.x1, e.z1}, y - 0.3f, y, {-1, 0, 0}, edge, Material::Interior);
    }
}

// A black steel railing along a line (local x/z), on a floor at y: posts, top rail, a mid rail and
// a glass panel (in the glass mesh: see railGlass).
void railing(const Ctx& c, glm::vec2 a, glm::vec2 b, float y)
{
    const float len = glm::length(b - a);
    if (len < 0.05f)
        return;
    const glm::vec2 t = (b - a) / len;
    const int posts = std::max(1, int(len / 1.5f));
    for (int i = 0; i <= posts; ++i) {
        const glm::vec2 p = a + t * (len * float(i) / float(posts));
        boxL(c, {p.x - 0.03f, y, p.y - 0.03f}, {p.x + 0.03f, y + 1.07f, p.y + 0.03f}, kBlack, Material::Metal);
    }
    beam(c, {a.x, y + 1.07f, a.y}, {b.x, y + 1.07f, b.y}, 0.06f, kBlack, Material::Metal);
    beam(c, {a.x, y + 0.12f, a.y}, {b.x, y + 0.12f, b.y}, 0.04f, kBlack, Material::Metal);
    // Vertical bars (the black picket rails of the real atrium), 12 cm apart.
    const int bars = int(len / 0.12f);
    for (int i = 1; i < bars; ++i) {
        const glm::vec2 p = a + t * (len * float(i) / float(bars));
        boxL(c, {p.x - 0.008f, y + 0.12f, p.y - 0.008f}, {p.x + 0.008f, y + 1.04f, p.y + 0.008f}, kBlack, Material::Metal);
    }
}

// Railings round a hole's edges, except along `skip` sides (0 z0, 1 z1, 2 x0, 3 x1).
void railRound(const Ctx& c, const Rect& h, float y, unsigned skip = 0)
{
    if (!(skip & 1))
        railing(c, {h.x0, h.z0}, {h.x1, h.z0}, y);
    if (!(skip & 2))
        railing(c, {h.x0, h.z1}, {h.x1, h.z1}, y);
    if (!(skip & 4))
        railing(c, {h.x0, h.z0}, {h.x0, h.z1}, y);
    if (!(skip & 8))
        railing(c, {h.x1, h.z0}, {h.x1, h.z1}, y);
}

void stairRun(const Ctx& c, const Run& r)
{
    const Surfaces& sf = surfaces();
    const int n = r.risers();
    const float rise = (r.yTop - r.yFoot) / float(n);
    auto box = [&](float b0, float b1, float y0, float y1, float a0, float a1, const glm::vec3& col, Material m) {
        if (r.alongZ)
            boxL(c, {a0, y0, b0}, {a1, y1, b1}, col, m);
        else
            boxL(c, {b0, y0, a0}, {b1, y1, a1}, col, m);
    };
    glm::vec3 step{0.62f, 0.6f, 0.58f};
    int tex = sf.marble;
    if (r.kind == Run::Escalator) {
        step = glm::vec3(0.42f, 0.43f, 0.45f);
        tex = -1;
    } else if (r.kind == Run::Timber) {
        step = kOak;
        tex = -1;
    } else if (r.kind == Run::Lit) { // dark honed granite treads over lit risers, as the real stair
        step = glm::vec3(0.11f, 0.11f, 0.115f);
        tex = -1;
    }
    const float soffit = r.yFoot - 0.25f;
    for (int i = 0; i < n; ++i) {
        // Step i counts up from the foot.
        const float far = r.foot() - r.dir * (float(i) * 0.3f), near = r.foot() - r.dir * (float(i + 1) * 0.3f);
        const float yTop = r.yFoot + rise * float(i + 1);
        if (r.kind == Run::Timber) {
            // An oak tread, 4 cm thick, its nose 2.5 cm proud of a riser set back in shadow.
            const float nose = far + r.dir * 0.025f;
            c.mb.texture = sf.oak;
            box(std::min(nose, near), std::max(nose, near), yTop - 0.045f, yTop, r.a0, r.a1, kOakTex, Material::Interior);
            box(std::min(far, near), std::max(far, near), std::max(soffit, yTop - 0.45f), yTop - 0.045f, r.a0 + 0.01f, r.a1 - 0.01f,
                kOakTex * 0.62f, Material::Interior);
            c.mb.texture = -1;
            continue;
        }
        c.mb.texture = tex;
        box(std::min(far, near), std::max(far, near), std::max(soffit, yTop - 1.2f), yTop, r.a0, r.a1, step, Material::Interior);
        c.mb.texture = -1;
        if (r.kind == Run::Lit)
            box(std::min(far, far + r.dir * 0.006f), std::max(far, far + r.dir * 0.006f), yTop - rise + 0.015f, yTop - 0.035f,
                r.a0 + 0.04f, r.a1 - 0.04f, glm::vec3(0.95f, 0.93f, 0.88f) * 0.32f, Material::Emissive); // each riser a bright, even panel of light
        if (r.kind == Run::Escalator) // the comb lines on each step
            for (float a = r.a0 + 0.1f; a < r.a1 - 0.05f; a += 0.08f)
                box(std::min(far, near), std::max(far, near), yTop, yTop + 0.005f, a, a + 0.02f, step * 0.6f, Material::Metal);
    }
    // Sides: escalators get their balustrades (black skirts, glass, black handrail); stairs a black
    // stringer and rail; the timber stair a solid oak side.
    const float len = r.length();
    for (float a : {r.a0, r.a1}) {
        const float out = a == r.a0 ? -1.0f : 1.0f;
        const float a0 = a + (out < 0 ? -0.12f : 0.0f), a1 = a + (out < 0 ? 0.0f : 0.12f);
        const int segs = 8;
        for (int k = 0; k < segs; ++k) {
            const float t0 = float(k) / segs, t1 = float(k + 1) / segs;
            const float b0 = r.top + r.dir * len * t0, b1 = r.top + r.dir * len * t1;
            const float y0 = r.yTop + (r.yFoot - r.yTop) * t0, y1 = r.yTop + (r.yFoot - r.yTop) * t1;
            if (r.kind == Run::Timber) {
                // A solid oak side panel following the slope (not stepped): its two faces, a cap,
                // and on its inner face a black steel handrail on brackets.
                auto at = [&](float b, float y, float a) { return r.alongZ ? glm::vec3(a, y, b) : glm::vec3(b, y, a); };
                const glm::vec3 nOut = r.alongZ ? glm::vec3(out, 0, 0) : glm::vec3(0, 0, out);
                c.mb.texture = sf.oak;
                for (float face : {a0, a1}) {
                    const glm::vec3 n = face == (out < 0 ? a0 : a1) ? nOut : -nOut;
                    const glm::vec3 q0 = at(b0, y0 - 0.5f, face), q1 = at(b1, y1 - 0.5f, face), q2 = at(b1, y1 + 1.0f, face), q3 = at(b0, y0 + 1.0f, face);
                    quadFacing(c.mb, c.P(q0.x, q0.y, q0.z), c.P(q1.x, q1.y, q1.z), c.P(q2.x, q2.y, q2.z), c.P(q3.x, q3.y, q3.z), n, kOakTex,
                               Material::Interior);
                }
                if (out < 0) { // the closed oak soffit under the treads, between the side panels
                    const glm::vec3 u0 = at(b0, y0 - 0.5f, r.a0), u1 = at(b1, y1 - 0.5f, r.a0), u2 = at(b1, y1 - 0.5f, r.a1), u3 = at(b0, y0 - 0.5f, r.a1);
                    quadFacing(c.mb, c.P(u0.x, u0.y, u0.z), c.P(u1.x, u1.y, u1.z), c.P(u2.x, u2.y, u2.z), c.P(u3.x, u3.y, u3.z), {0, -1, 0},
                               kOakTex * 0.75f, Material::Interior);
                }
                {
                    const glm::vec3 q0 = at(b0, y0 + 1.0f, a0), q1 = at(b1, y1 + 1.0f, a0), q2 = at(b1, y1 + 1.0f, a1), q3 = at(b0, y0 + 1.0f, a1);
                    quadFacing(c.mb, c.P(q0.x, q0.y, q0.z), c.P(q1.x, q1.y, q1.z), c.P(q2.x, q2.y, q2.z), c.P(q3.x, q3.y, q3.z), {0, 1, 0},
                               kOakTex * 1.08f, Material::Interior);
                    const glm::vec3 u0 = at(b0, y0 - 0.5f, a0), u1 = at(b1, y1 - 0.5f, a0), u2 = at(b1, y1 - 0.5f, a1), u3 = at(b0, y0 - 0.5f, a1);
                    quadFacing(c.mb, c.P(u0.x, u0.y, u0.z), c.P(u1.x, u1.y, u1.z), c.P(u2.x, u2.y, u2.z), c.P(u3.x, u3.y, u3.z), {0, -1, 0},
                               kOakTex * 0.7f, Material::Interior);
                }
                c.mb.texture = -1;
                const float ai = out < 0 ? a1 + 0.07f : a0 - 0.07f; // the rail, 7 cm in from the panel
                beam(c, at(b0, y0 + 0.9f, ai), at(b1, y1 + 0.9f, ai), 0.045f, kBlack, Material::Metal);
                if (k % 2 == 0)
                    beam(c, at(b0, y0 + 0.9f, ai), at(b0, y0 + 0.9f, out < 0 ? a1 : a0), 0.02f, kBlack, Material::Metal);
            } else {
                box(std::min(b0, b1), std::max(b0, b1), std::min(y0, y1) - 0.35f, std::max(y0, y1) + (r.kind == Run::Escalator ? 0.15f : 0.05f),
                    a0, a1, kBlack, Material::Metal);
                const float ry = r.kind == Run::Escalator ? 1.0f : 0.95f;
                glm::vec3 p0 = r.alongZ ? glm::vec3((a0 + a1) * 0.5f, y0 + ry, b0) : glm::vec3(b0, y0 + ry, (a0 + a1) * 0.5f);
                glm::vec3 p1 = r.alongZ ? glm::vec3((a0 + a1) * 0.5f, y1 + ry, b1) : glm::vec3(b1, y1 + ry, (a0 + a1) * 0.5f);
                beam(c, p0, p1, 0.07f, kBlack, Material::Metal);
            }
        }
    }
    if (r.kind == Run::Escalator) {
        // The landing plates and the machine pits' covers at both ends.
        for (float b : {r.top, r.foot()}) {
            const float y = b == r.top ? r.yTop : r.yFoot;
            const float b0 = b == r.top ? b - r.dir * 1.2f : b, b1 = b == r.top ? b : b + r.dir * 1.2f;
            box(std::min(b0, b1), std::max(b0, b1), y, y + 0.02f, r.a0, r.a1, glm::vec3(0.55f), Material::Metal);
        }
        // A middle balustrade splits it into a pair (one up, one down).
        const float am = (r.a0 + r.a1) * 0.5f;
        for (int k = 0; k < 8; ++k) {
            const float t0 = float(k) / 8.0f, t1 = float(k + 1) / 8.0f;
            const float b0 = r.top + r.dir * len * t0, b1 = r.top + r.dir * len * t1;
            const float y0 = r.yTop + (r.yFoot - r.yTop) * t0, y1 = r.yTop + (r.yFoot - r.yTop) * t1;
            box(std::min(b0, b1), std::max(b0, b1), std::min(y0, y1) - 0.2f, std::max(y0, y1) + 0.15f, am - 0.12f, am + 0.12f, kBlack,
                Material::Metal);
        }
    }
}

// ---- Outside ------------------------------------------------------------------------------------

void plaza(const Ctx& c, const Plan& p, glm::vec2 lo, glm::vec2 hi)
{
    const Surfaces& sf = surfaces();
    const float base = c.F.base;
    // Concrete under the plaza, granite on top; nothing under the tower or the annex (theirs).
    std::vector<Rect> cover{{-kT, -kT, kT, kT}, p.south, p.west};
    std::vector<Rect> cells;
    subtractRects({lo.x, lo.y, hi.x, hi.y}, cover, cells);
    const glm::vec3 granite{0.5f, 0.49f, 0.5f};
    for (const Rect& k : cells) {
        c.mb.texture = sf.concrete;
        c.mb.box(c.P(k.x0, -base, k.z0), c.P(k.x1, -0.01f, k.z1), glm::vec3(0.9f), Material::Concrete);
        c.mb.texture = sf.sidewalk;
        floorQuad(c, k.x0, k.z0, k.x1, k.z1, 0.0f, granite, Material::Concrete);
    }
    c.mb.texture = -1;
}

void plazaTrees(const Ctx& c, const Plan& p, glm::vec2 lo, glm::vec2 hi)
{
    // Honey locusts in granite planters along Franklin and Adams, the open sides.
    int n = 0;
    auto tree = [&](float x, float z) {
        c.mb.texture = surfaces().limestone;
        boxL(c, {x - 1.4f, 0.0f, z - 1.4f}, {x + 1.4f, 0.55f, z + 1.4f}, glm::vec3(0.36f, 0.35f, 0.36f), Material::Concrete);
        c.mb.texture = -1;
        broadleafTree(c.mb, c.P(x, 0.55f, z), 0x57EE1ull + uint64_t(++n) * 7919ull, 0.85f, false);
    };
    for (float x = lo.x + 10.0f; x < hi.x - 6.0f; x += 9.0f)
        if (x < p.west.x0 - 2.0f || x > -kT + 2.0f)
            tree(x, lo.y + 5.0f);
    for (float z = lo.y + 12.0f; z < hi.y - 6.0f; z += 9.0f)
        if (z < kT - 3.0f || z > p.south.z1 + 2.0f)
            tree(hi.x - 5.0f, z);
    (void)p;
}

// The annex's curtain wall along one side (from a to b, facing n), street to parapet: black
// mullions on the 15 ft bays, spandrel bands at each level, a deep black parapet, and at the
// street the storefronts framed in dark terracotta.
void annexFacade(const Ctx& c, glm::vec2 a, glm::vec2 b, glm::vec3 n, bool storefronts)
{
    const glm::vec2 n2{n.x, n.z};
    const float len = glm::length(b - a);
    const glm::vec2 t = (b - a) / len;
    const int bays = std::max(1, int(std::round(len / kBay)));
    for (int i = 0; i <= bays; ++i) {
        const glm::vec2 p = a + t * (len * float(i) / float(bays));
        const glm::vec2 q0 = p - t * 0.2f, q1 = p + t * 0.2f + n2 * 0.45f;
        boxL(c, {std::min(q0.x, q1.x), 0.0f, std::min(q0.y, q1.y)}, {std::max(q0.x, q1.x), kAnnexRoof + 1.2f, std::max(q0.y, q1.y)}, kBlack,
             Material::Metal);
    }
    for (float y : {kL2, kL3})
        wallQuad(c, a, b, y - 0.55f, y + 0.35f, n, kBlack, Material::Metal, 0.25f);
    wallQuad(c, a, b, kAnnexRoof - 0.6f, kAnnexRoof + 1.2f, n, kBlack, Material::Metal, 0.3f);
    // Parapet's top and back.
    const glm::vec2 in = -n2 * 0.4f;
    boxL(c, {std::min(a.x, b.x + in.x), kAnnexRoof, std::min(a.y, b.y + in.y)}, {std::max(a.x, b.x + in.x), kAnnexRoof + 1.2f, std::max(a.y, b.y + in.y)},
         kBlack, Material::Plain);
    if (storefronts)
        for (int i = 0; i < bays; i += 2) {
            // A dark terracotta frame round every other bay: jambs and a deep head over the door/window.
            const glm::vec2 p0 = a + t * (len * float(i) / float(bays)), p1 = a + t * (len * float(i + 1) / float(bays));
            const glm::vec2 o = n2 * 0.6f;
            auto frame = [&](glm::vec2 s0, glm::vec2 s1, float y0, float y1) {
                const glm::vec2 m0 = glm::min(s0, s1 + o), m1 = glm::max(s0, s1 + o);
                boxL(c, {m0.x, y0, m0.y}, {m1.x, y1, m1.y}, kTerracottaDark, Material::Plain);
            };
            frame(p0 + t * 0.2f, p0 + t * 0.55f, 0.0f, 4.3f);
            frame(p1 - t * 0.55f, p1 - t * 0.2f, 0.0f, 4.3f);
            frame(p0 + t * 0.2f, p1 - t * 0.2f, 3.6f, 4.3f);
        }
}

// The skylight over the atrium: a barrel of glass curving from the tower's face to the annex's
// south side, on a pale grey steel diagrid (12 x 20 cells, 240 panes).
constexpr int kVaultX = 12, kVaultArc = 20;
const glm::vec3 kVaultSteel{0.62f, 0.63f, 0.64f}; // pale grey, as the new skylight's frame (the old steel below stays black)
glm::vec3 vaultPoint(const Plan& p, float u, float v)
{
    // u along x (0..1), v across the arc (0..1, the tower's face to the south side).
    const float x = glm::mix(p.atrium.x0, p.atrium.x1, u);
    const float z = glm::mix(p.atrium.z0, p.atrium.z1, v);
    const float y = kAnnexRoof + 0.6f + 6.0f * std::sin(kPi * v) * (0.75f + 0.25f * std::sin(kPi * u));
    return {x, y, z};
}

void vaultFrame(const Ctx& c, const Plan& p, bool far)
{
    if (far)
        return;
    // Diagonals both ways through each cell, and the arcs at the ends.
    for (int i = 0; i < kVaultX; ++i)
        for (int j = 0; j < kVaultArc; ++j) {
            const float u0 = float(i) / kVaultX, u1 = float(i + 1) / kVaultX, v0 = float(j) / kVaultArc, v1 = float(j + 1) / kVaultArc;
            beam(c, vaultPoint(p, u0, v0), vaultPoint(p, u1, v1), 0.07f, kVaultSteel, Material::Metal);
            beam(c, vaultPoint(p, u1, v0), vaultPoint(p, u0, v1), 0.07f, kVaultSteel, Material::Metal);
        }
    for (int j = 0; j < kVaultArc; ++j)
        for (float u : {0.0f, 1.0f})
            beam(c, vaultPoint(p, u, float(j) / kVaultArc), vaultPoint(p, u, float(j + 1) / kVaultArc), 0.3f, kVaultSteel, Material::Metal);
    for (float v : {0.0f, 1.0f})
        beam(c, vaultPoint(p, 0.0f, v), vaultPoint(p, 1.0f, v), 0.35f, kVaultSteel, Material::Metal);
}

void vaultGlass(const Ctx& c, const Plan& p)
{
    for (int i = 0; i < kVaultX; ++i)
        for (int j = 0; j < kVaultArc; ++j) {
            const float u0 = float(i) / kVaultX, u1 = float(i + 1) / kVaultX, v0 = float(j) / kVaultArc, v1 = float(j + 1) / kVaultArc;
            const glm::vec3 a = vaultPoint(p, u0, v0), b = vaultPoint(p, u1, v0), d = vaultPoint(p, u1, v1), e = vaultPoint(p, u0, v1);
            const glm::vec3 nrm = glm::normalize(glm::cross(e - a, b - a));
            const glm::vec3 up = nrm.y > 0 ? nrm : -nrm;
            for (float s : {1.0f, -1.0f})
                quadFacing(c.mb, c.P(a.x, a.y, a.z), c.P(b.x, b.y, b.z), c.P(d.x, d.y, d.z), c.P(e.x, e.y, e.z), up * s, kClear,
                           Material::Glass);
        }
    // The two end lunettes: glass fans down to the roof line.
    for (float u : {0.0f, 1.0f})
        for (int j = 0; j < kVaultArc; ++j) {
            const glm::vec3 a = vaultPoint(p, u, float(j) / kVaultArc), b = vaultPoint(p, u, float(j + 1) / kVaultArc);
            const glm::vec3 a0{a.x, kAnnexRoof, a.z}, b0{b.x, kAnnexRoof, b.z};
            for (float s : {1.0f, -1.0f})
                quadFacing(c.mb, c.P(a0.x, a0.y, a0.z), c.P(b0.x, b0.y, b0.z), c.P(b.x, b.y, b.z), c.P(a.x, a.y, a.z), {s, 0, 0}, kClear,
                           Material::Glass);
        }
}

// The roof garden: native prairie grasses and wildflowers in deep beds, bur oaks, and paver paths
// curving through, against the building's square lines (as OLIN's). 2,800 m2.
void roofGarden(const Ctx& c, const Plan& p, bool far)
{
    const Surfaces& sf = surfaces();
    const float y = kAnnexRoof;
    // The roof: soil where it's planted, gravel at the edges.
    std::vector<Rect> cells;
    subtractRects(p.south, {p.atrium}, cells);
    cells.push_back(p.west);
    for (const Rect& k : cells) {
        c.mb.texture = sf.roofGravel;
        floorQuad(c, k.x0, k.z0, k.x1, k.z1, y, glm::vec3(0.5f), Material::Plain);
        // The bed: dark soil, a curb round it.
        const Rect b{k.x0 + 1.2f, k.z0 + 1.2f, k.x1 - 1.2f, k.z1 - 1.2f};
        if (b.x1 - b.x0 < 2.0f || b.z1 - b.z0 < 2.0f)
            continue;
        c.mb.texture = sf.concrete;
        boxL(c, {b.x0, y, b.z0}, {b.x1, y + 0.45f, b.z1}, glm::vec3(0.42f), Material::Concrete);
        c.mb.texture = -1;
        floorQuad(c, b.x0 + 0.15f, b.z0 + 0.15f, b.x1 - 0.15f, b.z1 - 0.15f, y + 0.46f, glm::vec3(0.2f, 0.15f, 0.1f), Material::Plain);
    }
    c.mb.texture = -1;
    if (far)
        return;
    // A path winding the length of the south wing, and one down the west wing.
    auto pathAt = [&](float x) { return kT + 13.5f + 4.5f * std::sin((x - p.south.x0) * 0.09f); };
    c.mb.texture = sf.sidewalk;
    for (float x = p.south.x0 + 1.5f; x < p.south.x1 - 1.5f; x += 1.0f) {
        if (x > p.atrium.x0 - 1.0f && x < p.atrium.x1 + 1.0f)
            continue;
        const float z0 = pathAt(x), z1 = pathAt(x + 1.0f);
        quadFacing(c.mb, c.P(x, y + 0.48f, z0 - 1.2f), c.P(x + 1.0f, y + 0.48f, z1 - 1.2f), c.P(x + 1.0f, y + 0.48f, z1 + 1.2f),
                   c.P(x, y + 0.48f, z0 + 1.2f), {0, 1, 0}, glm::vec3(0.72f, 0.7f, 0.66f), Material::Concrete);
    }
    for (float z = p.west.z0 + 1.5f; z < p.west.z1; z += 1.0f) {
        const float x0 = (p.west.x0 + p.west.x1) * 0.5f + 3.0f * std::sin(z * 0.12f), x1 = (p.west.x0 + p.west.x1) * 0.5f + 3.0f * std::sin((z + 1.0f) * 0.12f);
        quadFacing(c.mb, c.P(x0 - 1.1f, y + 0.48f, z), c.P(x0 + 1.1f, y + 0.48f, z), c.P(x1 + 1.1f, y + 0.48f, z + 1.0f),
                   c.P(x1 - 1.1f, y + 0.48f, z + 1.0f), {0, 1, 0}, glm::vec3(0.72f, 0.7f, 0.66f), Material::Concrete);
    }
    c.mb.texture = -1;
    // Grasses and flowers, thick away from the paths; oaks and benches along them.
    Random rng(0x5E17BA5Eull);
    for (const Rect& k : cells) {
        const float area = (k.x1 - k.x0) * (k.z1 - k.z0);
        const int tufts = int(area * 0.55f);
        for (int i = 0; i < tufts; ++i) {
            const float x = rng.range(k.x0 + 1.6f, k.x1 - 1.6f), z = rng.range(k.z0 + 1.6f, k.z1 - 1.6f);
            if (&k != &cells.back() && std::abs(z - pathAt(x)) < 1.6f)
                continue;
            if (&k == &cells.back() && std::abs(x - ((p.west.x0 + p.west.x1) * 0.5f + 3.0f * std::sin(z * 0.12f))) < 1.5f)
                continue;
            const int pic = rng.unit() < 0.55f ? 1 : (rng.unit() < 0.6f ? 0 : (rng.unit() < 0.5f ? 2 : 3));
            grassTuft(c.mb, c.P(x, y + 0.46f, z), rng.next(), pic, rng.range(0.5f, 1.2f), 3);
        }
    }
    int n = 0;
    for (float x = p.south.x0 + 6.0f; x < p.south.x1 - 4.0f; x += 11.0f) {
        if (x > p.atrium.x0 - 4.0f && x < p.atrium.x1 + 4.0f)
            continue;
        const float z = pathAt(x) + ((++n % 2) ? 5.0f : -5.0f);
        broadleafTree(c.mb, c.P(x, y + 0.46f, z), 0xB0A4ull + uint64_t(n) * 104729ull, 0.75f, false);
        // A bench beside the path.
        const float bz = pathAt(x + 3.0f) + ((n % 2) ? 1.6f : -1.6f);
        c.mb.texture = -1;
        boxL(c, {x + 2.0f, y + 0.48f, bz - 0.25f}, {x + 4.0f, y + 0.95f, bz + 0.25f}, kOak, Material::Plain);
        c.mb.texture = -1;
    }
}

// The Wacker entrance across the whole west tube's face, five bays (as the real tower's since its
// renovation): the tube's black columns standing on the pavement, a black spandrel over the
// lobby's two storeys of opening, broad granite steps before it, street lights on the steel.
void wackerPortal(const Ctx& c)
{
    const float x = -kT, half = kTube * 0.5f, top = 7.3f, head = 9.6f;
    const glm::vec3 kBlackSteel{0.045f, 0.05f, 0.058f};
    // The spandrel over the opening, up to where the tower's fins begin, and its soffit.
    boxL(c, {x - 0.5f, top, -half}, {x + 0.4f, head, half}, kBlackSteel, Material::Interior, false);
    signAt(c, "SENTINEL TOWER", {x - 0.52f, top + 1.15f, 0.0f}, {-1, 0, 0}, 0.62f, kBay * 3.0f);
    // Dark grey granite before the doors in two broad, shallow steps the width of the five bays,
    // each nosing a paler band.
    const glm::vec3 granite{0.3f, 0.3f, 0.31f};
    floorQuad(c, x - 6.0f, -half - 1.0f, x - 3.4f, half + 1.0f, 0.012f, granite, Material::Plain);
    boxL(c, {x - 3.4f, 0.0f, -half - 0.6f}, {x - 1.7f, 0.07f, half + 0.6f}, granite * 0.95f, Material::Plain);
    // (The upper step lies under the spandrel and the tower: Interior, so no snow settles on it.)
    boxL(c, {x - 1.7f, 0.0f, -half - 0.2f}, {x + 0.4f, 0.14f, half + 0.2f}, granite * 0.9f, Material::Interior);
    for (const auto& [nx, ny] : {std::pair{x - 3.4f, 0.07f}, std::pair{x - 1.7f, 0.14f}})
        boxL(c, {nx - 0.002f, ny - 0.03f, -half - (ny < 0.1f ? 0.6f : 0.2f)}, {nx + 0.06f, ny + 0.002f, half + (ny < 0.1f ? 0.6f : 0.2f)},
             granite * 1.6f, Material::Plain);
    // Street light on the steel: lamps on the pavement's poles and in the spandrel's soffit wash
    // the columns' faces (by day the sky does it).
    for (float z : {-kBay * 2.0f, 0.0f, kBay * 2.0f})
        addLamp(c, {x - 4.5f, 5.5f, z}, glm::vec3(1.0f, 0.86f, 0.66f) * 9.0f, 14.0f, glm::normalize(glm::vec3(1.0f, -0.25f, 0.0f)), 80.0f, {},
                LampWhen::Night);
    for (int k = -2; k <= 2; ++k)
        addLamp(c, {x - 0.6f, top - 0.15f, float(k) * kBay}, glm::vec3(1.0f, 0.9f, 0.75f) * 3.0f, 6.0f, {0, -1, 0}, 70.0f);
}

// "The gust wall": the Jackson facade's tilted steel tiles, each turned by the lake wind as it
// gusts across the wall (Shy Town's own piece, in the spirit of the real annex's wall).
void gustWall(const Ctx& c, const Plan& p)
{
    const float z = p.south.z1 + 0.5f, y0 = 4.6f, y1 = 13.7f;
    boxL(c, {p.gust0, y0, p.south.z1}, {p.gust1, y1, z - 0.06f}, glm::vec3(0.025f), Material::Plain);
    const float cell = 0.42f;
    for (float y = y0 + 0.05f; y < y1 - cell; y += cell)
        for (float x = p.gust0 + 0.05f; x < p.gust1 - cell; x += cell) {
            const float g = std::sin(x * 0.35f + y * 0.22f) * 0.6f + std::sin(x * 0.11f - y * 0.5f + 1.3f) * 0.4f;
            const float tilt = g * 0.7f; // radians about the tile's horizontal axis
            const float h = cell * 0.44f;
            const glm::vec3 m{x + cell * 0.5f, y + cell * 0.5f, z};
            const glm::vec3 up{0.0f, std::cos(tilt) * h, std::sin(tilt) * h};
            const glm::vec3 side{h, 0.0f, 0.0f};
            const glm::vec3 a = m - side - up, b = m + side - up, d = m + side + up, e = m - side + up;
            const float shade = 0.55f + 0.25f * g;
            quadFacing(c.mb, c.P(a.x, a.y, a.z), c.P(b.x, b.y, b.z), c.P(d.x, d.y, d.z), c.P(e.x, e.y, e.z),
                       glm::normalize(glm::vec3(0.0f, -std::sin(tilt), std::cos(tilt))), glm::vec3(shade), Material::Metal);
        }
}

// ---- Inside -----------------------------------------------------------------------------------

void basementShell(const Ctx& c, const Plan& p)
{
    const Surfaces& sf = surfaces();
    const glm::vec3 wall{0.16f, 0.16f, 0.17f}, ceil{0.07f};
    // LL2: floor, black open ceiling 4.4 m up, walls.
    const std::vector<Run> runs = runsFor(p);
    std::vector<Rect> ll2Ceil{runs[1].rect()};
    for (float x : {-8.5f, -5.1f})
        ll2Ceil.push_back({x, -5.2f, x + 3.4f, -1.8f});
    // (LL2's floor, dark poured resin, is laid by museum() with the exhibits' light baked into it.)
    std::vector<Rect> cells;
    subtractRects(p.ll2, ll2Ceil, cells);
    for (const Rect& k : cells)
        floorQuad(c, k.x0, k.z0, k.x1, k.z1, kLL1 - 0.6f, ceil, Material::Interior, true);
    const float ll2Top = kLL1 - 0.6f;
    auto walls = [&](const Rect& r, float y0, float y1, const glm::vec3& col, int tex) {
        c.mb.texture = tex;
        wallQuad(c, {r.x0, r.z0}, {r.x1, r.z0}, y0, y1, {0, 0, 1}, col, Material::Interior);
        wallQuad(c, {r.x0, r.z1}, {r.x1, r.z1}, y0, y1, {0, 0, -1}, col, Material::Interior);
        wallQuad(c, {r.x0, r.z0}, {r.x0, r.z1}, y0, y1, {1, 0, 0}, col, Material::Interior);
        wallQuad(c, {r.x1, r.z0}, {r.x1, r.z1}, y0, y1, {-1, 0, 0}, col, Material::Interior);
        c.mb.texture = -1;
    };
    walls(p.ll2, kLL2, ll2Top, wall, sf.plaster);
    // Exposed ducts and cable trays under the black ceiling.
    for (float x = p.ll2.x0 + 4.0f; x < p.ll2.x1; x += 9.0f) {
        const glm::vec3 a{x, ll2Top - 0.3f, p.ll2.z0 + 1.0f}, b{x, ll2Top - 0.3f, p.ll2.z1 - 1.0f};
        c.mb.loft({{c.P(a.x, a.y, a.z), 0.22f, 0.22f, glm::vec3(0.12f)}, {c.P(b.x, b.y, b.z), 0.22f, 0.22f, glm::vec3(0.12f)}},
                  {1, 0, 0}, {0, 1, 0}, 10, Material::Interior);
    }
    // LL1: the food hall's lower level, terrazzo floor; walls of board-formed concrete.
    std::vector<Rect> ll1Holes{runs[1].rect()};
    slab(c, p.ll1, kLL1, ll1Holes, -1, kTerrazzo, -1, ceil, true);
    walls(p.ll1, kLL1, -0.3f, glm::vec3(0.55f, 0.53f, 0.5f), sf.concreteWall);
    railRound(c, runs[1].rect(), kLL1, 2); // the escalators' top (z1) end stays open
    // Where LL1 doesn't reach over LL2 (under the tower), LL2's walls go on up to the lobby slab.
}

void annexInside(const Ctx& c, const Plan& p)
{
    const std::vector<Run> runs = runsFor(p);
    // Street level: terrazzo, holes for the opening and the runs down.
    std::vector<Rect> gHoles{p.opening, runs[0].rect(), runs[2].rect()};
    // Under the vault the floor is a shade paler (polished, in the skylight's light). It stays an
    // indoor surface: sunlit, the diagrid's shadow aliased into stripes.
    std::vector<Rect> gOuter = gHoles;
    gOuter.push_back(p.atrium);
    // Polished grey concrete, as the real hall's (a shade darker where the counters are).
    const Surfaces& sf = surfaces();
    slab(c, p.south, 0.0f, gOuter, sf.polished, kPolished, -1, glm::vec3(0.12f));
    slab(c, p.west, 0.0f, {}, sf.polished, kPolished, -1, glm::vec3(0.12f));
    slab(c, p.atrium, 0.0f, gHoles, sf.polished, kPolished * 0.78f, -1, glm::vec3(0.12f));
    { // The well's rail: straight along the gallery side, its far corners bent across at 45 degrees
      // (the real well's angled rail); the floor fills the corners it leaves.
        const Rect& w = p.opening;
        const float k = 2.2f;
        const glm::vec2 pts[] = {{w.x0, w.z0}, {w.x1, w.z0}, {w.x1, w.z1 - k}, {w.x1 - k, w.z1}, {w.x0 + k, w.z1}, {w.x0, w.z1 - k}, {w.x0, w.z0}};
        for (int i = 0; i + 1 < 7; ++i)
            railing(c, pts[i], pts[i + 1], 0.0f);
        c.mb.texture = sf.polished;
        for (const auto& [corner, a, b] : {std::tuple{glm::vec2(w.x1, w.z1), glm::vec2(w.x1, w.z1 - k), glm::vec2(w.x1 - k, w.z1)},
                                           std::tuple{glm::vec2(w.x0, w.z1), glm::vec2(w.x0 + k, w.z1), glm::vec2(w.x0, w.z1 - k)}}) {
            const glm::vec3 A = c.P(corner.x, 0.0f, corner.y), B = c.P(a.x, 0.0f, a.y), C = c.P(b.x, 0.0f, b.y);
            c.mb.triangle(A, B, C, kPolished * 0.78f, Material::Interior);
            c.mb.triangle(A, C, B, kPolished * 0.78f, Material::Interior);
        }
        c.mb.texture = -1;
    }
    railRound(c, runs[0].rect(), 0.0f, 2);
    railRound(c, runs[2].rect(), 0.0f, 1);
    // Galleries 2 and 3: round the atrium's void; black ceilings with the services showing.
    std::vector<Rect> l2Holes{p.atriumUpper, runs[3].rect()}, l3Holes{p.atriumUpper, runs[4].rect()};
    for (const Rect& wing : {p.south, p.west}) {
        // Warm oak soffits under the galleries, as the real hall's, with downlights in them.
        slab(c, wing, kL2, wing.x1 <= -kT + 0.01f ? std::vector<Rect>{} : l2Holes, sf.polished, kPolished, sf.oak, kOakTex * 0.95f);
        slab(c, wing, kL3, wing.x1 <= -kT + 0.01f ? std::vector<Rect>{} : l3Holes, sf.polished, kPolished * 0.95f, sf.oak, kOakTex * 0.95f);
        if (wing.x1 > -kT + 0.01f) {
            downlights(c, wing, kL2 - 0.3f, {p.atriumUpper, runs[3].rect()}, 0.0f);
            downlights(c, wing, kL3 - 0.3f, {p.atriumUpper, runs[4].rect()}, kL2);
        }
    }
    // The roof's underside.
    std::vector<Rect> cells;
    subtractRects(p.south, {p.atrium}, cells);
    cells.push_back(p.west);
    for (const Rect& k : cells)
        floorQuad(c, k.x0, k.z0, k.x1, k.z1, kAnnexRoof - 0.4f, glm::vec3(0.1f), Material::Interior, true);
    downlights(c, p.south, kAnnexRoof - 0.4f, {p.atrium}, kL3);
    for (float y : {kL2, kL3}) {
        // Rails along the void's open sides (the gallery on the tower's face is the void's z0 side).
        railing(c, {p.atriumUpper.x0, p.atriumUpper.z0}, {p.atriumUpper.x1, p.atriumUpper.z0}, y);
        railing(c, {p.atriumUpper.x0, p.atriumUpper.z0}, {p.atriumUpper.x0, p.atriumUpper.z1}, y);
        railing(c, {p.atriumUpper.x1, p.atriumUpper.z0}, {p.atriumUpper.x1, p.atriumUpper.z1}, y);
        if (y == kL2) { // the oak stair comes up through the south rail
            railing(c, {p.atriumUpper.x0, p.atriumUpper.z1}, {runs[3].a0, p.atriumUpper.z1}, y);
            railing(c, {runs[3].a1, p.atriumUpper.z1}, {p.atriumUpper.x1, p.atriumUpper.z1}, y);
        } else
            railing(c, {p.atriumUpper.x0, p.atriumUpper.z1}, {p.atriumUpper.x1, p.atriumUpper.z1}, y);
    }
    railRound(c, runs[4].rect(), kL3, 1);
    for (const Run& r : runs)
        stairRun(c, r);
    // The atrium's own columns: black steel, carrying the galleries and the skylight's edge.
    for (float x : {p.atrium.x0, p.atrium.x1})
        for (float z = p.atrium.z0 + kBay; z < p.atrium.z1 + 0.1f; z += kBay)
            boxL(c, {x - 0.3f, 0.0f, z - 0.3f}, {x + 0.3f, kAnnexRoof, z + 0.3f}, kBlack, Material::Metal);
    // Glazed offices round the void at levels 2 and 3, as the real annex's upper floors: on the
    // tower's face behind the gallery, and across the far (south) side, set back behind its walk.
    for (float y : {kL2, kL3}) {
        officeWall(c, {p.atrium.x0 + 0.4f, kT + 0.04f}, {p.atrium.x1 - 0.4f, kT + 0.04f}, {0, 0, 1}, y, y + kL3 - kL2 - 0.3f, 0x0FF1CEull + uint64_t(y));
        const float wz = p.atriumUpper.z1 + 1.6f;
        officeWall(c, {p.atrium.x1 - 0.4f, wz}, {p.atrium.x0 + 0.4f, wz}, {0, 0, -1}, y, y + kL3 - kL2 - 0.3f, 0x50F1CEull + uint64_t(y));
    }
}

// A wall of glazed offices along a line (local), facing n, from floor y0 to ceiling y1: floor-to-
// ceiling panes 1.52 m wide (the tower's 5 ft module) between black mullions, a black spandrel
// at the ceiling, and behind each run of three panes an office (the window shader's rooms).
void officeWall(const Ctx& c, glm::vec2 a, glm::vec2 b, const glm::vec3& n, float y0, float y1, uint64_t seed)
{
    const float len = glm::length(b - a);
    if (len < 1.0f)
        return;
    const glm::vec2 t = (b - a) / len;
    const int panes = std::max(1, int(std::round(len / 1.524f)));
    const float w = len / float(panes), glassTop = y1 - 0.55f;
    Random rng(seed);
    const glm::vec3 nn = n;
    float roomSeed = rng.unit(), roomBlind = 0.0f;
    for (int i = 0; i < panes; ++i) {
        if (i % 3 == 0)
            roomSeed = rng.unit();
        const glm::vec2 p0 = a + t * (w * float(i)), p1 = a + t * (w * float(i + 1));
        const glm::vec3 bl = c.P(p0.x, y0, p0.y), br = c.P(p1.x, y0, p1.y), tr = c.P(p1.x, glassTop, p1.y), tl = c.P(p0.x, glassTop, p0.y);
        const size_t first = c.mb.vertexCount();
        c.mb.texture = -1;
        quadFacing(c.mb, bl, br, tr, tl, nn, {buildings::roomCode(buildings::Room::Office, roomSeed), 3.0f * w / 4.0f, (glassTop - y0) / 4.0f},
                   Material::Window);
        // Where the pane sits in its room: thirds across, the whole height.
        auto& verts = c.mb.data().vertices;
        const float u0 = float(i % 3) / 3.0f, u1 = u0 + 1.0f / 3.0f;
        for (size_t k = first; k < verts.size(); ++k) {
            const glm::vec3 d = verts[k].position - bl;
            const bool right = glm::dot(d, br - bl) > 0.5f * glm::dot(br - bl, br - bl);
            const bool top = d.y > 0.5f * (glassTop - y0);
            verts[k].uv = {right ? u1 : u0, top ? 0.0f : 1.0f};
        }
        // Roller blinds, part down, one height per room (as the real offices': nobody leaves them
        // all up), in warm linen (the coated glass in front is in the glass mesh: buildBaseGlass).
        if (i % 3 == 0)
            roomBlind = rng.range(0.15f, 0.7f) * (rng.unit() < 0.25f ? 0.0f : 1.0f);
        const glm::vec2 off = glm::vec2(nn.x, nn.z) * 0.02f;
        if (roomBlind > 0.0f) {
            const float by = glassTop - roomBlind * (glassTop - y0);
            quadFacing(c.mb, c.P(p0.x + off.x, by, p0.y + off.y), c.P(p1.x + off.x, by, p1.y + off.y), c.P(p1.x + off.x, glassTop, p1.y + off.y),
                       c.P(p0.x + off.x, glassTop, p0.y + off.y), nn, glm::vec3(0.62f, 0.56f, 0.46f), Material::Interior);
            boxL(c, {std::min(p0.x, p1.x) + off.x, by - 0.03f, std::min(p0.y, p1.y) + off.y - 0.01f},
                 {std::max(p0.x, p1.x) + off.x, by, std::max(p0.y, p1.y) + off.y + 0.01f}, glm::vec3(0.2f), Material::Interior);
        }
        // The mullion on the pane's left edge.
        const glm::vec2 m = p0 + glm::vec2(nn.x, nn.z) * 0.05f;
        boxL(c, {m.x - 0.035f, y0, m.y - 0.035f}, {m.x + 0.035f, glassTop, m.y + 0.035f}, kBlack, Material::Metal);
    }
    // The spandrel over the glass, a sill rail.
    const glm::vec2 o = glm::vec2(nn.x, nn.z) * 0.06f;
    wallQuad(c, a + o, b + o, glassTop, y1, nn, kBlack * 1.6f, Material::Interior);
    beam(c, {a.x + o.x, glassTop, a.y + o.y}, {b.x + o.x, glassTop, b.y + o.y}, 0.09f, kBlack, Material::Metal);
}

// Recessed downlights in a soffit at height y over the rectangle r (minus holes): a warm disc
// every 2.4 m, and a real lamp under every third row (the room's light does the rest).
void downlights(const Ctx& c, const Rect& r, float y, const std::vector<Rect>& holes, float floorY)
{
    int row = 0;
    for (float z = r.z0 + 1.2f; z < r.z1 - 0.6f; z += 2.4f, ++row) {
        int col = 0;
        for (float x = r.x0 + 1.2f; x < r.x1 - 0.6f; x += 2.4f, ++col) {
            bool inHole = false;
            for (const Rect& h : holes)
                inHole = inHole || (x > h.x0 - 0.4f && x < h.x1 + 0.4f && z > h.z0 - 0.4f && z < h.z1 + 0.4f);
            if (inHole)
                continue;
            boxL(c, {x - 0.09f, y - 0.012f, z - 0.09f}, {x + 0.09f, y + 0.001f, z + 0.09f}, glm::vec3(1.0f, 0.86f, 0.62f) * 1.6f,
                 Material::Emissive, false);
            if (row % 3 == 1 && col % 3 == 1)
                lamp(c, {x, y - 0.05f, z}, glm::vec3(1.0f, 0.78f, 0.52f) * 2.2f, (y - floorY) * 1.6f + 1.0f, {0.0f, -1.0f, 0.0f}, 75.0f);
        }
    }
}

// A lit menu board (local box o..o+size facing n): a dark frame, a warm-white panel, lines of
// text and a few price columns in dark ink.
void menuBoard(const Ctx& c, glm::vec3 lo, glm::vec3 hi, const glm::vec3& n, uint64_t seed)
{
    boxL(c, lo, hi, glm::vec3(0.06f), Material::Interior);
    const glm::vec3 push = n * 0.012f;
    const bool alongX = std::abs(n.z) > 0.5f;
    const float w = alongX ? hi.x - lo.x : hi.z - lo.z, h = hi.y - lo.y;
    const float face = alongX ? (n.z > 0 ? hi.z : lo.z) : (n.x > 0 ? hi.x : lo.x);
    auto panel = [&](float u0, float u1, float v0, float v1, float d, const glm::vec3& col, Material m) {
        const float a0 = (alongX ? lo.x : lo.z) + u0, a1 = (alongX ? lo.x : lo.z) + u1;
        const float f = face + (alongX ? n.z : n.x) * d;
        if (alongX)
            boxL(c, {a0, lo.y + v0, std::min(face, f)}, {a1, lo.y + v1, std::max(face, f)}, col, m);
        else
            boxL(c, {std::min(face, f), lo.y + v0, a0}, {std::max(face, f), lo.y + v1, a1}, col, m);
    };
    (void)push;
    panel(0.05f, w - 0.05f, 0.05f, h - 0.05f, 0.012f, glm::vec3(0.92f, 0.86f, 0.72f) * 1.25f, Material::Emissive);
    Random rng(seed);
    const int cols = w > 1.6f ? 2 : 1;
    for (int k = 0; k < cols; ++k) {
        const float cx = 0.12f + float(k) * (w - 0.1f) / float(cols);
        const float cw = (w - 0.1f) / float(cols) - 0.15f;
        panel(cx, cx + cw * 0.6f, h - 0.2f, h - 0.13f, 0.016f, glm::vec3(0.55f, 0.08f, 0.05f), Material::Interior); // a heading
        for (int line = 0; line < 7; ++line) {
            const float v = h - 0.3f - float(line) * (h - 0.4f) / 7.0f;
            if (v < 0.1f)
                break;
            panel(cx, cx + cw * rng.range(0.4f, 0.7f), v - 0.025f, v, 0.016f, glm::vec3(0.05f), Material::Interior);
            panel(cx + cw * 0.85f, cx + cw * 0.97f, v - 0.025f, v, 0.016f, glm::vec3(0.05f), Material::Interior); // the price
        }
    }
}

// A timber food kiosk (5 x 3.5 m), as the real hall's stalls: oak counters round three sides with
// a quartz top and a lit glass case of the day's food, a black back wall of lit menus over the
// kitchen line (an espresso machine or a grill, a fridge, the till), an oak canopy carrying the
// stall's name and a row of pendants.
void kiosk(const Ctx& c, glm::vec2 at, float yaw, float y, const char* sign, uint64_t seed)
{
    const Surfaces& sf = surfaces();
    const glm::vec2 fw{std::sin(yaw), std::cos(yaw)}, rt{fw.y, -fw.x};
    auto P2 = [&](float r, float f) { return at + rt * r + fw * f; };
    auto obox = [&](float r0, float f0, float r1, float f1, float y0, float y1, const glm::vec3& col, Material m) {
        const glm::vec2 a = P2(r0, f0), b = P2(r1, f1);
        boxL(c, {std::min(a.x, b.x), y0, std::min(a.y, b.y)}, {std::max(a.x, b.x), y1, std::max(a.y, b.y)}, col, m);
    };
    c.mb.texture = sf.oak;
    obox(-2.5f, 1.2f, 2.5f, 1.75f, y + 0.1f, y + 1.05f, kOakTex, Material::Interior);   // front counter
    obox(-2.5f, -1.75f, -1.95f, 1.2f, y + 0.1f, y + 1.05f, kOakTex, Material::Interior); // sides
    obox(1.95f, -1.75f, 2.5f, 1.2f, y + 0.1f, y + 1.05f, kOakTex, Material::Interior);
    obox(-2.7f, -1.95f, 2.7f, 1.95f, y + 3.0f, y + 3.5f, kOakTex * 0.9f, Material::Interior); // the canopy
    c.mb.texture = -1;
    obox(-2.45f, 1.25f, 2.45f, 1.7f, y, y + 0.1f, glm::vec3(0.03f), Material::Interior); // a black plinth
    obox(-2.4f, 1.72f, 2.4f, 1.76f, y + 0.02f, y + 0.08f, glm::vec3(1.0f, 0.82f, 0.55f) * 1.4f, Material::Emissive); // toe light
    obox(-2.55f, 1.15f, 2.55f, 1.8f, y + 1.05f, y + 1.1f, glm::vec3(0.86f, 0.86f, 0.84f), Material::Interior); // quartz top
    obox(-2.55f, -1.8f, -1.9f, 1.15f, y + 1.05f, y + 1.1f, glm::vec3(0.86f, 0.86f, 0.84f), Material::Interior);
    obox(1.9f, -1.8f, 2.55f, 1.15f, y + 1.05f, y + 1.1f, glm::vec3(0.86f, 0.86f, 0.84f), Material::Interior);
    // The glass case on the counter: a black frame, the lit trays of food under it.
    Random rng(seed);
    obox(-1.9f, 1.25f, 0.6f, 1.7f, y + 1.1f, y + 1.13f, glm::vec3(1.0f, 0.93f, 0.8f) * 1.2f, Material::Emissive);
    for (float r = -1.8f; r < 0.5f; r += 0.42f) {
        const glm::vec3 food(rng.range(0.45f, 0.9f), rng.range(0.25f, 0.6f), rng.range(0.1f, 0.35f));
        obox(r, 1.32f, r + 0.34f, 1.62f, y + 1.13f, y + 1.13f + rng.range(0.04f, 0.09f), food, Material::Interior);
    }
    for (float r : {-1.9f, 0.6f})
        obox(r - 0.015f, 1.25f, r + 0.015f, 1.7f, y + 1.1f, y + 1.48f, kBlack, Material::Metal);
    obox(-1.9f, 1.25f, 0.6f, 1.7f, y + 1.47f, y + 1.49f, kBlack, Material::Metal);
    // The till and a tip jar at the other end.
    obox(1.0f, 1.3f, 1.35f, 1.55f, y + 1.1f, y + 1.38f, glm::vec3(0.05f), Material::Interior);
    obox(1.02f, 1.29f, 1.33f, 1.3f, y + 1.15f, y + 1.36f, glm::vec3(0.55f, 0.7f, 0.85f) * 0.8f, Material::Emissive);
    // The back wall: black, lit menus over the kitchen line.
    obox(-2.4f, -1.75f, 2.4f, -1.6f, y, y + 3.0f, glm::vec3(0.04f), Material::Interior);
    for (int k = 0; k < 3; ++k) {
        const glm::vec2 m0 = P2(-2.1f + float(k) * 1.45f, -1.6f), m1 = P2(-0.8f + float(k) * 1.45f, -1.56f);
        const glm::vec3 lo{std::min(m0.x, m1.x), y + 1.75f, std::min(m0.y, m1.y)}, hi{std::max(m0.x, m1.x), y + 2.75f, std::max(m0.y, m1.y)};
        menuBoard(c, lo, hi, {fw.x, 0.0f, fw.y}, seed * 7 + uint64_t(k));
    }
    // The kitchen line: a steel counter, an espresso machine or a grill, a glass-door fridge.
    obox(-2.3f, -1.6f, 2.3f, -0.95f, y, y + 0.92f, glm::vec3(0.55f, 0.56f, 0.58f), Material::Metal);
    if (seed % 2 == 0) {
        obox(-1.6f, -1.5f, -0.6f, -1.0f, y + 0.92f, y + 1.38f, glm::vec3(0.7f, 0.71f, 0.73f), Material::Metal); // espresso machine
        obox(-1.55f, -1.45f, -0.65f, -1.05f, y + 1.38f, y + 1.46f, glm::vec3(0.06f), Material::Metal);
    } else {
        obox(-1.8f, -1.55f, -0.4f, -1.0f, y + 0.92f, y + 1.02f, glm::vec3(0.1f), Material::Metal); // the flat-top grill
        obox(-1.8f, -1.6f, -0.4f, -1.55f, y + 1.02f, y + 1.5f, glm::vec3(0.6f, 0.61f, 0.63f), Material::Metal);
    }
    for (int i = 0; i < 5; ++i)
        obox(0.2f + float(i) * 0.36f, -1.5f, 0.45f + float(i) * 0.36f, -1.1f, y + 0.92f, y + 0.92f + rng.range(0.12f, 0.32f),
             glm::vec3(rng.range(0.3f, 0.85f), rng.range(0.3f, 0.75f), rng.range(0.3f, 0.6f)), Material::Interior);
    obox(1.7f, -1.6f, 2.3f, -1.0f, y, y + 1.9f, glm::vec3(0.6f), Material::Metal); // the fridge
    obox(1.75f, -0.99f, 2.25f, -0.98f, y + 0.1f, y + 1.8f, glm::vec3(0.75f, 0.85f, 0.9f) * 0.9f, Material::Emissive);
    for (float sh : {0.6f, 1.0f, 1.4f})
        obox(1.78f, -0.985f, 2.22f, -0.975f, y + sh, y + sh + 0.18f, glm::vec3(rng.range(0.2f, 0.9f), rng.range(0.2f, 0.6f), 0.2f), Material::Interior);
    for (float r : {-2.45f, 2.45f})
        obox(r - 0.05f, 1.65f, r + 0.05f, 1.75f, y, y + 3.0f, kBlack, Material::Metal); // posts
    // Pendants over the counter, and the lamp they stand for.
    for (float r : {-1.6f, 0.0f, 1.6f}) {
        const glm::vec2 q = P2(r, 1.45f);
        beam(c, {q.x, y + 3.0f, q.y}, {q.x, y + 2.3f, q.y}, 0.01f, kBlack, Material::Plain);
        c.mb.ellipsoid(c.P(q.x, y + 2.2f, q.y), glm::vec3(0.12f), glm::vec3(1.0f, 0.85f, 0.6f) * 1.3f, Material::Emissive, 10, 7);
    }
    const glm::vec2 lq = P2(0.0f, 0.6f);
    lamp(c, {lq.x, y + 2.9f, lq.y}, glm::vec3(1.0f, 0.8f, 0.55f) * 2.4f, 4.5f, {0.0f, -1.0f, 0.0f}, 100.0f);
    const glm::vec2 s = P2(0.0f, 1.96f);
    signAt(c, sign, {s.x, y + 3.25f, s.y}, {fw.x, 0.0f, fw.y}, 0.36f, 4.6f);
}

// A row of counters in the wall under a gallery, as the real hall's perimeter stalls: each bay a
// black-framed opening with its kitchen behind, an oak counter, lit menus, a name over it.
void stallRow(const Ctx& c, float x0, float x1, float z, float y, float depth, const std::vector<const char*>& names)
{
    const Surfaces& sf = surfaces();
    const int n = int(names.size());
    const float w = (x1 - x0) / float(n), h = y + kL2 - 0.3f;
    for (int i = 0; i < n; ++i) {
        const float a = x0 + w * float(i), b = a + w;
        Random rng(hashOf(uint64_t(i), 0x57A11ull));
        // The kitchen: back wall of white tile, a steel line, the lit hood.
        c.mb.texture = sf.floorTiles;
        boxL(c, {a, y, z}, {b, h, z + 0.1f}, glm::vec3(0.85f), Material::Interior);
        c.mb.texture = -1;
        boxL(c, {a + 0.3f, y, z + 0.1f}, {b - 0.3f, y + 0.92f, z + 0.75f}, glm::vec3(0.55f, 0.56f, 0.58f), Material::Metal);
        boxL(c, {a + 0.5f, y + 2.35f, z + 0.1f}, {b - 0.5f, y + 2.8f, z + 0.9f}, glm::vec3(0.6f, 0.61f, 0.63f), Material::Metal, false);
        boxL(c, {a + 0.6f, y + 2.33f, z + 0.2f}, {b - 0.6f, y + 2.35f, z + 0.8f}, glm::vec3(1.0f, 0.92f, 0.78f) * 1.3f, Material::Emissive, false);
        for (float q = a + 0.5f; q < b - 0.8f; q += rng.range(0.4f, 0.8f))
            boxL(c, {q, y + 0.92f, z + 0.2f}, {q + 0.3f, y + 0.92f + rng.range(0.1f, 0.4f), z + 0.6f},
                 glm::vec3(rng.range(0.3f, 0.85f), rng.range(0.3f, 0.7f), rng.range(0.25f, 0.55f)), Material::Interior);
        // Menus on the side walls of the bay, the counter, its toe light, the quartz top.
        menuBoard(c, {a + 0.35f, y + 1.55f, z + 0.11f}, {a + 0.35f + (w - 0.7f) * 0.48f, y + 2.25f, z + 0.14f}, {0, 0, 1}, uint64_t(i) * 3 + 1);
        menuBoard(c, {b - 0.35f - (w - 0.7f) * 0.48f, y + 1.55f, z + 0.11f}, {b - 0.35f, y + 2.25f, z + 0.14f}, {0, 0, 1}, uint64_t(i) * 3 + 2);
        c.mb.texture = sf.oak;
        boxL(c, {a + 0.2f, y + 0.1f, z + depth - 0.55f}, {b - 0.2f, y + 1.05f, z + depth}, kOakTex, Material::Interior);
        c.mb.texture = -1;
        boxL(c, {a + 0.15f, y + 1.05f, z + depth - 0.6f}, {b - 0.15f, y + 1.1f, z + depth + 0.04f}, glm::vec3(0.86f, 0.86f, 0.84f), Material::Interior);
        boxL(c, {a + 0.25f, y, z + depth - 0.5f}, {b - 0.25f, y + 0.1f, z + depth - 0.05f}, glm::vec3(0.03f), Material::Interior);
        boxL(c, {a + 0.25f, y + 0.02f, z + depth - 0.04f}, {b - 0.25f, y + 0.08f, z + depth - 0.02f}, glm::vec3(1.0f, 0.82f, 0.55f) * 1.4f,
             Material::Emissive);
        // Black frame: jambs, the fascia band carrying the name.
        boxL(c, {a, y, z}, {a + 0.15f, h, z + depth + 0.1f}, kBlack, Material::Metal);
        boxL(c, {b - 0.15f, y, z}, {b, h, z + depth + 0.1f}, kBlack, Material::Metal);
        boxL(c, {a, y + 3.0f, z + depth - 0.2f}, {b, h, z + depth + 0.1f}, kBlack * 1.4f, Material::Interior);
        signAt(c, names[size_t(i)], {(a + b) * 0.5f, y + 3.45f, z + depth + 0.12f}, {0, 0, 1}, 0.42f, w - 0.8f);
        lamp(c, {(a + b) * 0.5f, y + 2.9f, z + depth * 0.6f}, glm::vec3(1.0f, 0.82f, 0.6f) * 2.0f, 4.0f, {0.0f, -1.0f, 0.0f}, 110.0f);
    }
}

// A long oak communal table (len along x) with benches either side.
void longTable(const Ctx& c, float x, float z, float y, float len)
{
    c.mb.texture = surfaces().oak;
    boxL(c, {x - len * 0.5f, y + 0.72f, z - 0.5f}, {x + len * 0.5f, y + 0.78f, z + 0.5f}, kOakTex, Material::Interior, false);
    for (float s : {-1.0f, 1.0f})
        boxL(c, {x - len * 0.5f + 0.2f, y + 0.42f, z + s * 0.95f - 0.17f}, {x + len * 0.5f - 0.2f, y + 0.47f, z + s * 0.95f + 0.17f}, kOakTex,
             Material::Interior, false);
    c.mb.texture = -1;
    for (float dx : {-len * 0.5f + 0.4f, len * 0.5f - 0.4f}) {
        boxL(c, {x + dx - 0.04f, y, z - 0.45f}, {x + dx + 0.04f, y + 0.72f, z + 0.45f}, kBlack, Material::Metal);
        for (float s : {-1.0f, 1.0f})
            boxL(c, {x + dx - 0.04f, y, z + s * 0.95f - 0.15f}, {x + dx + 0.04f, y + 0.42f, z + s * 0.95f + 0.15f}, kBlack, Material::Metal);
    }
}

// A high oak bar table (len along x) on a black steel frame; its stools come from the game's
// furniture (addBaseLayout).
void highTable(const Ctx& c, float x, float z, float y, float len)
{
    c.mb.texture = surfaces().oak;
    boxL(c, {x - len * 0.5f, y + 1.02f, z - 0.35f}, {x + len * 0.5f, y + 1.07f, z + 0.35f}, kOakTex, Material::Interior, false);
    c.mb.texture = -1;
    for (float dx : {-len * 0.5f + 0.25f, len * 0.5f - 0.25f})
        boxL(c, {x + dx - 0.03f, y, z - 0.3f}, {x + dx + 0.03f, y + 1.02f, z + 0.3f}, kBlack, Material::Metal);
    boxL(c, {x - len * 0.5f + 0.25f, y + 0.25f, z - 0.02f}, {x + len * 0.5f - 0.25f, y + 0.29f, z + 0.02f}, kBlack, Material::Metal); // foot rail
}

// Strings of globe lights hung across the atrium (the catenary system), and hanging pendants.
void globes(const Ctx& c, const Plan& p)
{
    const glm::vec3 warm = glm::vec3(1.0f, 0.88f, 0.68f) * 0.55f; // frosted globes, soft (the hall's real light is the sky's)
    for (int s = 0; s < 6; ++s) {
        const float z = p.atriumUpper.z0 + 2.2f + float(s) * 3.4f;
        const float y0 = kL3 + 2.8f;
        const int n = 12;
        glm::vec3 prev{p.atrium.x0, y0, z};
        for (int i = 1; i <= n; ++i) {
            const float t = float(i) / n;
            const float x = glm::mix(p.atrium.x0, p.atrium.x1, t);
            const float sag = 2.2f * 4.0f * t * (1.0f - t);
            const glm::vec3 q{x, y0 - sag, z};
            beam(c, prev, q, 0.015f, kBlack, Material::Plain);
            if (i < n) {
                const float drop = 0.3f + 0.9f * float((s * 7 + i * 3) % 4) / 3.0f;
                beam(c, q, q - glm::vec3(0, drop, 0), 0.01f, kBlack, Material::Plain);
                c.mb.ellipsoid(c.P(q.x, q.y - drop - 0.16f, q.z), glm::vec3(0.15f), warm, Material::Emissive, 10, 7);
            }
            prev = q;
        }
    }
}

// The lower level's timber pavilion (as the real hall's centrepiece, the two-storey wooden kiosk):
// an open oak frame 7 x 6 m, a counter round three sides with a quartz top and a lit glass case, a
// back bar with lit menus, shelves and the machines, pendants under a slatted canopy; over the
// back half a second storey, a slatted oak box with a counter of its own, up an oak stair.
void pavilion(const Ctx& c, glm::vec2 at, float y)
{
    const Surfaces& sf = surfaces();
    const float hx = 3.5f, hz = 3.0f, h = 3.6f;
    const float x0 = at.x - hx, x1 = at.x + hx, z0 = at.y - hz, z1 = at.y + hz;
    const float h2 = h + 2.9f; // the upper storey's roof
    c.mb.texture = sf.oak;
    for (float x : {x0, x1}) // corner posts, up through both storeys at the back
        for (float z : {z0, z1})
            boxL(c, {x - 0.12f, y, z - 0.12f}, {x + 0.12f, y + (z == z0 ? h2 : h), z + 0.12f}, kOakTex, Material::Interior);
    c.mb.texture = -1; // (untextured: the grain on 7 cm slats only sparkles at a distance)
    for (float x = x0; x <= x1 + 0.01f; x += 0.22f) // the slatted canopy over the front half
        boxL(c, {x - 0.05f, y + h - 0.35f, at.y - 0.2f}, {x + 0.05f, y + h, z1 + 0.2f}, glm::vec3(0.55f, 0.37f, 0.21f), Material::Interior, false);
    // a roof over the slats: oak-brown on top (seen from the galleries), near-black underneath so
    // the gaps between the slats read as shadow, not as more lit wood
    boxL(c, {x0 - 0.2f, y + h + 0.01f, at.y - 0.2f}, {x1 + 0.2f, y + h + 0.05f, z1 + 0.2f}, glm::vec3(0.34f, 0.22f, 0.12f), Material::Interior);
    boxL(c, {x0 - 0.2f, y + h + 0.002f, at.y - 0.2f}, {x1 + 0.2f, y + h + 0.008f, z1 + 0.2f}, glm::vec3(0.03f, 0.025f, 0.02f), Material::Plain, false);
    // the frame the slats sit on: a rim, not a solid board (a board hid the slats from below and its
    // grain sparkled), so from under the canopy it reads as slats over shadow
    for (float zz : {z0 - 0.2f, z1 + 0.05f})
        boxL(c, {x0 - 0.2f, y + h - 0.45f, zz}, {x1 + 0.2f, y + h - 0.35f, zz + 0.15f}, glm::vec3(0.5f, 0.33f, 0.19f), Material::Interior, false);
    for (float xx : {x0 - 0.2f, x1 + 0.05f})
        boxL(c, {xx, y + h - 0.45f, z0 - 0.2f}, {xx + 0.15f, y + h - 0.35f, z1 + 0.2f}, glm::vec3(0.5f, 0.33f, 0.19f), Material::Interior, false);
    c.mb.texture = sf.oak;
    // The upper storey: a deck over the back half, its walls vertical oak slats with gaps of light.
    boxL(c, {x0 - 0.2f, y + h - 0.35f, z0 - 0.2f}, {x1 + 0.2f, y + h - 0.2f, at.y - 0.2f}, kOakTex * 0.9f, Material::Interior, false);
    for (float x = x0 + 0.05f; x < x1 - 0.02f; x += 0.14f)
        for (float zz : {z0 - 0.15f, at.y - 0.25f})
            boxL(c, {x, y + h - 0.2f, zz - 0.03f}, {x + 0.07f, y + h2, zz + 0.03f}, kOakTex, Material::Interior);
    for (float z = z0 - 0.1f; z < at.y - 0.25f; z += 0.14f)
        for (float xx : {x0 - 0.15f, x1 + 0.15f})
            boxL(c, {xx - 0.03f, y + h - 0.2f, z}, {xx + 0.03f, xx > at.x && z > z0 + 0.5f && z < z0 + 1.5f ? y + h - 0.15f : y + h2, z + 0.07f},
                 kOakTex, Material::Interior);
    // The stair's landing, at the upper storey's side door.
    boxL(c, {x1 + 0.3f, y + h - 0.35f, z0 + 0.2f}, {x1 + 1.4f, y + h - 0.2f, at.y - 0.35f}, kOakTex * 0.9f, Material::Interior, false);
    boxL(c, {x1 + 1.36f, y + h - 0.2f, z0 + 0.2f}, {x1 + 1.42f, y + h + 0.85f, at.y - 0.35f}, kBlack, Material::Metal);
    boxL(c, {x0 - 0.25f, y + h2, z0 - 0.25f}, {x1 + 0.25f, y + h2 + 0.2f, at.y - 0.15f}, kOakTex * 0.85f, Material::Interior, false);
    // Slatted screens on the back (z0) side of the lower storey.
    for (float x = x0 + 0.2f; x < x1 - 0.1f; x += 0.14f)
        boxL(c, {x, y, z0 - 0.04f}, {x + 0.06f, y + h - 0.45f, z0 + 0.04f}, kOakTex, Material::Interior);
    c.mb.texture = -1;
    // Inside the upper box: warm light through the slats (no menus up there: seen through the
    // slats from the hall they only read as glowing blocks).
    boxL(c, {x0 + 0.1f, y + h - 0.2f, z0 + 0.0f}, {x1 - 0.1f, y + h2 - 0.05f, z0 + 0.05f}, glm::vec3(1.0f, 0.82f, 0.56f) * 0.2f, Material::Emissive);
    lamp(c, {at.x, y + h2 - 0.3f, z0 + 1.4f}, glm::vec3(1.0f, 0.8f, 0.55f) * 2.2f, 4.0f);
    // The stair up the open end (x1 side), oak treads on a black stringer, a rail.
    for (int i = 0; i < 18; ++i) {
        const float zz = at.y + 2.6f - float(i) * 0.3f * 0.55f, yy = y + float(i + 1) * (h - 0.2f) / 18.0f;
        if (zz < z0 + 0.2f)
            break;
        c.mb.texture = sf.oak;
        boxL(c, {x1 + 0.35f, yy - 0.04f, zz - 0.16f}, {x1 + 1.35f, yy, zz + 0.0f}, kOakTex, Material::Interior, false);
        c.mb.texture = -1;
    }
    beam(c, {x1 + 1.4f, y, at.y + 2.6f}, {x1 + 1.4f, y + h - 0.2f, z0 + 0.2f}, 0.08f, kBlack, Material::Metal);
    beam(c, {x1 + 1.4f, y + 0.95f, at.y + 2.6f}, {x1 + 1.4f, y + h + 0.8f, z0 + 0.2f}, 0.04f, kBlack, Material::Metal);
    // Counters: front (z1) and both ends, oak fronts, quartz tops, a lit glass case on the front.
    auto counter = [&](float ax0, float az0, float ax1, float az1) {
        c.mb.texture = sf.oak;
        boxL(c, {ax0, y + 0.1f, az0}, {ax1, y + 1.05f, az1}, kOakTex * 0.95f, Material::Interior);
        c.mb.texture = -1;
        boxL(c, {ax0 + 0.05f, y, az0 + 0.05f}, {ax1 - 0.05f, y + 0.1f, az1 - 0.05f}, glm::vec3(0.03f), Material::Interior);
        boxL(c, {ax0 - 0.03f, y + 1.05f, az0 - 0.03f}, {ax1 + 0.03f, y + 1.1f, az1 + 0.03f}, glm::vec3(0.86f, 0.86f, 0.84f), Material::Interior);
    };
    counter(x0 + 0.4f, z1 - 0.9f, x1 - 0.4f, z1 - 0.3f);
    counter(x0 + 0.3f, z0 + 1.6f, x0 + 0.9f, z1 - 0.9f);
    counter(x1 - 0.9f, z0 + 1.6f, x1 - 0.3f, z1 - 0.9f);
    boxL(c, {x0 + 0.6f, y + 0.02f, z1 - 0.29f}, {x1 - 0.6f, y + 0.08f, z1 - 0.27f}, glm::vec3(1.0f, 0.82f, 0.55f) * 1.4f, Material::Emissive);
    Random rng(0xFA71110Full);
    boxL(c, {x0 + 1.0f, y + 1.1f, z1 - 0.85f}, {x0 + 3.6f, y + 1.13f, z1 - 0.35f}, glm::vec3(1.0f, 0.93f, 0.8f) * 1.2f, Material::Emissive);
    for (float x = x0 + 1.05f; x < x0 + 3.5f; x += 0.4f) // pastries in the case
        boxL(c, {x, y + 1.13f, z1 - 0.78f}, {x + 0.32f, y + 1.13f + rng.range(0.04f, 0.1f), z1 - 0.42f},
             glm::vec3(rng.range(0.6f, 0.9f), rng.range(0.4f, 0.6f), rng.range(0.15f, 0.3f)), Material::Interior);
    for (float x : {x0 + 1.0f, x0 + 3.6f})
        boxL(c, {x - 0.015f, y + 1.1f, z1 - 0.85f}, {x + 0.015f, y + 1.5f, z1 - 0.35f}, kBlack, Material::Metal);
    boxL(c, {x0 + 1.0f, y + 1.49f, z1 - 0.85f}, {x0 + 3.6f, y + 1.51f, z1 - 0.35f}, kBlack, Material::Metal);
    // The back bar: shelves, an espresso machine and taps, three lit menus over it.
    boxL(c, {x0 + 0.5f, y, z0 + 0.2f}, {x1 - 0.5f, y + 0.95f, z0 + 0.8f}, glm::vec3(0.12f), Material::Interior);
    boxL(c, {x0 + 0.8f, y + 0.95f, z0 + 0.3f}, {x0 + 1.8f, y + 1.4f, z0 + 0.75f}, glm::vec3(0.7f, 0.71f, 0.73f), Material::Metal);
    for (float x = x0 + 2.2f; x < x1 - 0.8f; x += 0.55f)
        boxL(c, {x, y + 0.95f, z0 + 0.35f}, {x + 0.35f, y + 0.95f + rng.range(0.25f, 0.55f), z0 + 0.7f},
             glm::vec3(rng.range(0.2f, 0.8f), rng.range(0.2f, 0.6f), rng.range(0.2f, 0.5f)), Material::Interior);
    for (int k = 0; k < 3; ++k) {
        const float mx = x0 + 1.0f + float(k) * 1.8f;
        menuBoard(c, {mx, y + 1.8f, z0 + 0.06f}, {mx + 1.5f, y + 2.7f, z0 + 0.1f}, {0, 0, 1}, 90 + uint64_t(k));
    }
    // Pendants under the canopy.
    for (float x = x0 + 1.0f; x < x1 - 0.5f; x += 1.25f) {
        beam(c, {x, y + h - 0.45f, z1 - 0.6f}, {x, y + 2.45f, z1 - 0.6f}, 0.01f, kBlack, Material::Plain);
        c.mb.ellipsoid(c.P(x, y + 2.35f, z1 - 0.6f), glm::vec3(0.13f), glm::vec3(1.0f, 0.85f, 0.6f) * 1.3f, Material::Emissive, 10, 7);
    }
    lamp(c, {at.x, y + h - 0.6f, z1 - 1.2f}, glm::vec3(1.0f, 0.8f, 0.55f) * 2.6f, 5.0f, {0.0f, -1.0f, 0.0f}, 110.0f);
    signAt(c, "PRAIRIE BAKERY", {at.x, y + h - 0.4f, z1 + 0.22f}, {0, 0, 1}, 0.32f, 5.0f);
    signAt(c, "PRAIRIE BAKERY", {at.x, y + h + 0.9f, at.y - 0.17f}, {0, 0, 1}, 0.4f, 5.5f);
}

// The mural wall on the west gallery (the real hall has a big black-and-white mural with its name
// in red over the counters): ours is the hall's name on black and a print of the city's skyline in
// pale grey, Sentinel's stepped tubes in the middle, drawn here (no copied artwork).
void mural(const Ctx& c, float x, float z0, float z1, float y0, float y1)
{
    boxL(c, {x - 0.2f, y0, z0}, {x, y1, z1}, glm::vec3(0.05f), Material::Interior);
    const float h = y1 - y0, zs = z0 + (z1 - z0) * 0.42f; // lettering on the left third, the print beyond
    signAt(c, "THE LEDGER", {x + 0.02f, y0 + h * 0.66f, (z0 + zs) * 0.5f}, {1, 0, 0}, h * 0.2f, zs - z0 - 0.6f);
    signAt(c, "FOOD HALL", {x + 0.02f, y0 + h * 0.36f, (z0 + zs) * 0.5f}, {1, 0, 0}, h * 0.24f, zs - z0 - 0.6f);
    Random rng(0x3A2A1ull);
    const glm::vec3 ink(0.78f, 0.78f, 0.76f);
    const float base = y0 + 0.5f, mid = (zs + z1) * 0.5f;
    for (float z = zs + 0.3f; z < z1 - 0.6f;) {
        const float w = rng.range(0.7f, 1.8f), d = std::fabs(z + w * 0.5f - mid);
        const float top = base + std::max(0.6f, (h - 1.2f) * (0.85f - d / (z1 - zs) * 1.1f) * rng.range(0.6f, 1.0f));
        boxL(c, {x, base, z}, {x + 0.03f, top, z + w}, ink * rng.range(0.85f, 1.05f), Material::Interior);
        for (float yy = base + 0.25f; yy < top - 0.2f; yy += 0.28f) // window bands, the print's ink lines
            boxL(c, {x + 0.03f, yy, z + 0.08f}, {x + 0.035f, yy + 0.06f, z + w - 0.08f}, glm::vec3(0.06f), Material::Interior);
        z += w + rng.range(0.05f, 0.35f);
    }
    // Sentinel itself: three stepped tubes rising over the rest.
    for (int k = 0; k < 3; ++k) {
        const float zz = mid - 0.9f + float(k) * 0.6f, top = y1 - 0.3f - float(std::abs(k - 1)) * 0.6f;
        boxL(c, {x, base, zz}, {x + 0.05f, top, zz + 0.6f}, glm::vec3(0.92f), Material::Interior);
        for (float yy = base + 0.2f; yy < top - 0.15f; yy += 0.2f)
            boxL(c, {x + 0.05f, yy, zz + 0.06f}, {x + 0.055f, yy + 0.04f, zz + 0.54f}, glm::vec3(0.05f), Material::Interior);
    }
    boxL(c, {x, base - 0.08f, zs + 0.2f}, {x + 0.04f, base, z1 - 0.4f}, ink, Material::Interior); // the ground line
}

// Draws what `draw` makes, turned half round about the upright through `pivot` (local x/z): a
// rotation, not a mirror, so faces keep their winding and words still read. The lamps it adds
// turn with it.
template <typename Draw>
void turnAround(const Ctx& c, glm::vec2 pivot, Draw draw)
{
    const size_t v0 = c.mb.vertexCount(), l0 = g_lamps ? g_lamps->size() : 0;
    draw();
    const glm::vec3 o = c.P(pivot.x, 0.0f, pivot.y);
    auto& verts = c.mb.data().vertices;
    for (size_t k = v0; k < verts.size(); ++k) {
        verts[k].position.x = 2.0f * o.x - verts[k].position.x;
        verts[k].position.z = 2.0f * o.z - verts[k].position.z;
        verts[k].normal.x = -verts[k].normal.x;
        verts[k].normal.z = -verts[k].normal.z;
    }
    if (g_lamps)
        for (size_t k = l0; k < g_lamps->size(); ++k) {
            redline::LocalLight& l = (*g_lamps)[k];
            l.position.x = 2.0f * o.x - l.position.x;
            l.position.z = 2.0f * o.z - l.position.z;
            l.direction.x = -l.direction.x;
            l.direction.z = -l.direction.z;
        }
}

void foodHall(const Ctx& c, const Plan& p)
{
    // Street level, laid out as the real hall: counters in the tower's face under the gallery (both
    // sides of the atrium), the bakery's two-storey oak pavilion in the middle with the timber stair
    // beside it, rows of long tables on the left, the well down to LL1 at the south end, the mural
    // wall up on the west gallery.
    stallRow(c, 14.6f, 34.0f, kT, 0.0f, 2.6f, {"SUSHI-SHY", "RIVERSIDE RAMEN", "SOUTH SIDE SMOKEHOUSE", "LAKE EFFECT COFFEE"});
    stallRow(c, -21.6f, -8.4f, kT, 0.0f, 2.6f, {"THE BEEF STAND", "SHY TOWN SLICE", "LAKESHORE POKE"});
    // The pavilion faces north, up the hall toward the tower and the well.
    turnAround(c, {-11.5f, kT + 16.4f}, [&] { pavilion(c, {-11.5f, kT + 16.4f}, 0.0f); });
    kiosk(c, {20.0f, p.south.z1 - 4.0f}, 0.0f, 0.0f, "LOOP DE LOOP DONUTS", 13);
    kiosk(c, {31.0f, p.south.z1 - 4.0f}, 0.0f, 0.0f, "GREEN LINE GREENS", 14);
    for (float z : {kT + 9.5f, kT + 12.5f, kT + 15.5f, kT + 18.5f})
        highTable(c, 32.0f, z, 0.0f, 3.2f);
    for (float z : {kT + 5.0f, kT + 7.6f, kT + 10.2f}) // high tables on the well's west side
        highTable(c, -19.0f, z, 0.0f, 2.6f);
    for (int i = 0; i < 3; ++i)
        longTable(c, 22.0f, kT + 12.0f + float(i) * 3.2f, 0.0f, 5.0f);
    for (float z : {kT + 16.5f, kT + 19.5f, kT + 24.8f})
        longTable(c, 9.0f, z, 0.0f, 6.0f);
    for (float z : {kT + 12.6f, kT + 15.4f, kT + 18.2f, kT + 21.0f}) // the hall's rows, from the well down to the Jackson glass
        for (float x : {-4.5f, 1.0f})
            longTable(c, x, z, 0.0f, 4.4f);
    for (float z : {kT + 4.4f, kT + 7.2f, kT + 10.0f}) // and down the well's east side
        longTable(c, 1.5f, z, 0.0f, 3.6f);
    // The mural wall up on the east gallery, facing across the void.
    turnAround(c, {6.95f, kT + 13.0f}, [&] { mural(c, 5.3f, kT + 1.5f, kT + 24.5f, kL2, kL3 - 0.3f); });
    // and the hall's name again on a black band hung in front of the east columns, where the whole
    // hall sees it.
    boxL(c, {p.atrium.x1 - 0.45f, kL2 + 0.55f, kT + 6.4f}, {p.atrium.x1 - 0.36f, kL2 + 3.05f, kT + 16.4f}, glm::vec3(0.04f), Material::Interior);
    signAt(c, "THE LEDGER", {p.atrium.x1 - 0.47f, kL2 + 2.3f, kT + 11.4f}, {-1, 0, 0}, 0.85f, 9.4f);
    signAt(c, "FOOD HALL", {p.atrium.x1 - 0.47f, kL2 + 1.2f, kT + 11.4f}, {-1, 0, 0}, 0.95f, 9.4f);
    // The lower level: dark cafe tables under the well and beyond (chairs are the layout's furniture):
    // black round tops on a steel pedestal.
    for (float z : {kT + 4.6f, kT + 7.6f, kT + 10.6f, kT + 13.6f, kT + 16.6f})
        for (float x : {-13.0f, -9.5f, -6.0f, -2.5f}) {
            c.mb.cylinder(c.P(x, kLL1, z), 0.24f, 0.03f, glm::vec3(0.05f), Material::Interior, 16);
            c.mb.cylinder(c.P(x, kLL1 + 0.03f, z), 0.04f, 0.68f, glm::vec3(0.05f), Material::Interior, 8);
            c.mb.cylinder(c.P(x, kLL1 + 0.71f, z), 0.42f, 0.04f, glm::vec3(0.045f, 0.042f, 0.04f), Material::Interior, 20);
        }
    // Round planters of greenery (oak rings) about the lower level and the street floor.
    for (const glm::vec3& q : {glm::vec3(-17.5f, kLL1, kT + 8.0f), glm::vec3(-17.5f, kLL1, kT + 3.5f), glm::vec3(6.5f, kLL1, kT + 14.0f),
                               glm::vec3(6.5f, 0.0f, kT + 22.0f), glm::vec3(-20.0f, 0.0f, kT + 22.0f)}) {
        c.mb.texture = surfaces().oak;
        c.mb.cylinder(c.P(q.x, q.y, q.z), 0.9f, 0.55f, kOakTex, Material::Interior, 20);
        c.mb.texture = -1;
        c.mb.cylinder(c.P(q.x, q.y + 0.55f, q.z), 0.82f, 0.02f, glm::vec3(0.12f, 0.09f, 0.06f), Material::Interior, 20);
        for (int k = 0; k < 4; ++k)
            bush(c.mb, c.P(q.x + 0.35f * std::cos(float(k) * 1.6f), q.y + 0.6f, q.z + 0.35f * std::sin(float(k) * 1.6f)), 0.5f,
                 uint64_t(q.x * 13.0f + q.z * 7.0f + float(k)));
    }
    kiosk(c, {-8.0f, p.ll1.z1 - 3.5f}, 0.0f, kLL1, "DEEP DISH DYNASTY", 21);
    kiosk(c, {2.0f, p.ll1.z1 - 3.5f}, 0.0f, kLL1, "TACO TERMINAL", 22);
    kiosk(c, {22.0f, kT + 5.5f}, kPi, kLL1, "NOODLE DISTRICT", 23);
    // A long planter of greenery down the middle (as the real hall's), and one at street level.
    for (float y : {kLL1, 0.0f}) {
        const float x0 = y < -1.0f ? -18.0f : 14.0f, x1 = y < -1.0f ? -14.5f : 30.0f, z0 = y < -1.0f ? kT + 18.5f : kT + 21.5f;
        c.mb.texture = surfaces().oak;
        boxL(c, {x0, y, z0}, {x1, y + 0.8f, z0 + 1.2f}, kOakTex * 0.85f, Material::Interior);
        c.mb.texture = -1;
        for (float x = x0 + 0.6f; x < x1 - 0.3f; x += 0.9f)
            bush(c.mb, c.P(x, y + 0.8f, z0 + 0.6f), 0.55f, uint64_t(x * 31.0f + y * 7.0f + 1000.0f));
    }
    globes(c, p);
    // Outside the glass on Jackson: a narrow planted strip, grass and a few young trees.
    c.mb.texture = surfaces().grass;
    floorQuad(c, p.atrium.x0 + 0.5f, p.south.z1 + 0.4f, p.atrium.x1 - 0.5f, p.south.z1 + 2.8f, 0.08f, glm::vec3(0.3f, 0.5f, 0.32f), Material::Plain);
    c.mb.texture = -1;
    boxL(c, {p.atrium.x0 + 0.4f, 0.0f, p.south.z1 + 0.3f}, {p.atrium.x1 - 0.4f, 0.12f, p.south.z1 + 0.4f}, glm::vec3(0.45f), Material::Plain);
    for (int i = 0; i < 4; ++i)
        broadleafTree(c.mb, c.P(p.atrium.x0 + 3.5f + float(i) * 6.2f, 0.08f, p.south.z1 + 1.6f), 0x7EE5ull + uint64_t(i), 0.55f, false);
    // The hall's street end on Jackson: a two-storey wall of glass in a black steel grid (mullions on
    // the 5 ft module, a transom over the doors), three revolving doors in it, as the real hall's.
    {
        const float zg = p.south.z1 - 0.06f, top = kL2 - 0.35f;
        for (float x = p.atrium.x0 + 0.3f; x <= p.atrium.x1 - 0.2f; x += 1.524f)
            boxL(c, {x - 0.04f, 0.0f, zg - 0.12f}, {x + 0.04f, top, zg}, kBlack, Material::Metal);
        for (float y : {0.12f, 2.75f, top - 0.1f})
            boxL(c, {p.atrium.x0 + 0.3f, y - 0.06f, zg - 0.12f}, {p.atrium.x1 - 0.2f, y + 0.06f, zg}, kBlack, Material::Metal, false);
        for (float x : {-15.0f, -9.0f, -3.0f}) {
            const float zc = zg - 1.15f;
            c.mb.cylinder(c.P(x, 0.0f, zc), 1.12f, 0.03f, glm::vec3(0.06f), Material::Interior, 28);
            c.mb.cylinder(c.P(x, 2.42f, zc), 1.15f, 0.3f, kBlack, Material::Metal, 28, true, true);
            for (int k = 0; k < 4; ++k) { // the wings: black-framed glass leaves round a centre post
                const float a = 0.4f + float(k) * kPi * 0.5f;
                beam(c, {x, 1.2f, zc}, {x + 1.05f * std::cos(a), 1.2f, zc + 1.05f * std::sin(a)}, 0.025f, kBlack, Material::Metal);
                beam(c, {x + 1.05f * std::cos(a), 0.05f, zc + 1.05f * std::sin(a)}, {x + 1.05f * std::cos(a), 2.4f, zc + 1.05f * std::sin(a)},
                     0.025f, kBlack, Material::Metal);
            }
            boxL(c, {x - 0.05f, 0.0f, zc - 0.05f}, {x + 0.05f, 2.42f, zc + 0.05f}, kBlack, Material::Metal);
        }
    }
    // The Skydeck ticket hall: the counter, queue rails, the sign.
    const Rect& th = p.ticketHall;
    boxL(c, {th.x0 + 3.0f, 0.0f, th.z0 + 3.0f}, {th.x0 + 4.2f, 1.1f, th.z0 + 14.0f}, glm::vec3(0.06f), Material::Interior);
    boxL(c, {th.x0 + 3.0f, 1.1f, th.z0 + 3.0f}, {th.x0 + 4.2f, 1.14f, th.z0 + 14.0f}, glm::vec3(0.85f), Material::Interior);
    for (int row = 0; row < 4; ++row)
        for (int i = 0; i < 6; ++i) {
            const float x = th.x0 + 7.0f + float(i) * 2.2f, z = th.z0 + 4.0f + float(row) * 2.2f;
            boxL(c, {x - 0.05f, 0.0f, z - 0.05f}, {x + 0.05f, 1.0f, z + 0.05f}, glm::vec3(0.7f), Material::Metal);
            if (i < 5)
                boxL(c, {x, 0.9f, z - 0.02f}, {x + 2.2f, 0.95f, z + 0.02f}, glm::vec3(0.1f, 0.12f, 0.3f), Material::Plain);
        }
    signAt(c, "SKYDECK SHY TOWN", {th.x0 + 0.3f, 3.2f, (th.z0 + th.z1) * 0.5f}, {1, 0, 0}, 1.0f, 12.0f);
}

// The Wacker grand stair, the reception gallery over the lounge, the escalators down to the
// lifts, and the murmuration hanging over it all.
void wackerLobby(const Ctx& c)
{
    const glm::vec3 kTravertineSmooth{0.64f, 0.61f, 0.55f}; // as the Franklin lobby's and the core's
    const Surfaces& sf = surfaces();
    for (const auto& f : kFlights)
        stairRun(c, {false, kGalleryX0, -1.0f, f[0], f[1], kGalleryY, 0.0f, Run::Lit});
    // The two-storey frame of dark steel the flights rise through (as the real tower's Wacker
    // entrance): square columns at the doors, floor to ceiling, a deep cross-beam joining them
    // over the flights, a second beam at the gallery's back. Between the flights only low glass:
    // balustrades on the flights' sides (railGlass, in the glass mesh), dark steel posts, brass on
    // top; the outer flights are split down the middle by a rail of their own.
    const glm::vec3 kSteel{0.05f, 0.055f, 0.065f}, kBrass{0.62f, 0.47f, 0.26f};
    // (Lit as paint, not metal, so the street lights and the lobby's lamps show on the steel.)
    const glm::vec3 kSteelLit{0.07f, 0.075f, 0.085f};
    const float edge = kTube * 0.5f - 0.45f;
    for (float z : {-2.3f, 2.3f, -6.85f, 6.85f, -edge, edge}) {
        boxL(c, {-kT + 0.4f, 0.0f, z - 0.42f}, {-kT + 1.3f, 7.3f, z + 0.42f}, kSteelLit, Material::Interior);
        if (std::abs(z) < 7.0f)
            boxL(c, {kGalleryX0 - 0.3f, kGalleryY, z - 0.3f}, {kGalleryX0 + 0.3f, 7.3f, z + 0.3f}, kSteelLit, Material::Interior);
    }
    // The cross beam across all five bays at the gallery's height, and over it a row of windows
    // up to the ceiling (black mullions every 5 ft; the lobby's ceiling and the cloud seen through).
    boxL(c, {-kT + 0.3f, 4.5f, -edge}, {-kT + 1.4f, 5.35f, edge}, kSteelLit, Material::Interior, false);
    for (int i = -7; i <= 7; ++i) {
        const float z = float(i) * 1.524f;
        if (std::abs(z) > edge - 0.3f)
            continue;
        boxL(c, {-kT + 0.75f, 5.35f, z - 0.04f}, {-kT + 0.95f, 7.3f, z + 0.04f}, kSteelLit, Material::Interior);
    }
    boxL(c, {-kT + 0.75f, 7.2f, -edge}, {-kT + 0.95f, 7.3f, edge}, kSteelLit, Material::Interior, false);
    boxL(c, {kGalleryX0 - 0.35f, 6.4f, -edge}, {kGalleryX0 + 0.35f, 7.1f, edge}, kSteelLit, Material::Interior, false);
    for (float z : {-edge, edge}) // the beams' ends carried along the sides
        boxL(c, {-kT + 1.3f, 6.4f, z - 0.3f}, {kGalleryX0, 7.1f, z + 0.3f}, kSteelLit, Material::Interior, false);
    // The outer two bays: under the gallery a wall of black stone, on its edge planters of tall
    // leaves behind the rail (as the real entrance's side bays).
    for (float sgn : {-1.0f, 1.0f}) {
        const float za = sgn * 7.3f, zb = sgn * (edge - 0.45f);
        boxL(c, {kGalleryX0 - 0.1f, 0.0f, std::min(za, zb)}, {kGalleryX0, kGalleryY, std::max(za, zb)}, glm::vec3(0.06f, 0.06f, 0.065f), Material::Interior);
        boxL(c, {kGalleryX0 + 0.1f, kGalleryY, std::min(za, zb)}, {kGalleryX0 + 1.0f, kGalleryY + 0.75f, std::max(za, zb)}, glm::vec3(0.08f, 0.08f, 0.085f),
             Material::Interior);
        for (int k = 0; k < 3; ++k)
            // Tall leaves standing up out of the planter (a round bush 1.5 m across read from the
            // stair as a green heap lying on the floor), in a deeper indoor green.
            for (int j = 0; j < 3; ++j)
                bush(c.mb, c.P(kGalleryX0 + 0.55f, kGalleryY + 0.7f + 0.3f * float(j), glm::mix(za, zb, 0.2f + 0.3f * float(k)) + 0.12f * float(j - 1)),
                     0.42f - 0.06f * float(j), 0x9A47E5ull + uint64_t(k * 3 + j) + (sgn > 0 ? 7u : 0u), glm::vec3(0.55f, 0.6f, 0.5f));
    }
    auto flightRail = [&](float z, bool glass) {
        // Along the flight's slope: posts every 1.2 m, a brass-capped handrail 0.95 m over the nosings.
        const float xFoot = kStairFoot, xTop = kGalleryX0;
        const int posts = 6;
        for (int i = 0; i <= posts; ++i) {
            const float t = float(i) / posts, x = glm::mix(xFoot, xTop, t), y = glm::mix(0.0f, kGalleryY, t);
            boxL(c, {x - 0.025f, y, z - 0.025f}, {x + 0.025f, y + 1.0f, z + 0.025f}, kSteel, Material::Metal);
        }
        beam(c, {xFoot - 0.3f, 1.0f, z}, {xTop, kGalleryY + 1.0f, z}, 0.06f, kSteel, Material::Metal);
        beam(c, {xFoot - 0.3f, 1.04f, z}, {xTop, kGalleryY + 1.04f, z}, 0.045f, kBrass, Material::Metal);
        beam(c, {xTop, kGalleryY + 1.04f, z}, {xTop + 0.6f, kGalleryY + 1.04f, z}, 0.045f, kBrass, Material::Metal);
        if (!glass) // a handrail post at the foot, bent down (the real stair's U-shaped ends)
            beam(c, {xFoot - 0.3f, 1.04f, z}, {xFoot - 0.3f, 0.0f, z}, 0.045f, kBrass, Material::Metal);
    };
    for (float z : {-6.55f, -2.6f, -2.0f, 2.0f, 2.6f, 6.55f})
        flightRail(z, true);
    for (float z : {-4.575f, 4.575f})
        flightRail(z, false);
    // The travertine wall the flights climb toward, behind the gallery.
    // Vein-cut, its beds running level (as the real wall's), in book-matched slabs.
    const glm::vec3 travSlab{0.86f, 0.84f, 0.8f};
    c.mb.texture = -1;
    boxL(c, {kGalleryX1 + 0.05f, kGalleryY, -11.2f}, {kGalleryX1 + 0.4f, 7.3f, 5.7f}, kTravertineSmooth * 0.6f, Material::Interior);
    boxL(c, {kGalleryX1 + 0.05f, kGalleryY + 2.6f, 5.7f}, {kGalleryX1 + 0.4f, 7.3f, 11.2f}, kTravertineSmooth * 0.6f, Material::Interior);
    // Travertine across the middle three bays; the outer bays dark grey panels in black steel
    // frames with a lit slot at the head (as the real lobby's side bays).
    stonePanels(c, {kGalleryX1 + 0.05f, 5.7f}, {kGalleryX1 + 0.05f, -6.9f}, kGalleryY, 7.3f, {-1, 0, 0}, travSlab, sf.travertine, 1.26f, 1.63f, 41u);
    auto darkBay = [&](float za, float zb, float y0) {
        const float wx = kGalleryX1 + 0.05f, lo = std::min(za, zb), hi = std::max(za, zb);
        wallQuad(c, {wx, hi}, {wx, lo}, y0, 7.3f, {-1, 0, 0}, glm::vec3(0.075f, 0.078f, 0.085f), Material::Interior, 0.004f);
        const int cols = std::max(1, int(std::round((hi - lo) / 1.5f)));
        for (int k = 0; k <= cols; ++k) { // mullions
            const float z = lo + (hi - lo) * float(k) / float(cols);
            boxL(c, {wx - 0.05f, y0, z - 0.03f}, {wx, 7.3f, z + 0.03f}, glm::vec3(0.025f), Material::Interior);
        }
        for (float y = y0 + 1.1f; y < 7.2f; y += 1.6f) // transoms
            boxL(c, {wx - 0.05f, y - 0.03f, lo}, {wx, y + 0.03f, hi}, glm::vec3(0.025f), Material::Interior);
        boxL(c, {wx - 0.09f, 7.12f, lo}, {wx - 0.05f, 7.18f, hi}, glm::vec3(1.0f, 0.93f, 0.82f) * 1.2f, Material::Emissive, false); // the slot
        addLamp(c, {wx - 0.5f, 6.9f, (lo + hi) * 0.5f}, glm::vec3(1.0f, 0.9f, 0.75f) * 2.0f, 4.0f, glm::normalize(glm::vec3(0.3f, -1.0f, 0.0f)), 80.0f,
                {0.0f, 0.0f, (hi - lo) * 0.4f});
    };
    darkBay(-6.9f, -11.2f, kGalleryY);
    darkBay(5.7f, 11.2f, kGalleryY + 2.6f);
    // And a travertine screen close behind the middle flight's top, as in the real lobby, where
    // the stair climbs straight at the stone (the lifts are round behind it).
    boxL(c, {kGalleryX0 + 4.0f, kGalleryY, -3.8f}, {kGalleryX0 + 4.45f, 7.3f, 3.8f}, kTravertineSmooth * 0.6f, Material::Interior);
    stonePanels(c, {kGalleryX0 + 4.0f, -3.8f}, {kGalleryX0 + 4.0f, 3.8f}, kGalleryY, 7.3f, {-1, 0, 0}, travSlab, sf.travertine, 1.27f, 1.63f, 43u);
    stonePanels(c, {kGalleryX0 + 4.45f, 3.8f}, {kGalleryX0 + 4.45f, -3.8f}, kGalleryY, 7.3f, {1, 0, 0}, travSlab, sf.travertine, 1.27f, 1.63f, 44u);
    for (float zz : {-3.8f, 3.8f})
        stonePanels(c, {kGalleryX0 + 4.0f, zz}, {kGalleryX0 + 4.45f, zz}, kGalleryY, 7.3f, {0, 0, zz > 0 ? 1.0f : -1.0f}, travSlab, sf.travertine, 0.45f, 1.63f, 45u);
    // The screen's back, onto the lounge's near half: a long built-in bench of walnut on a stone
    // plinth, a print of the city from the deck over it (a frame the game drew) under a picture
    // light, and a slim shelf of plants at its end.
    {
        const float bx = kGalleryX0 + 4.45f;
        boxL(c, {bx, kGalleryY, -3.3f}, {bx + 0.5f, kGalleryY + 0.12f, 3.3f}, glm::vec3(0.05f), Material::Interior);
        c.mb.texture = sf.oak;
        boxL(c, {bx, kGalleryY + 0.12f, -3.4f}, {bx + 0.55f, kGalleryY + 0.45f, 3.4f}, glm::vec3(0.36f, 0.27f, 0.22f), Material::Interior);
        boxL(c, {bx, kGalleryY + 0.45f, -3.3f}, {bx + 0.08f, kGalleryY + 0.95f, 3.3f}, glm::vec3(0.36f, 0.27f, 0.22f), Material::Interior);
        c.mb.texture = -1;
        for (float z = -3.2f; z < 3.2f; z += 0.8f) // its seat cushions in charcoal wool, a seam between
            boxL(c, {bx + 0.08f, kGalleryY + 0.45f, z + 0.01f}, {bx + 0.53f, kGalleryY + 0.53f, z + 0.79f}, glm::vec3(0.12f, 0.12f, 0.13f), Material::Interior);
        boxL(c, {bx, kGalleryY + 1.25f, -3.08f}, {bx + 0.03f, kGalleryY + 2.98f, 3.08f}, glm::vec3(0.03f), Material::Interior); // its black frame
        // The print: the Loop from 190 m, made at full size for this wall (lounge.jpg, two halves).
        printPicture(c, "lounge.jpg", {bx + 0.035f, kGalleryY + 1.32f, 3.0f}, {0.0f, 0.0f, -3.0f}, {0.0f, 1.6f, 0.0f}, {0.0f, 0.0f}, {1.0f, 0.5f}, 0.2f);
        printPicture(c, "lounge.jpg", {bx + 0.035f, kGalleryY + 1.32f, 0.0f}, {0.0f, 0.0f, -3.0f}, {0.0f, 1.6f, 0.0f}, {0.0f, 0.5f}, {1.0f, 1.0f}, 0.2f);
        boxL(c, {bx, kGalleryY + 3.1f, -2.6f}, {bx + 0.18f, kGalleryY + 3.16f, 2.6f}, glm::vec3(0.45f, 0.35f, 0.2f), Material::Metal); // picture light
        addLamp(c, {bx + 0.25f, kGalleryY + 3.1f, 0.0f}, glm::vec3(1.0f, 0.88f, 0.7f) * 2.5f, 3.0f, glm::normalize(glm::vec3(-0.4f, -1.0f, 0.0f)), 80.0f, {0.0f, 0.0f, 2.5f});
    }
    c.mb.texture = -1;
    // Wayfinding totems at the stair's foot, either side (teal panels, white lines of text).
    // (slim and upright, pale sea-green, in the outer bays just inside the line of the columns)
    for (float z : {-9.1f, 9.1f}) {
        const float x = -kT + 0.5f;
        boxL(c, {x, 0.0f, z - 0.24f}, {x + 0.08f, 2.2f, z + 0.24f}, glm::vec3(0.52f, 0.7f, 0.68f), Material::Interior);
        boxL(c, {x - 0.005f, 1.72f, z - 0.19f}, {x, 2.02f, z + 0.19f}, glm::vec3(0.3f), Material::Emissive);
        for (int line = 0; line < 7; ++line)
            boxL(c, {x - 0.008f, 1.5f - float(line) * 0.14f, z - 0.19f}, {x - 0.003f, 1.54f - float(line) * 0.14f, z - 0.02f + 0.12f * float(line % 2)},
                 glm::vec3(0.12f, 0.2f, 0.2f), Material::Interior);
    }
    // The gallery: stone floor, its edge a black band, rails.
    const Rect g{kGalleryX0, -kTube * 0.5f + 0.2f, kGalleryX1, kTube * 0.5f - 0.2f};
    slab(c, g, kGalleryY, {}, sf.marbleWhite, glm::vec3(0.5f, 0.49f, 0.47f), -1, glm::vec3(0.8f, 0.8f, 0.78f)); // polished grey marble
    railing(c, {g.x1, g.z0}, {g.x1, 5.6f}, kGalleryY);
    railing(c, {g.x1, 10.6f}, {g.x1, g.z1}, kGalleryY);
    railing(c, {g.x0, -6.55f}, {g.x0, g.z0}, kGalleryY);
    railing(c, {g.x0, 6.55f}, {g.x0, g.z1}, kGalleryY);
    // Escalators from the gallery down to the lift lobby.
    stairRun(c, {false, g.x1, 1.0f, 6.0f, 10.2f, kGalleryY, 0.0f, Run::Escalator});
    // Reception desk (south), lounge (north) against the travertine.
    c.mb.texture = -1;
    boxL(c, {-20.0f, kGalleryY, 5.0f}, {-18.8f, kGalleryY + 1.1f, 9.0f}, kTravertineSmooth * 0.6f, Material::Interior);
    stonePanels(c, {-20.0f, 9.0f}, {-20.0f, 5.0f}, kGalleryY + 0.08f, kGalleryY + 1.1f, {-1, 0, 0}, travSlab, sf.travertine, 1.0f, 1.1f, 46u);
    boxL(c, {-20.0f, kGalleryY, 5.0f}, {-19.95f, kGalleryY + 0.08f, 9.0f}, glm::vec3(0.04f), Material::Interior);
    c.mb.texture = sf.graniteBlack;
    boxL(c, {-20.08f, kGalleryY + 1.1f, 4.95f}, {-18.75f, kGalleryY + 1.15f, 9.05f}, glm::vec3(1.0f), Material::Interior);
    c.mb.texture = -1;
    boxL(c, {kGalleryX1 + 0.05f, kGalleryY, -10.8f}, {kGalleryX1 + 0.3f, 7.3f, -7.0f}, kTravertineSmooth * 0.6f, Material::Interior);
    wallQuad(c, {kGalleryX1 + 0.05f, -7.0f}, {kGalleryX1 + 0.05f, -10.8f}, kGalleryY, 7.3f, {-1, 0, 0}, glm::vec3(0.075f, 0.078f, 0.085f), Material::Interior, 0.006f);
    c.mb.texture = -1;
    // The tenants' lounge on the gallery's north side (as the 2017 refit's): a rug under the
    // chairs, a stretched, softly lit ceiling over its east half, and a drape of fine metal chain
    // hung from a ceiling track, closing the lounge off from the stair's top with a shimmer you
    // half see through.
    {
        const float rx0 = -23.4f, rx1 = -16.8f, rz0 = -10.4f, rz1 = -4.0f, ry = kGalleryY + 0.008f;
        floorQuad(c, rx0, rz0, rx1, rz1, ry, glm::vec3(0.16f, 0.17f, 0.19f), Material::Interior);
        floorQuad(c, rx0 + 0.25f, rz0 + 0.25f, rx1 - 0.25f, rz1 - 0.25f, ry + 0.002f, glm::vec3(0.28f, 0.29f, 0.31f), Material::Interior);
        for (float x = rx0 + 0.9f; x < rx1 - 0.6f; x += 1.1f) // a faint woven stripe
            floorQuad(c, x, rz0 + 0.25f, x + 0.05f, rz1 - 0.25f, ry + 0.003f, glm::vec3(0.22f, 0.23f, 0.25f), Material::Interior);
        // The stretched ceiling: one taut lit membrane in a slim dark frame.
        const float cx0 = -19.7f, cx1 = -14.3f, cz0 = -11.0f, cz1 = -4.2f, cy = 7.3f - 0.25f;
        boxL(c, {cx0 - 0.06f, cy - 0.02f, cz0 - 0.06f}, {cx1 + 0.06f, cy + 0.25f, cz1 + 0.06f}, glm::vec3(0.06f), Material::Interior, false);
        boxL(c, {cx0, cy - 0.03f, cz0}, {cx1, cy - 0.02f, cz1}, glm::vec3(1.0f, 0.97f, 0.9f) * 0.85f, Material::Emissive, false);
        addLamp(c, {(cx0 + cx1) * 0.5f, cy - 0.3f, (cz0 + cz1) * 0.5f}, glm::vec3(1.0f, 0.93f, 0.82f) * 3.0f, 6.5f, {0.0f, -1.0f, 0.0f}, 150.0f,
                {(cx1 - cx0) * 0.4f, 0.0f, (cz1 - cz0) * 0.4f});
        // The chain drape along z ~ -3.9: strands 4 cm apart in soft folds, from a black track.
        const float dz = -3.9f, top = 7.25f, foot = kGalleryY + 0.06f, dx0 = -19.6f, dx1 = -14.4f;
        boxL(c, {dx0 - 0.05f, top - 0.06f, dz - 0.22f}, {dx1 + 0.05f, top + 0.05f, dz + 0.22f}, glm::vec3(0.04f), Material::Interior, false);
        const glm::vec3 chain{0.66f, 0.62f, 0.54f}; // lit as paint: metal ignores the lamps and reads black
        for (float x = dx0; x < dx1; x += 0.04f) {
            const float fold = 0.14f * std::sin(x * 4.1f) + 0.05f * std::sin(x * 11.3f + 0.7f);
            const float z = dz + fold;
            const float shade = 0.85f + 0.3f * std::cos(x * 4.1f); // the folds' faces turned to the light or away
            boxL(c, {x, foot, z - 0.006f}, {x + 0.012f, top - 0.06f, z + 0.006f}, chain * shade, Material::Interior, false);
        }
    }
    // The cloud: some 4,000 polished discs on fine wires under the ceiling over the stair's top,
    // dark graphite and mirror steel, packed into one thick curved mass that swells down lowest
    // over the middle flight and rolls up toward the sides (the real lobby's own sculpture, done
    // our own way). Each disc a flat octagon on its wire, at its own turn.
    Random rng(0x57A41196ull);
    // (About the real one's size: some 13 m by 5 m in plan, over the middle flight and out over
    // the inner bays, a 2 m deep mass.)
    // Its underside keeps 2.6 m clear of the stair and gallery below it everywhere (the stair
    // climbs 4.04 m over 6.9 m to the gallery at kGalleryX0), so the mass hangs deepest out
    // over the lower steps and thins to a layer under the ceiling over the gallery.
    const float x0 = kGalleryX0 - 6.0f, x1 = kGalleryX0 + 3.0f, top = 7.15f, zr = 6.6f;
    auto floorUnder = [](float x) {
        const float run = 23.0f * 0.3f; // 23 risers of 0.3 m (Run::risers for 4.04 m)
        return x >= kGalleryX0 ? kGalleryY : std::max(0.0f, kGalleryY * (1.0f - (kGalleryX0 - x) / run));
    };
    int made = 0;
    for (int tries = 0; tries < 40000 && made < 6000; ++tries) {
        const float x = rng.range(x0, x1), z = rng.range(-zr, zr);
        const float u = (x - x0) / (x1 - x0), w = z / zr;
        // The underside: a long belly sagging 1.6 m in the middle, a ripple along it, tucked up at
        // the ends and the edges; the mass is 0.5-0.9 m thick above it.
        const float belly = 1.5f * (1.0f - w * w) * std::sin(kPi * std::clamp(u * 1.05f, 0.0f, 1.0f)) * (0.8f + 0.2f * std::sin(z * 0.9f + u * 3.0f));
        const float under = std::max(top - 0.35f - belly, floorUnder(x) + 2.6f), thick = 0.6f + 0.7f * (1.0f - w * w);
        if (under > top - 0.3f)
            continue;
        const glm::vec3 m{x, rng.range(under, std::min(top - 0.25f, under + thick)), z};
        ++made;
        const float r = rng.range(0.11f, 0.17f), yaw = rng.range(0.0f, kPi);
        const glm::vec3 f{std::cos(yaw), 0.0f, std::sin(yaw)}, up{0.0f, 1.0f, 0.0f}, side = glm::cross(f, up);
        // Graphite on the north side fading through steel to white on the south (the real cloud's
        // gradient), each disc a little off its neighbours.
        const float g = std::clamp(0.5f + 0.5f * w + rng.range(-0.18f, 0.18f), 0.0f, 1.0f);
        const glm::vec3 col = glm::mix(glm::vec3(0.03f, 0.03f, 0.035f), glm::vec3(0.9f, 0.9f, 0.92f), g * g);
        glm::vec3 ring[8];
        for (int k = 0; k < 8; ++k) {
            const float a = float(k) * kPi / 4.0f;
            ring[k] = m + side * (r * std::cos(a)) + up * (r * std::sin(a));
        }
        const glm::vec3 M = c.P(m.x, m.y, m.z);
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 A = c.P(ring[k].x, ring[k].y, ring[k].z), B = c.P(ring[(k + 1) % 8].x, ring[(k + 1) % 8].y, ring[(k + 1) % 8].z);
            c.mb.triangle(M, A, B, col, Material::Interior); // lit as paint: in the dark lobby mirror steel reads black
            c.mb.triangle(M, B, A, col, Material::Interior);
        }
        if (made % 3 == 0) // the wires (one in three drawn: they are a hair across)
            boxL(c, {m.x - 0.002f, m.y + r, m.z - 0.002f}, {m.x + 0.002f, 7.25f, m.z + 0.002f}, glm::vec3(0.5f), Material::Plain);
    }
}

// ---- The Skydeck experience (LL2) ---------------------------------------------------------------

// The museum's pictures: frames the game drew of Shy Town (tools/sentinel/make_museum_prints.py),
// painted onto the exhibits per vertex (no texture slot needed): the panorama, a photo for each
// letter, eight prints for the walls. Missing files leave a sky-to-city gradient.
struct Picture {
    redline::image::Rgba img;
    int layer = -1; // its texture (Surfaces), when the game has loaded them
    // Colour at (u, v) of the sub-rectangle [u0,u1] x [v0,v1] (v = 0 the top row), sRGB 0..1.
    glm::vec3 at(float u, float v) const
    {
        if (img.empty())
            return glm::mix(glm::vec3(0.55f, 0.7f, 0.9f), glm::vec3(0.35f, 0.33f, 0.32f), v);
        const float fx = std::clamp(u, 0.0f, 1.0f) * float(img.width - 1), fy = std::clamp(v, 0.0f, 1.0f) * float(img.height - 1);
        const uint32_t x0 = uint32_t(fx), y0 = uint32_t(fy), x1 = std::min(x0 + 1, img.width - 1), y1 = std::min(y0 + 1, img.height - 1);
        const float tx = fx - float(x0), ty = fy - float(y0);
        auto px = [&](uint32_t x, uint32_t y) {
            const uint8_t* q = &img.pixels[(size_t(y) * img.width + x) * 4];
            return glm::vec3(q[0], q[1], q[2]) / 255.0f;
        };
        return glm::mix(glm::mix(px(x0, y0), px(x1, y0), tx), glm::mix(px(x0, y1), px(x1, y1), tx), ty);
    }
};

const Picture& picture(const char* name)
{
    const Surfaces& sf = surfaces();
    const std::string n(name);
    const int layer = n == "prints.jpg"     ? sf.sentinelPrints
                      : n == "panorama.jpg" ? sf.sentinelPanorama
                      : n == "letters.jpg"  ? sf.sentinelLetters
                      : n == "sky.jpg"      ? sf.sentinelSky
                      : n == "down.jpg"     ? sf.sentinelDown
                      : n == "lounge.jpg"   ? sf.sentinelLounge
                                            : -1;
    static std::mutex m;
    static std::unordered_map<std::string, Picture> cache;
    std::lock_guard<std::mutex> lock(m);
    auto it = cache.find(name);
    if (it == cache.end())
        it = cache.emplace(name, Picture{layer >= 0 ? redline::image::Rgba{} : redline::image::read(redline::assetPath(std::string("textures/sentinel/") + name)), layer})
                 .first;
    return it->second;
}

// A lit print (printed film, backlit: Material::Sign, the picture as its texture; without the
// game's textures, as in the checks, painted per vertex instead): a grid of nu x nv cells from `o` (its bottom-left, local) along `du` and `dv`
// (local edge vectors), coloured from the picture's sub-rectangle uv0..uv1 (v0 the top).
// `bend` pushes the middle out along the normal (a curved wall), metres at the centre.
void print(const Ctx& c, const Picture& pic, glm::vec3 o, glm::vec3 du, glm::vec3 dv, glm::vec2 uv0, glm::vec2 uv1, int nu, int nv,
           float gain, float bend = 0.0f, Material m = Material::Emissive)
{
    const glm::vec3 n = glm::normalize(glm::cross(du, dv));
    const glm::vec3 wn = glm::normalize(c.P(n.x, n.y, n.z) - c.P(0, 0, 0));
    const bool textured = pic.layer >= 0;
    if (textured) { // the texture carries the detail: only a curve needs the grid
        nu = bend != 0.0f ? std::min(nu, 24) : 1;
        nv = 1;
        if (m == Material::Emissive)
            m = Material::Sign;
    }
    const uint32_t base = uint32_t(c.mb.data().vertices.size());
    for (int j = 0; j <= nv; ++j)
        for (int i = 0; i <= nu; ++i) {
            const float a = float(i) / float(nu), b = float(j) / float(nv);
            const glm::vec3 l = o + du * a + dv * b + n * (bend * (1.0f - (2.0f * a - 1.0f) * (2.0f * a - 1.0f)));
            redline::Vertex v;
            v.position = c.P(l.x, l.y, l.z);
            v.normal = wn;
            const glm::vec2 uv{glm::mix(uv0.x, uv1.x, a), glm::mix(uv1.y, uv0.y, b)};
            v.color = textured ? glm::vec3(gain * 2.2f) : pic.at(uv.x, uv.y) * gain;
            if (textured) {
                v.uv = uv;
                v.layer = float(pic.layer);
            }
            v.material = float(m);
            c.mb.vertex(v);
        }
    for (int j = 0; j < nv; ++j)
        for (int i = 0; i < nu; ++i) {
            const uint32_t a = base + uint32_t(j * (nu + 1) + i), b = a + 1, d = a + uint32_t(nu + 1), e = d + 1;
            c.mb.addTriangle(a, b, e);
            c.mb.addTriangle(a, e, d);
        }
}

// The rooms' own lamps (spots, light panels, lightboxes): real lights the renderer adds over the
// room's even light. The drawing code places them where it draws their fittings; addBaseLayout
// runs that code once more with this set to collect them into the layout (TowerLayout::lamps).

// A lamp at `at` (local). `dir` + `coneDeg` (full angle): a spot; `half` (local): a line light
// (a lightbox or a long panel) running from at - half to at + half.
void lamp(const Ctx& c, glm::vec3 at, glm::vec3 colour, float radius, glm::vec3 dir, float coneDeg, glm::vec3 half)
{
    if (!g_lamps)
        return;
    redline::LocalLight l;
    const glm::vec3 o = c.P(0, 0, 0);
    l.position = c.P(at.x, at.y, at.z);
    l.color = colour;
    l.radius = radius;
    if (coneDeg > 0.0f) {
        l.direction = glm::normalize(c.P(dir.x, dir.y, dir.z) - o);
        l.cosOuter = std::cos(glm::radians(coneDeg * 0.5f));
        l.cosInner = std::cos(glm::radians(coneDeg * 0.35f));
    }
    if (glm::dot(half, half) > 0.0f)
        l.lineHalf = c.P(half.x, half.y, half.z) - o;
    g_lamps->push_back(l);
}

// The SHY TOWN letters: tall, bold, rounded, 2.4 m high and 0.5 m deep, modelled in Blender
// (tools/blender/make_sentinel_letters.py -> assets/models/sentinel/shy_town_letters.gltf). As
// the real sign's, every letter's face is a photograph: here one of our own city, each letter
// a different place and hour (assets/textures/sentinel/letters.jpg, painted per vertex). `at` is
// where the word starts (local), its fronts looking north (-z) to the arriving visitor.
const redline::MeshData* lettersMesh(bool frame = false)
{
    static std::once_flag once;
    static redline::MeshData mesh, box;
    std::call_once(once, [] {
        std::unordered_map<std::string, redline::MeshData> kit;
        if (gear::GearProps::loadKit(redline::assetPath("models/sentinel/shy_town_letters.gltf"), kit)) {
            if (kit.count("shy_town"))
                mesh = std::move(kit["shy_town"]);
            if (kit.count("shy_town_frame"))
                box = std::move(kit["shy_town_frame"]);
        }
    });
    const redline::MeshData& m = frame ? box : mesh;
    return m.empty() ? nullptr : &m;
}

float lettersWidth()
{
    const redline::MeshData* m = lettersMesh();
    float w = 0.0f;
    if (m)
        for (const redline::Vertex& v : m->vertices)
            w = std::max(w, v.position.x);
    return w;
}

void letters(const Ctx& c, glm::vec3 at)
{
    const redline::MeshData* src = lettersMesh();
    if (!src)
        return;
    redline::MeshData md = *src;
    // Which letter each face vertex is on: its material's red (1.0, 0.9, ... from left to
    // right, see make_sentinel_letters.py), then each letter's extent along the word.
    // (The white rim round each face, "led_rim", is pure white: it stays as it is, lit.)
    auto rim = [](const redline::Vertex& v) { return v.color.r > 0.99f && v.color.g > 0.99f; };
    std::vector<float> keys;
    for (const redline::Vertex& v : md.vertices)
        if (v.material == float(Material::Emissive) && !rim(v) && std::none_of(keys.begin(), keys.end(), [&](float k) { return std::abs(k - v.color.r) < 0.01f; }))
            keys.push_back(v.color.r);
    std::sort(keys.begin(), keys.end(), std::greater<float>());
    auto letterOf = [&](float r) {
        size_t best = 0;
        for (size_t k = 1; k < keys.size(); ++k)
            if (std::abs(keys[k] - r) < std::abs(keys[best] - r))
                best = k;
        return int(best);
    };
    std::vector<glm::vec2> spans(keys.size(), glm::vec2(1e9f, -1e9f));
    for (const redline::Vertex& v : md.vertices)
        if (v.material == float(Material::Emissive) && !rim(v)) {
            glm::vec2& sp = spans[size_t(letterOf(v.color.r))];
            sp = {std::min(sp.x, v.position.x), std::max(sp.y, v.position.x)};
        }
    const Picture& pic = picture("letters.jpg");
    const float cells = 7.0f; // photos across the sheet
    for (redline::Vertex& v : md.vertices) {
        if (v.material != float(Material::Emissive)) {
            // The letters' returns (their sides, not the back) glow warm red-orange, lit from inside.
            if (std::abs(v.normal.z) < 0.5f) {
                v.color = glm::vec3(0.16f, 0.045f, 0.014f);
                v.material = float(Material::Emissive);
            }
            continue;
        }
        if (rim(v)) {
            v.color = glm::vec3(0.85f, 0.88f, 0.9f);
            continue;
        }
        const int li = letterOf(v.color.r);
        const glm::vec2 sp = spans[size_t(li)];
        const float u = (v.position.x - sp.x) / std::max(sp.y - sp.x, 0.1f), h = v.position.y / 2.4f;
        const glm::vec2 uv{(float(std::min(li, 6)) + 0.04f + 0.92f * u) / cells, 1.0f - h};
        if (pic.layer >= 0) { // the photo itself, backlit film
            v.color = glm::vec3(0.75f);
            v.uv = uv;
            v.layer = float(pic.layer);
            v.material = float(Material::Sign);
        } else {
            v.color = pic.at(uv.x, uv.y) * 0.24f;
        }
    }
    // Turned half round (the file's fronts look +z; ours look -z), so the word runs toward -x.
    const glm::mat3 R(glm::vec3(-1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, -1));
    const glm::vec3 world = c.P(at.x, at.y, at.z);
    // c.P maps local to the mesh's frame; the frame may be turned too: carry its turn.
    const glm::vec3 ex = c.P(at.x + 1.0f, at.y, at.z) - world, ez = c.P(at.x, at.y, at.z + 1.0f) - world;
    const glm::mat3 F(ex, glm::vec3(0, 1, 0), ez);
    c.mb.append(md, F * R, world);
    if (const redline::MeshData* frame = lettersMesh(true)) { // the box frame behind, its edge light
        redline::MeshData fm = *frame;
        for (redline::Vertex& v : fm.vertices)
            if (v.material == float(Material::Emissive))
                v.color = glm::vec3(0.9f, 0.16f, 0.04f);
        c.mb.append(fm, F * R, world);
    }
}

// The architecture corridor along the museum's east side (local z), and its glass cases.
constexpr float kCorridorZ0 = kT - 4.0f, kCorridorZ1 = kT + 9.5f;
constexpr int kCases = 4;
float kCaseZ(int i) { return kCorridorZ0 + 2.2f + float(i) * 2.2f; }

// A detailed model (about 1:450) of one of the city's towers in a case, standing at `at`
// (local, the case's floor): floors scored in fine bands, setbacks, crowns and masts.
void towerModel(const Ctx& c, int which, glm::vec3 at)
{
    const glm::vec3 dark{0.08f, 0.085f, 0.09f}, line{0.22f, 0.23f, 0.25f}, stone{0.82f, 0.8f, 0.74f};
    // A block of floors: the body, a fine band at every storey (2 cm apart), from h0 to h1.
    auto block = [&](float x0, float z0, float x1, float z1, float h0, float h1, glm::vec3 body, glm::vec3 band) {
        boxL(c, {at.x + x0, at.y + h0, at.z + z0}, {at.x + x1, at.y + h1, at.z + z1}, body, Material::Interior);
        for (float h = h0 + 0.02f; h < h1 - 0.01f; h += 0.02f)
            boxL(c, {at.x + x0 - 0.002f, at.y + h, at.z + z0 - 0.002f}, {at.x + x1 + 0.002f, at.y + h + 0.004f, at.z + z1 + 0.002f}, band,
                 Material::Interior);
    };
    boxL(c, {at.x - 0.32f, at.y, at.z - 0.32f}, {at.x + 0.32f, at.y + 0.015f, at.z + 0.32f}, glm::vec3(0.5f), Material::Interior); // the street
    switch (which % kCases) {
    case 0: // Sentinel: nine bundled tubes stepping back, the twin masts
        for (int r = 0; r < 3; ++r)
            for (int q = 0; q < 3; ++q) {
                const float x = -0.15f + float(q) * 0.1f, z = -0.15f + float(r) * 0.1f;
                block(x - 0.05f, z - 0.05f, x + 0.05f, z + 0.05f, 0.015f, 0.015f + 0.0074f * float(tubeFloors(r, q)), dark, line);
            }
        for (float dx : {-0.03f, 0.03f})
            c.mb.cylinder(c.P(at.x + dx, at.y + 0.8f, at.z + 0.02f), 0.006f, 0.16f, glm::vec3(0.75f), Material::Metal, 6);
        break;
    case 1: { // Marina Towers: two round cobs, petal balconies all the way up, the garage spiral below
        for (float dz : {-0.13f, 0.13f}) {
            c.mb.cylinder(c.P(at.x, at.y + 0.015f, at.z + dz), 0.075f, 0.55f, glm::vec3(0.55f), Material::Interior, 16);
            for (float h = 0.03f; h < 0.56f; h += 0.012f)
                c.mb.cylinder(c.P(at.x, at.y + h, at.z + dz), 0.1f, 0.004f, glm::vec3(0.93f), Material::Interior, 20, false, true);
        }
        break;
    }
    case 2: // Streeter: a tapering black tower, X braces on every face, two masts
        for (int k = 0; k < 40; ++k) {
            const float t = float(k) / 40.0f, h0 = 0.015f + t * 0.85f, h1 = h0 + 0.85f / 40.0f, r0 = 0.13f - 0.06f * t;
            boxL(c, {at.x - r0, at.y + h0, at.z - r0 * 0.7f}, {at.x + r0, at.y + h1, at.z + r0 * 0.7f}, dark, Material::Interior);
            if (k % 8 == 0) // the X bracing, read as a light line every eight storeys up
                boxL(c, {at.x - r0 - 0.002f, at.y + h0, at.z - r0 * 0.7f - 0.002f}, {at.x + r0 + 0.002f, at.y + h0 + 0.005f, at.z + r0 * 0.7f + 0.002f},
                     line, Material::Interior);
        }
        for (float dx : {-0.03f, 0.03f})
            c.mb.cylinder(c.P(at.x + dx, at.y + 0.865f, at.z), 0.005f, 0.12f, glm::vec3(0.7f), Material::Metal, 6);
        break;
    default: // the Clocktower: a white terracotta slab, its tiers and the clock tower on top
        block(-0.16f, -0.11f, 0.16f, 0.11f, 0.015f, 0.36f, stone, glm::vec3(0.6f, 0.58f, 0.52f));
        block(-0.09f, -0.07f, 0.09f, 0.07f, 0.36f, 0.5f, stone, glm::vec3(0.6f, 0.58f, 0.52f));
        boxL(c, {at.x - 0.05f, at.y + 0.5f, at.z - 0.05f}, {at.x + 0.05f, at.y + 0.62f, at.z + 0.05f}, stone, Material::Interior);
        for (float dx : {-0.051f, 0.051f}) // clock faces east and west
            boxL(c, {at.x + dx - 0.002f, at.y + 0.56f, at.z - 0.025f}, {at.x + dx + 0.002f, at.y + 0.6f, at.z + 0.025f}, glm::vec3(0.95f, 0.9f, 0.7f),
                 Material::Emissive);
        c.mb.loft({{c.P(at.x, at.y + 0.62f, at.z), 0.045f, 0.045f, stone}, {c.P(at.x, at.y + 0.7f, at.z), 0.004f, 0.004f, stone}}, {1, 0, 0}, {0, 0, 1}, 8,
                  Material::Interior);
    }
}

void museum(const Ctx& c, const Plan& p)
{
    const Surfaces& sf = surfaces();
    const float y = kLL2, top = kLL1 - 0.6f;
    const glm::vec3 teal{0.06f, 0.32f, 0.36f};
    // The light the exhibits throw on the floor (the screens, prints and lit edges glow on the dark
    // resin; the track lights leave pools): sampled along each source, baked into the floor's
    // vertices at the end (interior rooms take no lamps in the renderer, so it is painted in).
    struct Glow {
        glm::vec2 at;
        glm::vec3 color;
        float radius;
    };
    std::vector<Glow> glows;
    auto glowLine = [&](glm::vec2 a, glm::vec2 b, const glm::vec3& col, float radius) {
        const int n = std::max(1, int(glm::length(b - a) / 0.7f));
        for (int i = 0; i < n; ++i)
            glows.push_back({glm::mix(a, b, (float(i) + 0.5f) / float(n)), col, radius});
    };
    const Picture& prints = picture("prints.jpg");
    const Picture& pano = picture("panorama.jpg");
    auto printUV = [](int i) { return glm::vec2(float(i % 4) * 0.25f, float((i / 4) % 2) * 0.5f); };
    // 1. Welcome: the city's name in lightbox letters, each lit cell a photo-like tile, in front of
    //    a sky screen.
    {
        // Visitors come off the escalators to the north and look south (+z): the word runs from
        // +x toward -x as they read it, the letters in a black box frame with rounded corners and
        // a line of red-orange light round its edge (both from the Blender file), each letter's
        // face a photo of the city in a white rim of light. Behind and above, a sky screen as wide
        // as the sign; overhead, a ceiling of wide glowing panels (as the real room's).
        const float lz = p.ll2.z1 - 7.0f, w = std::max(lettersWidth(), 6.0f), x0 = -5.5f + w * 0.5f, x1 = x0 - w, xm = (x0 + x1) * 0.5f;
        Random rng(0x5A7E1ull);
        boxL(c, {x1 - 0.7f, y, lz - 0.6f}, {x0 + 0.7f, y + 0.2f, lz + 1.0f}, glm::vec3(0.025f), Material::Interior); // the plinth
        letters(c, {x0, y + 0.52f, lz});
        const float sz = lz + 1.05f;
        boxL(c, {x1 - 0.55f, y, sz}, {x0 + 0.55f, top - 0.02f, sz + 0.2f}, glm::vec3(0.02f), Material::Interior);
        print(c, picture("sky.jpg"), {x0 + 0.45f, y + 0.25f, sz - 0.01f}, {-(w + 0.9f), 0.0f, 0.0f}, {0.0f, top - 0.06f - y - 0.25f, 0.0f}, {0.0f, 0.0f},
              {1.0f, 1.0f}, 64, 32, 0.34f);
        lamp(c, {xm, y + 1.8f, lz - 1.2f}, glm::vec3(1.0f, 0.96f, 0.92f) * 2.6f, 7.0f, {}, 0.0f, {w * 0.5f, 0.0f, 0.0f}); // the faces' glow
        lamp(c, {xm, y + 0.5f, lz - 0.75f}, glm::vec3(1.0f, 0.25f, 0.08f) * 0.9f, 3.0f, {}, 0.0f, {w * 0.5f + 0.4f, 0.0f, 0.0f}); // the edge light
        lamp(c, {xm, y + 3.6f, sz - 0.4f}, glm::vec3(0.55f, 0.72f, 1.0f) * 2.0f, 6.0f, {}, 0.0f, {w * 0.5f, 0.0f, 0.0f}); // the sky
        glowLine({x1, lz - 0.7f}, {x0, lz - 0.7f}, glm::vec3(0.06f, 0.05f, 0.05f), 2.5f);
        // The ceiling: panels 2 x 1.15 m, glowing, in a dark grid, over the whole room.
        const float cx0 = x1 - 5.0f, cx1 = x0 + 5.0f;
        // In clusters of three by two, dark ceiling between them, so the sky screen stays the
        // brightest thing in the room.
        int iz = 0;
        for (float z = lz - 11.0f; z < p.ll2.z1 - 1.0f; z += 1.3f, ++iz) {
            if (iz % 3 == 2)
                continue;
            int ix = 0;
            for (float x = cx0 + 0.05f; x + 2.0f < cx1; x += 2.12f, ++ix) {
                if (ix % 4 == 3)
                    continue;
                boxL(c, {x - 0.04f, top - 0.09f, z - 0.04f}, {x + 2.04f, top - 0.02f, z + 1.19f}, glm::vec3(0.02f), Material::Interior);
                boxL(c, {x, top - 0.11f, z}, {x + 2.0f, top - 0.09f, z + 1.15f}, glm::vec3(0.22f, 0.24f, 0.26f), Material::Emissive, false);
                if (ix % 4 == 1 && iz % 3 == 0)
                    lamp(c, {x + 1.0f, top - 0.4f, z + 1.25f}, glm::vec3(0.92f, 0.95f, 1.0f) * 2.2f, 5.5f);
            }
        }
        // The Mirror, the city's own sculpture, small, on a plinth.
        boxL(c, {-25.0f, y, lz - 1.5f}, {-22.0f, y + 0.8f, lz + 1.5f}, glm::vec3(0.9f), Material::Interior);
        c.mb.ellipsoid(c.P(-23.5f, y + 1.45f, lz), glm::vec3(1.3f, 0.65f, 0.85f), glm::vec3(0.9f), Material::Metal, 24, 14);
    }
    // 2. Architecture: a narrow corridor (4.5-5 m), as the real one: on the east a long printed
    //    wall of the city over a teal counter of glass cases, each holding a detailed model of
    //    one of the city's towers, the counter's kick lit blue; on the west backlit prints; the
    //    far end bends away west past a big bright screen of the skyline. Round ducts, track
    //    spots and light boxes of sky in the open ceiling.
    {
        const float wx = p.ll2.x1, cw = 6.3f, z0 = kCorridorZ0, z1 = kCorridorZ1, zb = z1 - 3.6f; // zb: where it bends
        boxL(c, {wx - 0.25f, y, z0}, {wx - 0.05f, top, zb}, glm::vec3(0.03f), Material::Interior);
        for (int k = 0; k < 2; ++k) { // the printed wall: two big prints, edge to edge, each bowed 0.25 m
            const float za = z0 + 0.2f + float(k) * (zb - z0 - 0.2f) * 0.5f, zc = za + (zb - z0 - 0.2f) * 0.5f - 0.05f;
            const glm::vec2 uv0 = printUV(k * 2 + 1); // two of the daytime frames
            print(c, prints, {wx - 0.3f, y + 0.95f, za}, {0.0f, 0.0f, zc - za}, {0.0f, top - 0.25f - y - 0.95f, 0.0f}, uv0 + glm::vec2(0.004f),
                  uv0 + glm::vec2(0.246f, 0.496f), 96, 52, 0.32f, 0.25f);
            lamp(c, {wx - 0.9f, y + 2.3f, (za + zc) * 0.5f}, glm::vec3(0.62f, 0.78f, 1.0f) * 1.6f, 4.0f, {}, 0.0f, {0.0f, 0.0f, (zc - za) * 0.45f});
        }
        // The bend: the wall and its print swing in toward the west at the far end.
        {
            const glm::vec3 a{wx - 0.3f, y + 0.95f, zb}, b{wx - 2.6f, y + 0.95f, z1 - 0.3f};
            const glm::vec2 uv0 = printUV(7);
            print(c, prints, a, b - a, {0.0f, top - 0.25f - y - 0.95f, 0.0f}, uv0, uv0 + glm::vec2(0.25f, 0.5f), 24, 1, 0.32f);
        }
        signAt(c, "BUILT HIGHER", {wx - 0.6f, top - 0.9f, z0 + 3.0f}, {-1, 0, 0}, 0.45f, 5.0f);
        // The counter: teal, a black top, a blue line of light along its kick.
        boxL(c, {wx - 1.3f, y + 0.12f, z0 + 1.0f}, {wx - 0.4f, y + 0.85f, zb}, teal, Material::Interior);
        boxL(c, {wx - 1.22f, y, z0 + 1.0f}, {wx - 0.4f, y + 0.12f, zb}, glm::vec3(0.02f), Material::Interior);
        boxL(c, {wx - 1.25f, y + 0.02f, z0 + 1.0f}, {wx - 1.22f, y + 0.11f, zb}, glm::vec3(0.08f, 0.55f, 0.85f), Material::Emissive, false);
        boxL(c, {wx - 1.38f, y + 0.85f, z0 + 1.0f}, {wx - 0.35f, y + 0.9f, zb}, glm::vec3(0.03f), Material::Interior);
        lamp(c, {wx - 1.45f, y + 0.1f, (z0 + zb) * 0.5f}, glm::vec3(0.2f, 0.7f, 1.0f) * 2.4f, 2.2f, {}, 0.0f, {0.0f, 0.0f, (zb - z0) * 0.48f});
        glowLine({wx - 1.5f, z0 + 1.0f}, {wx - 1.5f, zb}, glm::vec3(0.03f, 0.12f, 0.18f), 1.3f);
        for (int i = 0; i < kCases; ++i) {
            const float z = kCaseZ(i);
            boxL(c, {wx - 1.2f, y + 0.9f, z - 0.45f}, {wx - 0.5f, y + 0.92f, z + 0.45f}, glm::vec3(0.78f, 0.77f, 0.74f), Material::Interior);
            towerModel(c, i, {wx - 0.85f, y + 0.92f, z});
            // The glass case (all glass, lid too: in the see-through pass), the lit story panel
            // with its caption, and a spot from the track on the model.
            boxL(c, {wx - 1.36f, y + 0.9f, z + 0.6f}, {wx - 1.3f, y + 1.25f, z + 1.2f}, glm::vec3(0.02f, 0.08f, 0.07f), Material::Emissive);
            static const char* const kCaptions[kCases] = {"NINE TUBES, ONE TOWER", "TWIN COBS ON THE RIVER", "BRACED AGAINST THE WIND",
                                                          "WHITE TERRA COTTA"};
            signAt(c, kCaptions[i], {wx - 1.375f, y + 1.075f, z + 0.9f}, {-1, 0, 0}, 0.07f, 0.52f);
            lamp(c, {wx - 1.6f, top - 0.4f, z}, glm::vec3(1.0f, 0.95f, 0.85f) * 4.5f, 4.5f, {0.4f, -1.0f, 0.0f}, 34.0f);
        }
        // The west wall: backlit prints.
        boxL(c, {cw - 0.25f, y, z0 + 1.0f}, {cw, top, z1 - 2.6f}, glm::vec3(0.03f), Material::Interior);
        for (int k = 0; k < 3; ++k) {
            const float za = z0 + 1.6f + float(k) * 3.3f;
            const glm::vec2 uv0 = printUV(k == 0 ? 2 : k == 1 ? 5 : 0);
            print(c, prints, {cw + 0.01f, y + 1.0f, za + 2.7f}, {0.0f, 0.0f, -2.7f}, {0.0f, 1.8f, 0.0f}, uv0, uv0 + glm::vec2(0.25f, 0.5f), 1, 1, 0.3f);
            boxL(c, {cw, y + 0.95f, za - 0.06f}, {cw + 0.06f, y + 2.85f, za}, glm::vec3(0.02f), Material::Interior);
            lamp(c, {cw + 0.7f, y + 1.9f, za + 1.35f}, glm::vec3(0.62f, 0.72f, 0.95f) * 0.9f, 3.0f, {}, 0.0f, {0.0f, 0.0f, 1.3f});
        }
        // The end: a big bright screen of the skyline across the far wall; the way on is to the west.
        boxL(c, {cw - 0.5f, y, z1}, {wx - 2.4f, top, z1 + 0.25f}, glm::vec3(0.03f), Material::Interior);
        print(c, pano, {wx - 2.7f, y + 0.6f, z1 - 0.01f}, {-(wx - 2.7f - cw + 0.3f), 0.0f, 0.0f}, {0.0f, top - 0.3f - y - 0.6f, 0.0f}, {0.08f, 0.12f},
              {0.92f, 0.8f}, 1, 1, 0.55f);
        lamp(c, {(cw + wx) * 0.5f - 1.2f, y + 2.0f, z1 - 1.0f}, glm::vec3(0.7f, 0.85f, 1.0f) * 4.0f, 8.0f, {}, 0.0f, {1.8f, 0.0f, 0.0f});
        glowLine({cw, z1 - 1.0f}, {wx - 2.5f, z1 - 1.0f}, glm::vec3(0.05f, 0.07f, 0.1f), 4.0f);
        // Above: two round insulated ducts down the corridor, light boxes of sky between them.
        for (float dx : {cw + 0.9f, wx - 1.9f})
            for (float z = z0; z < zb; z += 1.5f) {
                c.mb.loft({{c.P(dx, top - 0.5f, z), 0.3f, 0.3f, glm::vec3(0.42f, 0.43f, 0.44f)},
                           {c.P(dx, top - 0.5f, z + 1.45f), 0.3f, 0.3f, glm::vec3(0.42f, 0.43f, 0.44f)}},
                          {1, 0, 0}, {0, 1, 0}, 12, Material::Interior, false, false);
                c.mb.loft({{c.P(dx, top - 0.5f, z + 1.45f), 0.32f, 0.32f, glm::vec3(0.3f)}, {c.P(dx, top - 0.5f, z + 1.5f), 0.32f, 0.32f, glm::vec3(0.3f)}},
                          {1, 0, 0}, {0, 1, 0}, 12, Material::Interior, false, false); // the band where two lengths meet
            }
        for (int k = 0; k < 5; ++k) {
            const float z = z0 + 1.0f + float(k) * 2.4f, xm = (cw + wx) * 0.5f - 0.45f;
            boxL(c, {xm - 0.75f, top - 0.12f, z - 0.05f}, {xm + 0.75f, top - 0.04f, z + 0.85f}, glm::vec3(0.02f), Material::Interior);
            print(c, picture("sky.jpg"), {xm - 0.7f, top - 0.125f, z}, {1.4f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.75f}, {0.1f + 0.15f * float(k), 0.1f},
                  {0.25f + 0.15f * float(k), 0.4f}, 1, 1, 0.5f);
            lamp(c, {xm, top - 0.3f, z + 0.4f}, glm::vec3(0.7f, 0.85f, 1.0f) * 1.0f, 3.5f);
        }
    }
    // 3. The photo stage: two white masts, life-size of the antennas' tops, between them a
    //    printed floor of the city straight down, before a panorama that wraps round you floor to
    //    ceiling: the blue summer sky over our own city from 430 m (frames the game drew).
    {
        const float cx = -26.0f, cz = kT - 9.5f, R = 6.4f;
        const int segs = 24;
        const float a0 = -1.45f, a1 = 1.45f; // the arc: 166 degrees round the west
        auto rim = [&](float a) { return glm::vec3(cx - R * std::cos(a), y, cz + R * std::sin(a)); };
        // A piece of the printed floor (local corners): the city straight down, mapped flat over
        // the stage (both faces, so either winding shows).
        const Picture& down = picture("down.jpg");
        auto floorPrint = [&](std::array<glm::vec3, 4> q) {
            if (down.layer < 0)
                return;
            const glm::vec3 up = glm::normalize(c.P(0, 1, 0) - c.P(0, 0, 0));
            const uint32_t base = uint32_t(c.mb.data().vertices.size());
            for (const glm::vec3& k : q) {
                redline::Vertex v;
                v.position = c.P(k.x, y + 0.012f, k.z);
                v.normal = up;
                v.color = glm::vec3(0.8f);
                v.material = float(Material::Interior);
                v.uv = {(k.z - cz) / (2.2f * R) + 0.5f, (k.x - cx) / (2.2f * R) + 0.5f};
                v.layer = float(down.layer);
                c.mb.vertex(v);
            }
            c.mb.addTriangle(base, base + 1, base + 2);
            c.mb.addTriangle(base, base + 2, base + 3);
            c.mb.addTriangle(base, base + 2, base + 1);
            c.mb.addTriangle(base, base + 3, base + 2);
        };
        for (int k = 0; k < segs; ++k) {
            const float aa = a0 + (a1 - a0) * float(k) / float(segs), ab = a0 + (a1 - a0) * float(k + 1) / float(segs);
            const glm::vec3 p0 = rim(aa), p1 = rim(ab);
            // From p1 back to p0, so it faces the stage (east) and reads left to right from there.
            print(c, pano, p1, p0 - p1, {0.0f, top - 0.02f - y, 0.0f}, {1.0f - float(k + 1) / float(segs), 0.0f}, {1.0f - float(k) / float(segs), 1.0f}, 1,
                  1, 0.3f);
            { // its black back, facing out into the hall
                const glm::vec3 out = glm::normalize(glm::vec3((p0.x + p1.x) * 0.5f - cx, 0.0f, (p0.z + p1.z) * 0.5f - cz));
                wallQuad(c, {p0.x, p0.z}, {p1.x, p1.z}, y, top, out, glm::vec3(0.03f), Material::Interior, 0.06f);
            }
            // The floor runs on from the wall: the city seen straight down, out to the arc.
            floorPrint({glm::mix(glm::vec3(cx, y, cz), p0, 0.25f), p0, p1, glm::mix(glm::vec3(cx, y, cz), p1, 0.25f)});
        }
        { // the inner part of the printed floor, round the masts
            const float h = R * 0.25f;
            for (int k = 0; k < segs; ++k) {
                const float aa = a0 + (a1 - a0) * float(k) / float(segs), ab = a0 + (a1 - a0) * float(k + 1) / float(segs);
                floorPrint({glm::vec3(cx + h, y, cz), glm::mix(glm::vec3(cx, y, cz), rim(aa), 0.25f), glm::mix(glm::vec3(cx, y, cz), rim(ab), 0.25f),
                            glm::vec3(cx + h, y, cz)});
            }
        }
        for (int k = 0; k < 6; ++k) { // the panorama glows: light thrown back into the room
            const float a = a0 + (a1 - a0) * (float(k) + 0.5f) / 6.0f;
            const glm::vec3 q = glm::mix(glm::vec3(cx, y, cz), rim(a), 0.85f);
            lamp(c, {q.x, y + 2.2f, q.z}, glm::vec3(0.6f, 0.78f, 1.0f) * 1.8f, 6.0f);
            glows.push_back({{q.x, q.z}, glm::vec3(0.03f, 0.04f, 0.06f), 3.0f});
        }
        // The masts: white, tapering, a collar at each step, a thin rod at the top.
        for (float dz : {-1.3f, 1.3f}) {
            const float mx = cx - 0.6f, mz = cz + dz;
            const glm::vec3 white{0.92f};
            c.mb.cylinder(c.P(mx, y, mz), 0.36f, 0.06f, white, Material::Interior, 24);
            const float hs[4] = {0.06f, 1.55f, 2.6f, 3.35f}, rs[4] = {0.2f, 0.15f, 0.1f, 0.065f};
            for (int k = 0; k < 3; ++k) {
                c.mb.loft({{c.P(mx, y + hs[k], mz), rs[k], rs[k], white}, {c.P(mx, y + hs[k + 1], mz), rs[k] * 0.86f, rs[k] * 0.86f, white}}, {1, 0, 0},
                          {0, 0, 1}, 20, Material::Interior, k == 0, true);
                c.mb.cylinder(c.P(mx, y + hs[k + 1] - 0.04f, mz), rs[k] * 0.86f + 0.025f, 0.05f, white, Material::Interior, 20);
            }
            c.mb.cylinder(c.P(mx, y + hs[3], mz), 0.018f, top - 0.25f - y - hs[3], glm::vec3(0.85f), Material::Metal, 8);
            lamp(c, {cx + 2.4f, top - 0.45f, mz}, glm::vec3(1.0f, 0.96f, 0.9f) * 4.0f, 7.0f, {-1.0f, -0.9f, 0.0f}, 30.0f);
        }
        for (int k = 0; k < 7; ++k) // the spots on their bar
            c.mb.cylinder(c.P(cx + 2.4f, top - 0.45f, cz - 2.4f + float(k) * 0.8f), 0.08f, 0.22f, glm::vec3(0.02f), Material::Metal, 10);
        boxL(c, {cx + 2.35f, top - 0.24f, cz - 2.6f}, {cx + 2.45f, top - 0.2f, cz + 2.6f}, glm::vec3(0.02f), Material::Metal);
    }
    // 4. A Shy Town Transit car, full size (14.6 x 2.85 m), walk-through: seats, poles, lit windows
    //    playing the view from the El.
    {
        const float x0 = -10.5f, x1 = x0 + 2.85f, z0 = 4.0f, z1 = z0 + 14.6f, h = 3.0f;
        const glm::vec3 body{0.78f, 0.8f, 0.82f}, blue{0.1f, 0.3f, 0.75f};
        for (float x : {x0, x1}) {
            const float o = x == x0 ? -0.08f : 0.0f;
            for (float z = z0; z < z1 - 0.1f; z += 2.4f) {
                boxL(c, {x + o, y + 0.25f, z}, {x + o + 0.08f, y + 1.0f, z + 2.4f}, body, Material::Interior);        // below the windows
                boxL(c, {x + o, y + 2.05f, z}, {x + o + 0.08f, y + h, z + 2.4f}, body, Material::Interior);        // above
                boxL(c, {x + o, y + 1.0f, z}, {x + o + 0.08f, y + 2.05f, z + 0.35f}, body, Material::Interior);    // pier
                // The "window": dusk going by, a dim blue-grey glass with the street's lights drawn
                // out into streaks (a flat bright pane read as a blown-out white hole).
                const float gx0 = x + o + (x == x0 ? 0.09f : -0.02f), gx1 = gx0 + 0.01f;
                boxL(c, {gx0, y + 1.05f, z + 0.4f}, {gx1, y + 2.0f, z + 2.35f}, glm::vec3(0.045f, 0.06f, 0.09f), Material::Emissive);
                for (int k = 0; k < 4; ++k) {
                    const float sy = y + 1.2f + 0.19f * float(k) + 0.05f * std::sin(z * 3.1f + float(k));
                    const float s0 = z + 0.45f + 0.3f * std::fabs(std::sin(z * 1.7f + float(k) * 2.3f)), s1 = z + 2.3f - 0.4f * std::fabs(std::cos(z * 0.9f + float(k)));
                    const glm::vec3 lit = k % 2 ? glm::vec3(0.4f, 0.3f, 0.18f) : glm::vec3(0.2f, 0.23f, 0.3f);
                    for (float face : {-0.002f, 0.012f})
                        boxL(c, {gx0 + face - 0.001f, sy, s0}, {gx0 + face, sy + 0.012f, s1}, lit, Material::Emissive);
                }
            }
            boxL(c, {x + o, y + 1.0f, z1 - 0.35f}, {x + o + 0.08f, y + 2.05f, z1}, body, Material::Interior);
            boxL(c, {x + o - 0.01f, y + 0.6f, z0}, {x + o + 0.09f, y + 0.75f, z1}, blue, Material::Interior); // the stripe
        }
        boxL(c, {x0, y, z0}, {x1, y + 0.25f, z1}, glm::vec3(0.25f), Material::Interior);                         // floor
        boxL(c, {x0 - 0.08f, y + h, z0}, {x1 + 0.08f, y + h + 0.15f, z1}, body * 0.9f, Material::Interior);     // roof
        boxL(c, {x0 + 0.9f, y + h - 0.06f, z0 + 0.5f}, {x1 - 0.9f, y + h - 0.01f, z1 - 0.5f}, glm::vec3(1.0f, 0.97f, 0.9f), Material::Emissive);
        for (float z = z0 + 0.6f; z < z1 - 0.6f; z += 2.0f) {
            for (float x : {x0 + 0.05f, x1 - 0.5f})
                boxL(c, {x, y + 0.25f, z}, {x + 0.45f, y + 0.72f, z + 1.6f}, blue, Material::Interior); // seats
            c.mb.cylinder(c.P((x0 + x1) * 0.5f, y + 0.25f, z + 1.8f), 0.02f, h - 0.25f, glm::vec3(0.85f), Material::Metal, 6);
        }
        signAt(c, "Shy Town Transit Authority", {x1 + 0.1f, y + 2.6f, (z0 + z1) * 0.5f}, {1, 0, 0}, 0.3f);
    }
    // 5. The ten-foot deep-dish pizza, the Great Fire, the blues.
    {
        c.mb.cylinder(c.P(2.0f, y, 12.0f), 1.6f, 0.9f, glm::vec3(0.45f, 0.4f, 0.4f), Material::Interior, 24);
        c.mb.cylinder(c.P(2.0f, y + 0.9f, 12.0f), 1.52f, 0.42f, glm::vec3(0.72f, 0.48f, 0.22f), Material::Interior, 32);
        c.mb.cylinder(c.P(2.0f, y + 1.32f, 12.0f), 1.4f, 0.05f, glm::vec3(0.62f, 0.08f, 0.04f), Material::Interior, 32);
        // The Great Fire: a long wall glowing orange, the old wooden city in silhouette.
        const float wx = p.ll2.x1;
        boxL(c, {wx - 0.25f, y + 0.6f, 0.0f}, {wx - 0.05f, top - 0.4f, 12.0f}, glm::vec3(1.0f, 0.45f, 0.12f), Material::Emissive);
        Random rng(0xF1AEull);
        for (float z = 0.3f; z < 11.5f; z += 0.7f) {
            const float h = rng.range(0.6f, 1.6f);
            boxL(c, {wx - 0.28f, y + 0.6f, z}, {wx - 0.25f, y + 0.6f + h, z + 0.55f}, glm::vec3(0.05f), Material::Interior);
            boxL(c, {wx - 0.28f, y + 0.6f + h, z + 0.1f}, {wx - 0.25f, y + 0.9f + h, z + 0.45f}, glm::vec3(0.05f), Material::Interior); // roofs
        }
        signAt(c, "THE GREAT FIRE", {wx - 0.3f, top - 0.6f, 6.0f}, {-1, 0, 0}, 0.5f);
        // The blues: a small stage, an amp, a mic, a blue wash.
        boxL(c, {4.0f, y, -9.0f}, {9.0f, y + 0.35f, -6.0f}, glm::vec3(0.12f, 0.08f, 0.06f), Material::Interior);
        boxL(c, {7.6f, y + 0.35f, -8.6f}, {8.4f, y + 0.95f, -8.1f}, glm::vec3(0.08f), Material::Interior);
        c.mb.cylinder(c.P(6.0f, y + 0.35f, -7.4f), 0.015f, 1.5f, glm::vec3(0.7f), Material::Metal, 6);
        boxL(c, {3.8f, y + 0.4f, p.ll2.z0 + 0.05f}, {9.2f, top - 0.5f, p.ll2.z0 + 0.25f}, glm::vec3(0.12f, 0.22f, 0.6f), Material::Emissive);
        signAt(c, "BLUES ON THE SOUTH SIDE", {6.5f, top - 1.0f, p.ll2.z0 + 0.3f}, {0, 0, 1}, 0.4f);
    }
    // 5b. Origins: a dark tunnel you walk through over the river. Under a glass walk the water
    //     glows blue-green, its ripples moving as bands of light along the walls, the bridges'
    //     leaves standing up in silhouette against them; the sign tells how the city turned its
    //     river round to run away from the lake (as the real exhibit's opening room tells it).
    {
        const float tx0 = -13.6f, tx1 = -2.4f, tz0 = -10.6f, tz1 = -6.2f, wt = 0.3f, th = 3.1f;
        const glm::vec3 black{0.02f, 0.022f, 0.026f};
        boxL(c, {tx0, y, tz0}, {tx1, y + th, tz0 + wt}, black, Material::Interior);
        boxL(c, {tx0, y, tz1 - wt}, {tx1, y + th, tz1}, black, Material::Interior);
        boxL(c, {tx0, y + th, tz0}, {tx1, y + th + 0.15f, tz1}, black, Material::Interior, false);
        // The river under the walk: a sunken glowing channel, the glass over it, the walk's edges.
        const float iz0 = tz0 + wt, iz1 = tz1 - wt;
        floorQuad(c, tx0, iz0, tx1, iz1, y + 0.004f, glm::vec3(0.008f, 0.07f, 0.09f), Material::Emissive);
        for (float x = tx0 + 0.2f; x < tx1 - 0.3f; x += 0.18f) { // ripples: short pale streaks drifting across
            const float zc = (iz0 + iz1) * 0.5f + 1.1f * std::sin(x * 1.7f) * std::cos(x * 0.6f);
            const float len = 0.25f + 0.35f * (0.5f + 0.5f * std::sin(x * 5.3f));
            floorQuad(c, x, zc - len * 0.5f, x + 0.05f, zc + len * 0.5f, y + 0.006f, glm::vec3(0.25f, 0.6f, 0.62f), Material::Emissive);
        }
        for (float z : {iz0, iz1 - 0.12f})
            boxL(c, {tx0, y, z}, {tx1, y + 0.03f, z + 0.12f}, glm::vec3(0.06f), Material::Metal);
        // The walls: bands of light swaying like water's reflection, the bridges' raised leaves dark
        // in front of them.
        for (int side = 0; side < 2; ++side) {
            const float wz = side ? iz1 - 0.01f : iz0 + 0.01f;
            for (int band = 0; band < 6; ++band)
                for (float x = tx0 + 0.1f; x < tx1 - 0.2f; x += 0.3f) {
                    const float h = y + 0.5f + float(band) * 0.42f + 0.12f * std::sin(x * 2.1f + float(band) * 1.3f + float(side));
                    const float a = std::min(wz, wz + (side ? -0.005f : 0.005f)), b = std::max(wz, wz + (side ? -0.005f : 0.005f));
                    boxL(c, {x, h, a}, {x + 0.28f, h + 0.05f + 0.04f * std::sin(x * 3.7f + float(band)), b},
                         glm::vec3(0.12f, 0.45f, 0.55f) * (0.5f + 0.1f * float(band)), Material::Emissive);
                }
            for (float bx : {-11.0f, -6.5f}) { // a bascule bridge's two leaves, raised
                const float a = std::min(wz, wz + (side ? -0.02f : 0.02f)), b = std::max(wz, wz + (side ? -0.02f : 0.02f));
                boxL(c, {bx - 1.2f, y + 0.4f, a}, {bx - 0.95f, y + 2.6f, b}, black, Material::Interior);
                boxL(c, {bx + 0.95f, y + 0.4f, a}, {bx + 1.2f, y + 2.6f, b}, black, Material::Interior);
                for (float hh = 0.7f; hh < 2.5f; hh += 0.45f) // the leaves' trusses
                    for (float sx : {-1.0f, 1.0f}) { // a strut out from each leaf toward the middle
                        const float xa = bx + sx * 1.2f, xb = bx + sx * 0.7f;
                        boxL(c, {std::min(xa, xb), y + hh, a}, {std::max(xa, xb), y + hh + 0.04f, b}, black, Material::Interior);
                    }
                boxL(c, {bx - 2.4f, y + 0.35f, a}, {bx + 2.4f, y + 0.45f, b}, black, Material::Interior); // the bank's line
            }
        }
        signAt(c, "THE RIVER RUNS BACKWARD", {tx1 + 0.01f, y + th - 0.5f, (tz0 + tz1) * 0.5f}, {1, 0, 0}, 0.28f, 3.8f);
        lamp(c, {(tx0 + tx1) * 0.5f, y + 0.4f, (iz0 + iz1) * 0.5f}, glm::vec3(0.15f, 0.65f, 0.75f) * 2.2f, 4.0f, {}, 0.0f, {(tx1 - tx0) * 0.45f, 0.0f, 0.0f});
        glowLine({tx0, (iz0 + iz1) * 0.5f}, {tx1, (iz0 + iz1) * 0.5f}, glm::vec3(0.05f, 0.3f, 0.35f), 3.0f);
    }
    // 5c. Characters: a corner of the city's comedy clubs, the stage where its famous improv
    //     troupes started: a low black stage before a wall of old red brick, a stool and a mic in
    //     a single warm spot, a row of marquee bulbs over it, the club's name in script.
    {
        const float x0 = -32.5f, x1 = -24.0f, z0 = 5.0f, z1 = 16.0f;
        const glm::vec3 black{0.025f};
        boxL(c, {x0, y, z0}, {x0 + 0.25f, top, z1}, black, Material::Interior); // the room's walls
        boxL(c, {x0, y, z1}, {x1, top, z1 + 0.25f}, black, Material::Interior);
        boxL(c, {x1, y, z1 - 3.0f}, {x1 + 0.25f, top, z1 + 0.25f}, black, Material::Interior);
        c.mb.texture = sf.brickRed;
        boxL(c, {x0 + 0.25f, y, z0 + 1.5f}, {x0 + 0.45f, y + 3.6f, z1 - 1.5f}, glm::vec3(0.55f, 0.42f, 0.36f), Material::Interior);
        c.mb.texture = -1;
        boxL(c, {x0 + 0.45f, y, z0 + 2.0f}, {x0 + 3.6f, y + 0.45f, z1 - 2.0f}, glm::vec3(0.04f), Material::Interior); // the stage
        boxL(c, {x0 + 3.6f, y, z0 + 2.0f}, {x0 + 3.62f, y + 0.45f, z1 - 2.0f}, glm::vec3(0.6f, 0.45f, 0.2f), Material::Metal); // its nosing
        const float sx = x0 + 2.0f, sz = (z0 + z1) * 0.5f, sy = y + 0.45f;
        c.mb.cylinder(c.P(sx, sy, sz + 0.5f), 0.18f, 0.03f, glm::vec3(0.05f), Material::Metal, 12); // the stool
        c.mb.cylinder(c.P(sx, sy, sz + 0.5f), 0.02f, 0.72f, glm::vec3(0.6f), Material::Metal, 6);
        c.mb.cylinder(c.P(sx, sy + 0.72f, sz + 0.5f), 0.19f, 0.05f, glm::vec3(0.3f, 0.06f, 0.05f), Material::Interior, 14);
        c.mb.cylinder(c.P(sx + 0.6f, sy, sz - 0.3f), 0.14f, 0.02f, glm::vec3(0.05f), Material::Metal, 10); // the mic stand
        c.mb.cylinder(c.P(sx + 0.6f, sy, sz - 0.3f), 0.012f, 1.5f, glm::vec3(0.1f), Material::Metal, 6);
        c.mb.ellipsoid(c.P(sx + 0.6f, sy + 1.55f, sz - 0.3f), glm::vec3(0.03f, 0.05f, 0.03f), glm::vec3(0.06f), Material::Metal, 8, 6);
        for (float z = z0 + 2.2f; z < z1 - 2.0f; z += 0.3f) // marquee bulbs on a black bar over the brick
            c.mb.ellipsoid(c.P(x0 + 0.55f, y + 3.75f, z), glm::vec3(0.04f), glm::vec3(1.0f, 0.82f, 0.5f) * 1.6f, Material::Emissive, 8, 6);
        boxL(c, {x0 + 0.25f, y + 3.65f, z0 + 2.0f}, {x0 + 0.5f, y + 3.85f, z1 - 2.0f}, black, Material::Interior, false);
        signAt(c, "THE LATE SHIFT", {x0 + 0.46f, y + 2.9f, sz}, {1, 0, 0}, 0.4f, 4.0f);
        // The light: a hard warm spot on the stool and mic from a pipe over the seats, two soft
        // fronts washing the stage, the bulbs' glow on the brick, a little house light.
        boxL(c, {x0 + 5.5f, top - 0.35f, z0 + 2.0f}, {x0 + 5.56f, top - 0.29f, z1 - 2.0f}, glm::vec3(0.03f), Material::Interior, false); // the pipe
        for (float lz : {sz - 2.2f, sz, sz + 2.2f})
            c.mb.cylinder(c.P(x0 + 5.53f, top - 0.6f, lz), 0.09f, 0.25f, glm::vec3(0.03f), Material::Interior, 10, true, false);
        lamp(c, {x0 + 5.4f, top - 0.6f, sz}, glm::vec3(1.0f, 0.82f, 0.58f) * 14.0f, 7.0f, glm::normalize(glm::vec3(sx - (x0 + 5.4f), sy + 1.2f - (top - 0.6f), 0.4f)), 28.0f);
        for (float lz : {sz - 2.2f, sz + 2.2f})
            lamp(c, {x0 + 5.4f, top - 0.6f, lz}, glm::vec3(1.0f, 0.86f, 0.68f) * 6.0f, 7.0f, glm::normalize(glm::vec3(-3.4f, -2.4f, (sz - lz) * 0.4f)), 50.0f);
        lamp(c, {x0 + 0.9f, y + 3.4f, sz}, glm::vec3(1.0f, 0.62f, 0.38f) * 3.0f, 4.0f, {}, 0.0f, {0.0f, 0.0f, 3.2f}); // the bulbs' glow on the brick
        lamp(c, {x1 - 1.5f, top - 0.4f, sz}, glm::vec3(1.0f, 0.75f, 0.5f) * 1.2f, 6.0f, {}, 0.0f, {0.0f, 0.0f, 3.0f}); // house light
        // Red velvet legs either side of the brick, hanging in folds.
        for (float zz0 : {z0 + 1.5f, z1 - 2.1f})
            for (int k = 0; k < 6; ++k) {
                const float zz = zz0 + float(k) * 0.1f;
                boxL(c, {x0 + 0.45f + 0.03f * float(k % 2), y + 0.45f, zz}, {x0 + 0.6f + 0.03f * float(k % 2), top - 0.3f, zz + 0.1f},
                     glm::vec3(0.35f, 0.03f, 0.04f) * (k % 2 ? 0.75f : 1.0f), Material::Interior);
            }
        glowLine({sx, sz - 1.0f}, {sx, sz + 1.0f}, glm::vec3(0.25f, 0.18f, 0.1f), 1.6f);
    }
    // 5d. Streetscapes: a block of the city's own street built at full size to stand in for a
    //     photo: a greystone with its front bay and two brick three-flats, each with its stoop and
    //     iron rail, double-hung windows in painted frames on stone sills under lintels, panelled
    //     doors under transoms, pressed-metal cornices on brackets; a street lamp; the end of a
    //     ballpark's ivy wall with its hand-turned scoreboard numbers.
    {
        const float zf = 5.3f, x0 = -23.0f, ft = top - 0.1f; // the fronts' line (facing south, +Z), the block's west end, their tops
        auto window = [&](float wx, float wy, float ww, float wh, float zface, const glm::vec3& trim, bool lit) {
            const float zo = zface;
            boxL(c, {wx - 0.12f, wy - 0.12f, zo}, {wx + ww + 0.12f, wy - 0.02f, zo + 0.09f}, glm::vec3(0.62f, 0.6f, 0.56f), Material::Interior);  // the stone sill
            boxL(c, {wx - 0.1f, wy + wh, zo}, {wx + ww + 0.1f, wy + wh + 0.2f, zo + 0.05f}, glm::vec3(0.6f, 0.58f, 0.54f), Material::Interior); // the lintel
            boxL(c, {wx - 0.12f, wy + wh + 0.2f, zo}, {wx + ww + 0.12f, wy + wh + 0.24f, zo + 0.07f}, glm::vec3(0.55f, 0.53f, 0.5f), Material::Interior); // its drip
            for (float fx : {wx - 0.06f, wx + ww}) // the frame: jambs, head, the meeting rail between the sashes
                boxL(c, {fx, wy, zo}, {fx + 0.06f, wy + wh, zo + 0.03f}, trim, Material::Interior);
            boxL(c, {wx, wy + wh - 0.06f, zo}, {wx + ww, wy + wh, zo + 0.03f}, trim, Material::Interior);
            boxL(c, {wx, wy - 0.02f, zo}, {wx + ww, wy + 0.04f, zo + 0.03f}, trim, Material::Interior);
            boxL(c, {wx, wy + wh * 0.5f - 0.025f, zo}, {wx + ww, wy + wh * 0.5f + 0.025f, zo + 0.045f}, trim, Material::Interior);
            boxL(c, {wx + ww * 0.5f - 0.012f, wy + wh * 0.5f, zo}, {wx + ww * 0.5f + 0.012f, wy + wh - 0.06f, zo + 0.02f}, trim, Material::Interior); // upper sash's muntin
            // The glass: dark, the room behind it lit in a few (a lamp, a sheer curtain drawn half).
            const glm::vec3 glass = lit ? glm::vec3(0.2f, 0.15f, 0.09f) : glm::vec3(0.035f, 0.045f, 0.06f);
            boxL(c, {wx, wy + 0.04f, zo - 0.02f}, {wx + ww, wy + wh - 0.06f, zo + 0.005f}, glass, lit ? Material::Emissive : Material::Interior);
            boxL(c, {wx, wy + 0.04f, zo - 0.015f}, {wx + ww * 0.35f, wy + wh - 0.06f, zo + 0.008f}, lit ? glm::vec3(0.32f, 0.27f, 0.2f) : glm::vec3(0.4f, 0.4f, 0.38f),
                 lit ? Material::Emissive : Material::Interior); // the curtain
        };
        auto cornice = [&](float xa, float w, const glm::vec3& col) {
            boxL(c, {xa, ft - 0.45f, zf}, {xa + w, ft - 0.3f, zf + 0.12f}, col, Material::Interior);           // the frieze
            boxL(c, {xa - 0.05f, ft - 0.3f, zf}, {xa + w + 0.05f, ft - 0.08f, zf + 0.42f}, col, Material::Interior); // the crown, overhanging
            for (float bx = xa + 0.15f; bx < xa + w - 0.1f; bx += 0.45f) // brackets under it
                boxL(c, {bx, ft - 0.55f, zf}, {bx + 0.1f, ft - 0.3f, zf + 0.34f}, col * 0.92f, Material::Interior);
            for (float dx = xa + 0.05f; dx < xa + w - 0.05f; dx += 0.12f) // dentils
                boxL(c, {dx, ft - 0.36f, zf + 0.12f}, {dx + 0.06f, ft - 0.3f, zf + 0.2f}, col * 0.95f, Material::Interior);
        };
        auto stoop = [&](float cx, int seed) {
            const glm::vec3 stone{0.55f, 0.54f, 0.5f}, iron{0.04f};
            for (int st = 0; st < 4; ++st) // four risers up to the door, the top one a landing
                boxL(c, {cx - 0.75f, y, zf}, {cx + 0.75f, y + 0.17f * float(4 - st), zf + 0.3f * float(st + 1) + (st == 0 ? 0.3f : 0.0f)},
                     stone * (0.96f + 0.02f * float(st)), Material::Interior);
            for (float sx : {-0.72f, 0.72f}) { // the iron rail down each side: posts, a top rail along the slope
                for (int k = 0; k <= 4; ++k) {
                    const float zz = zf + 0.15f + 0.3f * float(k), hy = y + 0.68f - 0.17f * float(k) + 0.85f;
                    boxL(c, {cx + sx - 0.012f, y + std::max(0.0f, 0.68f - 0.17f * float(k)), zz - 0.012f}, {cx + sx + 0.012f, hy, zz + 0.012f}, iron, Material::Interior);
                }
                for (int k = 0; k < 4; ++k) {
                    const float za = zf + 0.15f + 0.3f * float(k), zb = za + 0.3f;
                    const float ya = y + 0.68f - 0.17f * float(k) + 0.85f;
                    boxL(c, {cx + sx - 0.02f, ya - 0.17f, za}, {cx + sx + 0.02f, ya, zb}, iron, Material::Interior);
                }
            }
            (void)seed;
        };
        auto door = [&](float cx, const glm::vec3& paint) {
            const float dy = y + 0.68f, dw = 0.95f, dh = 2.15f;
            boxL(c, {cx - dw * 0.5f - 0.18f, dy, zf}, {cx - dw * 0.5f, dy + dh + 0.55f, zf + 0.08f}, glm::vec3(0.62f, 0.6f, 0.56f), Material::Interior); // surround
            boxL(c, {cx + dw * 0.5f, dy, zf}, {cx + dw * 0.5f + 0.18f, dy + dh + 0.55f, zf + 0.08f}, glm::vec3(0.62f, 0.6f, 0.56f), Material::Interior);
            boxL(c, {cx - dw * 0.5f - 0.24f, dy + dh + 0.55f, zf}, {cx + dw * 0.5f + 0.24f, dy + dh + 0.72f, zf + 0.14f}, glm::vec3(0.6f, 0.58f, 0.54f), Material::Interior);
            boxL(c, {cx - dw * 0.5f, dy, zf - 0.05f}, {cx + dw * 0.5f, dy + dh, zf - 0.02f}, paint, Material::Interior); // the door, set back
            for (int pr = 0; pr < 2; ++pr) // its raised panels
                for (int pc = 0; pc < 2; ++pc)
                    boxL(c, {cx - dw * 0.5f + 0.1f + float(pc) * 0.42f, dy + 0.15f + float(pr) * 1.0f, zf - 0.02f},
                         {cx - dw * 0.5f + 0.43f + float(pc) * 0.42f, dy + 0.9f + float(pr) * 1.0f, zf - 0.005f}, paint * 1.15f, Material::Interior);
            boxL(c, {cx + dw * 0.5f - 0.14f, dy + 1.0f, zf - 0.02f}, {cx + dw * 0.5f - 0.1f, dy + 1.08f, zf + 0.01f}, glm::vec3(0.6f, 0.45f, 0.2f), Material::Interior); // knob
            boxL(c, {cx - dw * 0.5f, dy + dh + 0.05f, zf - 0.04f}, {cx + dw * 0.5f, dy + dh + 0.5f, zf - 0.02f}, glm::vec3(0.22f, 0.17f, 0.1f), Material::Emissive); // lit transom
            boxL(c, {cx - 0.12f, dy + dh + 0.18f, zf - 0.019f}, {cx + 0.12f, dy + dh + 0.36f, zf - 0.015f}, glm::vec3(0.85f, 0.75f, 0.45f), Material::Interior); // its number in gilt
        };
        auto flat = [&](float xa, float w, int tex, const glm::vec3& col, const glm::vec3& trim, const glm::vec3& paint, bool bay, int seed) {
            c.mb.texture = tex;
            boxL(c, {xa, y, zf - 0.4f}, {xa + w, ft, zf}, col, Material::Interior);
            c.mb.texture = -1;
            boxL(c, {xa, y, zf}, {xa + w, y + 0.62f, zf + 0.06f}, glm::vec3(0.5f, 0.49f, 0.46f), Material::Interior); // the stone base course
            for (float px : {xa, xa + w - 0.06f}) // the party-wall piers' edges
                boxL(c, {px, y, zf}, {px + 0.06f, ft - 0.45f, zf + 0.03f}, col * 0.85f, Material::Interior);
            const float dx = xa + 0.95f; // the door's centre, the stoop before it
            door(dx, paint);
            stoop(dx, seed);
            const float wx = xa + 1.75f, ww = 0.82f, wh = 1.1f;
            if (bay) { // the greystone's front bay: three sides of windows, a stone apron, its own cornice
                const float bz = zf + 0.55f, bx0 = wx - 0.15f, bx1 = std::min(xa + w - 0.2f, wx + ww * 1.0f + 0.65f);
                c.mb.texture = tex;
                boxL(c, {bx0, y + 0.62f, zf}, {bx1, ft - 0.55f, bz}, col, Material::Interior);
                c.mb.texture = -1;
                for (int fl = 0; fl < 2; ++fl)
                    window(bx0 + 0.15f, y + 0.95f + float(fl) * 1.45f, bx1 - bx0 - 0.3f, wh, bz, trim, fl == 0 && seed % 2 == 0);
                boxL(c, {bx0 - 0.05f, ft - 0.6f, zf}, {bx1 + 0.05f, ft - 0.5f, bz + 0.12f}, col * 0.9f, Material::Interior);
            } else
                for (int fl = 0; fl < 2; ++fl)
                    for (int k = 0; k < 2; ++k)
                        window(wx + float(k) * (ww + 0.35f), y + 0.95f + float(fl) * 1.45f, ww, wh, zf, trim, (fl + k + seed) % 3 == 0);
            cornice(xa, w, glm::vec3(0.32f, 0.3f, 0.28f) * (bay ? 1.6f : 1.0f));
        };
        flat(x0, 3.4f, sf.limestone, glm::vec3(0.58f, 0.57f, 0.55f), glm::vec3(0.12f, 0.12f, 0.11f), glm::vec3(0.12f, 0.06f, 0.05f), true, 2);
        flat(x0 + 3.4f, 3.2f, sf.brickRed, glm::vec3(0.6f, 0.45f, 0.38f), glm::vec3(0.82f, 0.8f, 0.74f), glm::vec3(0.06f, 0.16f, 0.1f), false, 1);
        flat(x0 + 6.6f, 3.2f, sf.brickYellow, glm::vec3(0.66f, 0.58f, 0.45f), glm::vec3(0.18f, 0.2f, 0.16f), glm::vec3(0.35f, 0.1f, 0.07f), false, 5);
        // The street lamp at the kerb: a fluted iron post, an acorn globe.
        const glm::vec3 iron{0.05f, 0.07f, 0.06f};
        c.mb.cylinder(c.P(x0 + 3.4f, y, zf + 2.4f), 0.16f, 0.5f, iron, Material::Interior, 12);
        c.mb.cylinder(c.P(x0 + 3.4f, y + 0.5f, zf + 2.4f), 0.08f, 3.0f, iron, Material::Interior, 12);
        c.mb.cylinder(c.P(x0 + 3.4f, y + 3.5f, zf + 2.4f), 0.12f, 0.12f, iron, Material::Interior, 12);
        c.mb.ellipsoid(c.P(x0 + 3.4f, y + 3.85f, zf + 2.4f), glm::vec3(0.18f, 0.25f, 0.18f), glm::vec3(1.0f, 0.85f, 0.6f) * 1.4f, Material::Emissive, 12, 10);
        c.mb.cylinder(c.P(x0 + 3.4f, y + 4.08f, zf + 2.4f), 0.06f, 0.1f, iron, Material::Interior, 10);
        lamp(c, {x0 + 3.4f, y + 3.6f, zf + 2.4f}, glm::vec3(1.0f, 0.82f, 0.55f) * 4.0f, 5.5f);
        // The ballpark wall: brick under green ivy, the scoreboard's dark green with white numbers.
        const float bx = x0 + 9.9f, bw = 3.3f;
        c.mb.texture = sf.brickRed;
        boxL(c, {bx, y, zf - 0.4f}, {bx + bw, y + 3.4f, zf}, glm::vec3(0.5f, 0.38f, 0.32f), Material::Interior);
        c.mb.texture = -1;
        for (int k = 0; k < 9; ++k)
            bush(c.mb, c.P(bx + 0.2f + float(k) * 0.37f, y + 0.4f + 0.25f * float(k % 3), zf + 0.05f), 0.5f, 0x1A7ull + uint64_t(k));
        boxL(c, {bx + 0.3f, y + 2.0f, zf + 0.02f}, {bx + bw - 0.3f, top - 0.2f, zf + 0.12f}, glm::vec3(0.04f, 0.16f, 0.1f), Material::Interior);
        for (int r = 0; r < 3; ++r)
            for (int k = 0; k < 7; ++k)
                if ((r * 7 + k) % 3 != 1)
                    boxL(c, {bx + 0.5f + float(k) * 0.34f, y + 2.25f + float(r) * 0.55f, zf + 0.12f}, {bx + 0.72f + float(k) * 0.34f, y + 2.6f + float(r) * 0.55f, zf + 0.13f},
                         glm::vec3(0.85f), Material::Interior);
        // The sidewalk: concrete flags with their joints, a granite kerb, a strip of the street.
        for (float x = x0; x < bx + bw - 0.01f; x += 1.5f)
            floorQuad(c, x + 0.01f, zf + 0.01f, std::min(x + 1.5f, bx + bw) - 0.01f, zf + 2.79f, y + 0.012f, glm::vec3(0.4f, 0.4f, 0.39f) * (0.95f + 0.05f * std::sin(x * 3.1f)),
                      Material::Interior);
        floorQuad(c, x0, zf, bx + bw, zf + 2.8f, y + 0.008f, glm::vec3(0.2f), Material::Interior);
        boxL(c, {x0, y, zf + 2.8f}, {bx + bw, y + 0.15f, zf + 3.0f}, glm::vec3(0.5f, 0.5f, 0.49f), Material::Interior);
        floorQuad(c, x0, zf + 3.0f, bx + bw, zf + 4.0f, y + 0.006f, glm::vec3(0.12f), Material::Interior);
        lamp(c, {x0 + 6.5f, top - 0.4f, zf + 3.0f}, glm::vec3(1.0f, 0.95f, 0.88f) * 3.5f, 7.0f, glm::normalize(glm::vec3(0.0f, -0.8f, -1.0f)), 80.0f,
             {5.0f, 0.0f, 0.0f});
    }
    // 5e. The lounge at the end of the walk: a low, dark seating corner in the museum's own
    //     materials (black steel, walnut, deep teal leather, the resin floor under a wool rug), where
    //     people sit a while before the lift up. Two long sofas face each other across a walnut table,
    //     a bench runs along the wall under a strip of prints, and brass reading lamps pool light on
    //     the rug. (It was a children's soft play once: Redline has no children.)
    {
        const float x0 = 0.5f, x1 = 10.5f, z0 = 15.5f, z1 = 26.5f;
        const glm::vec3 leather{0.05f, 0.17f, 0.19f}, walnut{0.16f, 0.09f, 0.05f}, steel{0.025f, 0.025f, 0.028f},
            brass{0.55f, 0.42f, 0.2f}, wool{0.09f, 0.09f, 0.1f};
        // The rug: charcoal wool, a teal border inset from its edge, its edge a hair proud of the floor.
        floorQuad(c, x0 + 1.0f, z0 + 1.5f, x1 - 1.0f, z1 - 2.0f, y + 0.012f, wool, Material::Interior);
        for (int e = 0; e < 4; ++e) {
            const float i0 = 0.25f, i1 = 0.33f;
            const float rx0 = x0 + 1.0f, rx1 = x1 - 1.0f, rz0 = z0 + 1.5f, rz1 = z1 - 2.0f;
            if (e == 0)
                floorQuad(c, rx0 + i0, rz0 + i0, rx1 - i0, rz0 + i1, y + 0.014f, teal * 0.7f, Material::Interior);
            else if (e == 1)
                floorQuad(c, rx0 + i0, rz1 - i1, rx1 - i0, rz1 - i0, y + 0.014f, teal * 0.7f, Material::Interior);
            else if (e == 2)
                floorQuad(c, rx0 + i0, rz0 + i1, rx0 + i1, rz1 - i1, y + 0.014f, teal * 0.7f, Material::Interior);
            else
                floorQuad(c, rx1 - i1, rz0 + i1, rx1 - i0, rz1 - i1, y + 0.014f, teal * 0.7f, Material::Interior);
        }
        // A sofa along X, its back on the side `back` (-1: -Z, +1: +Z): a black steel plinth on
        // short legs, three seat cushions with seams between, a back of two rolls, square arms.
        auto sofa = [&](float sx0, float sx1, float sz, float back) {
            const float d = 0.92f, fz = sz - back * d * 0.5f, bz = sz + back * d * 0.5f;
            const float lo = std::min(fz, bz), hi = std::max(fz, bz);
            for (float lx : {sx0 + 0.08f, sx1 - 0.12f})
                for (float lz : {lo + 0.08f, hi - 0.12f})
                    boxL(c, {lx, y, lz}, {lx + 0.04f, y + 0.12f, lz + 0.04f}, steel, Material::Interior);
            boxL(c, {sx0, y + 0.12f, lo}, {sx1, y + 0.2f, hi}, steel, Material::Interior);
            const float ax = 0.16f, cw = (sx1 - sx0 - 2.0f * ax) / 3.0f;
            for (int k = 0; k < 3; ++k) {
                const float cx0 = sx0 + ax + float(k) * cw + 0.006f, cx1 = cx0 + cw - 0.012f;
                const float cz0 = back < 0 ? lo + 0.2f : lo + 0.02f, cz1 = back < 0 ? hi - 0.02f : hi - 0.2f;
                boxL(c, {cx0, y + 0.2f, cz0}, {cx1, y + 0.42f, cz1}, leather * (0.96f + 0.04f * float(k % 2)), Material::Interior);
                boxL(c, {cx0 + 0.02f, y + 0.42f, cz0 + 0.02f}, {cx1 - 0.02f, y + 0.44f, cz1 - 0.02f}, leather * 1.06f, Material::Interior);
                // the back roll behind this cushion, leaning back a little (two stacked boxes)
                const float rz0 = back < 0 ? lo : hi - 0.2f, rz1 = back < 0 ? lo + 0.2f : hi;
                boxL(c, {cx0, y + 0.2f, rz0}, {cx1, y + 0.62f, rz1}, leather * 0.9f, Material::Interior);
                boxL(c, {cx0 + 0.01f, y + 0.62f, rz0 + (back < 0 ? 0.0f : 0.03f)}, {cx1 - 0.01f, y + 0.8f, rz1 - (back < 0 ? 0.03f : 0.0f)}, leather * 0.95f,
                     Material::Interior);
            }
            for (float axx : {sx0, sx1 - ax}) {
                boxL(c, {axx, y + 0.2f, lo}, {axx + ax, y + 0.6f, hi}, leather * 0.85f, Material::Interior);
                boxL(c, {axx + 0.01f, y + 0.6f, lo + 0.01f}, {axx + ax - 0.01f, y + 0.62f, hi - 0.01f}, leather * 0.95f, Material::Interior);
            }
        };
        sofa(2.4f, 5.4f, 18.0f, -1.0f); // its back to the walk, facing +Z
        sofa(2.4f, 5.4f, 22.6f, 1.0f);  // facing it
        // The walnut table between them: a slab on a black steel frame, two books and a bowl on it.
        boxL(c, {2.7f, y + 0.36f, 19.25f}, {5.1f, y + 0.41f, 21.35f}, walnut, Material::Interior);
        boxL(c, {2.72f, y + 0.41f, 19.27f}, {5.08f, y + 0.412f, 21.33f}, walnut * 1.2f, Material::Interior);
        for (float lx : {2.8f, 4.97f})
            for (float lz : {19.35f, 21.22f})
                boxL(c, {lx, y, lz}, {lx + 0.03f, y + 0.36f, lz + 0.03f}, steel, Material::Interior);
        boxL(c, {3.1f, y + 0.412f, 19.8f}, {3.5f, y + 0.45f, 20.1f}, glm::vec3(0.55f, 0.52f, 0.46f), Material::Interior);
        boxL(c, {3.13f, y + 0.45f, 19.84f}, {3.46f, y + 0.47f, 20.08f}, glm::vec3(0.12f, 0.22f, 0.3f), Material::Interior);
        c.mb.cylinder(c.P(4.4f, y + 0.412f, 20.6f), 0.17f, 0.07f, glm::vec3(0.75f, 0.72f, 0.66f), Material::Interior, 18, false, true);
        // Two low armchairs at the table's open end, turned in.
        for (float cz : {19.4f, 21.2f}) {
            const float ax0 = 6.2f, ax1 = 7.0f;
            boxL(c, {ax0, y + 0.1f, cz - 0.4f}, {ax1, y + 0.18f, cz + 0.4f}, steel, Material::Interior);
            boxL(c, {ax0 + 0.02f, y + 0.18f, cz - 0.38f}, {ax1 - 0.12f, y + 0.4f, cz + 0.38f}, leather, Material::Interior);
            boxL(c, {ax1 - 0.18f, y + 0.18f, cz - 0.4f}, {ax1, y + 0.78f, cz + 0.4f}, leather * 0.9f, Material::Interior);
            for (float s2 : {-0.4f, 0.32f})
                boxL(c, {ax0, y + 0.18f, cz + s2}, {ax1, y + 0.56f, cz + s2 + 0.08f}, leather * 0.85f, Material::Interior);
            for (float lx : {ax0 + 0.05f, ax1 - 0.09f})
                for (float lz : {cz - 0.35f, cz + 0.31f})
                    boxL(c, {lx, y, lz}, {lx + 0.04f, y + 0.1f, lz + 0.04f}, steel, Material::Interior);
        }
        // Brass reading lamps at the sofas' outer ends: a round black foot, a slim stem, a
        // drum shade lit from inside, each with its pool of light on the rug.
        for (const glm::vec2 l : {glm::vec2(1.9f, 18.0f), glm::vec2(1.9f, 22.6f), glm::vec2(7.4f, 23.8f)}) {
            c.mb.cylinder(c.P(l.x, y, l.y), 0.16f, 0.02f, steel, Material::Interior, 16, false, true);
            c.mb.cylinder(c.P(l.x, y + 0.02f, l.y), 0.012f, 1.38f, brass, Material::Interior, 8);
            c.mb.cylinder(c.P(l.x, y + 1.32f, l.y), 0.2f, 0.26f, glm::vec3(0.9f, 0.82f, 0.62f) * 0.9f, Material::Emissive, 20, true, true);
            lamp(c, {l.x, y + 1.3f, l.y}, glm::vec3(1.0f, 0.8f, 0.55f) * 2.2f, 3.5f);
            glows.push_back({l, glm::vec3(0.22f, 0.16f, 0.09f), 1.8f});
        }
        // The bench along the north wall under a strip of three lit prints of the city.
        boxL(c, {x0 + 1.5f, y, z1 - 0.9f}, {x1 - 1.5f, y + 0.4f, z1 - 0.45f}, walnut * 0.9f, Material::Interior);
        boxL(c, {x0 + 1.55f, y + 0.4f, z1 - 0.88f}, {x1 - 1.55f, y + 0.46f, z1 - 0.47f}, leather, Material::Interior);
        for (int k = 0; k < 3; ++k) {
            const float px = x0 + 2.2f + float(k) * 2.2f;
            boxL(c, {px - 0.05f, y + 1.15f, z1 - 0.06f}, {px + 1.85f, y + 2.35f, z1 - 0.02f}, steel, Material::Interior);
            print(c, prints, c.P(px, y + 1.2f, z1 - 0.065f), glm::vec3(1.8f, 0.0f, 0.0f), glm::vec3(0.0f, 1.1f, 0.0f), printUV(k + 3),
                  printUV(k + 3) + glm::vec2(0.25f, 0.5f), 1, 1, 0.3f);
            glows.push_back({{px + 0.9f, z1 - 1.0f}, glm::vec3(0.06f, 0.06f, 0.07f), 1.6f});
        }
        // Its name on a slim black board hung from the ceiling over the lounge's north edge.
        boxL(c, {x0 + 2.0f, top - 1.3f, z1 - 0.1f}, {x1 - 2.0f, top - 0.5f, z1}, glm::vec3(0.03f), Material::Interior);
        signAt(c, "SKYDECK LOUNGE", {(x0 + x1) * 0.5f, top - 0.9f, z1 - 0.11f}, {0, 0, -1}, 0.45f, 5.0f);
        lamp(c, {(x0 + x1) * 0.5f, top - 0.4f, (z0 + z1) * 0.5f}, glm::vec3(1.0f, 0.92f, 0.8f) * 2.4f, 8.0f, {0.0f, -1.0f, 0.0f}, 120.0f, {4.0f, 0.0f, 4.0f});
    }
    // 6. The theatre: a dark room, a screen, five tiers of benches.
    {
        const float x0 = p.ll2.x0, x1 = -15.0f, z0 = p.ll2.z0, z1 = 4.0f;
        c.mb.texture = sf.plaster;
        boxL(c, {x1, y, z0}, {x1 + 0.25f, top, -3.0f}, glm::vec3(0.08f), Material::Interior);
        boxL(c, {x1, y, -0.5f}, {x1 + 0.25f, top, z1}, glm::vec3(0.08f), Material::Interior);
        boxL(c, {x0, y, z1}, {x1 + 0.25f, top, z1 + 0.25f}, glm::vec3(0.08f), Material::Interior);
        c.mb.texture = -1;
        boxL(c, {x0 + 0.05f, y + 0.8f, z0 + 1.5f}, {x0 + 0.15f, top - 0.4f, z1 - 1.5f}, glm::vec3(0.75f, 0.8f, 0.85f), Material::Emissive);
        for (int t = 0; t < 5; ++t) {
            const float tx = x0 + 6.0f + float(t) * 2.4f;
            if (t > 0)
                boxL(c, {tx, y, z0 + 1.0f}, {x1, y + 0.3f * float(t), z1 - 1.0f}, glm::vec3(0.1f), Material::Interior);
            boxL(c, {tx + 0.3f, y + 0.3f * float(t), z0 + 1.5f}, {tx + 0.9f, y + 0.3f * float(t) + 0.45f, z1 - 1.5f}, glm::vec3(0.35f, 0.05f, 0.06f),
                 Material::Interior);
        }
        signAt(c, "THE TALLEST IN THE WORLD", {x1 + 0.3f, top - 0.8f, -1.75f}, {1, 0, 0}, 0.4f);
    }
    // Freestanding gallery walls, black, with backlit photo panels on both faces: they split the
    // hall into rooms the way the real exhibit's walls do (welcome, stage, El car, history).
    {
        Random rng(0x9A11E5ull);
        auto partition = [&](float x0, float z0, float x1, float z1) {
            boxL(c, {x0, y, z0}, {x1, top, z1}, glm::vec3(0.03f), Material::Interior); // floor to ceiling
            const bool alongX = (x1 - x0) > (z1 - z0);
            const float len = alongX ? x1 - x0 : z1 - z0;
            for (float s0 = 0.5f; s0 + 2.1f < len; s0 += 2.5f) {
                for (int side = 0; side < 2; ++side) {
                    // A backlit print (one of the eight frames of the city), its frame, its glow.
                    const glm::vec2 uv0 = printUV(int(rng.next() % 8u));
                    if (alongX) {
                        const float z = side ? z1 + 0.01f : z0 - 0.01f;
                        const glm::vec3 o = side ? glm::vec3(x0 + s0, y + 1.0f, z) : glm::vec3(x0 + s0 + 2.1f, y + 1.0f, z);
                        print(c, prints, o, {side ? 2.1f : -2.1f, 0.0f, 0.0f}, {0.0f, 1.4f, 0.0f}, uv0, uv0 + glm::vec2(0.25f, 0.5f), 42, 28, 0.2f);
                        glowLine({x0 + s0, z + (side ? 0.9f : -0.9f)}, {x0 + s0 + 2.1f, z + (side ? 0.9f : -0.9f)}, glm::vec3(0.04f, 0.05f, 0.07f), 2.0f);
                    } else {
                        const float x = side ? x1 + 0.01f : x0 - 0.01f;
                        const glm::vec3 o = side ? glm::vec3(x, y + 1.0f, z0 + s0 + 2.1f) : glm::vec3(x, y + 1.0f, z0 + s0);
                        print(c, prints, o, {0.0f, 0.0f, side ? -2.1f : 2.1f}, {0.0f, 1.4f, 0.0f}, uv0, uv0 + glm::vec2(0.25f, 0.5f), 42, 28, 0.2f);
                        glowLine({x + (side ? 0.9f : -0.9f), z0 + s0}, {x + (side ? 0.9f : -0.9f), z0 + s0 + 2.1f}, glm::vec3(0.04f, 0.05f, 0.07f), 2.0f);
                    }
                }
            }
        };
        partition(-14.0f, 23.5f, -3.0f, 23.8f);  // between the El car and the welcome letters
        partition(-17.0f, 32.0f, -16.7f, 44.0f); // the photo stage's back wall
        partition(-1.0f, 27.0f, -0.7f, 40.0f);   // before the architecture counter
    }
    // 7. To the lifts: the sign over the two Skydeck express doors.
    signAt(c, "SKYDECK SHY TOWN", {-5.1f, y + 3.4f, -1.75f}, {0, 0, 1}, 0.55f);
    // Track lights all over the black ceiling, and panels of sky set into it (as the real hall's).
    for (float z = p.ll2.z0 + 3.0f; z < p.ll2.z1 - 2.0f; z += 6.0f) {
        boxL(c, {p.ll2.x0 + 2.0f, top - 0.08f, z - 0.03f}, {p.ll2.x1 - 2.0f, top - 0.02f, z + 0.03f}, glm::vec3(0.03f), Material::Metal);
        for (float x = p.ll2.x0 + 3.0f; x < p.ll2.x1 - 2.0f; x += 2.5f) {
            c.mb.cylinder(c.P(x, top - 0.32f, z), 0.07f, 0.24f, glm::vec3(0.03f), Material::Metal, 8, true, false);
            if (int(std::round((x - p.ll2.x0) / 2.5f)) % 2 == 0) // a pool of warm light on the floor below
                lamp(c, {x, top - 0.35f, z}, glm::vec3(1.0f, 0.9f, 0.75f) * 3.0f, 7.0f, {0.15f, -1.0f, 0.1f}, 40.0f);
        }
    }
    for (float x = -22.0f; x < 8.0f; x += 4.0f)
        boxL(c, {x, top - 0.01f, kT + 2.0f}, {x + 2.4f, top, kT + 3.2f}, glm::vec3(0.55f, 0.75f, 0.95f), Material::Emissive, false);
    // The floor: dark poured resin, a 0.5 m grid of vertices carrying the light baked into it:
    // each glow fades out to its radius (squared), the pools of the track lights warm and small.
    for (float z = p.ll2.z0 + 3.0f; z < p.ll2.z1 - 2.0f; z += 6.0f)
        for (float x = p.ll2.x0 + 3.0f; x < p.ll2.x1 - 2.0f; x += 5.0f)
            glows.push_back({{x, z}, glm::vec3(0.2f, 0.16f, 0.11f), 2.2f}); // the track lights' pools
    // Polished, ground concrete (the aggregate shows as soft clouds; a low sheen picks up the
    // screens and lamps), a little paler and duller down the walking lines where feet have worn
    // the polish, darker along the walls, with saw-cut joints every 4.5 m.
    const glm::vec3 resin{0.52f, 0.505f, 0.49f};
    auto wear = [&](glm::vec2 q) {
        const uint32_t h = (uint32_t(int(std::floor(q.x * 0.7f)) * 73856093) ^ uint32_t(int(std::floor(q.y * 0.7f)) * 19349663)) * 2654435761u;
        const float mottle = 0.94f + 0.12f * float(h >> 24) / 255.0f; // patches poured and ground a shade apart
        const float walls = std::min({q.x - p.ll2.x0, p.ll2.x1 - q.x, q.y - p.ll2.z0, p.ll2.z1 - q.y});
        const float edge = 0.82f + 0.18f * std::clamp(walls / 1.4f, 0.0f, 1.0f);
        // The visitors' route: down the middle from the escalators, round the rooms.
        const float path = std::exp(-std::pow((q.x + 6.0f) / 3.2f, 2.0f)) + 0.6f * std::exp(-std::pow((q.y - 4.5f) / 2.5f, 2.0f));
        return mottle * edge * (1.0f + 0.07f * std::min(path, 1.0f));
    };
    const float cell = 0.5f;
    const int nx = std::max(1, int(std::ceil((p.ll2.x1 - p.ll2.x0) / cell))), nz = std::max(1, int(std::ceil((p.ll2.z1 - p.ll2.z0) / cell)));
    const uint32_t base = uint32_t(c.mb.data().vertices.size());
    const glm::vec3 up = glm::normalize(c.P(0, 1, 0) - c.P(0, 0, 0));
    for (int j = 0; j <= nz; ++j)
        for (int i = 0; i <= nx; ++i) {
            const glm::vec2 q{std::min(p.ll2.x0 + float(i) * cell, p.ll2.x1), std::min(p.ll2.z0 + float(j) * cell, p.ll2.z1)};
            glm::vec3 col = resin * wear(q);
            for (const Glow& g : glows) {
                const glm::vec2 d = q - g.at;
                const float dd = glm::dot(d, d);
                if (dd < g.radius * g.radius) {
                    const float f = 1.0f - std::sqrt(dd) / g.radius;
                    col += g.color * f * f;
                }
            }
            redline::Vertex v;
            v.position = c.P(q.x, y, q.y);
            v.normal = up;
            v.color = glm::min(col, glm::vec3(0.85f));
            v.material = float(Material::Interior);
            v.uv = glm::vec2(q.x, -q.y);
            v.layer = float(sf.polished);
            c.mb.vertex(v);
        }
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            const uint32_t a = base + uint32_t(j * (nx + 1) + i), b = a + 1, d = a + uint32_t(nx + 1), e = d + 1;
            c.mb.addTriangle(a, e, b);
            c.mb.addTriangle(a, d, e);
        }
    // The saw cuts: 4 mm dark lines in a 4.5 m grid.
    for (float x = p.ll2.x0 + 4.5f; x < p.ll2.x1 - 0.5f; x += 4.5f)
        floorQuad(c, x - 0.004f, p.ll2.z0, x + 0.004f, p.ll2.z1, y + 0.002f, glm::vec3(0.08f), Material::Interior);
    for (float z = p.ll2.z0 + 4.5f; z < p.ll2.z1 - 0.5f; z += 4.5f)
        floorQuad(c, p.ll2.x0, z - 0.004f, p.ll2.x1, z + 0.004f, y + 0.002f, glm::vec3(0.08f), Material::Interior);
}

void addFit(TowerLayout& L, FurnitureId id, float x, float y, float z, float yaw)
{
    Fitting f;
    f.model = id;
    f.position = L.frame.local(x, y, z);
    f.yaw = yaw;
    L.fittings.push_back(f);
}

} // namespace

bool baseCovers(float x, float z, const glm::vec2& lo, const glm::vec2& hi)
{
    const Plan p = planFor(lo, hi);
    return (std::abs(x) < kT && std::abs(z) < kT) || p.south.contains(x, z) || p.west.contains(x, z);
}

void buildBaseExterior(MeshBuilder& mb, const TowerFrame& F, glm::vec2 lo, glm::vec2 hi, bool far)
{
    const Ctx c{mb, F};
    const Plan p = planFor(lo, hi);
    plaza(c, p, lo, hi);
    // The annex: its shell (far: one dark glass block each wing, the skylight's bulge).
    if (far) {
        for (const Rect& w : {p.south, p.west})
            boxL(c, {w.x0, 0.0f, w.z0}, {w.x1, kAnnexRoof + 1.2f, w.z1}, glm::vec3(0.12f, 0.13f, 0.14f), Material::Glass);
        boxL(c, {p.atrium.x0, kAnnexRoof, p.atrium.z0 + 2.0f}, {p.atrium.x1, kAnnexRoof + 5.0f, p.atrium.z1 - 2.0f}, glm::vec3(0.5f, 0.6f, 0.65f),
             Material::Glass);
        return;
    }
    annexFacade(c, {p.south.x0, p.south.z1}, {p.south.x1, p.south.z1}, {0, 0, 1}, true);
    annexFacade(c, {p.south.x1, kT}, {p.south.x1, p.south.z1}, {1, 0, 0}, true);
    annexFacade(c, {kT, kT}, {p.south.x1, kT}, {0, 0, -1}, false);
    annexFacade(c, {p.west.x0, p.west.z0}, {p.west.x0, p.south.z1}, {-1, 0, 0}, true);
    annexFacade(c, {p.west.x0, p.west.z0}, {p.west.x1, p.west.z0}, {0, 0, -1}, true);
    // Over the void, the roof's edge round the skylight.
    for (float z : {p.atrium.z0, p.atrium.z1})
        boxL(c, {p.atrium.x0 - 0.4f, kAnnexRoof - 0.4f, z - 0.4f}, {p.atrium.x1 + 0.4f, kAnnexRoof + 0.6f, z + 0.4f}, kBlack, Material::Metal);
    roofGarden(c, p, false);
    vaultFrame(c, p, false);
    wackerPortal(c);
    gustWall(c, p);
    signAt(c, "SKYDECK SHY TOWN", {(p.jackson0 + p.jackson1) * 0.5f, 6.6f, p.south.z1 + 0.5f}, {0, 0, 1}, 1.3f, 9.0f);
    signAt(c, "THE LEDGER", {30.0f, 4.6f, p.south.z1 + 0.65f}, {0, 0, 1}, 0.9f, 8.0f);
    // A canopy over the Jackson doors.
    boxL(c, {p.jackson0 - 0.6f, 4.3f, p.south.z1}, {p.jackson1 + 0.6f, 4.6f, p.south.z1 + 3.2f}, kBlack, Material::Metal, false);
    plazaTrees(c, p, lo, hi);
}

void buildBaseInteriors(MeshBuilder& mb, const TowerFrame& F, glm::vec2 lo, glm::vec2 hi)
{
    const Ctx c{mb, F};
    const Plan p = planFor(lo, hi);
    basementShell(c, p);
    annexInside(c, p);
    foodHall(c, p);
    wackerLobby(c);
    museum(c, p);
}

void buildBaseGlass(MeshBuilder& mb, const TowerFrame& F, glm::vec2 lo, glm::vec2 hi)
{
    const Ctx c{mb, F};
    const Plan p = planFor(lo, hi);
    vaultGlass(c, p);
    // The coated glass of the offices round the void (officeWall): a shade grey, so the rooms
    // behind read quieter than an open view, with the hall reflected in it.
    for (float y : {kL2, kL3}) {
        const float top = y + kL3 - kL2 - 0.3f - 0.55f;
        for (const auto& [z, nz] : {std::pair{kT + 0.04f + 0.045f, 1.0f}, std::pair{p.atriumUpper.z1 + 1.6f - 0.045f, -1.0f}})
            quadFacing(mb, c.P(p.atrium.x0 + 0.4f, y, z), c.P(p.atrium.x1 - 0.4f, y, z), c.P(p.atrium.x1 - 0.4f, top, z),
                       c.P(p.atrium.x0 + 0.4f, top, z), {0.0f, 0.0f, nz}, glm::vec3(0.4f, 0.42f, 0.43f), Material::Glass);
    }
    // The Wacker stair's glass balustrades along the flights' sides, each seen from both sides.
    for (float z : {-6.55f, -2.6f, -2.0f, 2.0f, 2.6f, 6.55f}) {
        const float xFoot = kStairFoot, xTop = kGalleryX0;
        for (float sg : {1.0f, -1.0f})
            quadFacing(mb, c.P(xFoot, 0.08f, z + sg * 0.01f), c.P(xTop, kGalleryY + 0.08f, z + sg * 0.01f), c.P(xTop, kGalleryY + 0.95f, z + sg * 0.01f),
                       c.P(xFoot, 0.95f, z + sg * 0.01f), {0.0f, 0.0f, sg}, kClear, Material::Glass);
    }
    // The annex's curtain walls, street to roof (doors left open), seen from either side.
    auto wall = [&](glm::vec2 a, glm::vec2 b, glm::vec3 n, float d0, float d1) {
        const float len = glm::length(b - a);
        const glm::vec2 t = (b - a) / len;
        std::vector<std::pair<float, float>> spans{{0.0f, len}};
        if (d1 > d0) {
            spans = {{0.0f, d0}, {d1, len}};
        }
        for (auto s : spans) {
            const glm::vec2 p0 = a + t * s.first, p1 = a + t * s.second;
            for (float sg : {1.0f, -1.0f})
                wallQuad(c, p0, p1, 0.0f, kAnnexRoof, n * sg, kClear, Material::Glass, sg > 0 ? 0.1f : -0.1f);
        }
        if (d1 > d0) // over the doors
            for (float sg : {1.0f, -1.0f})
                wallQuad(c, a + t * d0, a + t * d1, 3.1f, kAnnexRoof, n * sg, kClear, Material::Glass, sg > 0 ? 0.1f : -0.1f);
    };
    wall({p.south.x0, p.south.z1}, {p.south.x1, p.south.z1}, {0, 0, 1}, p.jackson0 - p.south.x0, p.jackson1 - p.south.x0);
    wall({p.south.x1, kT}, {p.south.x1, p.south.z1}, {1, 0, 0}, 8.0f, 12.0f);
    wall({kT, kT}, {p.south.x1, kT}, {0, 0, -1}, 0.0f, 0.0f);
    wall({p.west.x0, p.west.z0}, {p.west.x0, p.south.z1}, {-1, 0, 0}, 20.0f, 24.0f);
    wall({p.west.x0, p.west.z0}, {p.west.x1, p.west.z0}, {0, 0, -1}, 0.0f, 0.0f);
    // The museum's glass cases.
    const float wx = p.ll2.x1;
    for (int i = 0; i < kCases; ++i) {
        const float z = kCaseZ(i);
        boxL(c, {wx - 1.2f, kLL2 + 0.92f, z - 0.45f}, {wx - 0.5f, kLL2 + 1.82f, z + 0.45f}, kClear, Material::Glass);
    }
}

void addBaseLayout(TowerLayout& L, glm::vec2 lo, glm::vec2 hi)
{
    const Plan p = planFor(lo, hi);
    const TowerFrame& F = L.frame;
    { // The museum's lamps: draw it once more into a scratch mesh, keeping only its lamps.
        MeshBuilder scratch;
        g_lamps = &L.lamps;
        museum(Ctx{scratch, F}, p);
        annexInside(Ctx{scratch, F}, p); // the hall's downlights, the kiosks' and stalls' lamps
        foodHall(Ctx{scratch, F}, p);
        g_lamps = nullptr;
    }
    { // The hall's crowd, on every level: at the long tables, queueing at the counters, at the rails.
        using motion::Activity;
        int look = 0;
        auto person = [&](float x, float y, float z, float yaw, Activity a, float seat = -1.0f) {
            TowerLayout::Visitor v;
            v.post.feet = F.local(x, y, z);
            v.post.yaw = yaw;
            v.post.look = (look++ * 7 + 5) % 40; // the everyday looks (kCivilianLooks)
            v.post.seat = seat;
            v.activity = int(a);
            L.visitors.push_back(v);
        };
        const float kP = 3.14159265f;
        // Seated along the long tables (both benches), talking or quiet.
        auto table = [&](float x, float z, float y, float len, int every) {
            int k = 0;
            for (float dx = -len * 0.5f + 0.6f; dx < len * 0.5f - 0.5f; dx += 0.75f, ++k) {
                if (k % every != 0)
                    continue;
                const bool far = (k / every) % 2 == 0;
                person(x + dx, y, z + (far ? 0.95f : -0.95f), far ? kP : 0.0f, Activity::Sit, 0.47f);
            }
        };
        table(22.0f, kT + 12.0f, 0.0f, 5.0f, 2);
        table(22.0f, kT + 15.2f, 0.0f, 5.0f, 3);
        table(9.0f, kT + 16.5f, 0.0f, 6.0f, 2);
        table(9.0f, kT + 19.5f, 0.0f, 6.0f, 3);
        // The hall's own rows: lunch, nearly full down to the glass.
        for (float z : {kT + 4.4f, kT + 7.2f, kT + 10.0f})
            table(1.5f, z, 0.0f, 3.6f, 1);
        for (float z : {kT + 12.6f, kT + 15.4f, kT + 18.2f, kT + 21.0f})
            for (float x : {-4.5f, 1.0f})
                table(x, z, 0.0f, 4.4f, z > kT + 20.0f ? 2 : 1);
        // The lower level: two at each cafe table under the well and beyond it.
        for (float z : {kT + 4.6f, kT + 7.6f, kT + 10.6f, kT + 13.6f, kT + 16.6f})
            for (float x : {-13.0f, -9.5f, -6.0f, -2.5f}) {
                person(x + 0.95f * std::sin(1.2f), kLL1, z + 0.95f * std::cos(1.2f), 1.2f + kP, Activity::SitTalk, 0.46f);
                if (int(x + z) % 3 != 0)
                    person(x + 0.95f * std::sin(1.2f + 2.094f * 2.0f), kLL1, z + 0.95f * std::cos(1.2f + 2.094f * 2.0f), 1.2f + 2.094f * 2.0f + kP,
                           Activity::Eat, 0.46f);
            }
        // People at the high tables by the well, on the stools.
        for (float z : {kT + 5.0f, kT + 7.6f, kT + 10.2f}) {
            person(-19.7f, 0.0f, z + 0.62f, kP, Activity::Sandwich, 0.75f);
            if (z < kT + 9.0f)
                person(-18.3f, 0.0f, z + 0.62f, kP, Activity::Talk, 0.75f);
        }
        // Walking through: carrying trays and coffee along the aisles, the rail, the stair's foot.
        person(-17.6f, 0.0f, kT + 11.8f, 1.4f, Activity::Coffee);
        person(-9.8f, 0.0f, kT + 11.6f, -2.0f, Activity::Sandwich);
        person(-15.9f, 0.0f, kT + 5.8f, 0.2f, Activity::PhoneText);
        person(-0.4f, 0.0f, kT + 11.6f, -0.6f, Activity::Coffee);
        person(2.4f, 0.0f, kT + 12.4f, 2.8f, Activity::Soda);
        person(-10.0f, 0.0f, kT + 22.3f, 0.4f, Activity::Water);
        person(-9.5f, 0.0f, kT + 21.6f, kP, Activity::Talk);
        // the open aisle between the oak stair and the bakery's back
        person(-16.8f, 0.0f, kT + 19.5f, 0.2f, Activity::Coffee);
        person(-15.9f, 0.0f, kT + 16.8f, kP + 0.3f, Activity::PhoneText);
        person(-17.4f, 0.0f, kT + 14.6f, 0.0f, Activity::PhoneCall);
        person(-16.3f, 0.0f, kT + 21.2f, kP, Activity::Talk);
        person(-15.5f, 0.0f, kT + 21.4f, -kP + 0.4f, Activity::Laugh);
        person(-8.7f, 0.0f, kT + 21.9f, -2.4f, Activity::Laugh);
        person(-20.4f, 0.0f, kT + 13.2f, kP, Activity::PhoneCall); // at the oak stair's foot
        person(-8.0f, kLL1, kT + 19.6f, 0.9f, Activity::Coffee);
        person(-1.0f, kLL1, kT + 19.0f, -1.2f, Activity::PhoneText);
        // Queues at the west counters.
        for (int i = 0; i < 3; ++i) {
            const float x = -21.6f + 4.4f * (float(i) + 0.5f);
            person(x - 0.3f, 0.0f, kT + 3.3f, kP, i == 1 ? Activity::PhoneText : Activity::Wait);
            person(x + 0.6f, 0.0f, kT + 3.9f, kP + 0.4f, Activity::Wait);
        }
        // Queues at the counters and the kiosks.
        for (int i = 0; i < 4; ++i) {
            const float x = 14.6f + 4.85f * (float(i) + 0.5f);
            person(x - 0.4f, 0.0f, kT + 3.2f, kP, i % 2 ? Activity::PhoneText : Activity::Wait);
            if (i != 2)
                person(x + 0.5f, 0.0f, kT + 4.1f, kP + 0.3f, Activity::Wait);
        }
        person(20.3f, 0.0f, p.south.z1 - 1.4f, kP, Activity::Coffee);
        person(-13.1f, 0.0f, kT + 12.65f, 0.0f, Activity::Wait); // at the bakery pavilion's front counter (it faces north)
        person(-11.9f, 0.0f, kT + 12.5f, 0.4f, Activity::Coffee);
        person(-10.1f, 0.0f, kT + 12.2f, 0.5f, Activity::Listen);
        person(-7.2f, 0.0f, kT + 16.0f, -kP * 0.5f, Activity::Wait); // and at its side counter
        person(-8.0f, kLL1, p.ll1.z1 - 1.2f, kP, Activity::Wait); // at DEEP DISH DYNASTY
        person(2.3f, kLL1, p.ll1.z1 - 1.0f, kP, Activity::PhoneText);
        // Standing about, and people at the rails looking down into the hall.
        person(-3.5f, 0.0f, kT + 23.0f, 0.6f, Activity::Talk);
        person(-2.7f, 0.0f, kT + 23.9f, -2.5f, Activity::Laugh);
        person(14.0f, 0.0f, kT + 21.0f, 2.2f, Activity::PhoneCall);
        for (float y : {kL2, kL3}) {
            person(-15.0f + (y > 6.0f ? 6.0f : 0.0f), y, kT + 2.7f, 0.0f, Activity::Wait);
            person(-5.0f + (y > 6.0f ? 3.0f : 0.0f), y, kT + 2.6f, 0.2f, Activity::PhoneText);
            person(-4.2f + (y > 6.0f ? 3.0f : 0.0f), y, kT + 2.6f, -0.3f, Activity::Talk);
            person(-10.0f, y, p.atriumUpper.z1 + 0.7f, kP, Activity::Wait);
        }
        for (int i = 0; i < 4; ++i) // at the gallery's cafe tables
            person(24.0f + float(i % 2) * 6.0f + 1.1f * std::sin(0.4f), kL2, kT + 8.0f + float(i / 2) * 6.0f + 1.1f * std::cos(0.4f), 0.4f + kP,
                   Activity::SitTalk, 0.46f);
    }
    { // A few visitors, there while you are: taking pictures, posing, reading the cases.
        using motion::Activity;
        const float lz = p.ll2.z1 - 7.0f, xm = -5.5f, cx = -26.0f, cz = kT - 9.5f, kPi = 3.14159265f;
        auto visitor = [&](float x, float z, float yaw, int look, Activity a) {
            TowerLayout::Visitor v;
            v.post.feet = F.local(x, kLL2, z);
            v.post.yaw = yaw;
            v.post.look = look;
            v.activity = int(a);
            L.visitors.push_back(v);
        };
        visitor(xm - 4.2f, lz - 6.5f, -0.35f, 3, Activity::PhoneText);  // a picture of the letters
        visitor(xm - 3.2f, lz - 7.2f, 0.3f, 11, Activity::Wait);
        visitor(xm + 5.9f, lz - 1.5f, kPi, 17, Activity::Wave);       // posing at the end of the word
        visitor(xm + 4.5f, lz - 9.0f, -0.4f, 24, Activity::Talk);
        visitor(xm + 5.2f, lz - 8.4f, kPi - 0.6f, 29, Activity::Listen);
        visitor(cx - 0.4f, cz, kPi * 0.5f, 8, Activity::Wave);         // on the stage, between the masts
        visitor(cx + 3.6f, cz + 0.4f, -kPi * 0.5f, 33, Activity::PhoneText); // the friend taking it
        visitor(cx + 4.4f, cz - 1.8f, -kPi * 0.5f + 0.3f, 37, Activity::Wait);
        visitor(p.ll2.x1 - 2.1f, kCaseZ(1) + 0.3f, kPi * 0.5f, 14, Activity::Wait); // at the cases
        visitor(p.ll2.x1 - 2.3f, kCaseZ(3) - 0.2f, kPi * 0.5f + 0.2f, 21, Activity::PhoneText);
    }
    auto room = [&](const Rect& r, float y0, float y1, glm::vec3 light, bool daylit, const char* name) {
        TowerRoom t;
        t.box.include(F.local(r.x0, y0, r.z0));
        t.box.include(F.local(r.x1, y1, r.z1));
        t.light = light;
        t.daylit = daylit;
        t.name = name;
        L.rooms.push_back(t);
    };
    room(p.ll2, kLL2, kLL1 - 0.6f, {0.3f, 0.32f, 0.38f}, false, "Skydeck entrance"); // dark: its lamps and exhibits light it
    room(p.ll1, kLL1, -0.3f, {1.0f, 0.88f, 0.72f}, false, "The Ledger, lower level");
    room(p.south, 0.0f, kAnnexRoof, {1.0f, 0.92f, 0.8f}, true, "The Ledger");
    room(p.west, 0.0f, kAnnexRoof, {1.0f, 0.92f, 0.8f}, true, "The Ledger");
    room({p.atrium.x0, p.atrium.z0, p.atrium.x1, p.atrium.z1}, kAnnexRoof, kAnnexRoof + 7.0f, {1.0f, 0.95f, 0.9f}, true, "The Ledger");

    // Seats and greenery.
    const float h = kPi * 0.5f;
    for (int row = 0; row < 3; ++row)
        for (int k = 0; k < 2; ++k) {
            const float x = -12.0f + float(k) * 8.5f, z = kT + 7.0f + float(row) * 4.0f;
            (void)x;
            (void)z;
        }
    // The lower level's mixed seating: stools at the pavilion's counter, cafe tables for two and
    // four, lounge chairs by the planters, ferns at the pavilion's corners.
    for (const glm::vec2 t : {glm::vec2(5.0f, kT + 5.0f), glm::vec2(5.0f, kT + 9.0f), glm::vec2(9.0f, kT + 18.0f), glm::vec2(-21.5f, kT + 12.0f)}) {
        addFit(L, FurnitureId::RoundTable, t.x, kLL1, t.y, 0.0f);
        for (int s2 = 0; s2 < 3; ++s2) {
            const float a = float(s2) * 2.094f + 0.3f;
            addFit(L, FurnitureId::WoodenChair, t.x + std::sin(a) * 0.95f, kLL1, t.y + std::cos(a) * 0.95f, a + kPi);
        }
    }
    for (float z : {kT + 21.0f, kT + 23.0f})
        addFit(L, FurnitureId::LoungeChair, 4.5f, kLL1, z, -kPi * 0.5f);
    addFit(L, FurnitureId::PlantFern, -16.0f, 0.0f, kT + 11.4f, 0.0f);
    addFit(L, FurnitureId::PlantFern, 3.6f, 0.0f, kT + 11.6f, 0.0f);
    // The lower level's dark cafe tables, under the well and on beyond it (the real hall's).
    for (float z : {kT + 4.6f, kT + 7.6f, kT + 10.6f, kT + 13.6f, kT + 16.6f})
        for (float x : {-13.0f, -9.5f, -6.0f, -2.5f}) {
            for (int s2 = 0; s2 < 3; ++s2) { // (the tables themselves are drawn: foodHall)
                const float a = float(s2) * 2.094f + 1.2f;
                addFit(L, FurnitureId::WoodenChair, x + std::sin(a) * 0.95f, kLL1, z + std::cos(a) * 0.95f, a + kPi);
            }
        }
    for (int i = 0; i < 4; ++i) {
        addFit(L, FurnitureId::RoundTable, 24.0f + float(i % 2) * 6.0f, kL2, kT + 8.0f + float(i / 2) * 6.0f, 0.0f);
        for (int s = 0; s < 4; ++s) {
            const float a = float(s) * h + 0.4f;
            addFit(L, FurnitureId::DiningChair, 24.0f + float(i % 2) * 6.0f + std::sin(a) * 1.1f, kL2,
                   kT + 8.0f + float(i / 2) * 6.0f + std::cos(a) * 1.1f, a + kPi);
        }
    }
    for (int i = 0; i < 6; ++i) { // coworking on 3
        addFit(L, FurnitureId::OfficeDesk, 14.0f + float(i % 3) * 4.0f, kL3, kT + 10.0f + float(i / 3) * 4.0f, 0.0f);
        addFit(L, FurnitureId::DiningChair, 14.0f + float(i % 3) * 4.0f, kL3, kT + 10.9f + float(i / 3) * 4.0f, kPi);
    }
    for (float z : {kT + 9.5f, kT + 12.5f, kT + 15.5f, kT + 18.5f}) // stools at the high tables
        for (float dx : {-1.0f, 0.0f, 1.0f})
            for (float s2 : {-1.0f, 1.0f})
                addFit(L, FurnitureId::BarStool, 32.0f + dx, 0.0f, z + s2 * 0.62f, s2 > 0 ? kPi : 0.0f);
    for (float z : {kT + 5.0f, kT + 7.6f, kT + 10.2f}) // and at the ones by the well
        for (float dx : {-0.7f, 0.7f})
            addFit(L, FurnitureId::BarStool, -19.0f + dx, 0.0f, z + 0.62f, kPi);
    for (const glm::vec2 t : {glm::vec2(26.5f, kT + 21.0f), glm::vec2(5.5f, kT + 22.4f)}) { // cafe tables
        addFit(L, FurnitureId::RoundTable, t.x, 0.0f, t.y, 0.0f);
        for (int s2 = 0; s2 < 3; ++s2) {
            const float a = float(s2) * 2.094f + 0.9f;
            addFit(L, FurnitureId::WoodenChair, t.x + std::sin(a) * 0.95f, 0.0f, t.y + std::cos(a) * 0.95f, a + kPi);
        }
    }
    // Lounge under the gallery and on it.
    for (int i = 0; i < 2; ++i) // pairs of low modern chairs (the catalogue's sofas all read as parlour pieces)
        for (float dz : {-0.6f, 0.6f})
            addFit(L, FurnitureId::ModernArmChair, -22.6f, kGalleryY, -9.0f + float(i) * 3.5f + dz, h);
    addFit(L, FurnitureId::ModernCoffeeTable, -20.6f, kGalleryY, -6.5f, 0.0f);
    addFit(L, FurnitureId::ModernArmChair, -18.6f, kGalleryY, -8.0f, -h);
    addFit(L, FurnitureId::ModernArmChair, -18.6f, kGalleryY, -5.2f, -h);
    for (float z : {-9.6f, 9.6f}) // big leafy planters at the gallery's front corners, seen through the outer bays
        addFit(L, FurnitureId::PlantFern, kGalleryX0 + 0.8f, kGalleryY, z, 0.0f);
    {
        using motion::Activity;
        const float kP = 3.14159265f;
        auto person = [&](float x, float y, float z, float yaw, Activity a, int look) {
            TowerLayout::Visitor v;
            v.post.feet = F.local(x, y, z);
            v.post.yaw = yaw;
            v.post.look = look;
            v.activity = int(a);
            L.visitors.push_back(v);
        };
        person(kGalleryX0 + 1.2f, kGalleryY, -0.6f, -kP * 0.5f, Activity::Talk, 6); // at the top of the middle flight
        person(kGalleryX0 + 1.6f, kGalleryY, 0.5f, -kP * 0.5f - 0.6f, Activity::Listen, 19);
        person(kGalleryX0 + 0.9f, kGalleryY, -4.0f, -kP * 0.5f, Activity::PhoneText, 27);
        person(-kT + 2.2f, 0.0f, 7.4f, kP * 0.5f, Activity::PhoneCall, 31);
        person(kGalleryX0 + 2.5f, kGalleryY, 4.4f, kP, Activity::Coffee, 12);
    }
    addFit(L, FurnitureId::PlantFern, -15.0f, kGalleryY, -10.5f, 0.0f);
    addFit(L, FurnitureId::PlantCalathea, -15.0f, kGalleryY, 10.5f, 0.0f);
    for (float z : {-9.0f, 9.0f})
        addFit(L, FurnitureId::LoungeChair, -20.0f, 0.0f, z, h);
    // Museum benches before the panorama and the sky screen.

    // Glass you can't walk through: the curtain walls (bays, doors left open).
    auto wallSolid = [&](glm::vec2 a, glm::vec2 b, float d0, float d1) {
        const float len = glm::length(b - a);
        const glm::vec2 t = (b - a) / len;
        for (float s = 0.0f; s < len - 0.01f; s += 4.0f) {
            const float e = std::min(len, s + 4.0f);
            const float mid = (s + e) * 0.5f;
            if (d1 > d0 && mid > d0 && mid < d1)
                continue;
            const glm::vec2 p0 = a + t * s, p1 = a + t * e;
            Bounds g;
            g.include(F.local(std::min(p0.x, p1.x) - 0.1f, 0.0f, std::min(p0.y, p1.y) - 0.1f));
            g.include(F.local(std::max(p0.x, p1.x) + 0.1f, kAnnexRoof, std::max(p0.y, p1.y) + 0.1f));
            L.glassSolids.push_back(g);
        }
    };
    wallSolid({p.south.x0, p.south.z1}, {p.south.x1, p.south.z1}, p.jackson0 - p.south.x0, p.jackson1 - p.south.x0);
    wallSolid({p.south.x1, kT}, {p.south.x1, p.south.z1}, 8.0f, 12.0f);
    wallSolid({kT, kT}, {p.south.x1, kT}, 0.0f, 0.0f);
    wallSolid({p.west.x0, p.west.z0}, {p.west.x0, p.south.z1}, 20.0f, 24.0f);
    wallSolid({p.west.x0, p.west.z0}, {p.west.x1, p.west.z0}, 0.0f, 0.0f);
}

int baseLevelAt(const TowerFrame& F, glm::vec2 lo, glm::vec2 hi, const glm::vec3& w)
{
    const Plan p = planFor(lo, hi);
    const float x = w.x - F.centre.x, z = w.z - F.centre.y, y = w.y - F.base;
    if (p.ll2.contains(x, z) && y > kLL2 - 0.6f && y < kLL1 - 0.6f)
        return kFloorLL2;
    if (p.ll1.contains(x, z) && y > kLL1 - 0.6f && y < -0.3f)
        return kFloorLL1;
    if (!(p.south.contains(x, z) || p.west.contains(x, z)))
        return 0;
    if (y > -0.6f && y < kL2 - 0.3f)
        return 1;
    if (y < kL3 - 0.3f)
        return 2;
    if (y < kAnnexRoof)
        return 3;
    return 0;
}

void setLampSinks(std::vector<redline::LocalLight>* always, std::vector<redline::LocalLight>* day, std::vector<redline::LocalLight>* night)
{
    g_lamps = always;
    g_dayLamps = day;
    g_nightLamps = night;
}

void addLamp(const Ctx& c, glm::vec3 at, glm::vec3 colour, float radius, glm::vec3 dir, float coneDeg, glm::vec3 half, LampWhen when)
{
    std::vector<redline::LocalLight>* keep = g_lamps;
    g_lamps = when == LampWhen::Day ? g_dayLamps : when == LampWhen::Night ? g_nightLamps : keep;
    lamp(c, at, colour, radius, dir, coneDeg, half);
    g_lamps = keep;
}

void printPicture(const Ctx& c, const char* sheet, glm::vec3 o, glm::vec3 du, glm::vec3 dv, glm::vec2 uv0, glm::vec2 uv1, float gain)
{
    print(c, picture(sheet), o, du, dv, uv0, uv1, 1, 1, gain);
}

} // namespace sandbox::buildings
