// The Kestrel Point battery: a Cold War air-defence missile magazine under the lakefront park,
// built in 1958 and given up in 1974. On top, a cracked concrete apron behind what's left of
// the fence: two pairs of flush steel elevator doors (one leaf jammed half open, the day falling
// down the shaft) and a squat headhouse over the crew's stair. Seven metres down, the magazine:
// a long, dark, wet hall with rails in the floor, the empty cradles the missiles rode on, a
// rusted tug, water standing on the floor and rust running down the walls; the crew's ready room
// (stripped bunk frames, toppled lockers) and the pump room off it. Nobody's used it in fifty
// years but the kids who climb in: their camp by the stair, their words on the walls.
//
// Frame: origin on the ground at the headhouse door, +z into the headhouse; the apron and the
// magazine under it lie toward -z.

#include "underground/UgBuild.h"

#include "GroundMeshes.h"
#include "Random.h"
#include "Surfaces.h"
#include "World.h"
#include "roads/RoadNetwork.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>

namespace sandbox::underground::build {

namespace {

using redline::Vertex;

namespace kb {
constexpr float F = -7.0f;                          // the magazine's floor
constexpr float kHouseX = 1.9f, kHouseZ1 = 7.85f;   // the headhouse: x -1.9..1.9, z 0..7.85
constexpr float kIn = 1.65f, kInZ0 = 0.25f, kInZ1 = 7.6f; // inside its walls (and the stair shaft's)
constexpr float kTopLanding = 1.2f;                 // the top landing: z 0.25..1.2
constexpr float kMid = -3.5f;                       // the half landing, z 6.06..7.6
constexpr int kTreads = 18;
constexpr float kRiser = 3.5f / 18.0f, kTread = 0.27f;
constexpr float kFlightEnd = kTopLanding + kTread * float(kTreads); // 6.06
constexpr float kHallX = 8.0f, kHallZ0 = -32.0f, kHallZ1 = -4.0f, kHallH = 5.0f;
constexpr float kElevX0 = 1.4f, kElevX1 = 4.6f, kElevMid = 3.0f;
constexpr float kElevA0 = -14.6f, kElevA1 = -7.4f, kElevB0 = -26.6f, kElevB1 = -19.4f;
constexpr float kApronX = 9.5f, kApronZ0 = -35.0f, kApronZ1 = -0.15f;
constexpr float kFenceX = 12.5f, kFenceZ0 = -38.0f, kFenceZ1 = 10.5f;
constexpr float kRoomX0 = -14.0f, kRoomX1 = -8.1f; // (a thin wall: a gap outside every room would be lit by the sky)
const glm::vec3 kRust{0.15f, 0.085f, 0.05f}; // (untextured colours render bright: these are dark on purpose)
const glm::vec3 kOldPaint{0.17f, 0.19f, 0.13f}; // army green gone grey
const glm::vec3 kDamp{0.36f, 0.36f, 0.34f};
} // namespace kb

Box bx(float x0, float y0, float z0, float x1, float y1, float z1)
{
    return {glm::min(glm::vec3(x0, y0, z0), glm::vec3(x1, y1, z1)), glm::max(glm::vec3(x0, y0, z0), glm::vec3(x1, y1, z1))};
}

void S(MeshBuilder& mb, float x0, float y0, float z0, float x1, float y1, float z1, const glm::vec3& c, int tex = -1)
{
    const Box b = bx(x0, y0, z0, x1, y1, z1);
    solid(mb, b.lo, b.hi, c, Material::Plain, tex);
}

// Cards from the street-decal atlas (Decals.cpp: soft-edged marks, ARM red = how much shows), laid
// a centimetre off a surface facing `n`, the picture's top toward `up`.
enum DecalCell { kOil = 0, kCrackCell = 2, kAlligator = 3, kTideRing = 7, kSpill = 9, kTagA = 12, kTagB = 13, kSplash = 14, kRustCell = 15 };

void decal(MeshBuilder& mb, glm::vec3 c, glm::vec3 n, glm::vec3 up, glm::vec2 size, int cell, const glm::vec3& colour, float lift = 0.01f)
{
    const int layer = surfaces().decals;
    if (layer < 0)
        return;
    n = glm::normalize(n);
    up = glm::normalize(up - n * glm::dot(up, n));
    const glm::vec3 right = glm::cross(up, n);
    const float inset = 2.0f / 1024.0f;
    const float u0 = float(cell % 4) / 4.0f + inset, u1 = float(cell % 4 + 1) / 4.0f - inset;
    const float v0 = float(cell / 4) / 4.0f + inset, v1 = float(cell / 4 + 1) / 4.0f - inset;
    const glm::vec3 o = c + n * lift, r = right * (size.x * 0.5f), u = up * (size.y * 0.5f);
    const glm::vec3 pos[4] = {o - r - u, o + r - u, o + r + u, o - r + u};
    const glm::vec2 uv[4] = {{u0, v1}, {u1, v1}, {u1, v0}, {u0, v0}};
    uint32_t idx[4];
    for (int k = 0; k < 4; ++k)
        idx[k] = mb.vertex(redline::Vertex{pos[k], n, colour, float(Material::Decal), uv[k], float(layer)});
    mb.addTriangle(idx[0], idx[1], idx[2]);
    mb.addTriangle(idx[0], idx[2], idx[3]);
}

// A thin line of growth (or a crack) lying on a level surface at height y along `pts`: a strip whose
// width swells and thins, wandering a little side to side, broken in places. Textured, so it reads
// as matt in the sun (untextured Plain outdoors goes glossy).
void groundLine(MeshBuilder& mb, const std::vector<glm::vec2>& pts, float y, float w0, float w1, const glm::vec3& col, float gaps, Random& r)
{
    const int saved = mb.texture;
    mb.texture = surfaces().concrete;
    const float ph = r.range(0.0f, 6.28f), ph2 = r.range(0.0f, 6.28f);
    float run = 0.0f;
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const glm::vec2 a = pts[i], b = pts[i + 1];
        const float len = glm::length(b - a);
        if (len < 1e-4f)
            continue;
        const glm::vec2 d = (b - a) / len, n(-d.y, d.x);
        const int steps = std::max(1, int(len / 0.12f));
        for (int k = 0; k < steps; ++k) {
            const float t0 = float(k) / steps, t1 = float(k + 1) / steps;
            const float s0 = run + len * t0, s1 = run + len * t1;
            if (gaps > 0.0f && std::sin(s0 * 1.7f + ph2) + 0.6f * std::sin(s0 * 4.3f + ph) < -2.0f * (1.0f - gaps) + 0.4f)
                continue; // a break in the line
            auto wid = [&](float s) { return glm::mix(w0, w1, 0.5f + 0.5f * std::sin(s * 2.3f + ph) * std::sin(s * 0.9f + ph2)); };
            auto off = [&](float s) { return 0.025f * std::sin(s * 3.1f + ph2) + 0.012f * std::sin(s * 7.7f + ph); };
            const glm::vec2 p0 = glm::mix(a, b, t0) + n * off(s0), p1 = glm::mix(a, b, t1) + n * off(s1);
            const float h0 = wid(s0) * 0.5f, h1 = wid(s1) * 0.5f;
            const float sh = r.range(0.8f, 1.15f);
            faceQuad(mb, {p0.x - n.x * h0, y, p0.y - n.y * h0}, {p1.x - n.x * h1, y, p1.y - n.y * h1}, {p1.x + n.x * h1, y, p1.y + n.y * h1},
                     {p0.x + n.x * h0, y, p0.y + n.y * h0}, {0, 1, 0}, col * sh, Material::Plain);
        }
        run += len;
    }
    mb.texture = saved;
}

// A branching crack across a slab from `start`: a random walk that forks now and then.
void crackWalk(std::vector<std::vector<glm::vec2>>& out, glm::vec2 start, float heading, float length, Random& r, int depth = 0)
{
    std::vector<glm::vec2> pts{start};
    glm::vec2 p = start;
    for (float s = 0.0f; s < length; s += 0.25f) {
        heading += r.range(-0.45f, 0.45f);
        p += glm::vec2(std::cos(heading), std::sin(heading)) * 0.25f;
        pts.push_back(p);
        if (depth < 2 && r.chance(0.07f))
            crackWalk(out, p, heading + (r.chance(0.5f) ? 1.0f : -1.0f) * r.range(0.5f, 1.2f), length * r.range(0.25f, 0.5f), r, depth + 1);
    }
    out.push_back(pts);
}

glm::vec3 levelDir(Random& r)
{
    const float a = r.range(0.0f, 2.0f * kPi);
    return {std::cos(a), 0.0f, std::sin(a)};
}

// Standing water: a pool with a ragged, soft outline. The middle is near-black and smooth (polished
// sheet: low roughness, so the lamps and the daylight make long glossy highlights in it); round it a
// band of wet concrete fades from dark to the dry floor, so there is no hard rim and no dithered card.
void puddle(MeshBuilder& mb, glm::vec3 c, float rx, float rz, uint64_t seed)
{
    Random r(seed);
    const int seg = 40;
    const float a1 = r.range(0.0f, 6.28f), a2 = r.range(0.0f, 6.28f), a3 = r.range(0.0f, 6.28f);
    auto edge = [&](int k, float scale) {
        const float t = 2.0f * kPi * float(k % seg) / seg;
        const float w = 1.0f + 0.16f * std::sin(2.0f * t + a1) + 0.1f * std::sin(3.0f * t + a2) + 0.06f * std::sin(7.0f * t + a3);
        return glm::vec3(c.x + std::cos(t) * rx * w * scale, 0.0f, c.z + std::sin(t) * rz * w * scale);
    };
    const int saved = mb.texture;
    const glm::vec3 dry = kRawConcrete * 0.5f, wet = kRawConcrete * 0.2f;
    auto vert = [&](glm::vec3 p, float y, const glm::vec3& col, int layer) {
        p.y = y;
        return mb.vertex(redline::Vertex{p, {0, 1, 0}, col, float(Material::Plain), {p.x, p.z}, float(layer)});
    };
    // The wet margin, on the floor's own concrete: three rings, darkest inside.
    const int conc = surfaces().concrete;
    const float rings[4] = {0.82f, 1.0f, 1.14f, 1.32f};
    const glm::vec3 ringCol[4] = {wet * 0.9f, wet, glm::mix(wet, dry, 0.55f), dry};
    for (int ring = 0; ring < 3; ++ring)
        for (int k = 0; k < seg; ++k) {
            const float y = c.y + 0.001f;
            const uint32_t i0 = vert(edge(k, rings[ring]), y, ringCol[ring], conc), i1 = vert(edge(k + 1, rings[ring]), y, ringCol[ring], conc);
            const uint32_t o0 = vert(edge(k, rings[ring + 1]), y, ringCol[ring + 1], conc), o1 = vert(edge(k + 1, rings[ring + 1]), y, ringCol[ring + 1], conc);
            mb.addTriangle(i0, o1, o0);
            mb.addTriangle(i0, i1, o1);
        }
    // The water: a fan, a touch above, dark and smooth.
    const int pol = surfaces().polished >= 0 ? surfaces().polished : conc;
    const glm::vec3 water{0.075f, 0.08f, 0.088f};
    const uint32_t mid = vert(c, c.y + 0.002f, water, pol);
    for (int k = 0; k < seg; ++k) {
        const uint32_t e0 = vert(edge(k, 0.9f), c.y + 0.002f, water * 1.4f, pol), e1 = vert(edge(k + 1, 0.9f), c.y + 0.002f, water * 1.4f, pol);
        mb.addTriangle(mid, e1, e0);
    }
    mb.texture = saved;
}

// Rust bleeding down a wall from a crack or a beam's end: a few soft streaks on a wall facing `n`.
void streaks(MeshBuilder& mb, glm::vec3 top, glm::vec3 n, float width, float length, uint64_t seed)
{
    Random r(seed);
    const glm::vec3 along = glm::normalize(glm::cross(glm::vec3(0, 1, 0), n));
    const int count = 2 + int(width * 1.2f);
    for (int k = 0; k < count; ++k) {
        const float w = r.range(0.35f, 0.9f), len = length * r.range(0.5f, 1.0f);
        const glm::vec3 a = top + along * (r.range(-0.5f, 0.5f) * width) - glm::vec3(0, len * 0.5f, 0);
        decal(mb, a, n, {0, 1, 0}, {w, len}, kRustCell, glm::vec3(r.range(0.8f, 1.1f)), 0.008f + 0.0007f * float(k));
    }
}

// Spray paint, by hand: every writer's letters lean, stretch and drift off level their own way; the
// line swells where the can slowed and thins where it sped up; the outline (when there is one) was
// a second, quicker pass that never sits evenly round the fill; overspray mists the edges; paint
// runs where it pooled. `rough` scales how sloppy the hand is (1 = a practised tagger).
void spray(MeshBuilder& mb, glm::vec3 centre, glm::vec3 normal, const std::string& text, float height, const glm::vec3& fill,
           const glm::vec3& outline, redline::neon::Lettering style = redline::neon::Lettering::Script, float rough = 1.0f)
{
    float width = 0.0f;
    const auto lines = redline::neon::strokeText(text, style, height, &width);
    const glm::vec3 up{0, 1, 0};
    const glm::vec3 along = glm::normalize(glm::cross(up, normal));
    uint64_t h = 1469598103934665603ull;
    for (char ch : text)
        h = (h ^ uint64_t(uint8_t(ch))) * 1099511628211ull;
    Random r(h);
    const float slant = r.range(-0.06f, 0.34f), stretch = r.range(0.85f, 1.2f), drift = r.range(-0.09f, 0.09f);
    const float wobble = height * 0.05f * rough;
    const float core = height * r.range(0.13f, 0.2f), rim = height * r.range(0.04f, 0.07f);
    const float phase = r.range(0.0f, 6.28f);
    const glm::vec3 start = centre - along * (width * stretch * 0.5f);
    auto to = [&](glm::vec2 p, float lift) {
        return start + along * (p.x * stretch + p.y * slant) + up * (p.y + p.x * drift) + normal * lift;
    };
    auto disc = [&](glm::vec2 c, float rad, const glm::vec3& col, float lift) {
        const int seg = 10;
        for (int k = 0; k < seg; ++k) {
            const float a0 = 2.0f * kPi * float(k) / seg, a1 = 2.0f * kPi * float(k + 1) / seg;
            glm::vec3 A = to(c, lift), B = to(c + glm::vec2(std::cos(a0), std::sin(a0)) * rad, lift), C = to(c + glm::vec2(std::cos(a1), std::sin(a1)) * rad, lift);
            if (glm::dot(glm::cross(B - A, C - A), normal) < 0.0f)
                std::swap(B, C);
            mb.triangle(A, B, C, col, Material::Plain);
        }
    };
    auto band = [&](glm::vec2 a, glm::vec2 b, float wa, float wb, const glm::vec3& col, float lift) {
        glm::vec2 d = b - a;
        const float len = glm::length(d);
        if (len < 1e-4f)
            return;
        d /= len;
        const glm::vec2 n(-d.y, d.x);
        faceQuad(mb, to(a - n * wa, lift), to(b - n * wb, lift), to(b + n * wb, lift), to(a + n * wa, lift), normal, col, Material::Plain);
    };
    std::vector<std::vector<glm::vec2>> strokes;
    for (const auto& line : lines) {
        std::vector<glm::vec2> pts;
        const glm::vec2 shift(r.range(-wobble, wobble) * 1.5f, r.range(-wobble, wobble) * 1.5f); // each letter set down a little off
        for (const auto& q : line)
            pts.push_back(glm::vec2(q.x, q.y) + shift + glm::vec2(r.range(-wobble, wobble), r.range(-wobble, wobble)));
        strokes.push_back(pts);
    }
    float travel = 0.0f;
    auto thick = [&](float s) { return 0.7f + 0.3f * std::sin(s * 9.0f / height + phase) + 0.15f * std::sin(s * 23.0f / height); };
    for (int pass = 0; pass < 2; ++pass) {
        const glm::vec3 col = pass == 0 ? outline : fill;
        const float lift = pass == 0 ? 0.005f : 0.007f;
        travel = 0.0f;
        for (const auto& pts : strokes) {
            if (pass == 0 && r.chance(0.12f * rough))
                continue; // the outline pass missed this one
            const glm::vec2 off = pass == 0 ? glm::vec2(r.range(-rim, rim), r.range(-rim, rim)) * 0.8f : glm::vec2(0.0f);
            std::vector<float> wid(pts.size());
            for (size_t i = 0; i < pts.size(); ++i) {
                if (i > 0)
                    travel += glm::length(pts[i] - pts[i - 1]);
                wid[i] = core * 0.5f * thick(travel) + (pass == 0 ? rim * r.range(0.6f, 1.3f) : 0.0f);
            }
            for (size_t i = 0; i < pts.size(); ++i) {
                disc(pts[i] + off, wid[i], col * (pass == 1 ? r.range(0.88f, 1.0f) : 1.0f), lift);
                if (i + 1 < pts.size())
                    band(pts[i] + off, pts[i + 1] + off, wid[i], wid[i + 1], col, lift);
                if (pass == 1 && r.chance(0.12f)) // overspray misting the stroke's edge
                    decal(mb, to(pts[i], 0.0f), normal, up, glm::vec2(core * r.range(2.0f, 3.2f)), kSplash, fill * 0.9f, 0.0045f);
            }
            if (pass == 1 && !pts.empty() && r.chance(0.3f + 0.2f * rough)) { // a run
                glm::vec2 low = pts[0];
                for (const glm::vec2& q : pts)
                    if (q.y < low.y)
                        low = q;
                const float len = height * r.range(0.2f, 0.9f);
                band(low, low - glm::vec2(0.0f, len), core * 0.14f, core * 0.08f, fill * 0.9f, 0.0072f);
                disc(low - glm::vec2(0.0f, len), core * 0.14f, fill * 0.85f, 0.0073f);
            }
        }
    }
}

// An I-beam along z from z0 to z1, its top at `top`.
void iBeam(MeshBuilder& mb, float x, float top, float z0, float z1, float h, float w, const glm::vec3& c)
{
    const float t = 0.02f;
    solid(mb, {x - w * 0.5f, top - t, z0}, {x + w * 0.5f, top, z1}, c);
    solid(mb, {x - 0.012f, top - h + t, z0}, {x + 0.012f, top - t, z1}, c * 0.85f);
    solid(mb, {x - w * 0.5f, top - h, z0}, {x + w * 0.5f, top - h + t, z1}, c);
}

// A curved band (a saddle): the arc of a circle about the z axis through `c`, from angle a0 to a1
// (0 = +x, up = pi/2), between radii r0 and r1, from z0 to z1.
void arcBand(MeshBuilder& mb, glm::vec3 c, float r0, float r1, float z0, float z1, float a0, float a1, const glm::vec3& col)
{
    const int seg = 12;
    for (int k = 0; k < seg; ++k) {
        const float t0 = a0 + (a1 - a0) * float(k) / seg, t1 = a0 + (a1 - a0) * float(k + 1) / seg;
        const glm::vec3 d0{std::cos(t0), std::sin(t0), 0.0f}, d1{std::cos(t1), std::sin(t1), 0.0f};
        const glm::vec3 nm = glm::normalize(d0 + d1);
        auto P = [&](const glm::vec3& d, float rr, float z) { return c + d * rr + glm::vec3(0, 0, z); };
        faceQuad(mb, P(d0, r0, z0), P(d1, r0, z0), P(d1, r0, z1), P(d0, r0, z1), -nm, col, Material::Plain);   // the inside, where it bears
        faceQuad(mb, P(d0, r1, z0), P(d1, r1, z0), P(d1, r1, z1), P(d0, r1, z1), nm, col * 0.8f, Material::Plain); // the outside
        faceQuad(mb, P(d0, r0, z0), P(d1, r0, z0), P(d1, r1, z0), P(d0, r1, z0), {0, 0, -1}, col * 0.9f, Material::Plain);
        faceQuad(mb, P(d0, r0, z1), P(d1, r0, z1), P(d1, r1, z1), P(d0, r1, z1), {0, 0, 1}, col * 0.9f, Material::Plain);
    }
}

// A launching-handling rail section where a missile lay in store: an I-beam 5 m long on two braced
// stands bolted to the floor rails, three padded saddles on it, rust through the olive paint, the
// rubber pads perished. `tipped`: knocked off its stands onto its side.
void cradle(MeshBuilder& mb, glm::vec3 c, bool tipped, uint64_t seed)
{
    using namespace kb;
    Random r(seed);
    const glm::vec3 paint = glm::mix(kOldPaint, kRust, r.range(0.3f, 0.7f)) * 0.9f;
    const size_t first = mb.vertexCount();
    const int saved = mb.texture;
    mb.texture = surfaces().metal;
    iBeam(mb, 0.0f, 0.78f, -2.5f, 2.5f, 0.22f, 0.28f, paint);
    for (float z : {-1.7f, 1.7f}) { // the stands: base plate, two raked legs, a cross tie, a head plate
        solid(mb, {-0.5f, 0.0f, z - 0.16f}, {0.5f, 0.025f, z + 0.16f}, paint * 0.8f);
        for (float x : {-1.0f, 1.0f}) {
            solid(mb, {x * 0.42f - 0.03f, 0.025f, z - 0.03f}, {x * 0.42f + 0.03f, 0.1f, z + 0.03f}, paint * 0.7f);
            cylinderAlong(mb, {x * 0.4f, 0.03f, z}, {x * 0.07f, 0.55f, z}, 0.032f, paint * 0.85f, Material::Plain, 6);
        }
        solid(mb, {-0.27f, 0.28f, z - 0.02f}, {0.27f, 0.33f, z + 0.02f}, paint * 0.8f);
        solid(mb, {-0.14f, 0.54f, z - 0.12f}, {0.14f, 0.56f, z + 0.12f}, paint * 0.75f);
        mb.texture = -1;
        for (float bx2 : {-0.44f, 0.44f}) // the anchor bolts and nuts
            for (float bz : {-0.11f, 0.11f})
                mb.cylinder({bx2, 0.025f, z + bz}, 0.022f, 0.035f, kRust * 0.6f, Material::Plain, 6);
        mb.texture = surfaces().metal;
    }
    for (float z : {-1.9f, 0.0f, 1.9f}) { // the saddles, and their pads gone hard and cracked
        arcBand(mb, {0.0f, 1.04f, 0.0f}, 0.23f, 0.27f, z - 0.09f, z + 0.09f, kPi * 1.18f, kPi * 1.82f, paint * 0.95f);
        solid(mb, {-0.12f, 0.78f, z - 0.06f}, {0.12f, 0.8f, z + 0.06f}, paint * 0.8f);
        mb.texture = -1;
        arcBand(mb, {0.0f, 1.04f, 0.0f}, 0.215f, 0.23f, z - 0.08f, z + 0.08f, kPi * 1.25f, kPi * 1.75f, glm::vec3(0.03f, 0.03f, 0.03f));
        for (float x : {-0.16f, 0.16f})
            cylinderAlong(mb, {x, 0.83f, z - 0.095f}, {x, 0.83f, z - 0.11f}, 0.012f, kRust * 0.5f, Material::Plain, 6); // bolt heads
        mb.texture = surfaces().metal;
    }
    mb.texture = -1;
    for (float z = -2.3f; z < 2.4f; z += 0.5f) // a row of rivets along the top flange
        for (float x : {-0.11f, 0.11f})
            mb.cylinder({x, 0.78f, z}, 0.008f, 0.006f, kRust * 0.55f, Material::Plain, 5);
    glm::mat3 R(1.0f);
    if (tipped) {
        const float a = 1.45f;
        R = glm::mat3(glm::vec3(std::cos(a), std::sin(a), 0), glm::vec3(-std::sin(a), std::cos(a), 0), glm::vec3(0, 0, 1));
        R = glm::mat3(glm::vec3(std::cos(0.3f), 0, -std::sin(0.3f)), glm::vec3(0, 1, 0), glm::vec3(std::sin(0.3f), 0, std::cos(0.3f))) * R;
    }
    mb.texture = saved;
    mb.transformFrom(first, R, c + (tipped ? glm::vec3(0.0f, 0.62f, 0.0f) : glm::vec3(0.0f)));
}

// A steel locker, standing or fallen on its face.
void locker(MeshBuilder& mb, glm::vec3 foot, glm::vec3 facing, bool fallen, uint64_t seed)
{
    Random r(seed);
    const size_t first = mb.vertexCount();
    const glm::vec3 c = glm::mix(kb::kOldPaint, kb::kRust, r.range(0.1f, 0.5f));
    solid(mb, {-0.22f, 0.0f, -0.25f}, {0.22f, 1.8f, 0.25f}, c);
    solid(mb, {-0.2f, 0.06f, 0.25f}, {0.2f, 1.76f, 0.27f}, c * 0.9f); // the door
    for (float y : {1.6f, 1.55f, 1.5f})
        solid(mb, {-0.12f, y, 0.27f}, {0.12f, y + 0.015f, 0.272f}, c * 0.4f); // vents
    solid(mb, {0.14f, 0.9f, 0.27f}, {0.17f, 1.02f, 0.3f}, kSteel * 0.6f);
    glm::mat3 R = facingTurn(facing);
    glm::vec3 at = foot;
    if (fallen) {
        const glm::mat3 down(glm::vec3(1, 0, 0), glm::vec3(0, 0, -1), glm::vec3(0, 1, 0)); // onto its back
        R = R * down;
        at += glm::vec3(0, 0.25f, 0);
    }
    mb.transformFrom(first, R, at);
}

// A bunk frame with its springs gone: two tiers of steel tube.
void bunkFrame(MeshBuilder& mb, glm::vec3 lo, glm::vec3 along, const glm::vec3& c)
{
    const glm::vec3 across = glm::normalize(glm::cross(glm::vec3(0, 1, 0), along));
    const float L = 1.95f, W = 0.85f;
    for (float a : {0.0f, L})
        for (float b : {0.0f, W})
            cylinderAlong(mb, lo + along * a + across * b, lo + along * a + across * b + glm::vec3(0, 1.6f, 0), 0.02f, c, Material::Plain, 8);
    for (float y : {0.4f, 1.3f}) {
        for (float b : {0.0f, W})
            cylinderAlong(mb, lo + across * b + glm::vec3(0, y, 0), lo + along * L + across * b + glm::vec3(0, y, 0), 0.018f, c, Material::Plain, 8);
        for (float a : {0.0f, L})
            cylinderAlong(mb, lo + along * a + glm::vec3(0, y, 0), lo + along * a + across * W + glm::vec3(0, y, 0), 0.018f, c, Material::Plain, 8);
        for (float a = 0.25f; a < L; a += 0.25f) // a few straps left of the spring
            if (int(a * 8.0f) % 3 != 1)
                cylinderAlong(mb, lo + along * a + glm::vec3(0, y, 0), lo + along * a + across * W + glm::vec3(0, y - 0.04f, 0), 0.004f, c * 0.8f,
                              Material::Plain, 3);
    }
}

// The explorers' battery lantern: a squat plastic body, a frosted globe round the bulb (the bulb is
// the lamp's own glow), a wire bail.
void campLantern(MeshBuilder& mb, glm::vec3 foot, const glm::vec3& body)
{
    mb.loft({{foot, 0.065f, 0.065f, body}, {foot + glm::vec3(0, 0.07f, 0), 0.06f, 0.06f, body}, {foot + glm::vec3(0, 0.075f, 0), 0.045f, 0.045f, body * 0.8f}},
            {1, 0, 0}, {0, 0, -1}, 20, Material::Plain, true, true);
    mb.loft({{foot + glm::vec3(0, 0.075f, 0), 0.042f, 0.042f, {1.6f, 1.45f, 1.2f}}, {foot + glm::vec3(0, 0.15f, 0), 0.046f, 0.046f, {1.6f, 1.45f, 1.2f}},
             {foot + glm::vec3(0, 0.2f, 0), 0.03f, 0.03f, {1.5f, 1.35f, 1.1f}}},
            {1, 0, 0}, {0, 0, -1}, 20, Material::Emissive, false, false);
    mb.cylinder(foot + glm::vec3(0, 0.2f, 0), 0.05f, 0.02f, body, Material::Plain, 20);
    cylinderAlong(mb, foot + glm::vec3(-0.05f, 0.22f, 0), foot + glm::vec3(0, 0.29f, 0), 0.004f, kSteel, Material::Plain, 4);
    cylinderAlong(mb, foot + glm::vec3(0, 0.29f, 0), foot + glm::vec3(0.05f, 0.22f, 0), 0.004f, kSteel, Material::Plain, 4);
}

// Ground height under a local point (local y).
float groundLocal(const World& w, const Site& s, glm::vec3 local)
{
    const glm::vec3 p = s.toWorld({local.x, 0.0f, local.z});
    return groundAt(w, {p.x, p.z}) - s.origin.y;
}

Site makeBattery(const World& w, glm::vec3 origin, int turn)
{
    using namespace kb;
    (void)w;
    Site s;
    s.kind = SiteKind::Battery;
    s.id = 0xBA77E5ull;
    s.name = "the Kestrel Point battery";
    s.origin = origin;
    s.turn = turn;
    s.floor = F;
    s.paved = true; // (its floors and treads lie flat below the street: keep them solid, as the city's cellars)
    s.rooms.push_back({bx(-kIn, 0.0f, kInZ0, kIn, 2.5f, kInZ1), "the headhouse"});                 // 0
    s.rooms.push_back({bx(-kIn, F, kInZ0, kIn, 0.0f, kInZ1), "the crew stair"});                    // 1
    s.rooms.push_back({bx(-1.6f, F, kHallZ1, -0.3f, F + 2.4f, kInZ0), "the passage"});              // 2
    s.rooms.push_back({bx(-kHallX, F, kHallZ0, kHallX, F + kHallH, kHallZ1), "the magazine"});      // 3
    s.rooms.push_back({bx(kElevX0, F + kHallH, kElevA0, kElevX1, 0.0f, kElevA1), "the elevator shaft"}); // 4
    s.rooms.push_back({bx(kElevX0, F + kHallH, kElevB0, kElevX1, 0.0f, kElevB1), "the second elevator"}); // 5
    s.rooms.push_back({bx(kRoomX0, F, -14.0f, kRoomX1, F + 2.6f, -6.0f), "the ready room"});         // 6
    s.rooms.push_back({bx(kRoomX0, F, -28.0f, kRoomX1, F + 2.8f, -17.0f), "the pump room"});         // 7

    // The ground opened for the headhouse, the apron and its two elevator pits.
    s.cuts.push_back(bx(-kHouseX, 0, 0.0f, kHouseX, 0, kHouseZ1));
    s.cuts.push_back(bx(-kApronX, 0, kApronZ0, kApronX, 0, kApronZ1));

    // The headhouse door: steel, rust through the paint, still swings.
    Door top;
    top.kind = DoorKind::Hinged;
    top.hinge = {-0.5f, 0.0f, 0.0f};
    top.across = {1.0f, 0.0f, 0.0f};
    top.up = {0.0f, 2.1f, 0.0f};
    top.inward = {0.0f, 0.0f, 1.0f};
    top.thickness = 0.06f;
    top.openAngle = 1.6f; // out onto the apron
    top.speed = 0.9f;
    top.handle = {0.3f, 0.0f, -0.15f};
    top.colour = glm::mix(kOldPaint, kRust, 0.55f);
    top.startsOpen = true; // the kids left it open
    s.doors.push_back(top);

    // Light: the day down the jammed elevator; the explorers' lanterns by the stair and in the
    // ready room. Nothing else has worked since 1974.
    Lamp day;
    day.kind = LightKind::Daylight;
    day.radius = 15.0f;
    day.room = 4;
    for (float z = kElevA0 + 0.5f; z < kElevA1 - 0.3f; z += 0.55f) { // a slab of light the shape of the open half: a row along it
        day.at = {(kElevX0 + kElevMid) * 0.5f, F + kHallH + 2.2f, z};
        s.lamps.push_back(day);
    }
    Lamp camp;
    camp.kind = LightKind::Bulb;
    camp.radius = 5.5f;
    camp.room = 3;
    camp.at = {-5.65f, F + 0.62f + 0.14f, -5.9f};
    s.lamps.push_back(camp);
    // Their work lamp on its tripod, aimed down the hall: the one real light in the place.
    Lamp work;
    work.kind = LightKind::Bulb;
    work.at = {-2.2f, F + 1.62f, -8.2f};
    work.radius = 30.0f;
    work.room = 3;
    work.shaded = true;
    s.lamps.push_back(work);
    // A trail of their lanterns down the stair: on the half landing and at the foot.
    camp.radius = 4.0f;
    camp.room = 1;
    camp.at = {1.25f, kMid + 0.14f, 7.25f};
    s.lamps.push_back(camp);
    camp.room = 2;
    camp.at = {-1.35f, F + 0.14f, -0.6f};
    s.lamps.push_back(camp);
    camp.room = 7; // one left on the diesel, nearly flat
    camp.radius = 4.5f;
    camp.at = {-12.0f, F + 1.1f + 0.14f, -18.7f};
    s.lamps.push_back(camp);
    camp.room = 6;
    camp.at = {-11.9f, F + 0.75f + 0.14f, -10.6f};
    s.lamps.push_back(camp);
    // Whatever the kids missed: an ammunition can in the pump room's sump pit, a roll of old notes in it.
    s.loot.push_back({"strap_20", {-12.6f, F + 0.18f, -26.9f}, 0.3f});
    finishSite(s);
    return s;
}

// The battery's place: a stretch of the lakefront park, off the beach and the parkway, flat enough
// for the apron, high enough to dig seven metres into.
struct Spot {
    bool found = false;
    glm::vec3 origin{0.0f};
    int turn = 0;
};

Spot findBattery(const World& w)
{
    Spot out;
    if (w.springfield() || w.settings().town != Town::ShyTown || (w.settings().year != 0 && w.settings().year < 1958))
        return out;
    const int n = w.settings().chunksPerSide * w.settings().blocksPerChunk;
    const bool dump = std::getenv("UG_BATTERY_DUMP") != nullptr;
    // South along the lakefront from downtown, past the harbour: the nearest fit to the mark.
    const glm::vec2 target{1250.0f, -2250.0f};
    float best = 1e30f;
    for (int bz = 1; bz < n - 1; ++bz)
        for (int bxk = 1; bxk < n - 1; ++bxk) {
            if (w.blockKind(bxk, bz) != BlockKind::Shore)
                continue;
            const BlockPlan plan = w.planBlock(bxk, bz);
            const glm::vec2 mid{(plan.x0 + plan.x1) * 0.5f, (plan.z0 + plan.z1) * 0.5f};
            const float d = glm::length(mid - target);
            if (d > best)
                continue;
            for (int turn = 0; turn < 4; ++turn)
                for (float ox : {-12.0f, 0.0f, 12.0f})
                    for (float oz : {-12.0f, 0.0f, 12.0f}) {
                        Site probe;
                        probe.turn = turn;
                        const glm::vec2 at = mid + glm::vec2(ox, oz);
                        probe.origin = {at.x, groundAt(w, at), at.y};
                        if (probe.origin.y < -0.15f) // (the park lies at street level; not on the sand)
                            continue;
                        bool ok = true;
                        // Everything from the fence in: off the beach and the parkway, level within 0.35 m.
                        for (float x = -kb::kFenceX; x <= kb::kFenceX + 0.01f && ok; x += 2.5f)
                            for (float z = kb::kFenceZ0; z <= kb::kFenceZ1 + 0.01f && ok; z += 2.5f) {
                                const glm::vec3 p = probe.toWorld({x, 0.0f, z});
                                const glm::vec2 q{p.x, p.z};
                                if (w.blockKind(w.blockX(q.x), w.blockZ(q.y)) != BlockKind::Shore || w.island().shoreDistance(q) < 30.0f ||
                                    w.roads().onCorridor(q, 6.0f) || std::abs(groundAt(w, q) - probe.origin.y) > 0.35f)
                                    ok = false;
                            }
                        if (!ok)
                            continue;
                        if (dump)
                            std::printf("    battery fits at %.1f %.1f %.1f turn %d (%.0f m from the mark)\n", double(probe.origin.x),
                                        double(probe.origin.y), double(probe.origin.z), turn, double(d));
                        if (d < best) {
                            best = d;
                            out.found = true;
                            out.origin = probe.origin;
                            out.turn = turn;
                        }
                    }
        }
    return out;
}

} // namespace

std::vector<Site> makeBatterySites(const World& w)
{
    std::vector<Site> out;
    const Spot spot = findBattery(w);
    if (spot.found)
        out.push_back(makeBattery(w, spot.origin, spot.turn));
    return out;
}

void buildBattery(MeshBuilder& mb, const World& w, const Site& s, bool far)
{
    using namespace kb;
    const Surfaces& sf = surfaces();
    Random r(s.id);
    auto g = [&](float x, float z) { return groundLocal(w, s, {x, 0.0f, z}); };

    // ---- On top ----------------------------------------------------------------------------------
    // The apron: slabs poured in bays, cracked and heaved, moss in the joints, a skirt down into the
    // grass round its edge.
    {
        const float y = 0.12f; // (above 0.1: lower, a flat Plain face would be taken for road paint and not walked on)
        mb.texture = sf.concrete;
        for (float z = kApronZ0; z < kApronZ1 - 0.01f; z += 4.0f)
            for (float x = -kApronX; x < kApronX - 0.01f; x += 4.75f) {
                const float z1 = std::min(z + 4.0f, kApronZ1), x1 = std::min(x + 4.75f, kApronX);
                // (Leave the elevator pits.)
                std::vector<glm::vec4> holes{{kElevX0, kElevA0, kElevX1, kElevA1}, {kElevX0, kElevB0, kElevX1, kElevB1}};
                auto inHole = [&](float px, float pz) {
                    for (const glm::vec4& h : holes)
                        if (px > h.x - 0.01f && px < h.z + 0.01f && pz > h.y - 0.01f && pz < h.w + 0.01f)
                            return true;
                    return false;
                };
                const float tilt = r.range(-0.03f, 0.03f), shade = r.range(0.66f, 0.82f);
                // Cut each bay round the pits on a 0.4 m grid (the pits' edges fall on it).
                for (float zz = z; zz < z1 - 0.01f; zz += 0.4f)
                    for (float xx = x; xx < x1 - 0.01f; xx += 0.4f) {
                        const float xe = std::min(xx + 0.4f, x1), ze = std::min(zz + 0.4f, z1);
                        if (inHole((xx + xe) * 0.5f, (zz + ze) * 0.5f))
                            continue;
                        const float h0 = y + tilt * (xx - x) * 0.2f, h1 = y + tilt * (xe - x) * 0.2f;
                        faceQuad(mb, {xx, h0, zz}, {xe, h1, zz}, {xe, h1, ze}, {xx, h0, ze}, {0, 1, 0}, kRawConcrete * shade, Material::Plain);
                    }
            }
        mb.texture = -1;
        // The joints between bays: sawn grooves gone dark, moss and grass along them, worst where the
        // slab holds the wet (the low end, by the fence).
        mb.texture = sf.concrete;
        for (float z = kApronZ0 + 4.0f; z < kApronZ1 - 0.1f; z += 4.0f)
            faceQuad(mb, {-kApronX, y + 0.002f, z - 0.025f}, {kApronX, y + 0.002f, z - 0.025f}, {kApronX, y + 0.002f, z + 0.025f},
                     {-kApronX, y + 0.002f, z + 0.025f}, {0, 1, 0}, kRawConcrete * 0.22f, Material::Plain);
        for (float x = -kApronX + 4.75f; x < kApronX - 0.1f; x += 4.75f)
            faceQuad(mb, {x - 0.025f, y + 0.002f, kApronZ0}, {x + 0.025f, y + 0.002f, kApronZ0}, {x + 0.025f, y + 0.002f, kApronZ1},
                     {x - 0.025f, y + 0.002f, kApronZ1}, {0, 1, 0}, kRawConcrete * 0.22f, Material::Plain);
        mb.texture = -1;
        auto onApron = [&](float px, float pz) {
            return !((px > kElevX0 - 0.3f && px < kElevX1 + 0.3f && ((pz > kElevA0 - 0.3f && pz < kElevA1 + 0.3f) || (pz > kElevB0 - 0.3f && pz < kElevB1 + 0.3f))) ||
                     (std::abs(px) < kHouseX + 0.2f && pz > -0.2f));
        };
        // Moss in the joints: thin green lines hugging each side of a groove, thicker where the slab
        // stays wet, broken where feet and tyres wear it off (the HAER photos of IL-116: growth lives
        // in the cracks and joints, the slab between stays bare).
        const glm::vec3 green{0.20f, 0.42f, 0.07f}, dryGreen{0.30f, 0.40f, 0.12f};
        auto clipLines = [&](const std::vector<glm::vec2>& in, std::vector<std::vector<glm::vec2>>& out) {
            std::vector<glm::vec2> cur;
            for (const glm::vec2& q : in) {
                if (onApron(q.x, q.y) && std::abs(q.x) < kApronX - 0.05f && q.y > kApronZ0 + 0.05f && q.y < kApronZ1 - 0.05f)
                    cur.push_back(q);
                else {
                    if (cur.size() > 1)
                        out.push_back(cur);
                    cur.clear();
                }
            }
            if (cur.size() > 1)
                out.push_back(cur);
        };
        for (float z = kApronZ0 + 4.0f; z < kApronZ1 - 0.1f; z += 4.0f)
            for (float side : {-1.0f, 1.0f}) {
                std::vector<glm::vec2> line;
                for (float x = -kApronX; x <= kApronX; x += 0.3f)
                    line.push_back({x, z + side * 0.034f});
                std::vector<std::vector<glm::vec2>> parts;
                clipLines(line, parts);
                for (const auto& pl : parts)
                    groundLine(mb, pl, y + 0.004f, 0.012f, z < -12.0f ? 0.1f : 0.07f, r.chance(0.5f) ? green : dryGreen, 0.35f, r);
            }
        for (float x = -kApronX + 4.75f; x < kApronX - 0.1f; x += 4.75f)
            for (float side : {-1.0f, 1.0f}) {
                std::vector<glm::vec2> line;
                for (float z = kApronZ0; z <= kApronZ1; z += 0.3f)
                    line.push_back({x + side * 0.034f, z});
                std::vector<std::vector<glm::vec2>> parts;
                clipLines(line, parts);
                for (const auto& pl : parts)
                    groundLine(mb, pl, y + 0.004f, 0.012f, 0.08f, r.chance(0.5f) ? green : dryGreen, 0.35f, r);
            }
        // Cracks that branch across the bays, dark, with a thread of moss and weeds growing in them.
        {
            std::vector<std::vector<glm::vec2>> cracks;
            for (int k = 0; k < 22; ++k)
                crackWalk(cracks, {r.range(-kApronX + 0.5f, kApronX - 0.5f), r.range(kApronZ0 + 0.5f, kApronZ1 - 0.5f)}, r.range(0.0f, 6.28f),
                          r.range(1.5f, 4.5f), r);
            for (const auto& c : cracks) {
                std::vector<std::vector<glm::vec2>> parts;
                clipLines(c, parts);
                for (const auto& pl : parts) {
                    groundLine(mb, pl, y + 0.003f, 0.012f, 0.03f, kRawConcrete * 0.14f, 0.0f, r);
                    if (r.chance(0.7f))
                        groundLine(mb, pl, y + 0.0045f, 0.0f, 0.065f, r.chance(0.6f) ? green : dryGreen, 0.55f, r);
                }
            }
        }
        // Where the rain stands: big soft dark stains in the slab's hollows, tide rings round them.
        for (int k = 0; k < 14; ++k) {
            const glm::vec3 p{r.range(-kApronX + 1.5f, kApronX - 1.5f), y, r.range(kApronZ0 + 1.5f, kApronZ1 - 1.5f)};
            if (onApron(p.x, p.z))
                decal(mb, p, {0, 1, 0}, levelDir(r), glm::vec2(r.range(2.0f, 4.0f)), k % 2 ? kTideRing : kSpill, glm::vec3(0.5f, 0.5f, 0.45f), 0.0075f);
        }
        // Cracks (single and crazed), patches of moss and lichen, old oil where the trucks stood.
        for (int k = 0; k < 60; ++k) {
            const glm::vec3 p{r.range(-kApronX + 0.6f, kApronX - 0.6f), y, r.range(kApronZ0 + 0.6f, kApronZ1 - 0.6f)};
            if (!onApron(p.x, p.z))
                continue;
            const int kind = k % 4;
            if (kind == 0 || kind == 1)
                decal(mb, p, {0, 1, 0}, levelDir(r), glm::vec2(r.range(1.2f, 2.6f)), kind == 0 ? kCrackCell : kAlligator, glm::vec3(0.9f), 0.009f);
            else if (kind == 2)
                continue;
            else
                decal(mb, p, {0, 1, 0}, levelDir(r), glm::vec2(r.range(0.6f, 1.6f)), kOil, glm::vec3(0.9f), 0.011f);
        }
        // The skirt: the slab's edge, down to the grass.
        auto skirt = [&](glm::vec3 a, glm::vec3 b, glm::vec3 n) {
            mb.texture = sf.concrete;
            faceQuad(mb, a + glm::vec3(0, y, 0), b + glm::vec3(0, y, 0), b + glm::vec3(0, g(b.x, b.z) - 0.4f, 0), a + glm::vec3(0, g(a.x, a.z) - 0.4f, 0), n,
                     kRawConcrete * 0.6f, Material::Plain);
            mb.texture = -1;
        };
        for (float x = -kApronX; x < kApronX - 0.01f; x += 2.0f) {
            skirt({x + 2.0f, 0, kApronZ0}, {x, 0, kApronZ0}, {0, 0, -1});
            skirt({x, 0, kApronZ1}, {x + 2.0f, 0, kApronZ1}, {0, 0, 1});
        }
        for (float z = kApronZ0; z < kApronZ1 - 0.01f; z += 2.0f) {
            const float z1 = std::min(z + 2.0f, kApronZ1);
            skirt({-kApronX, 0, z}, {-kApronX, 0, z1}, {-1, 0, 0});
            skirt({kApronX, 0, z1}, {kApronX, 0, z}, {1, 0, 0});
        }
        // The elevator pits' steel frames, and the doors: two leaves each, hinged along the long sides.
        // Elevator 1's west leaf stuck half open (its ram seized), the day falling down past it.
        for (const glm::vec2& e : {glm::vec2(kElevA0, kElevA1), glm::vec2(kElevB0, kElevB1)}) {
            for (float x : {kElevX0 - 0.15f, kElevX1})
                S(mb, x, -0.25f, e.x - 0.15f, x + 0.15f, y + 0.02f, e.y + 0.15f, kRust * 0.8f);
            for (float z : {e.x - 0.15f, e.y})
                S(mb, kElevX0, -0.25f, z, kElevX1, y + 0.02f, z + 0.15f, kRust * 0.8f);
        }
        auto leaf = [&](float hingeX, float dir, float z0, float z1, float angle) {
            // A plate 1.6 m across, 0.12 thick, ribbed underneath, painted once, rusted since. Built
            // out from its hinge along `dir` (+x or -x), then turned up about the hinge line (along z).
            const size_t first = mb.vertexCount();
            const float W = kElevMid - kElevX0;
            const float xa = dir > 0.0f ? 0.0f : -W, xb = dir > 0.0f ? W : 0.0f;
            mb.texture = sf.metal;
            solid(mb, {xa, -0.12f, z0}, {xb, 0.0f, z1}, glm::mix(kOldPaint, kRust, 0.6f));
            mb.texture = -1;
            for (float z = z0 + 0.6f; z < z1 - 0.3f; z += 1.2f)
                solid(mb, {xa + 0.05f, -0.3f, z - 0.05f}, {xb - 0.05f, -0.12f, z + 0.05f}, kRust * 0.6f);
            for (float z = z0 + 0.4f; z < z1; z += 0.8f) // the tread pattern's raised bars, worn
                solid(mb, {xa + 0.1f, 0.0f, z - 0.02f}, {xb - 0.1f, 0.012f, z + 0.02f}, kRust * 0.9f);
            const float a = angle * dir, c = std::cos(a), sn = std::sin(a);
            const glm::mat3 R(glm::vec3(c, sn, 0.0f), glm::vec3(-sn, c, 0.0f), glm::vec3(0, 0, 1));
            mb.transformFrom(first, R, {hingeX, y + 0.02f, 0.0f});
        };
        leaf(kElevX0, 1.0f, kElevA0, kElevA1, 1.15f); // jammed open (about 66 degrees)
        leaf(kElevX1, -1.0f, kElevA0, kElevA1, 0.0f);
        leaf(kElevX0, 1.0f, kElevB0, kElevB1, 0.0f);
        leaf(kElevX1, -1.0f, kElevB0, kElevB1, 0.0f);
        // The seized ram under the open leaf, and rust run down from its hinge pins.
        cylinderAlong(mb, {kElevX0 + 0.2f, -1.6f, (kElevA0 + kElevA1) * 0.5f}, {kElevX0 + 0.55f, y + 0.5f, (kElevA0 + kElevA1) * 0.5f}, 0.06f, kRust * 0.7f,
                      Material::Plain, 10);
        // A pipe guard rail round the open pit, put up after the battery closed: one run bent down where
        // something backed into it, one length missing altogether (it's how the kids get a look down).
        {
            const float gx0 = kElevX0 - 0.75f, gx1 = kElevX1 + 0.75f, gz0 = kElevA0 - 0.75f, gz1 = kElevA1 + 0.75f;
            std::vector<glm::vec3> posts;
            auto run = [&](glm::vec3 a, glm::vec3 b) {
                const int n = std::max(1, int(std::round(glm::length(b - a) / 1.6f)));
                for (int k = 0; k < n; ++k)
                    posts.push_back(a + (b - a) * (float(k) / float(n)));
            };
            run({gx0, y, gz0}, {gx1, y, gz0});
            run({gx1, y, gz0}, {gx1, y, gz1});
            run({gx1, y, gz1}, {gx0, y, gz1});
            run({gx0, y, gz1}, {gx0, y, gz0});
            const glm::vec3 yellow{0.50f, 0.40f, 0.08f};
            std::vector<glm::vec3> tops(posts.size());
            for (size_t k = 0; k < posts.size(); ++k) {
                glm::vec3 t = posts[k] + glm::vec3(0, 1.07f, 0);
                const bool bent = k == posts.size() / 2 || k == posts.size() / 2 + 1; // the east run's middle
                if (bent)
                    t = posts[k] + glm::vec3(0.55f, 0.62f, 0.0f); // pushed over outward
                tops[k] = t;
                const glm::vec3 col = glm::mix(yellow, kRust, r.range(0.3f, 0.7f));
                if (k == 1) // the missing length's posts: snapped stubs
                    cylinderAlong(mb, posts[k], posts[k] + glm::vec3(0.03f, 0.18f, 0.0f), 0.026f, kRust * 0.7f, Material::Plain, 8);
                else
                    cylinderAlong(mb, posts[k], t, 0.026f, col, Material::Plain, 8);
                mb.cylinder(posts[k], 0.06f, 0.015f, kRust * 0.6f, Material::Plain, 8); // its base plate
            }
            for (size_t k = 0; k < posts.size(); ++k) {
                const size_t m = (k + 1) % posts.size();
                if (k == 0 || k == 1)
                    continue; // the gap
                const glm::vec3 col = glm::mix(yellow, kRust, 0.45f);
                const glm::vec3 midA = posts[k] + (tops[k] - posts[k]) * 0.52f, midB = posts[m] + (tops[m] - posts[m]) * 0.52f;
                const glm::vec3 sag = glm::vec3(0, -0.05f, 0);
                cylinderAlong(mb, tops[k], (tops[k] + tops[m]) * 0.5f + sag, 0.022f, col, Material::Plain, 8);
                cylinderAlong(mb, (tops[k] + tops[m]) * 0.5f + sag, tops[m], 0.022f, col, Material::Plain, 8);
                cylinderAlong(mb, midA, midB, 0.018f, col * 0.9f, Material::Plain, 8);
            }
            // The missing length lying in the grass by the fence, and a hand-lettered warning on the next run.
            cylinderAlong(mb, {gx1 + 1.6f, y + 0.03f, gz0 - 1.2f}, {gx1 + 3.1f, y + 0.03f, gz0 - 0.6f}, 0.022f, glm::mix(yellow, kRust, 0.6f), Material::Plain, 8);
        }
        // A keep-off line beside each pit, half worn away.
        for (const glm::vec2& e : {glm::vec2(kElevA0, kElevA1), glm::vec2(kElevB0, kElevB1)})
            for (float z = e.x - 0.9f; z < e.y + 0.9f; z += 0.6f)
                if (r.chance(0.7f))
                    faceQuad(mb, {kElevX0 - 0.95f, y + 0.005f, z}, {kElevX0 - 0.85f, y + 0.005f, z}, {kElevX0 - 0.85f, y + 0.005f, z + 0.35f},
                             {kElevX0 - 0.95f, y + 0.005f, z + 0.35f}, {0, 1, 0}, glm::vec3(0.62f, 0.56f, 0.24f) * r.range(0.5f, 0.9f), Material::Plain);
    }
    // The headhouse: poured concrete, a flat roof, a vent hood, the steel door.
    {
        mb.texture = sf.concreteWall;
        const glm::vec3 wall = kRawConcrete * 0.7f;
        S(mb, -kHouseX, 0.0f, kHouseZ1 - 0.25f, kHouseX, 2.7f, kHouseZ1, wall);
        S(mb, -kHouseX, 0.0f, 0.0f, -kIn, 2.7f, kHouseZ1, wall);
        S(mb, kIn, 0.0f, 0.0f, kHouseX, 2.7f, kHouseZ1, wall);
        S(mb, -kIn, 0.0f, 0.0f, -0.55f, 2.7f, kInZ0, wall);
        S(mb, 0.55f, 0.0f, 0.0f, kIn, 2.7f, kInZ0, wall);
        S(mb, -0.55f, 2.15f, 0.0f, 0.55f, 2.7f, kInZ0, wall);
        S(mb, -kHouseX - 0.1f, 2.7f, -0.1f, kHouseX + 0.1f, 2.95f, kHouseZ1 + 0.1f, wall * 0.9f); // the roof slab
        // Down to the ground all round (the ground's not quite level).
        for (float x : {-kHouseX, kHouseX - 0.01f})
            S(mb, x, std::min({g(x, 0.0f), g(x, kHouseZ1), 0.0f}) - 0.4f, 0.0f, x + 0.01f, 0.0f, kHouseZ1, wall * 0.8f);
        S(mb, -kHouseX, std::min(g(0.0f, kHouseZ1), 0.0f) - 0.4f, kHouseZ1 - 0.01f, kHouseX, 0.0f, kHouseZ1, wall * 0.8f);
        mb.texture = -1;
        S(mb, -0.8f, 2.95f, 5.2f, 0.4f, 3.5f, 6.4f, kRust * 0.8f); // the vent hood
        S(mb, -0.9f, 3.45f, 5.1f, 0.5f, 3.55f, 6.5f, kRust * 0.65f);
        S(mb, -0.6f, 0.0f, -0.05f, -0.55f, 2.15f, 0.0f, kRust * 0.7f); // the door frame
        S(mb, 0.55f, 0.0f, -0.05f, 0.6f, 2.15f, 0.0f, kRust * 0.7f);
        S(mb, -0.6f, 2.15f, -0.05f, 0.6f, 2.2f, 0.0f, kRust * 0.7f);
        // (No run-off streaks out here: in the sun the plain colour reads as a glossy black.)
        // What's written on it: the army's stencil, and everyone since.
        paint(mb, {-1.25f, 1.55f, -0.002f}, {0, 0, -1}, "RESTRICTED", 0.11f, {0.80f, 0.78f, 0.70f});
        paint(mb, {-1.25f, 1.36f, -0.002f}, {0, 0, -1}, "AREA", 0.11f, {0.80f, 0.78f, 0.70f});
        spray(mb, {1.24f, 1.45f, 0.0f}, {0, 0, -1}, "nobody", 0.3f, {0.62f, 0.06f, 0.05f}, {0.04f, 0.04f, 0.04f});
        spray(mb, {1.26f, 1.08f, 0.0f}, {0, 0, -1}, "home", 0.3f, {0.62f, 0.06f, 0.05f}, {0.04f, 0.04f, 0.04f});
        decal(mb, {-1.2f, 0.75f, 0.0f}, {0, 0, -1}, {0, 1, 0}, {0.9f, 0.9f}, kTagB, glm::vec3(1.0f), 0.004f);
        paint(mb, {-kHouseX - 0.002f, 1.2f, 3.9f}, {-1, 0, 0}, "KESTREL 59-74", 0.2f, {0.82f, 0.82f, 0.86f});
        spray(mb, {kHouseX, 1.1f, 3.9f}, {1, 0, 0}, "J + M", 0.45f, {0.12f, 0.30f, 0.66f}, {0.05f, 0.05f, 0.06f});
        decal(mb, {kHouseX, 0.6f, 6.4f}, {1, 0, 0}, {0, 1, 0}, {1.2f, 1.2f}, kTagA, glm::vec3(1.0f), 0.004f);
    }
    // What's left of the fence: galvanised posts on concrete footings, leaning; chain-link sagging
    // between them under a top rail; arms raked outward with three strands of barbed wire. Two runs cut
    // and peeled back where people get in, a sign on the post beside the first.
    {
        std::vector<glm::vec3> line;
        for (float x = -kFenceX; x < kFenceX; x += 3.0f)
            line.push_back({x, 0.0f, kFenceZ0});
        for (float z = kFenceZ0; z < kFenceZ1; z += 3.0f)
            line.push_back({kFenceX, 0.0f, z});
        for (float x = kFenceX; x > -kFenceX; x -= 3.0f)
            line.push_back({x, 0.0f, kFenceZ1});
        for (float z = kFenceZ1; z > kFenceZ0; z -= 3.0f)
            line.push_back({-kFenceX, 0.0f, z});
        const glm::vec3 galv = kSteel * 0.75f, wire = kSteel * 0.6f;
        std::vector<glm::vec3> feet, tops, arms;
        for (const glm::vec3& p : line) {
            const glm::vec3 foot = p + glm::vec3(0, g(p.x, p.z), 0);
            const glm::vec3 lean{r.range(-0.1f, 0.1f), 0.0f, r.range(-0.1f, 0.1f)};
            const glm::vec3 top = foot + glm::vec3(0, 1.85f, 0) + lean;
            // Outward: away from the middle of the site.
            glm::vec3 out = glm::vec3(p.x, 0.0f, p.z - (kFenceZ0 + kFenceZ1) * 0.5f);
            out = std::abs(out.x) / kFenceX > std::abs(out.z) / ((kFenceZ1 - kFenceZ0) * 0.5f) ? glm::vec3(out.x > 0 ? 1 : -1, 0, 0)
                                                                                                  : glm::vec3(0, 0, out.z > 0 ? 1 : -1);
            const glm::vec3 arm = top + out * 0.32f + glm::vec3(0, 0.32f, 0);
            mb.cylinder(foot - glm::vec3(0, 0.1f, 0), 0.13f, 0.14f, kRawConcrete * 0.55f, Material::Plain, 10);
            cylinderAlong(mb, foot, top + glm::vec3(0, 0.05f, 0), 0.03f, galv, Material::Plain, 8);
            cylinderAlong(mb, top, arm, 0.014f, galv, Material::Plain, 6);
            mb.ellipsoid(top + glm::vec3(0, 0.05f, 0), {0.04f, 0.03f, 0.04f}, galv, Material::Plain, 8, 5); // the cap
            feet.push_back(foot), tops.push_back(top), arms.push_back(arm);
        }
        const size_t n = tops.size();
        for (size_t i = 0; i < n; ++i) {
            const size_t m = (i + 1) % n;
            const bool cut = i % 11 == 3 || i % 11 == 9;
            // Barbed wire: three strands along the arms, sagging; cut runs hang down in a loop.
            for (float f : {0.0f, 0.5f, 1.0f}) {
                const glm::vec3 a = tops[i] + (arms[i] - tops[i]) * f, b = tops[m] + (arms[m] - tops[m]) * f;
                if (cut) {
                    cylinderAlong(mb, a, a + (b - a) * 0.2f - glm::vec3(0, 0.6f + f * 0.3f, 0), 0.0035f, wire, Material::Plain, 3);
                    continue;
                }
                const glm::vec3 mid = (a + b) * 0.5f - glm::vec3(0, 0.06f, 0);
                cylinderAlong(mb, a, mid, 0.0035f, wire, Material::Plain, 3);
                cylinderAlong(mb, mid, b, 0.0035f, wire, Material::Plain, 3);
                for (float t = 0.12f; t < 0.95f; t += 0.13f) { // the barbs
                    const glm::vec3 q = t < 0.5f ? a + (mid - a) * (t * 2.0f) : mid + (b - mid) * (t * 2.0f - 1.0f);
                    cylinderAlong(mb, q - glm::vec3(0.012f, 0.012f, 0.012f), q + glm::vec3(0.012f, 0.012f, 0.012f), 0.002f, wire, Material::Plain, 3);
                }
            }
            if (cut) { // the chain-link peeled back from the left-hand post in a roll
                const glm::vec3 base = feet[i] + (feet[m] - feet[i]) * 0.12f;
                for (float h = 0.1f; h < 1.8f; h += 0.18f)
                    mb.cylinder(base + glm::vec3(0, h - 0.06f, 0), 0.09f + 0.03f * std::sin(h * 9.0f), 0.12f, wire * 0.9f, Material::Plain, 8, false, false);
                continue;
            }
            // The top rail, and the chain-link: two sets of wires on the diagonal, 15 cm apart.
            cylinderAlong(mb, tops[i] - glm::vec3(0, 0.04f, 0), tops[m] - glm::vec3(0, 0.04f, 0), 0.018f, galv, Material::Plain, 6);
            const glm::vec3 a0 = feet[i] + glm::vec3(0, 0.05f, 0), b0 = feet[m] + glm::vec3(0, 0.05f, 0);
            const glm::vec3 a1 = tops[i] - glm::vec3(0, 0.05f, 0), b1 = tops[m] - glm::vec3(0, 0.05f, 0);
            auto at = [&](float u, float v) { // u along 0..1, v up 0..1, the mesh bellied out a little low down
                const glm::vec3 lo = a0 + (b0 - a0) * u, hi = a1 + (b1 - a1) * u;
                return lo + (hi - lo) * v;
            };
            const float L = glm::length(b0 - a0), H = 1.75f, step = 0.15f;
            for (float t = -H; t < L; t += step)
                for (int dir = 0; dir < 2; ++dir) {
                    // Wire from (t, 0) to (t + H, H) (or down), clipped to the panel.
                    float s0 = 0.0f, s1 = H;
                    s0 = std::max(s0, -t);
                    s1 = std::min(s1, L - t);
                    if (s1 <= s0 + 0.01f)
                        continue;
                    const float v0 = dir == 0 ? s0 / H : 1.0f - s0 / H, v1 = dir == 0 ? s1 / H : 1.0f - s1 / H;
                    cylinderAlong(mb, at((t + s0) / L, v0), at((t + s1) / L, v1), 0.0022f, wire, Material::Plain, 3);
                }
        }
        // A sign on the post beside the first cut.
        if (n > 4) {
            const glm::vec3 t = tops[3] - glm::vec3(0, 0.55f, 0);
            S(mb, t.x - 0.35f, t.y - 0.25f, t.z - 0.06f, t.x + 0.35f, t.y + 0.25f, t.z - 0.04f, {0.52f, 0.50f, 0.45f});
            paint(mb, {t.x, t.y + 0.06f, t.z - 0.065f}, {0, 0, -1}, "KEEP OUT", 0.09f, {0.55f, 0.08f, 0.06f});
            paint(mb, {t.x, t.y - 0.1f, t.z - 0.065f}, {0, 0, -1}, "NO TRESPASSING", 0.06f, {0.10f, 0.10f, 0.10f});
            decal(mb, {t.x + 0.1f, t.y - 0.05f, t.z - 0.06f}, {0, 0, -1}, {0, 1, 0}, {0.35f, 0.5f}, kRustCell, glm::vec3(1.0f), 0.004f);
        }
    }
    if (far)
        return;

    // ---- Below -----------------------------------------------------------------------------------
    Paint stair;
    stair.wallLow = kDamp * 0.55f;
    stair.wallHigh = kRawConcrete * 0.62f;
    stair.floor = kRawConcrete * 0.5f;
    stair.ceiling = kRawConcrete * 0.55f;
    stair.dado = 1.1f;
    stair.wallTex = sf.concreteWall;
    stair.floorTex = sf.concrete;
    // The headhouse's inside (its walls are the solids above; this is the floor over the lower flight).
    mb.texture = sf.concrete;
    S(mb, -kIn, -0.25f, kInZ0, kIn, 0.0f, kTopLanding, kRawConcrete * 0.5f);
    S(mb, -kIn, -0.25f, kTopLanding, -0.1f, 0.0f, kInZ1, kRawConcrete * 0.5f);
    mb.texture = -1;
    S(mb, -kIn, 2.45f, kInZ0, kIn, 2.7f, kInZ1, kRawConcrete * 0.45f); // its ceiling
    for (float z = kTopLanding; z < kInZ1; z += 1.6f) // the railing over the upper flight
        cylinderAlong(mb, {-0.05f, 0.0f, z}, {-0.05f, 1.0f, z}, 0.02f, kRust * 0.7f, Material::Plain, 6);
    cylinderAlong(mb, {-0.05f, 1.0f, kTopLanding}, {-0.05f, 1.0f, kInZ1 - 0.05f}, 0.024f, kRust * 0.7f, Material::Plain, 8);
    // The stair shaft and its two flights, a wall between.
    shell(mb, s.rooms[1].box, {bx(-1.5f, F, kInZ0 - 0.1f, -0.4f, F + 2.15f, kInZ0 + 0.1f)}, stair, false, 1u << 3);
    flight(mb, 0.1f, kIn, kTopLanding, 0.0f, 1.0f, kTreads, kRiser, kTread, 0.25f, kRawConcrete * 0.5f, sf.concrete);
    mb.texture = sf.concrete;
    S(mb, -kIn, kMid - 0.25f, kFlightEnd, kIn, kMid, kInZ1, kRawConcrete * 0.5f); // the half landing
    mb.texture = -1;
    flight(mb, -kIn, -0.1f, kFlightEnd, kMid, -1.0f, kTreads, kRiser, kTread, 0.25f, kRawConcrete * 0.5f, sf.concrete);
    mb.texture = sf.concreteWall;
    S(mb, -0.1f, F, kTopLanding, 0.1f, -0.25f, kFlightEnd, kRawConcrete * 0.55f);
    mb.texture = -1;
    for (const glm::vec3& h : {glm::vec3(kIn - 0.05f, -1.0f, 3.5f), glm::vec3(-kIn + 0.05f, kMid - 1.0f, 3.5f)}) // the handrails
        cylinderAlong(mb, h + glm::vec3(0, 0.95f, -2.3f * (h.x > 0 ? 1.0f : -1.0f)), h + glm::vec3(0, -0.15f, 2.3f * (h.x > 0 ? 1.0f : -1.0f)), 0.022f,
                      kRust * 0.7f, Material::Plain, 8);
    streaks(mb, {kIn - 0.003f, -0.4f, 4.4f}, {-1, 0, 0}, 1.2f, 2.6f, r.next());
    streaks(mb, {-kIn + 0.003f, kMid - 0.3f, 2.4f}, {1, 0, 0}, 1.6f, 2.4f, r.next());
    spray(mb, {-kIn, kMid - 1.7f, 3.3f}, {1, 0, 0}, "TURN BACK", 0.22f, {0.72f, 0.72f, 0.72f}, {0.05f, 0.05f, 0.05f}, redline::neon::Lettering::Block);
    spray(mb, {kIn, -1.9f, 3.8f}, {-1, 0, 0}, "down here", 0.24f, {0.75f, 0.58f, 0.06f}, {0.05f, 0.05f, 0.05f});
    puddle(mb, {-0.9f, F + 0.003f, 0.7f}, 0.6f, 0.35f, r.next());
    campLantern(mb, {1.25f, kMid, 7.25f}, {0.12f, 0.12f, 0.13f});
    campLantern(mb, {-1.35f, F, -0.6f}, {0.10f, 0.28f, 0.14f});

    // The passage under the apron to the magazine's door.
    Paint passage = stair;
    shell(mb, s.rooms[2].box, {}, passage, false, (1u << 4) | (1u << 5));
    for (float z = kHallZ1 + 0.6f; z < kInZ0; z += 1.4f) // conduit on hangers along the ceiling
        cylinderAlong(mb, {-0.5f, F + 2.25f, z}, {-0.5f, F + 2.4f, z}, 0.008f, kRust * 0.6f, Material::Plain, 4);
    cylinderAlong(mb, {-0.5f, F + 2.25f, kHallZ1}, {-0.5f, F + 2.25f, kInZ0}, 0.025f, kRust * 0.75f, Material::Plain, 8);
    puddle(mb, {-0.95f, F + 0.003f, -2.2f}, 0.5f, 0.9f, r.next());

    // The magazine.
    Paint hall = stair;
    hall.wallLow = kDamp * 0.5f;
    hall.wallHigh = kRawConcrete * 0.58f;
    hall.dado = 1.4f;
    const float top = F + kHallH;
    std::vector<Box> holes{bx(-1.6f, F, kHallZ1 - 0.05f, -0.3f, F + 2.4f, kHallZ1 + 0.05f),
                           bx(kElevX0, top - 0.05f, kElevA0, kElevX1, top + 0.05f, kElevA1),
                           bx(kElevX0, top - 0.05f, kElevB0, kElevX1, top + 0.05f, kElevB1),
                           bx(-kHallX - 0.05f, F, -9.6f, -kHallX + 0.05f, F + 2.15f, -8.5f),
                           bx(-kHallX - 0.05f, F, -21.0f, -kHallX + 0.05f, F + 2.15f, -19.9f)};
    shell(mb, s.rooms[3].box, holes, hall);
    for (const Box& o : {bx(kRoomX1, F, -9.6f, -kHallX, F + 2.15f, -8.5f), bx(kRoomX1, F, -21.0f, -kHallX, F + 2.15f, -19.9f)})
        reveal(mb, o, kRawConcrete * 0.5f, sf.concreteWall);
    // Steel threshold plates in the doorways (they also close the seams where the rooms' floors meet).
    mb.texture = sf.metal;
    for (const Box& t : {bx(kRoomX1 - 0.12f, F - 0.05f, -9.65f, -kHallX + 0.12f, F + 0.006f, -8.45f), bx(kRoomX1 - 0.12f, F - 0.05f, -21.05f, -kHallX + 0.12f, F + 0.006f, -19.85f),
                         bx(-1.62f, F - 0.05f, kHallZ1 - 0.15f, -0.28f, F + 0.006f, kHallZ1 + 0.15f), bx(-1.52f, F - 0.05f, kInZ0 - 0.15f, -0.38f, F + 0.006f, kInZ0 + 0.15f)})
        solid(mb, t.lo, t.hi, kSteel * 0.45f);
    mb.texture = -1;
    // The roof's beams, spanning the hall every 3 m (but not across the shafts).
    for (float z = kHallZ0 + 1.0f; z < kHallZ1; z += 3.0f) {
        const bool shaft = (z > kElevA0 - 0.3f && z < kElevA1 + 0.3f) || (z > kElevB0 - 0.3f && z < kElevB1 + 0.3f);
        const glm::vec3 c = glm::mix(kSteel, kRust, 0.6f) * 0.7f;
        if (shaft) {
            S(mb, -kHallX, top - 0.5f, z - 0.15f, kElevX0, top, z + 0.15f, c);
            S(mb, kElevX1, top - 0.5f, z - 0.15f, kHallX, top, z + 0.15f, c);
        } else {
            S(mb, -kHallX, top - 0.5f, z - 0.15f, kHallX, top, z + 0.15f, c);
        }
    }
    // The shafts: concrete up to the doors; elevator 2's shut, its leaves' undersides overhead.
    Paint shaftP = stair;
    shaftP.wallLow = shaftP.wallHigh = kRawConcrete * 0.55f;
    shell(mb, s.rooms[4].box, {}, shaftP, false, (1u << 2) | (1u << 3));
    shell(mb, s.rooms[5].box, {}, shaftP, false, (1u << 2) | (1u << 3));
    streaks(mb, {kElevX0 + 0.003f, -0.1f, (kElevA0 + kElevA1) * 0.5f}, {1, 0, 0}, 5.0f, 4.5f, r.next());
    streaks(mb, {kElevX1 - 0.003f, -0.1f, (kElevB0 + kElevB1) * 0.5f}, {-1, 0, 0}, 5.0f, 3.5f, r.next());
    // The elevator platforms, down, flush with the floor; the rails along the hall and across to
    // the storage line on the west side.
    for (const glm::vec2& e : {glm::vec2(kElevA0, kElevA1), glm::vec2(kElevB0, kElevB1)}) {
        mb.texture = sf.metal;
        S(mb, kElevX0, F, e.x, kElevX1, F + 0.02f, e.y, glm::mix(kOldPaint, kRust, 0.55f) * 0.8f);
        mb.texture = -1;
        for (float z = e.x; z < e.y; z += 0.5f) { // the yellow and black at its edge, scuffed
            const glm::vec3 c = int((z - e.x) * 2.0f) % 2 ? glm::vec3(0.06f) : glm::vec3(0.55f, 0.46f, 0.12f);
            for (float x : {kElevX0, kElevX1 - 0.12f})
                S(mb, x, F + 0.02f, z, x + 0.12f, F + 0.024f, z + 0.5f, c * r.range(0.6f, 1.0f));
        }
    }
    auto rails = [&](glm::vec3 a, glm::vec3 b, float gauge) {
        const glm::vec3 d = glm::normalize(b - a), side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), d)) * (gauge * 0.5f);
        for (float sgn : {-1.0f, 1.0f}) {
            const glm::vec3 p = a + side * sgn, q = b + side * sgn;
            const glm::vec3 w = glm::normalize(glm::cross(glm::vec3(0, 1, 0), d)) * 0.035f;
            solid(mb, glm::min(p - w, q + w) + glm::vec3(0, 0.0f, 0), glm::max(p - w, q + w) + glm::vec3(0, 0.05f, 0), kRust * 0.55f);
        }
    };
    rails({kElevMid, F + 0.02f, kHallZ0 + 0.5f}, {kElevMid, F + 0.02f, kHallZ1 - 0.5f}, 1.2f);
    rails({-4.0f, F, kHallZ0 + 0.5f}, {-4.0f, F, kHallZ1 - 1.5f}, 1.2f);
    for (float z : {(kElevA0 + kElevA1) * 0.5f, (kElevB0 + kElevB1) * 0.5f})
        rails({-3.3f, F, z}, {kElevX0 - 0.1f, F, z}, 1.2f);
    // The cradles: three on the storage line, one by elevator 1, one knocked off onto its side.
    cradle(mb, {-4.0f, F + 0.05f, -28.0f}, false, r.next());
    cradle(mb, {-4.0f, F + 0.05f, -16.5f}, false, r.next());
    cradle(mb, {-4.0f, F + 0.05f, -8.0f}, false, r.next());
    cradle(mb, {kElevMid, F + 0.07f, -17.0f}, false, r.next());
    cradle(mb, {-6.2f, F, -22.4f}, true, r.next());
    // The tug that hauled them: a low box on four solid tyres, a seat, a steering column.
    {
        const glm::vec3 t{5.9f, F, -5.6f};
        const glm::vec3 body = glm::mix(glm::vec3(0.45f, 0.38f, 0.12f), kRust, 0.5f) * 0.7f;
        mb.texture = sf.metal;
        S(mb, t.x - 0.6f, t.y + 0.3f, t.z - 1.2f, t.x + 0.6f, t.y + 0.85f, t.z + 1.2f, body);
        S(mb, t.x - 0.5f, t.y + 0.85f, t.z + 0.2f, t.x + 0.5f, t.y + 1.2f, t.z + 1.1f, body * 0.85f); // the engine cover
        mb.texture = -1;
        S(mb, t.x - 0.25f, t.y + 0.85f, t.z - 0.9f, t.x + 0.25f, t.y + 0.95f, t.z - 0.45f, {0.10f, 0.09f, 0.08f}); // the seat
        cylinderAlong(mb, {t.x, t.y + 0.85f, t.z - 0.1f}, {t.x, t.y + 1.35f, t.z - 0.35f}, 0.025f, kSteel * 0.5f, Material::Plain, 8);
        cylinderAlong(mb, {t.x - 0.17f, t.y + 1.36f, t.z - 0.36f}, {t.x + 0.17f, t.y + 1.36f, t.z - 0.36f}, 0.018f, {0.08f, 0.08f, 0.08f}, Material::Plain, 8);
        for (float x : {-0.66f, 0.66f})
            for (float z : {-0.8f, 0.8f}) {
                cylinderAlong(mb, {t.x + x - 0.1f, t.y + 0.3f, t.z + z}, {t.x + x + 0.1f, t.y + 0.3f, t.z + z}, 0.3f, {0.07f, 0.07f, 0.07f}, Material::Plain, 20);
                cylinderAlong(mb, {t.x + x - 0.11f, t.y + 0.3f, t.z + z}, {t.x + x + 0.11f, t.y + 0.3f, t.z + z}, 0.14f, kRust * 0.6f, Material::Plain, 12);
            }
        paint(mb, {t.x + 0.602f, t.y + 0.55f, t.z}, {1, 0, 0}, "M-4", 0.1f, {0.75f, 0.72f, 0.62f});
    }
    // Water standing where the floor sank, the drips that feed it, rust down the walls.
    puddle(mb, {0.5f, F + 0.004f, -20.5f}, 3.4f, 2.6f, r.next());
    puddle(mb, {-5.5f, F + 0.004f, -29.0f}, 2.0f, 2.2f, r.next());
    puddle(mb, {6.0f, F + 0.004f, -26.5f}, 1.4f, 3.0f, r.next());
    puddle(mb, {kElevMid, F + 0.025f, (kElevA0 + kElevA1) * 0.5f}, 1.2f, 2.8f, r.next()); // rain down the open shaft
    for (int k = 0; k < 12; ++k) {
        const bool west = k % 2 == 0;
        const float z = r.range(kHallZ0 + 1.0f, kHallZ1 - 1.0f);
        streaks(mb, {west ? -kHallX + 0.003f : kHallX - 0.003f, top - 0.55f, z}, {west ? 1.0f : -1.0f, 0, 0}, 1.4f, 3.6f, r.next());
    }
    for (int k = 0; k < 5; ++k)
        streaks(mb, {r.range(-6.0f, 6.0f), top - 0.4f, kHallZ0 + 0.003f}, {0, 0, 1}, 1.2f, 3.0f, r.next());
    // A fallen run of conduit and its light fittings, hanging off one hanger; the rest on the floor.
    cylinderAlong(mb, {-2.0f, top - 0.6f, -12.0f}, {-1.4f, F + 0.06f, -18.0f}, 0.03f, kRust * 0.6f, Material::Plain, 8);
    S(mb, -1.75f, F, -16.4f, -1.25f, F + 0.12f, -15.1f, kSteel * 0.6f);
    for (int k = 0; k < 9; ++k) { // chunks of spalled concrete
        const glm::vec3 p{r.range(-7.0f, 7.0f), F, r.range(kHallZ0 + 1.0f, kHallZ1 - 1.0f)};
        const float sz = r.range(0.08f, 0.25f);
        mb.texture = sf.concrete;
        solid(mb, p + glm::vec3(-sz, 0.0f, -sz * 0.7f), p + glm::vec3(sz, sz * 0.6f, sz * 0.7f), kRawConcrete * 0.5f);
        mb.texture = -1;
    }
    // The army's stencils, and the visitors' words.
    paint(mb, {0.0f, F + 3.4f, kHallZ0 + 0.004f}, {0, 0, 1}, "MAGAZINE", 0.32f, {0.78f, 0.76f, 0.68f});
    paint(mb, {kHallX - 0.004f, F + 2.6f, (kElevA0 + kElevA1) * 0.5f}, {-1, 0, 0}, "ELEVATOR 1", 0.22f, {0.78f, 0.76f, 0.68f});
    paint(mb, {kHallX - 0.004f, F + 2.6f, (kElevB0 + kElevB1) * 0.5f}, {-1, 0, 0}, "ELEVATOR 2", 0.22f, {0.78f, 0.76f, 0.68f});
    paint(mb, {kHallX - 0.004f, F + 1.9f, -10.0f}, {-1, 0, 0}, "NO SMOKING WITHIN 50 FT", 0.12f, {0.70f, 0.18f, 0.12f});
    spray(mb, {-kHallX, F + 1.6f, -14.0f}, {1, 0, 0}, "We were here", 0.5f, {0.12f, 0.45f, 0.68f}, {0.05f, 0.06f, 0.08f});
    // Later visitors writing over the first: a fat red tag, a quick black throw-up, a scrawl.
    spray(mb, {-kHallX, F + 1.75f, -12.9f}, {1, 0, 0}, "KX", 0.75f, {0.62f, 0.07f, 0.06f}, {0.04f, 0.04f, 0.04f}, redline::neon::Lettering::Block, 1.6f);
    spray(mb, {-kHallX, F + 1.0f, -15.6f}, {1, 0, 0}, "zed", 0.32f, {0.05f, 0.05f, 0.05f}, {0.05f, 0.05f, 0.05f}, redline::neon::Lettering::Script, 2.2f);
    spray(mb, {-kHallX, F + 2.3f, -16.6f}, {1, 0, 0}, "SLAB", 0.28f, {0.80f, 0.80f, 0.78f}, {0.62f, 0.08f, 0.40f}, redline::neon::Lettering::Block, 1.8f);
    decal(mb, {-kHallX, F + 1.2f, -17.8f}, {1, 0, 0}, {0, 1, 0}, {1.4f, 1.4f}, kTagA, glm::vec3(1.0f), 0.004f);
    decal(mb, {kHallX, F + 1.1f, -22.5f}, {-1, 0, 0}, {0, 1, 0}, {1.6f, 1.6f}, kTagB, glm::vec3(1.0f), 0.004f);
    spray(mb, {-kHallX, F + 1.3f, -27.0f}, {1, 0, 0}, "DON'T DRINK THE WATER", 0.2f, {0.8f, 0.8f, 0.8f}, {0.06f, 0.06f, 0.06f}, redline::neon::Lettering::Block);
    spray(mb, {3.0f, F + 1.5f, kHallZ1}, {0, 0, -1}, "IT'S ALL GONE", 0.3f, {0.66f, 0.07f, 0.06f}, {0.05f, 0.05f, 0.05f}, redline::neon::Lettering::Block);
    spray(mb, {5.5f, F + 2.2f, kHallZ0}, {0, 0, 1}, "R + T 09", 0.45f, {0.80f, 0.62f, 0.06f}, {0.30f, 0.05f, 0.05f});
    spray(mb, {6.3f, F + 2.05f, kHallZ0}, {0, 0, 1}, "KX", 0.6f, {0.05f, 0.05f, 0.05f}, {0.05f, 0.05f, 0.05f}, redline::neon::Lettering::Block, 2.0f);
    // The magazine's door: a steel blast door, seized half open on the passage.
    {
        const size_t first = mb.vertexCount();
        mb.texture = sf.metal;
        solid(mb, {0.0f, 0.0f, -0.1f}, {1.3f, 2.4f, 0.1f}, glm::mix(kOldPaint, kRust, 0.5f) * 0.8f);
        mb.texture = -1;
        for (float y : {0.3f, 1.2f, 2.1f})
            solid(mb, {-0.06f, y - 0.12f, -0.14f}, {0.1f, y + 0.12f, 0.14f}, kRust * 0.6f); // the hinges
        solid(mb, {1.05f, 1.05f, 0.1f}, {1.2f, 1.25f, 0.2f}, kSteel * 0.5f);
        const float a = -1.05f; // swung back into the hall, stuck there
        const glm::mat3 R(glm::vec3(std::cos(a), 0, std::sin(a)), glm::vec3(0, 1, 0), glm::vec3(-std::sin(a), 0, std::cos(a)));
        mb.transformFrom(first, R, {-1.6f, F, kHallZ1 - 0.12f});
    }
    // The kids' camp by the door: a mattress dragged in, a sleeping bag kicked half off it, a pillow,
    // a backpack, a slatted crate for a table with the lantern on it, cans, spray cans, candle stubs.
    {
        const glm::vec3 c{-5.6f, F, -6.6f};
        const glm::vec3 x{1, 0, 0}, z{0, 0, 1}, up{0, 1, 0};
        // The mattress: a quilted slab with a rolled edge, sagging, stained.
        mb.texture = sf.cotton;
        mb.loft({{c + glm::vec3(-0.99f, 0.08f, 0.0f), 0.47f, 0.08f, kCream * 0.55f},
                 {c + glm::vec3(-0.6f, 0.075f, 0.0f), 0.48f, 0.075f, kCream * 0.52f},
                 {c + glm::vec3(0.0f, 0.065f, 0.0f), 0.48f, 0.065f, kCream * 0.5f},
                 {c + glm::vec3(0.6f, 0.072f, 0.0f), 0.48f, 0.072f, kCream * 0.52f},
                 {c + glm::vec3(0.94f, 0.08f, 0.0f), 0.47f, 0.08f, kCream * 0.55f}},
                z, up, 16, Material::Plain, true, true);
        // The bag: a quilted tube, rumpled (each ring its own size), open end turned back.
        mb.texture = sf.denim;
        std::vector<redline::LoftRing> bag;
        Random br(77);
        for (int k = 0; k <= 12; ++k) {
            const float t = float(k) / 12.0f;
            const float wav = 0.025f * std::sin(t * 23.0f) + br.range(-0.02f, 0.02f);
            const float rr = k == 0 || k == 12 ? 0.6f : 1.0f;
            bag.push_back({c + glm::vec3(-0.85f + 1.45f * t, 0.19f + wav * 0.4f, -0.05f + 0.06f * std::sin(t * 4.0f)), rr * (0.33f + wav), rr * (0.07f + wav * 0.5f),
                           glm::vec3(0.07f, 0.11f, 0.22f) * (0.85f + 0.3f * std::abs(std::sin(t * 23.0f)))});
        }
        mb.loft(bag, z, up, 16, Material::Plain, true, true);
        mb.loft({{c + glm::vec3(0.55f, 0.23f, -0.05f), 0.31f, 0.02f, {0.45f, 0.18f, 0.08f}}, {c + glm::vec3(0.45f, 0.3f, -0.05f), 0.33f, 0.035f, {0.5f, 0.2f, 0.09f}},
                 {c + glm::vec3(0.3f, 0.28f, -0.05f), 0.32f, 0.02f, {0.45f, 0.18f, 0.08f}}},
                z, up, 14, Material::Plain); // the flap turned back: its orange lining
        mb.texture = sf.cotton;
        mb.ellipsoid(c + glm::vec3(0.78f, 0.2f, 0.0f), {0.14f, 0.06f, 0.24f}, kCream * 0.5f, Material::Plain, 14, 8); // the pillow
        // The backpack, slumped against the crate.
        mb.texture = sf.denim;
        const glm::vec3 pk = c + glm::vec3(0.55f, 0.0f, 0.75f);
        mb.loft({{pk + glm::vec3(0, 0.0f, 0), 0.15f, 0.1f, {0.30f, 0.07f, 0.05f}}, {pk + glm::vec3(0, 0.04f, 0), 0.17f, 0.12f, {0.30f, 0.07f, 0.05f}},
                 {pk + glm::vec3(0.01f, 0.25f, 0.01f), 0.16f, 0.11f, {0.28f, 0.07f, 0.05f}}, {pk + glm::vec3(0.03f, 0.42f, 0.02f), 0.13f, 0.09f, {0.27f, 0.06f, 0.05f}},
                 {pk + glm::vec3(0.04f, 0.46f, 0.02f), 0.08f, 0.05f, {0.27f, 0.06f, 0.05f}}},
                x, z, 16, Material::Plain, true, true);
        mb.ellipsoid(pk + glm::vec3(0.03f, 0.42f, -0.03f), {0.14f, 0.05f, 0.12f}, {0.22f, 0.05f, 0.04f}, Material::Plain, 12, 6); // its lid
        mb.loft({{pk + glm::vec3(-0.02f, 0.08f, -0.12f), 0.1f, 0.05f, {0.12f, 0.12f, 0.12f}}, {pk + glm::vec3(-0.02f, 0.2f, -0.13f), 0.11f, 0.06f, {0.12f, 0.12f, 0.12f}},
                 {pk + glm::vec3(-0.02f, 0.28f, -0.12f), 0.09f, 0.04f, {0.12f, 0.12f, 0.12f}}},
                x, z, 12, Material::Plain); // the front pocket
        mb.texture = -1;
        for (float sx : {-0.08f, 0.08f})
            cylinderAlong(mb, pk + glm::vec3(sx, 0.4f, 0.1f), pk + glm::vec3(sx * 1.4f, 0.06f, 0.14f), 0.012f, {0.05f, 0.05f, 0.05f}, Material::Plain, 6);
        // The crate: slats with gaps, corner posts, rope handles.
        const glm::vec3 cr = c + glm::vec3(0.0f, 0.0f, 0.8f);
        mb.texture = sf.wood;
        for (float h = 0.02f; h < 0.58f; h += 0.15f) {
            S(mb, cr.x - 0.26f, F + h, cr.z - 0.21f, cr.x + 0.26f, F + h + 0.11f, cr.z - 0.19f, kWood * 0.6f);
            S(mb, cr.x - 0.26f, F + h, cr.z + 0.19f, cr.x + 0.26f, F + h + 0.11f, cr.z + 0.21f, kWood * 0.62f);
            S(mb, cr.x - 0.26f, F + h, cr.z - 0.19f, cr.x - 0.24f, F + h + 0.11f, cr.z + 0.19f, kWood * 0.58f);
            S(mb, cr.x + 0.24f, F + h, cr.z - 0.19f, cr.x + 0.26f, F + h + 0.11f, cr.z + 0.19f, kWood * 0.64f);
        }
        for (float dz : {-0.15f, -0.05f, 0.05f, 0.15f}) // the top boards (it's upside down)
            S(mb, cr.x - 0.26f, F + 0.6f, cr.z + dz - 0.045f, cr.x + 0.26f, F + 0.62f, cr.z + dz + 0.045f, kWood * (0.55f + 0.05f * dz * 10.0f));
        for (float ex : {-0.24f, 0.24f})
            for (float ez : {-0.19f, 0.19f})
                S(mb, cr.x + ex - 0.025f, F, cr.z + ez - 0.025f, cr.x + ex + 0.025f, F + 0.6f, cr.z + ez + 0.025f, kWood * 0.5f);
        mb.texture = -1;
        campLantern(mb, {cr.x - 0.05f, F + 0.62f, cr.z - 0.1f}, {0.10f, 0.28f, 0.14f});
        // On the crate and round it: cans standing and crushed, spray cans, candle stubs, a lighter.
        const glm::vec3 canCols[3] = {{0.55f, 0.08f, 0.06f}, {0.06f, 0.18f, 0.45f}, {0.6f, 0.6f, 0.62f}};
        for (int k = 0; k < 9; ++k) {
            const glm::vec3 p = c + glm::vec3(r.range(-1.3f, 1.4f), 0.0f, r.range(0.55f, 1.7f));
            if (std::abs(p.x - cr.x) < 0.35f && std::abs(p.z - cr.z) < 0.3f)
                continue;
            const glm::vec3 col = canCols[k % 3] * r.range(0.7f, 1.1f);
            if (k % 3 == 0) {
                mb.cylinder(p, 0.033f, 0.122f, col, Material::Plain, 14);
                mb.cylinder(p + glm::vec3(0, 0.122f, 0), 0.028f, 0.004f, kSteel * 1.4f, Material::Plain, 14);
            } else if (k % 3 == 1) { // crushed flat
                mb.loft({{p + glm::vec3(0, 0.0f, 0), 0.038f, 0.035f, col}, {p + glm::vec3(0, 0.02f, 0), 0.045f, 0.02f, col * 0.8f},
                         {p + glm::vec3(0.0f, 0.035f, 0), 0.036f, 0.03f, col}},
                        x, z, 12, Material::Plain);
            } else {
                const glm::vec3 d = levelDir(r) * 0.122f;
                cylinderAlong(mb, p + glm::vec3(0, 0.033f, 0), p + d + glm::vec3(0, 0.033f, 0), 0.033f, col, Material::Plain, 14);
            }
        }
        const glm::vec3 sprayCols[3] = {{0.62f, 0.06f, 0.05f}, {0.12f, 0.45f, 0.68f}, {0.80f, 0.62f, 0.06f}};
        for (int k = 0; k < 3; ++k) {
            const glm::vec3 p = cr + glm::vec3(-0.12f + 0.1f * float(k), 0.62f, 0.08f);
            mb.cylinder(p, 0.033f, 0.17f, sprayCols[k], Material::Plain, 14);
            mb.cylinder(p + glm::vec3(0, 0.17f, 0), 0.028f, 0.02f, kSteel * 1.3f, Material::Plain, 12);
            mb.cylinder(p + glm::vec3(0, 0.19f, 0), 0.008f, 0.012f, {0.85f, 0.85f, 0.85f}, Material::Plain, 6);
        }
        for (int k = 0; k < 4; ++k) {
            const glm::vec3 p = c + glm::vec3(-1.2f + 0.18f * float(k), 0.0f, 0.65f + 0.08f * float(k % 2));
            mb.cylinder(p, 0.014f, 0.035f + 0.02f * float(k % 3), {0.80f, 0.78f, 0.70f}, Material::Plain, 8);
            decal(mb, p, {0, 1, 0}, levelDir(r), {0.12f, 0.12f}, kSpill, glm::vec3(1.0f), 0.004f); // its wax
        }
        S(mb, cr.x + 0.1f, F + 0.62f, cr.z - 0.15f, cr.x + 0.12f, F + 0.69f, cr.z - 0.13f, {0.5f, 0.1f, 0.4f}); // a lighter
    }

    // The work lamp: a tripod of thin legs, a square LED head tipped down the hall, its battery
    // pack on the floor and the lead between.
    {
        const glm::vec3 head{-2.2f, F + 1.7f, -8.2f};
        for (int k = 0; k < 3; ++k) {
            const float a = 2.0f * kPi * float(k) / 3.0f + 0.4f;
            cylinderAlong(mb, head - glm::vec3(0, 0.12f, 0), glm::vec3(head.x + std::cos(a) * 0.55f, F, head.z + std::sin(a) * 0.55f), 0.012f,
                          {0.10f, 0.10f, 0.10f}, Material::Plain, 6);
        }
        cylinderAlong(mb, head - glm::vec3(0, 0.12f, 0), head, 0.016f, {0.1f, 0.1f, 0.1f}, Material::Plain, 8);
        const size_t first = mb.vertexCount();
        solid(mb, {-0.17f, -0.13f, -0.05f}, {0.17f, 0.13f, 0.05f}, {0.55f, 0.40f, 0.06f}); // the housing, site-yellow
        solid(mb, {-0.15f, -0.11f, -0.052f}, {0.15f, 0.11f, -0.05f}, {3.2f, 3.2f, 3.0f}, Material::Emissive); // the LED face
        for (float x = -0.14f; x < 0.15f; x += 0.035f)
            solid(mb, {x, -0.11f, 0.05f}, {x + 0.012f, 0.11f, 0.075f}, {0.06f, 0.06f, 0.06f}); // its fins
        const float tip = 0.25f; // aimed down the hall (-z) and down a little
        const glm::mat3 R(glm::vec3(1, 0, 0), glm::vec3(0, std::cos(tip), std::sin(tip)), glm::vec3(0, -std::sin(tip), std::cos(tip)));
        mb.transformFrom(first, R, head + glm::vec3(0, 0.1f, 0));
        S(mb, -1.75f, F, -7.3f, -1.45f, F + 0.2f, -7.05f, {0.08f, 0.08f, 0.09f}); // the battery pack
        cylinderAlong(mb, {-1.6f, F + 0.1f, -7.2f}, {-1.9f, F + 0.02f, -7.6f}, 0.006f, {0.05f, 0.05f, 0.05f}, Material::Plain, 4);
        cylinderAlong(mb, {-1.9f, F + 0.02f, -7.6f}, head - glm::vec3(0, 0.6f, 0) + glm::vec3(0.05f, 0, 0.05f), 0.006f, {0.05f, 0.05f, 0.05f}, Material::Plain, 4);
    }

    // The ready room: stripped bunk frames, lockers knocked over, a table and a roster board.
    {
        Paint room = stair;
        shell(mb, s.rooms[6].box, {bx(kRoomX1 - 0.05f, F, -9.6f, kRoomX1 + 0.05f, F + 2.15f, -8.5f)}, room);
        for (int k = 0; k < 3; ++k)
            bunkFrame(mb, {kRoomX0 + 0.15f, F, -13.8f + 2.4f * float(k)}, {1, 0, 0}, glm::mix(kOldPaint, kRust, 0.5f));
        locker(mb, {kRoomX1 - 0.35f, F, -13.2f}, {-1, 0, 0}, false, r.next());
        locker(mb, {kRoomX1 - 0.35f, F, -12.6f}, {-1, 0, 0}, false, r.next());
        locker(mb, {kRoomX1 - 1.5f, F, -11.6f}, {0, 0, 1}, true, r.next());
        locker(mb, {kRoomX1 - 0.35f, F, -6.6f}, {-1, 0, 0}, false, r.next());
        mb.texture = sf.wood;
        S(mb, -12.4f, F + 0.72f, -11.0f, -11.2f, F + 0.76f, -9.9f, kWood * 0.6f);
        for (float x : {-12.35f, -11.25f})
            for (float z : {-10.95f, -9.95f})
                S(mb, x - 0.02f, F, z - 0.02f, x + 0.02f, F + 0.72f, z + 0.02f, kWood * 0.5f);
        mb.texture = -1;
        campLantern(mb, {-11.9f, F + 0.76f, -10.6f}, {0.55f, 0.22f, 0.08f}); // (its lamp is the site's third)
        S(mb, kRoomX0 + 0.003f, F + 1.1f, -9.2f, kRoomX0 + 0.03f, F + 1.9f, -7.6f, {0.08f, 0.10f, 0.09f}); // the roster board
        paint(mb, {kRoomX0 + 0.035f, F + 1.7f, -8.4f}, {1, 0, 0}, "DUTY", 0.08f, {0.72f, 0.72f, 0.68f}, redline::neon::Lettering::Script);
        paint(mb, {kRoomX0 + 0.035f, F + 1.45f, -8.4f}, {1, 0, 0}, "CREW 2  0600", 0.06f, {0.72f, 0.72f, 0.68f}, redline::neon::Lettering::Script);
        spray(mb, {kRoomX0, F + 1.6f, -12.0f}, {1, 0, 0}, "LAST ONE OUT", 0.18f, {0.78f, 0.78f, 0.78f}, {0.06f, 0.06f, 0.06f}, redline::neon::Lettering::Block);
        puddle(mb, {-10.0f, F + 0.003f, -7.3f}, 0.8f, 0.6f, r.next());
        streaks(mb, {-11.0f, F + 2.55f, -14.0f + 0.003f}, {0, 0, 1}, 2.0f, 1.8f, r.next());
    }
    // The pump room: the sump pumps that kept the lake out (they lost), a dead diesel, deeper water.
    {
        Paint room = stair;
        shell(mb, s.rooms[7].box, {bx(kRoomX1 - 0.05f, F, -21.0f, kRoomX1 + 0.05f, F + 2.15f, -19.9f)}, room);
        for (float z : {-25.5f, -22.5f}) {
            const glm::vec3 p{-12.6f, F, z};
            mb.cylinder(p, 0.45f, 0.25f, kRawConcrete * 0.45f, Material::Plain, 20); // the plinth
            mb.cylinder(p + glm::vec3(0, 0.25f, 0), 0.32f, 0.7f, glm::mix(kOldPaint, kRust, 0.6f), Material::Plain, 24); // the pump
            mb.cylinder(p + glm::vec3(0, 0.95f, 0), 0.22f, 0.4f, kRust * 0.7f, Material::Plain, 20); // its motor
            cylinderAlong(mb, p + glm::vec3(0.3f, 0.6f, 0), {kRoomX1 - 0.1f, F + 0.6f, z}, 0.09f, kRust * 0.65f, Material::Plain, 16);
            cylinderAlong(mb, p + glm::vec3(0, 1.35f, 0), p + glm::vec3(0, 2.75f, 0), 0.07f, kRust * 0.65f, Material::Plain, 14);
        }
        // The diesel set: a skid, the engine block with its row of six heads and rocker covers,
        // a flywheel and the generator behind it, the radiator at the front. Textured iron.
        {
            const glm::vec3 iron = glm::mix(kOldPaint, kRust, 0.45f);
            mb.texture = sf.metal;
            S(mb, -13.9f, F, -19.7f, -11.5f, F + 0.18f, -17.5f, kRust * 0.6f);                  // the skid
            S(mb, -13.55f, F + 0.18f, -19.4f, -12.55f, F + 1.05f, -18.0f, iron);                // the block
            for (int k = 0; k < 6; ++k) {                                                       // the heads
                const float x = -13.5f + 0.155f * float(k);
                S(mb, x, F + 1.05f, -19.35f, x + 0.14f, F + 1.22f, -18.05f, iron * 0.85f);
            }
            S(mb, -13.52f, F + 1.22f, -19.25f, -12.6f, F + 1.32f, -18.15f, kRust * 0.55f);       // the rocker cover
            S(mb, -12.5f, F + 0.18f, -19.3f, -11.6f, F + 1.1f, -18.1f, iron * 0.9f);            // the generator
            mb.texture = -1;
            cylinderAlong(mb, {-12.58f, F + 0.75f, -18.7f}, {-12.5f, F + 0.75f, -18.7f}, 0.55f, kRust * 0.55f, Material::Plain, 28); // the flywheel
            for (float z = -19.3f; z < -18.0f; z += 0.06f) // the radiator's fins, at the front (-x)
                S(mb, -13.8f, F + 0.25f, z, -13.6f, F + 1.15f, z + 0.025f, kRust * 0.45f);
            S(mb, -13.82f, F + 0.2f, -19.35f, -13.58f, F + 0.25f, -17.95f, kRust * 0.5f);
            S(mb, -13.82f, F + 1.15f, -19.35f, -13.58f, F + 1.22f, -17.95f, kRust * 0.5f);
            for (int k = 0; k < 6; ++k) // the exhaust manifold's stubs into one pipe
                cylinderAlong(mb, {-13.43f + 0.155f * float(k), F + 0.95f, -19.4f}, {-13.43f + 0.155f * float(k), F + 0.95f, -19.55f}, 0.035f, kRust * 0.5f,
                              Material::Plain, 8);
            cylinderAlong(mb, {-13.5f, F + 0.95f, -19.56f}, {-12.6f, F + 0.95f, -19.56f}, 0.06f, kRust * 0.5f, Material::Plain, 10);
            cylinderAlong(mb, {-12.6f, F + 0.95f, -19.56f}, {-12.6f, F + 2.75f, -19.56f}, 0.07f, kRust * 0.5f, Material::Plain, 10);
        }
        campLantern(mb, {-12.0f, F + 1.1f, -18.7f}, {0.12f, 0.12f, 0.13f}); // on the generator
        S(mb, -13.0f, F - 0.4f, -27.6f, -12.2f, F + 0.003f, -26.4f, {0.03f, 0.03f, 0.03f}); // the sump pit
        S(mb, -12.85f, F + 0.003f, -27.3f, -12.35f, F + 0.18f, -26.6f, kOldPaint * 0.7f);    // the ammunition can in it
        puddle(mb, {-11.0f, F + 0.004f, -23.5f}, 2.6f, 4.4f, r.next());
        paint(mb, {kRoomX0 + 0.004f, F + 1.8f, -21.0f}, {1, 0, 0}, "PUMPS ON AT ALL TIMES", 0.1f, {0.78f, 0.76f, 0.68f});
        streaks(mb, {kRoomX0 + 0.003f, F + 2.75f, -24.0f}, {1, 0, 0}, 3.0f, 2.2f, r.next());
    }
}

} // namespace sandbox::underground::build
