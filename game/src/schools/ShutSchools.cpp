#include "schools/ShutSchools.h"

#include "Foliage.h"
#include "Grass.h"
#include "GroundMeshes.h"
#include "IndustrialYards.h"
#include "Random.h"
#include "Signs.h"
#include "Surfaces.h"

#include <algorithm>
#include <iterator>
#include <cctype>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::schools {

using redline::Bounds;
using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;

namespace {

constexpr float kPi = 3.14159265f;

// Colours: everything a few years past its last coat of paint.
const glm::vec3 kLimestone{0.72f, 0.69f, 0.62f};
const glm::vec3 kLimestoneDirty{0.52f, 0.5f, 0.45f};
const glm::vec3 kBrick{0.62f, 0.5f, 0.45f}; // multiplies the brick photo
const glm::vec3 kPlywood{0.56f, 0.47f, 0.36f};
const glm::vec3 kPlywoodGrey{0.42f, 0.4f, 0.37f}; // plywood a few winters old
const glm::vec3 kGlassGrime{0.075f, 0.085f, 0.09f};
const glm::vec3 kHole{0.012f, 0.012f, 0.014f};
const glm::vec3 kDoorGreen{0.1f, 0.2f, 0.15f};
const glm::vec3 kChain{0.3f, 0.29f, 0.27f};
const glm::vec3 kIron{0.06f, 0.06f, 0.065f};
const glm::vec3 kRust{0.34f, 0.16f, 0.07f};
const glm::vec3 kAsphalt{0.2f, 0.2f, 0.21f};
const glm::vec3 kConcrete{0.6f, 0.59f, 0.56f};
const glm::vec3 kDirt{0.3f, 0.24f, 0.18f};
const glm::vec3 kBusYellow{0.66f, 0.5f, 0.12f}; // school-bus yellow, chalked by the sun

glm::mat3 yawMatrix(float yaw)
{
    const float c = std::cos(yaw), s = std::sin(yaw);
    return glm::mat3(glm::vec3(c, 0, -s), glm::vec3(0, 1, 0), glm::vec3(s, 0, c));
}

// Builds a piece around the origin, then places it turned and moved.
template <typename F>
void placed(MeshBuilder& mb, float yaw, const glm::vec3& at, F build)
{
    MeshBuilder tmp;
    build(tmp);
    mb.append(tmp.data(), yawMatrix(yaw), at);
}

void tbox(MeshBuilder& mb, glm::vec3 lo, glm::vec3 hi, const glm::vec3& col, Material m, int tex = -1, bool bottom = true)
{
    const int saved = mb.texture;
    mb.texture = tex;
    mb.box(lo, hi, col, m, bottom);
    mb.texture = saved;
}

// A painted sign (not lit: Plain, so it doesn't glow after dark), faded to `fade` of its colour.
void paintedSign(MeshBuilder& mb, const std::string& name, const glm::vec3& centre, const glm::vec3& normal, float height, float maxWidth,
                 float fade)
{
    const SignRef* s = signNamed(name);
    if (!s || s->layer < 0)
        return;
    const size_t first = mb.vertexCount();
    wallSign(mb, centre, normal, height, *s, maxWidth);
    auto& v = const_cast<MeshData&>(mb.data()).vertices;
    for (size_t i = first; i < v.size(); ++i) {
        v[i].material = float(Material::Plain);
        v[i].color = glm::vec3(fade);
    }
}

void weeds(MeshBuilder& mb, glm::vec3 at, uint64_t seed, float size)
{
    Random r(seed);
    const int pic = r.chance(0.45f) ? 3 : r.chance(0.5f) ? 1 : 0;
    grassTuft(mb, at, seed, pic, size * r.range(0.6f, 1.2f), 2);
}

// Weeds along a line (a fence's foot, a crack, a kerb).
void weedLine(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float every, uint64_t seed, float size)
{
    Random r(seed);
    const float len = glm::length(b - a);
    for (float s = r.range(0.0f, every); s < len; s += every * r.range(0.5f, 1.6f))
        weeds(mb, glm::mix(a, b, s / std::max(len, 0.01f)) + glm::vec3(r.range(-0.2f, 0.2f), 0.0f, r.range(-0.2f, 0.2f)), r.next(), size);
}

// A crack in a pavement: a dark zig-zag strip a few millimetres up, weeds in it.
void crack(MeshBuilder& mb, glm::vec2 a, glm::vec2 b, float y, uint64_t seed, bool weedy)
{
    Random r(seed);
    glm::vec2 p = a;
    const int n = std::max(2, int(glm::length(b - a) / 0.6f));
    for (int i = 1; i <= n; ++i) {
        glm::vec2 q = glm::mix(a, b, float(i) / float(n));
        if (i < n)
            q += glm::vec2(r.range(-0.25f, 0.25f), r.range(-0.25f, 0.25f));
        const glm::vec2 d = glm::normalize(q - p + glm::vec2(1e-4f));
        const glm::vec2 s = glm::vec2(-d.y, d.x) * 0.018f;
        mb.quad({p.x - s.x, y, p.y - s.y}, {p.x + s.x, y, p.y + s.y}, {q.x + s.x, y, q.y + s.y}, {q.x - s.x, y, q.y - s.y},
                glm::vec3(0.06f), Material::Plain);
        if (weedy && r.chance(0.35f))
            weeds(mb, {q.x, y - 0.004f, q.y}, r.next(), 0.35f);
        p = q;
    }
}

// A chain hung across two door handles (sagging between them), with a padlock at the low point.
void doorChain(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, const glm::vec3& out)
{
    const int links = std::max(6, int(glm::length(b - a) / 0.045f));
    const glm::vec3 along = glm::normalize(b - a);
    for (int i = 0; i < links; ++i) {
        const float t = (float(i) + 0.5f) / float(links);
        const float sag = 0.12f * std::sin(kPi * t);
        const glm::vec3 c = glm::mix(a, b, t) - glm::vec3(0, sag, 0) + out * 0.04f;
        const bool flat = i % 2 == 0; // links alternate: one lying flat, the next on edge
        const glm::vec3 h = flat ? along * 0.03f + glm::vec3(0, 0.012f, 0) + out * 0.006f : along * 0.03f + glm::vec3(0, 0.006f, 0) + out * 0.014f;
        mb.box(c - glm::abs(h), c + glm::abs(h), kChain * (0.85f + 0.15f * float(i % 3)), Material::Metal, false);
    }
    const glm::vec3 lock = glm::mix(a, b, 0.5f) - glm::vec3(0, 0.12f + 0.07f, 0) + out * 0.05f;
    mb.box(lock - glm::vec3(0.03f, 0.035f, 0.012f), lock + glm::vec3(0.03f, 0.035f, 0.012f), glm::vec3(0.45f, 0.38f, 0.18f), Material::Metal, false);
}

// ---- A window in a brick wall ------------------------------------------------

// A window opening on a wall, in the wall's own 2D frame: u along the wall from `o`, v up; the
// wall faces `n`. state: 0 grimy glass, 1 broken (a dark hole with shards left in the frame),
// 2 boarded with plywood.
void windowAt(MeshBuilder& mb, glm::vec3 o, glm::vec3 u, glm::vec3 n, float w, float h, int state, uint64_t seed, bool far)
{
    const glm::vec3 up{0, 1, 0};
    auto P = [&](float a, float b, float d) { return o + u * a + up * b + n * d; };
    auto panel = [&](float a0, float b0, float a1, float b1, float d, const glm::vec3& col, Material m) {
        mb.quad(P(a0, b0, d), P(a1, b0, d), P(a1, b1, d), P(a0, b1, d), col, m);
    };
    // The stone sill and lintel.
    {
        const glm::vec3 lo = P(-0.12f, -0.14f, 0.0f), hi = P(w + 0.12f, 0.0f, 0.09f);
        mb.box(glm::min(lo, hi), glm::max(lo, hi), kLimestoneDirty, Material::Plain, false);
        const glm::vec3 lo2 = P(-0.15f, h, 0.0f), hi2 = P(w + 0.15f, h + 0.28f, 0.05f);
        mb.box(glm::min(lo2, hi2), glm::max(lo2, hi2), kLimestone * 0.9f, Material::Plain, false);
    }
    Random r(seed);
    if (state == 2) {
        // Plywood: two sheets, the seam between, nailed to the frame, darkened where rain runs.
        const glm::vec3 ply = r.chance(0.5f) ? kPlywood : kPlywoodGrey;
        mb.texture = surfaces().planks;
        panel(-0.04f, -0.02f, w * 0.5f - 0.004f, h + 0.02f, 0.035f, ply * r.range(0.85f, 1.05f), Material::Plain);
        panel(w * 0.5f + 0.004f, -0.02f, w + 0.04f, h + 0.02f, 0.035f, ply * r.range(0.85f, 1.05f), Material::Plain);
        mb.texture = -1;
        if (!far) {
            panel(-0.04f, -0.02f, w + 0.04f, 0.18f, 0.037f, ply * 0.55f, Material::Plain); // rain stain along the foot
            if (r.chance(0.3f)) // a sprayed X across the boards (the city's mark: checked, empty)
                for (int k = 0; k < 2; ++k) {
                    const float a0 = k ? w : 0.0f, a1 = k ? 0.0f : w;
                    const glm::vec3 A = P(a0 * 0.8f + w * 0.1f, h * 0.15f, 0.04f), B = P(a1 * 0.8f + w * 0.1f, h * 0.85f, 0.04f);
                    const glm::vec3 s = glm::normalize(glm::cross(B - A, n)) * 0.04f;
                    mb.quad(A - s, B - s, B + s, A + s, glm::vec3(0.55f, 0.1f, 0.08f), Material::Plain);
                }
        }
        return;
    }
    // The frame: steel sash painted once, gone to rust at the joints.
    const glm::vec3 frame = glm::vec3(0.32f, 0.3f, 0.27f) * r.range(0.8f, 1.1f);
    panel(0.0f, 0.0f, w, h, 0.012f, state == 1 ? kHole : kGlassGrime * r.range(0.8f, 1.3f), state == 1 ? Material::Interior : Material::Plain);
    // A dark reveal round the opening, so it reads as set into the brick.
    panel(-0.1f, -0.02f, w + 0.1f, h + 0.02f, 0.006f, glm::vec3(0.07f, 0.06f, 0.055f), Material::Plain);
    if (far)
        return;
    const float bar = 0.045f;
    for (float a : {0.0f, w * 0.5f, w})
        panel(a - bar, 0.0f, a + bar, h, 0.024f, frame, Material::Plain);
    for (float b : {0.0f, h * 0.62f, h})
        panel(0.0f, b - bar, w, b + bar, 0.024f, frame, Material::Plain);
    if (state == 1) {
        // Shards: a few triangles of dirty glass still stuck in the panes' corners.
        for (int k = 0; k < 4; ++k) {
            const float ax = (k % 2 ? w * 0.5f + bar : bar), ay = (k / 2 ? h * 0.62f + bar : bar);
            const float pw = w * 0.5f - 2.0f * bar, ph = (k / 2 ? h * 0.38f : h * 0.62f) - 2.0f * bar;
            if (r.chance(0.6f)) {
                const float s1 = r.range(0.2f, 0.7f), s2 = r.range(0.2f, 0.6f);
                mb.triangle(P(ax, ay, 0.018f), P(ax + pw * s1, ay, 0.018f), P(ax, ay + ph * s2, 0.018f), kGlassGrime * 1.6f, Material::Plain);
            }
            if (r.chance(0.4f)) {
                const float s1 = r.range(0.2f, 0.6f);
                mb.triangle(P(ax + pw, ay + ph, 0.018f), P(ax + pw * (1.0f - s1), ay + ph, 0.018f), P(ax + pw, ay + ph * (1.0f - s1), 0.018f),
                            kGlassGrime * 1.4f, Material::Plain);
            }
        }
    }
}

// A wall of window bays from a to b (on the ground), facing n, floors of floorH from y0.
void windowWall(MeshBuilder& mb, glm::vec2 a, glm::vec2 b, glm::vec3 n, int floors, float floorH, float y0, float bayW, uint64_t seed, bool far,
                float boardedUpper)
{
    const glm::vec3 A{a.x, y0, a.y}, B{b.x, y0, b.y};
    const float len = glm::length(B - A);
    const glm::vec3 u = (B - A) / len;
    const int bays = std::max(1, int(len / bayW));
    const float pitch = len / float(bays);
    Random r(seed);
    for (int f = 0; f < floors; ++f)
        for (int k = 0; k < bays; ++k) {
            const float w = std::min(1.9f, pitch - 1.2f), h = std::min(2.5f, floorH - 1.5f);
            const glm::vec3 o = A + u * (float(k) * pitch + (pitch - w) * 0.5f) + glm::vec3(0, float(f) * floorH + 0.95f, 0) + n * 0.0f;
            const float roll = r.unit();
            const int state = f == 0 ? 2 : roll < boardedUpper ? 2 : roll < boardedUpper + 0.3f ? 1 : 0;
            windowAt(mb, o, u, n, w, h, state, r.next(), far);
        }
}

// Stone bands round a box (a base course, string courses at the floors, a cornice and coping).
void bands(MeshBuilder& mb, glm::vec3 lo, glm::vec3 hi, int floors, float floorH)
{
    const float p = 0.07f;
    tbox(mb, {lo.x - p, lo.y, lo.z - p}, {hi.x + p, lo.y + 0.9f, hi.z + p}, kLimestoneDirty, Material::Plain, surfaces().limestone);
    for (int f = 1; f < floors; ++f) {
        const float y = lo.y + float(f) * floorH + 0.6f;
        tbox(mb, {lo.x - p * 0.7f, y, lo.z - p * 0.7f}, {hi.x + p * 0.7f, y + 0.25f, hi.z + p * 0.7f}, kLimestone, Material::Plain, surfaces().limestone);
    }
    tbox(mb, {lo.x - 0.35f, hi.y - 0.55f, lo.z - 0.35f}, {hi.x + 0.35f, hi.y - 0.2f, hi.z + 0.35f}, kLimestone * 0.92f, Material::Plain,
         surfaces().limestone); // cornice
    // the parapet and its coping
    tbox(mb, {lo.x, hi.y, lo.z}, {hi.x, hi.y + 0.9f, lo.z + 0.3f}, kBrick, Material::Plain, surfaces().brickRed);
    tbox(mb, {lo.x, hi.y, hi.z - 0.3f}, {hi.x, hi.y + 0.9f, hi.z}, kBrick, Material::Plain, surfaces().brickRed);
    tbox(mb, {lo.x, hi.y, lo.z}, {lo.x + 0.3f, hi.y + 0.9f, hi.z}, kBrick, Material::Plain, surfaces().brickRed);
    tbox(mb, {hi.x - 0.3f, hi.y, lo.z}, {hi.x, hi.y + 0.9f, hi.z}, kBrick, Material::Plain, surfaces().brickRed);
    tbox(mb, {lo.x - 0.05f, hi.y + 0.9f, lo.z - 0.05f}, {hi.x + 0.05f, hi.y + 1.0f, lo.z + 0.35f}, kLimestone, Material::Plain);
    tbox(mb, {lo.x - 0.05f, hi.y + 0.9f, hi.z - 0.35f}, {hi.x + 0.05f, hi.y + 1.0f, hi.z + 0.05f}, kLimestone, Material::Plain);
    tbox(mb, {lo.x - 0.05f, hi.y + 0.9f, lo.z}, {lo.x + 0.35f, hi.y + 1.0f, hi.z}, kLimestone, Material::Plain);
    tbox(mb, {hi.x - 0.35f, hi.y + 0.9f, lo.z}, {hi.x + 0.05f, hi.y + 1.0f, hi.z}, kLimestone, Material::Plain);
    // the roof: gravel, puddle stains
    mb.texture = surfaces().roofGravel;
    mb.quadXZ(lo.x + 0.3f, lo.z + 0.3f, hi.x - 0.3f, hi.z - 0.3f, hi.y + 0.05f, glm::vec3(0.6f), Material::Plain);
    mb.texture = -1;
}

// A brick block with windows on every side and its bands. sides: bit i set = skip windows on side i
// (0 -z, 1 +z, 2 -x, 3 +x) where another block stands against it.
void brickBlock(MeshBuilder& mb, glm::vec3 lo, glm::vec3 hi, int floors, float floorH, unsigned skip, uint64_t seed, bool far, float boardedUpper)
{
    tbox(mb, lo, hi, kBrick, Material::Plain, surfaces().brickRed);
    if (!far) {
        bands(mb, lo, hi, floors, floorH);
        const float y0 = lo.y;
        if (!(skip & 1))
            windowWall(mb, {hi.x, lo.z}, {lo.x, lo.z}, {0, 0, -1}, floors, floorH, y0, 3.4f, seed + 1, far, boardedUpper);
        if (!(skip & 2))
            windowWall(mb, {lo.x, hi.z}, {hi.x, hi.z}, {0, 0, 1}, floors, floorH, y0, 3.4f, seed + 2, far, boardedUpper);
        if (!(skip & 4))
            windowWall(mb, {lo.x, lo.z}, {lo.x, hi.z}, {-1, 0, 0}, floors, floorH, y0, 3.4f, seed + 3, far, boardedUpper);
        if (!(skip & 8))
            windowWall(mb, {hi.x, hi.z}, {hi.x, lo.z}, {1, 0, 0}, floors, floorH, y0, 3.4f, seed + 4, far, boardedUpper);
        // Downpipes at the corners, rust bleeding down the brick under the leaky joints.
        for (const glm::vec2 c : {glm::vec2(lo.x + 0.15f, hi.z + 0.08f), glm::vec2(hi.x - 0.15f, hi.z + 0.08f), glm::vec2(lo.x + 0.15f, lo.z - 0.08f),
                                  glm::vec2(hi.x - 0.15f, lo.z - 0.08f)}) {
            mb.box({c.x - 0.05f, lo.y, c.y - 0.05f}, {c.x + 0.05f, hi.y - 0.3f, c.y + 0.05f}, glm::vec3(0.2f, 0.19f, 0.18f), Material::Metal, false);
        }
    }
}

// ---- The site's layout -------------------------------------------------------

struct Rect {
    float x0, z0, x1, z1;
    bool contains(float x, float z) const { return x >= x0 && x <= x1 && z >= z0 && z <= z1; }
};

struct SchoolLayout {
    float hx = 0.0f, hz = 0.0f;
    int floors = 2;
    float floorH = 4.2f;
    Rect wing{};      // the main block
    Rect pavilion{};  // the entrance block standing forward of it (taller)
    Rect gym{};       // the gym, behind (main school; else none)
    bool hasGym = false;
    Rect lane{};      // the drive down the east side (main school)
    bool hasLane = false;
    Rect lot{};       // the fenced empty lot where the playground was (main school)
    bool hasLot = false;
    glm::vec2 bus{0.0f};      // the bus dumped behind the school (main school)
    float busYaw = 0.0f;
    bool hasBus = false;
    float walk = 0.0f; // the front walk's middle (x)
    bool tower = false; // Ravenwood's clock tower
    bool barn = false;  // Ag Science's empty barn
};

SchoolLayout layoutOf(const SchoolSite& s)
{
    SchoolLayout L;
    L.hx = s.half.x;
    L.hz = s.half.y;
    const float hx = L.hx, hz = L.hz;
    L.tower = s.name.find("Clock Tower") != std::string::npos;
    L.barn = s.name.find("Ag Science") != std::string::npos;
    if (s.main) {
        L.floors = 3;
        const float front = 11.0f, deep = std::min(16.0f, hz * 2.0f - front - 14.0f);
        L.hasLane = true;
        L.lane = {hx - 8.0f, -hz + 1.0f, hx - 1.2f, hz};
        L.wing = {-hx + 2.5f, hz - front - deep, hx - 10.0f, hz - front};
        L.pavilion = {(L.wing.x0 + L.wing.x1) * 0.5f - 6.5f, L.wing.z1 - 1.0f, (L.wing.x0 + L.wing.x1) * 0.5f + 6.5f, L.wing.z1 + 1.6f};
        L.hasGym = true;
        L.gym = {-hx + 2.5f, std::max(-hz + 3.0f, L.wing.z0 - 20.0f), -hx + 24.0f, L.wing.z0};
        L.hasLot = true;
        L.lot = {L.gym.x1 + 3.0f, -hz + 6.5f, L.lane.x0 - 2.0f, L.wing.z0 - 3.0f};
        L.hasBus = true;
        L.bus = {(L.lot.x0 + L.lot.x1) * 0.5f, -hz + 3.2f};
        L.busYaw = kPi * 0.5f; // lying along the back fence
    } else {
        L.floors = s.kind == ShutKind::Museum ? 2 : 2;
        const float front = std::min(9.0f, hz * 0.35f), deep = std::min(15.0f, hz * 2.0f - front - 6.0f);
        L.wing = {-hx + 3.0f, hz - front - deep, hx - 3.0f, hz - front};
        if (L.barn)
            L.wing.x1 = std::min(L.wing.x1, -hx + 3.0f + std::max(20.0f, hx));
        L.pavilion = {(L.wing.x0 + L.wing.x1) * 0.5f - 4.5f, L.wing.z1 - 1.0f, (L.wing.x0 + L.wing.x1) * 0.5f + 4.5f, L.wing.z1 + 1.2f};
    }
    L.walk = (L.pavilion.x0 + L.pavilion.x1) * 0.5f;
    return L;
}

// ---- The bus wreck -------------------------------------------------------------

} // namespace

void busWreck(MeshBuilder& mb, float rust, uint64_t seed, bool far)
{
    Random r(seed);
    const float len = 11.2f, w = 2.4f, body0 = 0.55f, body1 = 3.0f; // sitting low: tyres flat or gone
    const float z0 = -len * 0.5f, z1 = len * 0.5f - 1.7f;            // the box body; the hood is the last 1.7 m
    auto paint = [&](float extra) {
        const float t = std::clamp(rust + extra, 0.0f, 1.0f);
        return glm::mix(kBusYellow * r.range(0.85f, 1.05f), kRust * r.range(0.7f, 1.1f), t);
    };
    // The body in panels along its length: each its own mix of chalked yellow and rust.
    const int panels = far ? 2 : 8;
    for (int k = 0; k < panels; ++k) {
        const float a = z0 + (z1 - z0) * float(k) / float(panels), b = z0 + (z1 - z0) * float(k + 1) / float(panels);
        mb.box({-w * 0.5f, body0, a}, {w * 0.5f, body0 + 1.15f, b}, paint(r.range(-0.2f, 0.35f)), Material::Plain, true);
        mb.box({-w * 0.5f, body0 + 2.05f, a}, {w * 0.5f, body1 - 0.15f, b}, paint(r.range(-0.1f, 0.3f)), Material::Plain, true);
        // the window band: posts between holes where the glass was
        mb.box({-w * 0.5f + 0.06f, body0 + 1.15f, a}, {w * 0.5f - 0.06f, body0 + 2.05f, b}, kHole, Material::Interior, true);
        if (!far)
            for (float side : {-1.0f, 1.0f})
                mb.box({side * w * 0.5f - 0.04f, body0 + 1.15f, b - 0.09f}, {side * w * 0.5f + 0.04f, body0 + 2.05f, b + 0.09f}, paint(0.1f), Material::Plain,
                       false);
    }
    // The roof: a low crown with the warning lamps' empty sockets at each end.
    mb.box({-w * 0.5f + 0.12f, body1 - 0.15f, z0 + 0.05f}, {w * 0.5f - 0.12f, body1, z1 - 0.05f}, paint(0.15f), Material::Plain, false);
    // The hood and the grille (a conventional bus), its bumper hanging.
    mb.box({-1.05f, body0, z1}, {1.05f, body0 + 1.25f, z1 + 1.6f}, paint(0.25f), Material::Plain, true);
    mb.box({-0.8f, body0 + 0.2f, z1 + 1.6f}, {0.8f, body0 + 1.15f, z1 + 1.66f}, glm::vec3(0.1f, 0.09f, 0.08f), Material::Metal, false);
    mb.box({-1.2f, body0 - 0.05f, z1 + 1.62f}, {1.2f, body0 + 0.18f, z1 + 1.78f}, kIron, Material::Metal, false);
    mb.box({-w * 0.5f, body0, z0 - 0.12f}, {w * 0.5f, body0 + 0.25f, z0}, kIron, Material::Metal, false);
    // The windscreen: gone.
    mb.box({-1.1f, body0 + 1.25f, z1 - 0.02f}, {1.1f, body0 + 2.05f, z1 + 0.02f}, kHole, Material::Interior, false);
    if (far)
        return;
    // Black rub rails down both sides.
    for (float y : {body0 + 0.3f, body0 + 0.75f, body0 + 2.35f})
        for (float side : {-1.0f, 1.0f})
            mb.box({side * w * 0.5f - 0.03f, y, z0}, {side * w * 0.5f + 0.03f, y + 0.06f, z1}, kIron * 1.5f, Material::Plain, false);
    // Its words across the back and the front of the roof, chalky and half gone.
    paintedSign(mb, "SCHOOL BUS", {0.0f, body1 - 0.55f, z0 - 0.01f}, {0, 0, -1}, 0.32f, 1.9f, 0.55f + 0.3f * (1.0f - rust));
    paintedSign(mb, "SCHOOL BUS", {0.0f, body1 - 0.55f, z1 + 0.01f}, {0, 0, 1}, 0.32f, 1.9f, 0.55f + 0.3f * (1.0f - rust));
    // The stop arm, folded and rusted on.
    mb.box({-w * 0.5f - 0.05f, body0 + 1.6f, z1 - 1.6f}, {-w * 0.5f - 0.02f, body0 + 2.0f, z1 - 1.2f}, glm::vec3(0.45f, 0.08f, 0.06f), Material::Plain, false);
    // Wheels: a couple of flat, cracked tyres on rusted rims; the rest gone, the axle on blocks.
    for (float wz : {z1 + 0.9f, z0 + 2.2f})
        for (float side : {-1.0f, 1.0f}) {
            if (r.chance(0.4f)) {
                mb.box({side * w * 0.5f - 0.3f * (side > 0), 0.0f, wz - 0.25f}, {side * w * 0.5f + 0.3f * (side < 0), body0, wz + 0.25f},
                       glm::vec3(0.45f, 0.44f, 0.4f), Material::Plain, true); // a cinder block
                continue;
            }
            const size_t first = mb.vertexCount();
            mb.cylinder({0.0f, -0.16f, 0.0f}, 0.5f, 0.32f, glm::vec3(0.035f), Material::Plain, 14);
            mb.cylinder({0.0f, 0.16f, 0.0f}, 0.28f, 0.02f, kRust * 0.8f, Material::Metal, 10, false, true);
            const glm::mat3 rot = glm::mat3_cast(glm::angleAxis(kPi * 0.5f * side, glm::vec3(0, 0, 1)));
            mb.transformFrom(first, rot, {side * (w * 0.5f - 0.1f), 0.42f, wz});
        }
    // Rust streaks running down from the window frames.
    for (int k = 0; k < 10; ++k) {
        const float side = r.chance(0.5f) ? -1.0f : 1.0f, z = r.range(z0 + 0.3f, z1 - 0.3f), h = r.range(0.4f, 1.0f);
        mb.box({side * (w * 0.5f + 0.004f) - 0.002f, body0 + 1.15f - h, z - 0.06f}, {side * (w * 0.5f + 0.004f) + 0.002f, body0 + 1.15f, z + 0.06f},
               kRust * 0.7f, Material::Plain, false);
    }
}

Bounds busWreckBounds()
{
    Bounds b;
    b.include({-1.25f, 0.0f, -5.7f});
    b.include({1.25f, 3.0f, 5.7f});
    return b;
}

namespace {

// ---- The main school's empty lot -------------------------------------------------

// Where the playground stood: the equipment was taken out by city order and the lot fenced off.
// Bare packed dirt, paler squares where the rubber mats were lifted, concrete footings with the
// bolts cut off flush, weeds, and the city's notice on the fence.
void emptyLot(MeshBuilder& mb, const Rect& r, uint64_t seed, bool far)
{
    Random rng(seed);
    mb.quadXZ(r.x0, r.z0, r.x1, r.z1, 0.02f, kDirt, Material::Plain);
    if (far)
        return;
    // The mats' outlines (lighter, flattened ground) and the footings.
    for (int k = 0; k < 3; ++k) {
        const float w = rng.range(4.0f, 7.0f), d = rng.range(4.0f, 6.0f);
        const float x = rng.range(r.x0 + 1.0f, std::max(r.x0 + 1.0f, r.x1 - w - 1.0f)), z = rng.range(r.z0 + 1.0f, std::max(r.z0 + 1.0f, r.z1 - d - 1.0f));
        mb.quadXZ(x, z, x + w, z + d, 0.024f, glm::vec3(0.4f, 0.36f, 0.3f), Material::Plain);
        for (int f = 0; f < 4; ++f) {
            const float fx = x + (f % 2 ? w - 0.5f : 0.5f), fz = z + (f / 2 ? d - 0.5f : 0.5f);
            mb.box({fx - 0.22f, 0.0f, fz - 0.22f}, {fx + 0.22f, 0.07f, fz + 0.22f}, kConcrete * 0.85f, Material::Plain, true);
            for (int b = 0; b < 4; ++b) // the cut bolts, shiny where the saw went through
                mb.cylinder({fx + (b % 2 ? 0.1f : -0.1f), 0.07f, fz + (b / 2 ? 0.1f : -0.1f)}, 0.012f, 0.015f, glm::vec3(0.7f, 0.68f, 0.62f),
                            Material::Metal, 6, false, true);
        }
    }
    // Weeds: thick along the fence, scattered over the dirt.
    weedLine(mb, {r.x0 + 0.2f, 0.02f, r.z0 + 0.2f}, {r.x1 - 0.2f, 0.02f, r.z0 + 0.2f}, 0.5f, rng.next(), 0.7f);
    weedLine(mb, {r.x0 + 0.2f, 0.02f, r.z1 - 0.2f}, {r.x1 - 0.2f, 0.02f, r.z1 - 0.2f}, 0.5f, rng.next(), 0.7f);
    weedLine(mb, {r.x0 + 0.2f, 0.02f, r.z0 + 0.2f}, {r.x0 + 0.2f, 0.02f, r.z1 - 0.2f}, 0.5f, rng.next(), 0.7f);
    weedLine(mb, {r.x1 - 0.2f, 0.02f, r.z0 + 0.2f}, {r.x1 - 0.2f, 0.02f, r.z1 - 0.2f}, 0.5f, rng.next(), 0.7f);
    for (int k = 0; k < 60; ++k)
        weeds(mb, {rng.range(r.x0 + 0.5f, r.x1 - 0.5f), 0.02f, rng.range(r.z0 + 0.5f, r.z1 - 0.5f)}, rng.next(), 0.45f);
    // Its own fence, the gate chained shut.
    const float gateA = (r.x1 - r.x0) * 0.5f - 1.0f, gateB = gateA + 2.0f;
    chainLinkFence(mb, {r.x0, 0.0f, r.z1}, {r.x1, 0.0f, r.z1}, gateA, gateB, false, rng.next(), far, false);
    chainLinkFence(mb, {r.x0, 0.0f, r.z0}, {r.x1, 0.0f, r.z0}, 0.0f, 0.0f, false, rng.next(), far, false);
    chainLinkFence(mb, {r.x0, 0.0f, r.z0}, {r.x0, 0.0f, r.z1}, 0.0f, 0.0f, false, rng.next(), far, false);
    chainLinkFence(mb, {r.x1, 0.0f, r.z1}, {r.x1, 0.0f, r.z0}, 0.0f, 0.0f, false, rng.next(), far, false);
    // The gate: a pipe frame with mesh, chained to the post.
    const float gx = r.x0 + gateA;
    mb.box({gx, 0.05f, r.z1 - 0.03f}, {gx + 2.0f, 0.09f, r.z1 + 0.03f}, glm::vec3(0.5f), Material::Metal, false);
    mb.box({gx, 1.9f, r.z1 - 0.03f}, {gx + 2.0f, 1.94f, r.z1 + 0.03f}, glm::vec3(0.5f), Material::Metal, false);
    mb.box({gx, 0.05f, r.z1 - 0.03f}, {gx + 0.04f, 1.94f, r.z1 + 0.03f}, glm::vec3(0.5f), Material::Metal, false);
    mb.box({gx + 1.96f, 0.05f, r.z1 - 0.03f}, {gx + 2.0f, 1.94f, r.z1 + 0.03f}, glm::vec3(0.5f), Material::Metal, false);
    for (int k = 0; k < 18; ++k) {
        const float a = gx + 0.11f * float(k);
        mb.box({a, 0.1f, r.z1 - 0.004f}, {a + 0.01f, 1.88f, r.z1 + 0.004f}, glm::vec3(0.38f), Material::Metal, false);
    }
    doorChain(mb, {gx + 1.9f, 1.05f, r.z1 + 0.04f}, {gx + 2.12f, 1.05f, r.z1 + 0.04f}, {0, 0, 1});
    // The notice: a white board on two posts by the gate, the city's seal and its words.
    const float nx = gx + 3.4f;
    for (float px : {nx - 0.75f, nx + 0.75f})
        mb.box({px - 0.03f, 0.0f, r.z1 + 0.25f}, {px + 0.03f, 2.0f, r.z1 + 0.31f}, glm::vec3(0.4f), Material::Metal, false);
    mb.box({nx - 0.9f, 0.95f, r.z1 + 0.31f}, {nx + 0.9f, 2.05f, r.z1 + 0.34f}, glm::vec3(0.82f, 0.82f, 0.78f), Material::Plain, false);
    paintedSign(mb, "CITY OF SHY TOWN - NOTICE", {nx, 1.86f, r.z1 + 0.345f}, {0, 0, 1}, 0.2f, 1.6f, 0.9f);
    paintedSign(mb, "PLAY EQUIPMENT REMOVED BY CITY ORDER", {nx, 1.56f, r.z1 + 0.345f}, {0, 0, 1}, 0.13f, 1.7f, 0.88f);
    paintedSign(mb, "THIS LOT IS CLOSED - NO TRESPASSING", {nx, 1.34f, r.z1 + 0.345f}, {0, 0, 1}, 0.13f, 1.7f, 0.88f);
    paintedSign(mb, "PARKS AND SCHOOLS OFFICE", {nx, 1.1f, r.z1 + 0.345f}, {0, 0, 1}, 0.1f, 1.2f, 0.8f);
}

// The front: the monument sign, the flagpole with no flag, the iron railings, the walk.
void frontYard(MeshBuilder& mb, const SchoolSite& s, const SchoolLayout& L, Random& rng, bool far)
{
    const float hx = L.hx, hz = L.hz;
    const Surfaces& sf = surfaces();
    // The lawn: gone to seed, dull and patchy, tall weeds through it.
    mb.texture = sf.grass;
    mb.quadXZ(-hx + 0.6f, L.wing.z1, (L.hasLane ? L.lane.x0 : hx - 0.6f), hz - 0.6f, 0.03f, glm::vec3(0.36f, 0.42f, 0.3f), Material::Foliage);
    mb.texture = -1;
    // The walk to the doors: concrete flags, cracked and heaved, weeds in the joints.
    const float w0 = L.walk - 1.6f, w1 = L.walk + 1.6f;
    mb.texture = sf.concrete;
    mb.quadXZ(w0, L.pavilion.z1, w1, hz - 0.6f, 0.045f, kConcrete, Material::Concrete);
    mb.texture = -1;
    if (!far) {
        for (float z = L.pavilion.z1 + 1.5f; z < hz - 0.8f; z += 1.5f) {
            mb.quadXZ(w0, z - 0.01f, w1, z + 0.01f, 0.05f, glm::vec3(0.1f), Material::Plain);
            weedLine(mb, {w0 + 0.1f, 0.05f, z}, {w1 - 0.1f, 0.05f, z}, 0.6f, rng.next(), 0.25f);
        }
        crack(mb, {w0 + 0.4f, L.pavilion.z1 + 2.0f}, {w1 - 0.5f, hz - 2.0f}, 0.052f, rng.next(), true);
        for (int k = 0; k < 140; ++k) {
            const float x = rng.range(-hx + 1.0f, (L.hasLane ? L.lane.x0 : hx) - 1.0f), z = rng.range(L.wing.z1 + 0.5f, hz - 1.0f);
            if (x > w0 - 0.2f && x < w1 + 0.2f)
                continue;
            weeds(mb, {x, 0.03f, z}, rng.next(), rng.range(0.5f, 1.1f));
        }
        // Shrubs by the building, grown out of shape.
        for (float x = L.wing.x0 + 1.5f; x < L.wing.x1 - 1.0f; x += rng.range(2.5f, 4.0f))
            if (x < L.pavilion.x0 - 1.0f || x > L.pavilion.x1 + 1.0f)
                bush(mb, {x, 0.03f, L.wing.z1 + 1.2f}, rng.range(0.6f, 1.0f), rng.next(), glm::vec3(0.8f, 0.85f, 0.7f));
    }
    // The monument sign by the street: a brick base, a stone face with the name, a stone cap.
    {
        const float mx = -hx + 8.0f, mz = hz - 3.0f;
        tbox(mb, {mx - 2.4f, 0.0f, mz - 0.45f}, {mx + 2.4f, 1.3f, mz + 0.45f}, kBrick, Material::Plain, sf.brickRed);
        tbox(mb, {mx - 2.1f, 0.35f, mz + 0.45f}, {mx + 2.1f, 1.05f, mz + 0.5f}, kLimestone * 0.85f, Material::Plain, sf.limestone);
        tbox(mb, {mx - 2.55f, 1.3f, mz - 0.55f}, {mx + 2.55f, 1.45f, mz + 0.55f}, kLimestone, Material::Plain, sf.limestone);
        if (!far) {
            paintedSign(mb, signNameFor(s.name), {mx, 0.7f, mz + 0.505f}, {0, 0, 1}, 0.34f, 3.9f, 0.62f);
            // The changeable-letter board under it, a few letters left hanging at angles.
            tbox(mb, {mx - 1.8f, 1.45f, mz - 0.08f}, {mx + 1.8f, 2.5f, mz + 0.08f}, glm::vec3(0.12f), Material::Plain);
            for (int k = 0; k < 7; ++k) {
                const float lx = mx - 1.4f + float(k) * 0.38f + rng.range(-0.05f, 0.05f), ly = rng.range(1.65f, 2.25f);
                mb.box({lx, ly, mz + 0.08f}, {lx + 0.12f, ly + 0.16f, mz + 0.095f}, glm::vec3(0.65f), Material::Plain, false);
            }
            weedLine(mb, {mx - 2.4f, 0.03f, mz + 0.6f}, {mx + 2.4f, 0.03f, mz + 0.6f}, 0.35f, rng.next(), 0.9f);
        }
    }
    // The flagpole: no flag, the rope slack, the clip knocking on the pole in the wind.
    {
        const float fx = L.walk + 5.0f, fz = hz - 4.0f;
        mb.box({fx - 0.6f, 0.0f, fz - 0.6f}, {fx + 0.6f, 0.25f, fz + 0.6f}, kConcrete * 0.8f, Material::Plain, true);
        mb.cylinder({fx, 0.25f, fz}, 0.075f, 9.5f, glm::vec3(0.6f, 0.6f, 0.58f), Material::Metal, far ? 6 : 12);
        mb.ellipsoid({fx, 9.85f, fz}, glm::vec3(0.1f), glm::vec3(0.55f, 0.45f, 0.2f), Material::Metal, 8, 6);
        if (!far)
            mb.box({fx + 0.08f, 0.9f, fz - 0.005f}, {fx + 0.09f, 9.7f, fz + 0.005f}, glm::vec3(0.6f, 0.58f, 0.5f), Material::Plain, false);
    }
    // The street side: a low brick wall with iron railings, the gate at the walk chained.
    {
        const float zf = hz - 0.35f, xEnd = L.hasLane ? L.lane.x0 : hx - 0.3f;
        for (const glm::vec2 run : {glm::vec2(-hx + 0.3f, w0 - 0.2f), glm::vec2(w1 + 0.2f, xEnd)}) {
            if (run.y - run.x < 0.3f)
                continue;
            tbox(mb, {run.x, 0.0f, zf - 0.2f}, {run.y, 0.6f, zf + 0.2f}, kBrick, Material::Plain, sf.brickRed);
            tbox(mb, {run.x, 0.6f, zf - 0.24f}, {run.y, 0.68f, zf + 0.24f}, kLimestoneDirty, Material::Plain);
            if (far)
                continue;
            mb.box({run.x, 1.7f, zf - 0.02f}, {run.y, 1.74f, zf + 0.02f}, kIron, Material::Metal, false);
            mb.box({run.x, 0.82f, zf - 0.02f}, {run.y, 0.85f, zf + 0.02f}, kIron, Material::Metal, false);
            for (float x = run.x + 0.07f; x < run.y - 0.05f; x += 0.14f) {
                const bool bent = rng.chance(0.03f);
                mb.box({x - 0.011f, 0.68f, zf - 0.011f}, {x + 0.011f, bent ? 1.3f : 1.86f, zf + 0.011f}, kIron * (1.0f + 3.0f * rng.unit() * rng.unit()),
                       Material::Metal, false);
            }
            for (float x = run.x; x < run.y; x += 3.0f)
                tbox(mb, {x, 0.0f, zf - 0.25f}, {x + 0.5f, 1.0f, zf + 0.25f}, kBrick * 0.95f, Material::Plain, sf.brickRed);
        }
        // The gate: two iron leaves shut, a chain round the middle bars.
        if (!far) {
            for (int g = 0; g < 2; ++g) {
                const float gx0 = g ? L.walk : w0 - 0.2f, gx1 = g ? w1 + 0.2f : L.walk;
                mb.box({gx0, 0.1f, zf - 0.02f}, {gx1, 0.14f, zf + 0.02f}, kIron, Material::Metal, false);
                mb.box({gx0, 1.75f, zf - 0.02f}, {gx1, 1.8f, zf + 0.02f}, kIron, Material::Metal, false);
                for (float x = gx0 + 0.07f; x < gx1 - 0.03f; x += 0.14f)
                    mb.box({x - 0.012f, 0.1f, zf - 0.012f}, {x + 0.012f, 1.95f, zf + 0.012f}, kIron, Material::Metal, false);
            }
            doorChain(mb, {L.walk - 0.15f, 1.1f, zf + 0.02f}, {L.walk + 0.15f, 1.1f, zf + 0.02f}, {0, 0, 1});
            // Faded "NO TRESPASSING" plates wired to the railings.
            for (float x : {-hx + 4.0f, w1 + 4.0f})
                paintedSign(mb, "NO TRESPASSING - CITY PROPERTY", {x, 1.3f, zf + 0.05f}, {0, 0, 1}, 0.18f, 1.4f, 0.7f);
            weedLine(mb, {-hx + 0.4f, 0.03f, zf - 0.4f}, {xEnd, 0.03f, zf - 0.4f}, 0.4f, rng.next(), 0.8f);
        }
    }
}

// The entrance: stone steps, a stone portal with the school's name over it, doors chained shut.
void entrance(MeshBuilder& mb, const SchoolSite& s, const SchoolLayout& L, Random& rng, bool far, float height)
{
    const Surfaces& sf = surfaces();
    const Rect& p = L.pavilion;
    const float cx = (p.x0 + p.x1) * 0.5f, z = p.z1;
    const bool museum = s.kind == ShutKind::Museum;
    // Steps.
    for (int k = 0; k < 4; ++k)
        tbox(mb, {cx - 4.0f + 0.0f, 0.0f, z + 0.4f * float(3 - k)}, {cx + 4.0f, 0.16f * float(k + 1), z + 0.4f * float(4 - k)}, kConcrete * 0.92f,
             Material::Concrete, sf.concrete);
    const float floorY = 0.64f;
    if (museum) {
        // The museum's glass front: all of it boarded over, a mural of shapes long faded on the boards.
        const glm::vec3 lo{cx - 5.5f, floorY, z}, hi{cx + 5.5f, floorY + 5.0f, z + 0.06f};
        mb.texture = sf.planks;
        mb.box(lo, hi, kPlywoodGrey, Material::Plain, false);
        mb.texture = -1;
        if (!far)
            for (int k = 0; k < 9; ++k) {
                const float x = rng.range(lo.x + 0.5f, hi.x - 1.5f), y = rng.range(lo.y + 0.3f, hi.y - 1.5f), r0 = rng.range(0.4f, 1.0f);
                const glm::vec3 col = glm::mix(glm::vec3(rng.unit(), rng.unit(), rng.unit()), glm::vec3(0.55f), 0.65f);
                mb.box({x, y, hi.z}, {x + r0, y + r0, hi.z + 0.006f}, col, Material::Plain, false);
            }
    } else {
        // The portal: pilasters, a deep stone surround, the frieze with the name.
        tbox(mb, {cx - 3.6f, floorY, z}, {cx - 2.9f, floorY + 5.2f, z + 0.35f}, kLimestone, Material::Plain, sf.limestone);
        tbox(mb, {cx + 2.9f, floorY, z}, {cx + 3.6f, floorY + 5.2f, z + 0.35f}, kLimestone, Material::Plain, sf.limestone);
        tbox(mb, {cx - 3.8f, floorY + 3.6f, z}, {cx + 3.8f, floorY + 5.6f, z + 0.4f}, kLimestone * 0.95f, Material::Plain, sf.limestone);
        if (!far)
            paintedSign(mb, signNameFor(s.name), {cx, floorY + 4.6f, z + 0.41f}, {0, 0, 1}, 0.5f, 7.0f, 0.55f);
        // the date stone high up
        if (!far && height > 9.0f)
            paintedSign(mb, "ERECTED 1926", {cx, height - 1.6f, z + 0.02f}, {0, 0, 1}, 0.35f, 3.0f, 0.5f);
    }
    // Three pairs of doors, paint peeling to the primer, chained through the push bars.
    const float dw = 0.9f, dh = 2.3f;
    for (int d = -1; d <= 1; ++d) {
        if (museum && d != 0)
            continue;
        const float x0 = cx + float(d) * 2.0f - dw;
        mb.box({x0, floorY, z - 0.05f}, {x0 + dw * 2.0f, floorY + dh + 0.6f, z + 0.03f}, kIron * 2.0f, Material::Plain, false); // the frame
        for (int leaf = 0; leaf < 2; ++leaf) {
            const float a = x0 + float(leaf) * dw + 0.03f, b = a + dw - 0.06f;
            mb.box({a, floorY, z + 0.03f}, {b, floorY + dh, z + 0.08f}, kDoorGreen * rng.range(0.8f, 1.2f), Material::Plain, false);
            if (far)
                continue;
            // peeled patches
            for (int k = 0; k < 3; ++k) {
                const float px = rng.range(a + 0.05f, b - 0.25f), py = rng.range(floorY + 0.2f, floorY + dh - 0.4f);
                mb.box({px, py, z + 0.08f}, {px + rng.range(0.08f, 0.2f), py + rng.range(0.08f, 0.3f), z + 0.082f}, glm::vec3(0.45f, 0.42f, 0.36f),
                       Material::Plain, false);
            }
            // the transom over each leaf: boarded
            mb.texture = sf.planks;
            mb.box({a, floorY + dh + 0.05f, z + 0.03f}, {b, floorY + dh + 0.55f, z + 0.06f}, kPlywoodGrey, Material::Plain, false);
            mb.texture = -1;
            // the push bar
            mb.box({a + 0.05f, floorY + 1.0f, z + 0.08f}, {b - 0.05f, floorY + 1.06f, z + 0.13f}, glm::vec3(0.5f, 0.5f, 0.48f), Material::Metal, false);
        }
        if (!far) {
            doorChain(mb, {x0 + 0.3f, floorY + 1.08f, z + 0.12f}, {x0 + dw * 2.0f - 0.3f, floorY + 1.08f, z + 0.12f}, {0, 0, 1});
            if (d == 0) // the paper notice taped up, sun-bleached
                paintedSign(mb, "CLOSED", {x0 + dw * 0.5f, floorY + 1.6f, z + 0.085f}, {0, 0, 1}, 0.2f, 0.6f, 0.75f);
        }
    }
    // Leaves and litter blown into the doorway's corners.
    if (!far)
        for (int k = 0; k < 20; ++k) {
            const float x = cx + rng.range(-3.5f, 3.5f), zz = z + rng.range(0.1f, 0.5f);
            const glm::vec3 col = rng.chance(0.3f) ? glm::vec3(0.8f, 0.8f, 0.76f) : glm::vec3(0.35f, 0.25f, 0.12f) * rng.range(0.6f, 1.2f);
            const float sz = rng.range(0.04f, 0.12f);
            mb.quadXZ(x, zz, x + sz, zz + sz * 0.7f, floorY + 0.005f, col, Material::Plain);
        }
}

void rearYard(MeshBuilder& mb, const SchoolLayout& L, Random& rng, bool far)
{
    const float hx = L.hx, hz = L.hz;
    // Cracked asphalt behind the school, its painted lines nearly gone, weeds in every crack.
    const float back = L.wing.z0;
    mb.texture = surfaces().asphalt;
    mb.quadXZ(-hx + 0.6f, -hz + 0.6f, hx - 0.6f, back, 0.02f, kAsphalt * 1.1f, Material::Asphalt);
    if (L.hasLane)
        mb.quadXZ(L.lane.x0, back, L.lane.x1, hz, 0.02f, kAsphalt * 1.15f, Material::Asphalt);
    mb.texture = -1;
    if (far)
        return;
    for (int k = 0; k < 16; ++k) {
        const glm::vec2 a{rng.range(-hx + 1.0f, hx - 1.0f), rng.range(-hz + 1.0f, back - 1.0f)};
        const glm::vec2 b = a + glm::vec2(rng.range(-6.0f, 6.0f), rng.range(-6.0f, 6.0f));
        crack(mb, a, glm::clamp(b, glm::vec2(-hx + 1.0f, -hz + 1.0f), glm::vec2(hx - 1.0f, back - 0.5f)), 0.026f, rng.next(), true);
    }
    // A faded parking line or two and the basketball post with its bent rim, no net.
    for (int k = 0; k < 5; ++k) {
        const float x = -hx + 4.0f + float(k) * 2.7f;
        if (L.hasGym && x < L.gym.x1 + 0.5f)
            continue;
        mb.quadXZ(x, -hz + 1.0f, x + 0.1f, -hz + 5.5f, 0.025f, glm::vec3(0.5f, 0.5f, 0.45f), Material::Plain);
    }
    if (L.hasLane) {
        // Grass coming through the lane's edges, oil stains where the buses idled.
        weedLine(mb, {L.lane.x0 + 0.1f, 0.02f, -hz + 1.0f}, {L.lane.x0 + 0.1f, 0.02f, hz - 1.0f}, 0.6f, rng.next(), 0.6f);
        weedLine(mb, {L.lane.x1 - 0.1f, 0.02f, -hz + 1.0f}, {L.lane.x1 - 0.1f, 0.02f, hz - 1.0f}, 0.6f, rng.next(), 0.6f);
        for (int k = 0; k < 4; ++k) {
            const float z = hz - 6.0f - float(k) * 3.0f;
            mb.quadXZ(L.lane.x0 + 2.4f, z, L.lane.x0 + 4.0f, z + 1.2f, 0.024f, glm::vec3(0.09f), Material::Plain);
        }
        // The old painted words in the lane, worn to ghosts.
        paintedSign(mb, "BUSES ONLY", {(L.lane.x0 + L.lane.x1) * 0.5f, 0.026f, hz - 15.0f}, {0, 1, 0}, 0.6f, 3.0f, 0.45f);
    }
}

void fencesRound(MeshBuilder& mb, const SchoolLayout& L, Random& rng, bool far, bool forCollision)
{
    const float hx = L.hx - 0.3f, hz = L.hz - 0.3f;
    // Sides and back: chain link, with the city's plates on it. The front is the railings (frontYard).
    chainLinkFence(mb, {-hx, 0.0f, -hz}, {hx, 0.0f, -hz}, 0.0f, 0.0f, false, rng.next(), far, forCollision);
    chainLinkFence(mb, {-hx, 0.0f, -hz}, {-hx, 0.0f, hz}, 0.0f, 0.0f, false, rng.next(), far, forCollision);
    chainLinkFence(mb, {hx, 0.0f, hz}, {hx, 0.0f, -hz}, 0.0f, 0.0f, false, rng.next(), far, forCollision);
    if (!forCollision && !far) {
        weedLine(mb, {-hx + 0.3f, 0.02f, -hz + 0.3f}, {hx - 0.3f, 0.02f, -hz + 0.3f}, 0.4f, rng.next(), 0.9f);
        weedLine(mb, {-hx + 0.3f, 0.02f, -hz + 0.3f}, {-hx + 0.3f, 0.02f, hz - 0.3f}, 0.4f, rng.next(), 0.9f);
        weedLine(mb, {hx - 0.3f, 0.02f, -hz + 0.3f}, {hx - 0.3f, 0.02f, hz - 0.3f}, 0.4f, rng.next(), 0.9f);
        // Plastic bags caught in the wire.
        for (int k = 0; k < 8; ++k) {
            const float t = rng.unit();
            const bool back = rng.chance(0.5f);
            const glm::vec3 at = back ? glm::vec3(-hx + 2.0f * hx * t, rng.range(0.3f, 1.8f), -hz + 0.03f)
                                      : glm::vec3(rng.chance(0.5f) ? -hx + 0.03f : hx - 0.03f, rng.range(0.3f, 1.8f), -hz + 2.0f * hz * t);
            const glm::vec3 n = back ? glm::vec3(0, 0, 1) : glm::vec3(at.x < 0 ? 1.0f : -1.0f, 0, 0);
            const glm::vec3 u = glm::cross(n, glm::vec3(0, 1, 0)) * 0.15f;
            mb.quad(at - u, at + u, at + u + glm::vec3(0, 0.2f, 0), at - u + glm::vec3(0, 0.18f, 0), glm::vec3(0.82f, 0.82f, 0.8f), Material::Plain);
        }
        for (float z : {-hz * 0.3f, hz * 0.4f})
            for (float side : {-1.0f, 1.0f})
                paintedSign(mb, "NO TRESPASSING - CITY PROPERTY", {side * (hx + 0.04f), 1.4f, z}, {side, 0, 0}, 0.18f, 1.4f, 0.65f);
    }
}

// Ravenwood's clock tower over the entrance: brick, a stone belfry, four faces stopped at the
// same minute.
void clockTower(MeshBuilder& mb, const SchoolLayout& L, float base, bool far)
{
    const float cx = L.walk, cz = (L.pavilion.z0 + L.pavilion.z1) * 0.5f, h = 14.0f;
    tbox(mb, {cx - 3.0f, base, cz - 2.5f}, {cx + 3.0f, base + h, cz + 2.5f}, kBrick, Material::Plain, surfaces().brickRed);
    tbox(mb, {cx - 3.3f, base + h, cz - 2.8f}, {cx + 3.3f, base + h + 0.6f, cz + 2.8f}, kLimestone, Material::Plain, surfaces().limestone);
    tbox(mb, {cx - 2.4f, base + h + 0.6f, cz - 1.9f}, {cx + 2.4f, base + h + 4.0f, cz + 1.9f}, kLimestone * 0.9f, Material::Plain, surfaces().limestone);
    // the roof: a dark copper pyramid gone green
    const glm::vec3 apex{cx, base + h + 8.0f, cz};
    const glm::vec3 c0{cx - 2.6f, base + h + 4.0f, cz - 2.1f}, c1{cx + 2.6f, base + h + 4.0f, cz - 2.1f}, c2{cx + 2.6f, base + h + 4.0f, cz + 2.1f},
        c3{cx - 2.6f, base + h + 4.0f, cz + 2.1f};
    const glm::vec3 cu{0.28f, 0.45f, 0.38f};
    mb.triangle(c1, c0, apex, cu, Material::Plain);
    mb.triangle(c2, c1, apex, cu * 0.9f, Material::Plain);
    mb.triangle(c3, c2, apex, cu, Material::Plain);
    mb.triangle(c0, c3, apex, cu * 0.9f, Material::Plain);
    if (far)
        return;
    // the clock faces (front and back), yellowed, hands stopped at 3:47
    for (float side : {-1.0f, 1.0f}) {
        const float z = cz + side * 2.5f + side * 0.02f, y = base + h - 3.0f;
        const size_t first = mb.vertexCount();
        mb.cylinder({0, 0, 0}, 1.5f, 0.05f, glm::vec3(0.75f, 0.72f, 0.6f), Material::Plain, 32, false, true);
        mb.cylinder({0, 0.05f, 0}, 1.6f, 0.02f, kIron, Material::Metal, 32, false, true);
        const glm::mat3 rot = glm::mat3_cast(glm::angleAxis(side * kPi * 0.5f, glm::vec3(1, 0, 0)));
        mb.transformFrom(first, rot, {cx, y, z - side * 0.05f});
        auto hand = [&](float angle, float len, float wd) {
            const glm::vec3 c{cx, y, z + side * 0.03f};
            const glm::vec3 d{std::sin(angle) * side, std::cos(angle), 0.0f}, s2{d.y * wd, -d.x * wd, 0.0f};
            if (side > 0)
                mb.quad(c - s2, c + s2, c + s2 + d * len, c - s2 + d * len, kIron, Material::Plain);
            else
                mb.quad(c + s2, c - s2, c - s2 + d * len, c + s2 + d * len, kIron, Material::Plain);
        };
        hand(2.0f * kPi * (3.0f + 47.0f / 60.0f) / 12.0f, 0.85f, 0.05f);
        hand(2.0f * kPi * 47.0f / 60.0f, 1.25f, 0.03f);
    }
}

// Ag Science's empty barn and the bare field where the cows were.
void barnAndField(MeshBuilder& mb, const SchoolLayout& L, Random& rng, bool far)
{
    const float x0 = L.wing.x1 + 3.0f, x1 = L.hx - 2.0f, z0 = -L.hz + 2.0f, z1 = L.hz - 3.0f;
    if (x1 - x0 < 8.0f)
        return;
    mb.texture = surfaces().grass;
    mb.quadXZ(x0, z0, x1, z1, 0.03f, glm::vec3(0.45f, 0.42f, 0.28f), Material::Foliage);
    mb.texture = -1;
    const float bw = std::min(10.0f, x1 - x0 - 2.0f), bx = x0 + 1.0f, bz = z0 + 2.0f;
    const glm::vec3 red{0.4f, 0.13f, 0.1f};
    tbox(mb, {bx, 0.0f, bz}, {bx + bw, 4.5f, bz + 14.0f}, red, Material::Plain, surfaces().clapboard);
    const glm::vec3 a{bx - 0.4f, 4.5f, bz - 0.2f}, b{bx + bw + 0.4f, 4.5f, bz - 0.2f}, ap{bx + bw * 0.5f, 7.5f, bz - 0.2f};
    const glm::vec3 a2{bx - 0.4f, 4.5f, bz + 14.2f}, b2{bx + bw + 0.4f, 4.5f, bz + 14.2f}, ap2{bx + bw * 0.5f, 7.5f, bz + 14.2f};
    mb.triangle(b, a, ap, red, Material::Plain);
    mb.triangle(a2, b2, ap2, red, Material::Plain);
    mb.quad(a, a2, ap2, ap, glm::vec3(0.25f, 0.24f, 0.22f), Material::Metal);
    mb.quad(b2, b, ap, ap2, glm::vec3(0.25f, 0.24f, 0.22f), Material::Metal);
    if (far)
        return;
    // the big door hanging off one runner, dark inside
    mb.box({bx + bw * 0.3f, 0.0f, bz - 0.05f}, {bx + bw * 0.7f, 3.4f, bz}, kHole, Material::Interior, false);
    // a sagging rail fence round the field
    for (float z = z0 + 1.0f; z < z1; z += 2.5f) {
        mb.box({x1 - 0.06f, 0.0f, z - 0.06f}, {x1 + 0.06f, 1.3f, z + 0.06f}, glm::vec3(0.35f, 0.3f, 0.24f), Material::Plain, false);
        if (rng.chance(0.8f))
            mb.box({x1 - 0.03f, 1.0f, z}, {x1 + 0.03f, 1.1f, z + 2.5f}, glm::vec3(0.4f, 0.34f, 0.26f), Material::Plain, false);
    }
    for (int k = 0; k < 120; ++k)
        weeds(mb, {rng.range(x0 + 0.5f, x1 - 0.5f), 0.03f, rng.range(z0 + 0.5f, z1 - 0.5f)}, rng.next(), rng.range(0.6f, 1.3f));
}

} // namespace

glm::mat3 siteRotation(float yaw) { return glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0))); }

float siteGround(const World& world) { return world.settings().kerbHeight; }

glm::vec3 siteToWorld(const World& world, glm::vec2 centre, float yaw, const glm::vec3& local)
{
    return glm::vec3(centre.x, siteGround(world), centre.y) + siteRotation(yaw) * local;
}

bool busBay(const World& world, const SchoolSite& site, glm::vec2& centre, float& yaw)
{
    if (!site.main)
        return false;
    const SchoolLayout L = layoutOf(site);
    // In the lane, its back end just past the school's front wall, its nose 1.5 m short of the
    // sidewalk: it pulls straight out over the dropped kerb.
    const glm::vec3 local{(L.lane.x0 + L.lane.x1) * 0.5f, 0.0f, L.hz - 1.5f - 5.75f};
    const glm::vec3 w = siteToWorld(world, site.centre, site.yaw, local);
    centre = {w.x, w.z};
    yaw = site.yaw; // nose toward the street side (+z in the site frame)
    return true;
}

std::string signNameFor(const std::string& siteName)
{
    std::string n = siteName;
    for (const char* cut : {" Clock Tower"})
        if (const size_t at = n.find(cut); at != std::string::npos)
            n.erase(at);
    if (n == "Ravenwood Tech High")
        n = "Ravenwood Tech High School";
    for (char& ch : n)
        ch = char(std::toupper(static_cast<unsigned char>(ch)));
    return n;
}

MeshData buildSchool(const SchoolSite& site, bool far)
{
    MeshBuilder mb;
    const SchoolLayout L = layoutOf(site);
    Random rng(hashOf(0x5C4001ull, uint64_t(site.plot.bx * 7919 + site.plot.bz)));
    const bool museum = site.kind == ShutKind::Museum;
    const float H = float(L.floors) * L.floorH + 0.6f;
    rearYard(mb, L, rng, far);
    frontYard(mb, site, L, rng, far);
    if (museum) {
        // The museum: a concrete box with big faded panels of colour, its glass front boarded.
        tbox(mb, {L.wing.x0, 0.0f, L.wing.z0}, {L.wing.x1, H, L.wing.z1}, glm::vec3(0.62f, 0.6f, 0.56f), Material::Plain, surfaces().concreteWall);
        const glm::vec3 cols[4] = {{0.3f, 0.5f, 0.55f}, {0.7f, 0.45f, 0.22f}, {0.68f, 0.6f, 0.3f}, {0.55f, 0.3f, 0.35f}};
        const float pw = (L.wing.x1 - L.wing.x0) / 4.0f;
        for (int k = 0; k < 4; ++k) {
            const glm::vec3 c = glm::mix(cols[k], glm::vec3(0.6f), 0.45f);
            tbox(mb, {L.wing.x0 + pw * float(k) + 0.2f, H * 0.45f, L.wing.z1}, {L.wing.x0 + pw * float(k + 1) - 0.2f, H - 0.6f, L.wing.z1 + 0.08f}, c,
                 Material::Plain);
        }
        tbox(mb, {L.pavilion.x0, 0.0f, L.pavilion.z0}, {L.pavilion.x1, H * 0.45f, L.pavilion.z1}, glm::vec3(0.6f, 0.58f, 0.55f), Material::Plain,
             surfaces().concreteWall);
        if (!far) {
            paintedSign(mb, signNameFor(site.name), {L.walk, H * 0.45f + 1.0f, L.wing.z1 + 0.09f}, {0, 0, 1}, 0.8f, (L.wing.x1 - L.wing.x0) * 0.8f,
                        0.6f);
            windowWall(mb, {L.wing.x0, L.wing.z0}, {L.wing.x0, L.wing.z1}, {-1, 0, 0}, 1, 4.5f, 0.0f, 4.0f, rng.next(), far, 1.0f);
            windowWall(mb, {L.wing.x1, L.wing.z1}, {L.wing.x1, L.wing.z0}, {1, 0, 0}, 1, 4.5f, 0.0f, 4.0f, rng.next(), far, 1.0f);
            // The empty plinth by the walk where the big painted sculpture stood: four bolts, a shadow.
            const float px = L.walk - 6.0f, pz = L.hz - 4.5f;
            tbox(mb, {px - 1.2f, 0.0f, pz - 1.2f}, {px + 1.2f, 0.7f, pz + 1.2f}, kConcrete, Material::Concrete, surfaces().concrete);
            mb.quadXZ(px - 0.7f, pz - 0.7f, px + 0.7f, pz + 0.7f, 0.705f, kConcrete * 0.75f, Material::Plain);
        }
        entrance(mb, site, L, rng, far, H);
    } else {
        brickBlock(mb, {L.wing.x0, 0.0f, L.wing.z0}, {L.wing.x1, H, L.wing.z1}, L.floors, L.floorH, L.hasGym ? 1u : 0u, rng.next(), far, 0.25f);
        brickBlock(mb, {L.pavilion.x0, 0.0f, L.pavilion.z0}, {L.pavilion.x1, H + 2.4f, L.pavilion.z1}, L.floors, L.floorH, 1u | 4u | 8u, rng.next(), far,
                   0.4f);
        if (L.hasGym) {
            // The gym: one tall room, its high windows boarded, the gym's name in stone over its door.
            const float gh = 9.5f;
            tbox(mb, {L.gym.x0, 0.0f, L.gym.z0}, {L.gym.x1, gh, L.gym.z1}, kBrick * 0.95f, Material::Plain, surfaces().brickRed);
            if (!far) {
                bands(mb, {L.gym.x0, 0.0f, L.gym.z0}, {L.gym.x1, gh, L.gym.z1}, 1, gh);
                for (int side = 0; side < 2; ++side) {
                    const float x = side ? L.gym.x1 : L.gym.x0;
                    const glm::vec3 n{side ? 1.0f : -1.0f, 0, 0};
                    const glm::vec2 a = side ? glm::vec2(x, L.gym.z1) : glm::vec2(x, L.gym.z0), b = side ? glm::vec2(x, L.gym.z0) : glm::vec2(x, L.gym.z1);
                    // the clerestory: a band of high windows, every one boarded
                    const float len = std::abs(b.y - a.y);
                    const int n2 = std::max(1, int(len / 3.0f));
                    for (int k = 0; k < n2; ++k) {
                        const float t = (float(k) + 0.5f) / float(n2);
                        const glm::vec3 o{x, 5.6f, glm::mix(a.y, b.y, t) - (side ? -1.0f : 1.0f) * 1.0f};
                        windowAt(mb, o, {0, 0, side ? -1.0f : 1.0f}, n, 2.0f, 2.4f, 2, rng.next(), far);
                    }
                }
                // its double door onto the yard, chained
                const float dx = (L.gym.x0 + L.gym.x1) * 0.5f, dz = L.gym.z0;
                mb.box({dx - 1.0f, 0.0f, dz - 0.06f}, {dx + 1.0f, 2.4f, dz}, kDoorGreen * 0.8f, Material::Plain, false);
                doorChain(mb, {dx - 0.35f, 1.05f, dz - 0.07f}, {dx + 0.35f, 1.05f, dz - 0.07f}, {0, 0, -1});
                paintedSign(mb, "GYMNASIUM", {dx, 3.2f, dz - 0.02f}, {0, 0, -1}, 0.45f, 4.0f, 0.55f);
            }
        }
        entrance(mb, site, L, rng, far, H + 2.4f);
        if (!far) {
            // Rooftop: the stair bulkhead and old ventilators, rusted.
            tbox(mb, {L.wing.x1 - 7.0f, H + 0.05f, L.wing.z0 + 2.0f}, {L.wing.x1 - 3.0f, H + 3.0f, L.wing.z0 + 5.0f}, kBrick, Material::Plain,
                 surfaces().brickRed);
            for (int k = 0; k < 3; ++k) {
                const float x = L.wing.x0 + 5.0f + float(k) * 7.0f;
                mb.box({x, H + 0.05f, L.wing.z0 + 4.0f}, {x + 2.2f, H + 1.4f, L.wing.z0 + 6.0f}, glm::mix(glm::vec3(0.5f), kRust, rng.range(0.3f, 0.8f)),
                       Material::Metal, false);
            }
        }
        if (L.tower)
            clockTower(mb, L, H + 2.4f, far);
        if (L.barn)
            barnAndField(mb, L, rng, far);
    }
    fencesRound(mb, L, rng, far, false);
    if (L.hasLot)
        emptyLot(mb, L.lot, rng.next(), far);
    if (L.hasBus)
        placed(mb, L.busYaw, {L.bus.x, 0.0f, L.bus.y}, [&](MeshBuilder& b) { busWreck(b, 0.75f, rng.next(), far); });
    return mb.data();
}

void schoolColliders(const SchoolSite& site, std::vector<Bounds>& out)
{
    const SchoolLayout L = layoutOf(site);
    const float H = float(L.floors) * L.floorH + 1.5f;
    auto box = [&](glm::vec3 lo, glm::vec3 hi) {
        Bounds b;
        b.include(lo);
        b.include(hi);
        out.push_back(b);
    };
    box({L.wing.x0, 0.0f, L.wing.z0}, {L.wing.x1, H, L.wing.z1});
    box({L.pavilion.x0, 0.0f, L.pavilion.z0}, {L.pavilion.x1, H + 2.4f, L.pavilion.z1});
    if (L.hasGym)
        box({L.gym.x0, 0.0f, L.gym.z0}, {L.gym.x1, 10.0f, L.gym.z1});
    // the steps (one box a step up: you walk up them to the chained doors)
    const float cx = L.walk;
    for (int k = 0; k < 4; ++k)
        box({cx - 4.0f, 0.0f, L.pavilion.z1 + 0.4f * float(3 - k)}, {cx + 4.0f, 0.16f * float(k + 1), L.pavilion.z1 + 0.4f * float(4 - k)});
    // fences: the sides and back, the front wall
    const float hx = L.hx - 0.3f, hz = L.hz - 0.3f;
    box({-hx, 0.0f, -hz - 0.05f}, {hx, 2.1f, -hz + 0.05f});
    box({-hx - 0.05f, 0.0f, -hz}, {-hx + 0.05f, 2.1f, hz});
    box({hx - 0.05f, 0.0f, -hz}, {hx + 0.05f, 2.1f, hz});
    const float xEnd = L.hasLane ? L.lane.x0 : L.hx - 0.3f;
    box({-L.hx + 0.3f, 0.0f, L.hz - 0.6f}, {xEnd, 1.9f, L.hz - 0.1f}); // the wall and railings, the chained gate with them
    // the monument and the flagpole
    box({-L.hx + 5.6f, 0.0f, L.hz - 3.5f}, {-L.hx + 10.4f, 2.5f, L.hz - 2.5f});
    box({L.walk + 4.9f, 0.0f, L.hz - 4.1f}, {L.walk + 5.1f, 9.8f, L.hz - 3.9f});
    if (L.tower)
        box({cx - 3.0f, H, (L.pavilion.z0 + L.pavilion.z1) * 0.5f - 2.5f}, {cx + 3.0f, H + 20.0f, (L.pavilion.z0 + L.pavilion.z1) * 0.5f + 2.5f});
    if (L.hasLot) {
        const Rect& r = L.lot;
        box({r.x0, 0.0f, r.z1 - 0.05f}, {r.x1, 2.1f, r.z1 + 0.05f});
        box({r.x0, 0.0f, r.z0 - 0.05f}, {r.x1, 2.1f, r.z0 + 0.05f});
        box({r.x0 - 0.05f, 0.0f, r.z0}, {r.x0 + 0.05f, 2.1f, r.z1});
        box({r.x1 - 0.05f, 0.0f, r.z0}, {r.x1 + 0.05f, 2.1f, r.z1});
        const float nx = r.x0 + (r.x1 - r.x0) * 0.5f - 1.0f + 3.4f;
        box({nx - 0.9f, 0.0f, r.z1 + 0.22f}, {nx + 0.9f, 2.05f, r.z1 + 0.35f});
    }
    if (L.hasBus) {
        const Bounds b = busWreckBounds();
        const glm::mat3 R = yawMatrix(L.busYaw);
        Bounds w;
        for (int k = 0; k < 8; ++k)
            w.include(glm::vec3(L.bus.x, 0.0f, L.bus.y) + R * glm::vec3(k & 1 ? b.max.x : b.min.x, k & 2 ? b.max.y : b.min.y, k & 4 ? b.max.z : b.min.z));
        out.push_back(w);
    }
}

// ---- Scrapyards ------------------------------------------------------------------

namespace {

// An old car's paint: one of the colours cars were really sold in, faded, dirtied and gone to rust.
glm::vec3 junkPaint(Random& rng, float rustFrom, float rustTo)
{
    static const glm::vec3 kPaints[] = {{0.62f, 0.62f, 0.6f},  {0.42f, 0.43f, 0.44f}, {0.2f, 0.2f, 0.21f},  {0.05f, 0.05f, 0.055f},
                                        {0.38f, 0.07f, 0.06f}, {0.1f, 0.13f, 0.26f},  {0.1f, 0.2f, 0.13f},  {0.5f, 0.45f, 0.34f},
                                        {0.3f, 0.08f, 0.1f},   {0.22f, 0.3f, 0.4f},   {0.28f, 0.18f, 0.1f}, {0.45f, 0.36f, 0.12f}};
    const glm::vec3 base = kPaints[rng.range(0, int(std::size(kPaints)) - 1)];
    const glm::vec3 faded = glm::mix(base, glm::vec3(0.36f, 0.35f, 0.33f), rng.range(0.2f, 0.5f)); // sun and years
    return glm::mix(faded, kRust, rng.range(rustFrom, rustTo)) * rng.range(0.62f, 0.85f);           // rust and dirt
}

// A crushed car: a flattened slab of panels, never quite square, its colour still showing on the
// flat top and the sides gone to rust and dirt; the crumpled roof line, a wheel or a bumper
// sticking out, the black of what was the glass.
void crushedCar(MeshBuilder& mb, glm::vec3 at, float yaw, Random& rng)
{
    const glm::vec3 paint = junkPaint(rng, 0.08f, 0.4f);
    const glm::vec3 side = glm::mix(paint, kRust, rng.range(0.35f, 0.65f)) * 0.7f;
    const float L = rng.range(1.8f, 2.25f), W = rng.range(0.82f, 0.95f), H = rng.range(0.42f, 0.56f);
    const float tilt = rng.range(-0.06f, 0.06f), roll = rng.range(-0.05f, 0.05f);
    placed(mb, yaw, at, [&](MeshBuilder& b) {
        b.texture = surfaces().metal;
        b.box({-L, 0.0f, -W}, {L, H * 0.6f, W}, side, Material::Plain, true); // the crushed sills and floor
        b.texture = -1;
        // The flattened body on top, in pieces at slightly different heights (the roof, the bonnet, the boot).
        const float x1 = rng.range(-0.9f, -0.5f), x2 = rng.range(0.4f, 0.9f);
        const float cuts[] = {-L + 0.05f, x1, x2, L - 0.05f};
        for (int k = 0; k < 3; ++k) {
            const float h0 = H * 0.6f, h1 = H + rng.range(-0.06f, 0.05f) + (k == 1 ? 0.05f : 0.0f);
            const float yA = h1 + tilt * cuts[k], yB = h1 + tilt * cuts[k + 1];
            const float w = W - rng.range(0.0f, 0.08f);
            b.box({cuts[k], h0, -w}, {cuts[k + 1], std::max(yA, yB), w}, glm::mix(paint, side, rng.range(0.0f, 0.3f)), Material::Plain, false);
        }
        // What was the glass: black slots along both sides, under the crushed roof.
        for (float sz : {-W - 0.005f, W + 0.005f}) {
            const float z0 = std::min(sz, sz + (sz < 0 ? 0.01f : -0.01f)), z1 = std::max(sz, sz + (sz < 0 ? 0.01f : -0.01f));
            b.box({x1 + 0.1f, H * 0.62f, z0}, {x2 - 0.1f, H * 0.62f + 0.08f, z1}, glm::vec3(0.02f), Material::Plain, false);
        }
        // Folded seams along the sides.
        for (float sz : {-W, W})
            b.box({-L + 0.1f, H * 0.3f, sz - 0.012f}, {L - 0.1f, H * 0.34f, sz + 0.012f}, side * 0.55f, Material::Plain, false);
        // A wheel still on it, or a bumper hanging off an end.
        if (rng.chance(0.35f))
            b.cylinder({rng.chance(0.5f) ? L - 0.55f : -L + 0.55f, H * 0.25f, rng.chance(0.5f) ? W + 0.02f : -W - 0.12f}, 0.3f, 0.1f,
                       glm::vec3(0.03f), Material::Plain, 10, false, true);
        if (rng.chance(0.4f)) {
            const float e = rng.chance(0.5f) ? 1.0f : -1.0f;
            b.box({e > 0 ? L : -L - 0.14f, H * 0.15f, -W * 0.8f}, {e > 0 ? L + 0.14f : -L, H * 0.32f, W * rng.range(0.3f, 0.85f)},
                  rng.chance(0.5f) ? glm::vec3(0.04f) : glm::vec3(0.45f, 0.45f, 0.44f), Material::Plain, false);
        }
    });
    (void)roll;
}

// A wreck still in its shape: a hull, glass gone, wheels gone, on the ground.
void carHulk(MeshBuilder& mb, glm::vec3 at, float yaw, Random& rng)
{
    const glm::vec3 paint = junkPaint(rng, 0.15f, 0.6f);
    placed(mb, yaw, at, [&](MeshBuilder& b) {
        b.box({-0.85f, 0.15f, -2.2f}, {0.85f, 0.85f, 2.2f}, paint, Material::Plain, true);
        b.box({-0.75f, 0.85f, -1.0f}, {0.75f, 1.35f, 0.9f}, kHole, Material::Interior, false);
        b.box({-0.72f, 1.35f, -0.9f}, {0.72f, 1.4f, 0.8f}, paint * 0.9f, Material::Plain, false);
        for (float x : {-0.73f, 0.73f})
            for (float z : {-0.95f, 0.85f})
                b.box({x - 0.04f, 0.85f, z - 0.04f}, {x + 0.04f, 1.36f, z + 0.04f}, paint, Material::Plain, false);
        // the hood up or gone
        if (rng.chance(0.5f))
            b.box({-0.8f, 0.85f, 1.2f}, {0.8f, 1.45f, 1.25f}, paint * 0.8f, Material::Plain, false);
    });
}

void tyrePile(MeshBuilder& mb, glm::vec3 at, Random& rng)
{
    const int n = rng.range(4, 9);
    for (int k = 0; k < n; ++k) {
        const float y = 0.22f * float(k);
        mb.cylinder(at + glm::vec3(rng.range(-0.08f, 0.08f), y, rng.range(-0.08f, 0.08f)), 0.34f, 0.22f, glm::vec3(0.03f), Material::Plain, 12, false, true);
    }
}

struct ScrapLayout {
    float hx = 0.0f, hz = 0.0f;
    Rect office{};
    std::vector<std::pair<glm::vec2, float>> buses; // middle and yaw
    std::vector<Rect> stacks;                      // stacks of crushed cars
    std::vector<std::pair<glm::vec2, float>> hulks;
    glm::vec2 crane{0.0f};
    float gateA = 0.0f, gateB = 0.0f; // the gate opening along the front (from -hx)
};

ScrapLayout scrapLayout(const ScrapSite& s)
{
    ScrapLayout L;
    L.hx = s.half.x;
    L.hz = s.half.y;
    Random rng(hashOf(0x5C4A9ull, uint64_t(s.plot.bx * 7919 + s.plot.bz)));
    L.gateA = L.hx - 9.0f;
    L.gateB = L.gateA + 6.0f;
    L.office = {-L.hx + 2.0f, L.hz - 6.0f, -L.hx + 9.0f, L.hz - 2.5f};
    // Buses side by side: each 2.5 m wide, standing across the back row (yaw 0, along z).
    for (float x = -L.hx + 3.5f; x < L.hx - 3.0f && L.buses.size() < 6; x += 3.4f)
        L.buses.push_back({{x, -L.hz + 6.5f}, rng.range(-0.06f, 0.06f) + (rng.chance(0.3f) ? kPi : 0.0f)});
    // Stacks of crushed cars and hulks in rows in the middle, an aisle down the middle for the loader.
    for (float z = -L.hz + 15.0f; z < L.hz - 9.0f; z += 6.0f) {
        L.stacks.push_back({-L.hx + 2.5f, z, -3.0f, z + 2.0f});
        L.stacks.push_back({3.0f, z, L.hx - 2.5f, z + 2.0f});
        L.hulks.push_back({{rng.range(-L.hx + 5.0f, -4.0f), z + 4.0f}, kPi * 0.5f + rng.range(-0.4f, 0.4f)});
        L.hulks.push_back({{rng.range(4.0f, L.hx - 5.0f), z + 4.0f}, kPi * 0.5f + rng.range(-0.4f, 0.4f)});
    }
    L.crane = {0.0f, L.hz - 12.0f};
    return L;
}

} // namespace

MeshData buildScrapyard(const ScrapSite& site, bool far)
{
    MeshBuilder mb;
    const ScrapLayout L = scrapLayout(site);
    Random rng(hashOf(0x5C4AAull, uint64_t(site.plot.bx * 7919 + site.plot.bz)));
    const float hx = L.hx, hz = L.hz;
    // The ground: packed dirt and gravel, oil-black where the cars were drained.
    mb.texture = surfaces().dirtRoad;
    mb.quadXZ(-hx + 0.3f, -hz + 0.3f, hx - 0.3f, hz - 0.3f, 0.02f, glm::vec3(0.55f, 0.5f, 0.45f), Material::Plain);
    mb.texture = -1;
    if (!far)
        for (int k = 0; k < 14; ++k) {
            const float x = rng.range(-hx + 2.0f, hx - 4.0f), z = rng.range(-hz + 2.0f, hz - 4.0f), r0 = rng.range(0.8f, 2.5f);
            mb.quadXZ(x, z, x + r0, z + r0 * rng.range(0.6f, 1.2f), 0.024f, glm::vec3(0.05f), Material::Plain);
        }
    // The fence: corrugated sheet on posts all round, the gate gap at the front.
    const glm::vec3 sheet{0.5f, 0.48f, 0.44f};
    auto fence = [&](glm::vec3 a, glm::vec3 b, float g0, float g1) {
        const glm::vec3 d = b - a;
        const float len = glm::length(d);
        const glm::vec3 u = d / len;
        const glm::vec3 n = glm::cross(glm::vec3(0, 1, 0), u);
        for (float s0 = 0.0f; s0 < len - 0.01f; s0 += 1.2f) {
            const float s1 = std::min(len, s0 + 1.2f);
            if (s1 > g0 && s0 < g1)
                continue;
            const float h = 2.6f + (rng.chance(0.1f) ? -0.4f : 0.0f);
            const glm::vec3 col = glm::mix(sheet, kRust, rng.range(0.0f, 0.6f));
            const glm::vec3 p0 = a + u * s0, p1 = a + u * s1;
            mb.texture = surfaces().metal;
            mb.quad(p0 + n * 0.02f, p1 + n * 0.02f, p1 + n * 0.02f + glm::vec3(0, h, 0), p0 + n * 0.02f + glm::vec3(0, h, 0), col, Material::Metal);
            mb.quad(p1 - n * 0.02f, p0 - n * 0.02f, p0 - n * 0.02f + glm::vec3(0, h, 0), p1 - n * 0.02f + glm::vec3(0, h, 0), col * 0.8f, Material::Metal);
            mb.texture = -1;
        }
    };
    fence({-hx, 0, hz - 0.3f}, {hx, 0, hz - 0.3f}, L.gateA, L.gateB);
    fence({hx - 0.3f, 0, hz}, {hx - 0.3f, 0, -hz}, 0.0f, 0.0f);
    fence({hx, 0, -hz + 0.3f}, {-hx, 0, -hz + 0.3f}, 0.0f, 0.0f);
    fence({-hx + 0.3f, 0, -hz}, {-hx + 0.3f, 0, hz}, 0.0f, 0.0f);
    // Its name over the gate on a steel frame, and the office: a trailer on blocks, barred windows.
    {
        const float gx0 = -hx + L.gateA, gx1 = -hx + L.gateB, zf = hz - 0.3f;
        for (float x : {gx0, gx1})
            mb.box({x - 0.12f, 0.0f, zf - 0.12f}, {x + 0.12f, 4.4f, zf + 0.12f}, glm::mix(glm::vec3(0.4f), kRust, 0.6f), Material::Metal, false);
        mb.box({gx0, 3.5f, zf - 0.05f}, {gx1, 4.4f, zf + 0.05f}, glm::vec3(0.7f, 0.68f, 0.6f), Material::Plain, false);
        if (!far)
            paintedSign(mb, signNameFor(site.name), {(gx0 + gx1) * 0.5f, 3.95f, zf + 0.06f}, {0, 0, 1}, 0.55f, gx1 - gx0 - 0.3f, 0.75f);
        const Rect& o = L.office;
        mb.box({o.x0, 0.0f, o.z0}, {o.x1, 0.5f, o.z1}, glm::vec3(0.4f), Material::Plain, true);
        mb.box({o.x0, 0.5f, o.z0}, {o.x1, 3.1f, o.z1}, glm::vec3(0.72f, 0.7f, 0.64f), Material::Plain, true);
        if (!far)
            for (int k = 0; k < 2; ++k) {
                const float x = o.x0 + 1.2f + float(k) * 3.5f;
                mb.box({x, 1.5f, o.z1}, {x + 1.2f, 2.4f, o.z1 + 0.03f}, kGlassGrime, Material::Plain, false);
                for (int b = 0; b < 5; ++b)
                    mb.box({x + 0.1f + 0.25f * float(b), 1.5f, o.z1 + 0.03f}, {x + 0.13f + 0.25f * float(b), 2.4f, o.z1 + 0.06f}, kIron, Material::Metal,
                           false);
            }
    }
    // The buses: the city's school buses, side by side in the back row, rusting where they stopped.
    for (const auto& [at, yaw] : L.buses)
        placed(mb, yaw, {at.x, 0.0f, at.y}, [&](MeshBuilder& b) { busWreck(b, rng.range(0.35f, 0.9f), rng.next(), far); });
    // Stacks of crushed cars, three to five high.
    for (const Rect& r : L.stacks)
        for (float x = r.x0 + 2.2f; x < r.x1 - 2.0f; x += 4.5f) {
            const int h = rng.range(2, 5);
            for (int k = 0; k < h; ++k)
                crushedCar(mb, {x + rng.range(-0.2f, 0.2f), 0.55f * float(k), (r.z0 + r.z1) * 0.5f + rng.range(-0.15f, 0.15f)}, rng.range(-0.1f, 0.1f), rng);
        }
    if (!far) {
        for (const auto& [at, yaw] : L.hulks)
            carHulk(mb, {at.x, 0.0f, at.y}, yaw, rng);
        for (int k = 0; k < 6; ++k)
            tyrePile(mb, {rng.range(-hx + 2.0f, hx - 2.0f), 0.0f, rng.range(-hz + 12.0f, hz - 8.0f)}, rng);
        weedLine(mb, {-hx + 0.6f, 0.02f, -hz + 0.6f}, {hx - 0.6f, 0.02f, -hz + 0.6f}, 0.5f, rng.next(), 0.8f);
        weedLine(mb, {-hx + 0.6f, 0.02f, -hz + 0.6f}, {-hx + 0.6f, 0.02f, hz - 0.6f}, 0.5f, rng.next(), 0.8f);
        weedLine(mb, {hx - 0.6f, 0.02f, -hz + 0.6f}, {hx - 0.6f, 0.02f, hz - 0.6f}, 0.5f, rng.next(), 0.8f);
        // weeds round the buses' flat tyres
        for (const auto& [at, yaw] : L.buses)
            for (int k = 0; k < 6; ++k)
                weeds(mb, {at.x + rng.range(-1.4f, 1.4f), 0.02f, at.y + rng.range(-5.5f, 5.5f)}, rng.next(), 0.7f);
    }
    // The crane with its magnet: a tracked base, a lattice boom, the magnet hanging.
    {
        const glm::vec3 c{L.crane.x, 0.0f, L.crane.y};
        const glm::vec3 yel = glm::mix(glm::vec3(0.75f, 0.55f, 0.1f), kRust, 0.35f);
        mb.box(c + glm::vec3(-1.7f, 0.0f, -2.2f), c + glm::vec3(1.7f, 1.0f, 2.2f), glm::vec3(0.12f), Material::Metal, true);
        mb.box(c + glm::vec3(-1.4f, 1.0f, -1.6f), c + glm::vec3(1.4f, 3.2f, 1.6f), yel, Material::Plain, true);
        mb.box(c + glm::vec3(-1.3f, 2.0f, 1.6f), c + glm::vec3(0.1f, 3.0f, 1.65f), kGlassGrime, Material::Plain, false);
        const glm::vec3 b0 = c + glm::vec3(0.0f, 3.0f, 1.0f), b1 = c + glm::vec3(0.0f, 12.0f, 8.0f);
        const glm::vec3 d = glm::normalize(b1 - b0), s = glm::vec3(0.35f, 0, 0);
        for (float sx : {-1.0f, 1.0f}) {
            const glm::vec3 o = s * sx;
            const glm::vec3 n = glm::normalize(glm::cross(d, glm::vec3(1, 0, 0)));
            mb.quad(b0 + o - n * 0.05f, b1 + o - n * 0.05f, b1 + o + n * 0.05f, b0 + o + n * 0.05f, yel, Material::Metal);
            mb.quad(b0 + o + n * 0.05f, b1 + o + n * 0.05f, b1 + o - n * 0.05f, b0 + o - n * 0.05f, yel, Material::Metal);
        }
        mb.box(b1 + glm::vec3(-0.01f, -6.5f, -0.01f), b1 + glm::vec3(0.01f, 0.0f, 0.01f), glm::vec3(0.2f), Material::Metal, false); // the cable
        mb.cylinder(b1 + glm::vec3(0.0f, -7.2f, 0.0f), 0.7f, 0.7f, glm::vec3(0.15f), Material::Metal, far ? 8 : 16);
    }
    return mb.data();
}

void scrapColliders(const ScrapSite& site, std::vector<Bounds>& out)
{
    const ScrapLayout L = scrapLayout(site);
    auto box = [&](glm::vec3 lo, glm::vec3 hi) {
        Bounds b;
        b.include(lo);
        b.include(hi);
        out.push_back(b);
    };
    const float hx = L.hx, hz = L.hz;
    box({-hx, 0.0f, hz - 0.4f}, {-hx + L.gateA, 2.6f, hz - 0.2f});
    box({-hx + L.gateB, 0.0f, hz - 0.4f}, {hx, 2.6f, hz - 0.2f});
    box({-hx, 0.0f, -hz + 0.2f}, {hx, 2.6f, -hz + 0.4f});
    box({-hx + 0.2f, 0.0f, -hz}, {-hx + 0.4f, 2.6f, hz});
    box({hx - 0.4f, 0.0f, -hz}, {hx - 0.2f, 2.6f, hz});
    box({L.office.x0, 0.0f, L.office.z0}, {L.office.x1, 3.1f, L.office.z1});
    for (const auto& [at, yaw] : L.buses) {
        const Bounds b = busWreckBounds();
        const glm::mat3 R = yawMatrix(yaw);
        Bounds w;
        for (int k = 0; k < 8; ++k)
            w.include(glm::vec3(at.x, 0.0f, at.y) + R * glm::vec3(k & 1 ? b.max.x : b.min.x, k & 2 ? b.max.y : b.min.y, k & 4 ? b.max.z : b.min.z));
        out.push_back(w);
    }
    for (const Rect& r : L.stacks)
        box({r.x0, 0.0f, r.z0 - 0.3f}, {r.x1, 2.2f, r.z1 + 0.3f});
    for (const auto& [at, yaw] : L.hulks)
        box({at.x - 2.0f, 0.0f, at.y - 2.0f}, {at.x + 2.0f, 1.4f, at.y + 2.0f});
    box({L.crane.x - 1.7f, 0.0f, L.crane.y - 2.2f}, {L.crane.x + 1.7f, 3.2f, L.crane.y + 2.2f});
}

// ---- The city's story, in passing -----------------------------------------------

const std::vector<const char*>& passingLines()
{
    static const std::vector<const char*> lines = {
        "I went to school there. Now look at it.",
        "They never did find that money, did they.",
        "My sister moved out to the suburbs the year they shut it. Everybody did.",
        "City won't sell it, won't fix it. Just lets it sit.",
        "There used to be a bus stop right here. Yellow buses, every morning.",
    };
    return lines;
}

} // namespace sandbox::schools
