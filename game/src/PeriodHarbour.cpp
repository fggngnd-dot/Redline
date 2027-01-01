#include "PeriodHarbour.h"

#include "Island.h"
#include "Random.h"
#include "Surfaces.h"

#include <redline/MeshBuilder.h>
#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;

namespace {

constexpr float kPi = glm::pi<float>();
constexpr float kDeckY = 0.35f;     // the piers' planking, a step above the street
constexpr float kSailSpeed = 2.6f;  // m/s, about five knots
constexpr float kSailRange = 1100.0f;

bool deepWater(const World& w, glm::vec2 p) { return w.island().heightAt(p) < kWaterLevel - 0.8f; }

glm::vec2 perpOf(glm::vec2 d) { return {-d.y, d.x}; }

// The first point from `from` along `dir` that is open water (within `reach`); false if none.
bool shoreAlong(const World& w, glm::vec2 from, glm::vec2 dir, float reach, glm::vec2& at)
{
    bool land = false;
    for (float t = 0.0f; t < reach; t += 4.0f) {
        const glm::vec2 p = from + dir * t;
        if (!deepWater(w, p))
            land = true;
        else if (land) {
            at = p;
            return true;
        }
    }
    return false;
}

// A box turned about Y: centre, half sizes along its own x (across) and z (along), the way z points.
void turnedBox(MeshBuilder& mb, glm::vec3 c, glm::vec3 half, glm::vec2 along, const glm::vec3& colour, Material m)
{
    const size_t first = mb.vertexCount();
    mb.box(-half, half, colour, m, false);
    const glm::vec3 z(along.x, 0, along.y), x(along.y, 0, -along.x);
    mb.transformFrom(first, glm::mat3(x, glm::vec3(0, 1, 0), z), c);
}

void tube(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float r, const glm::vec3& c, int seg = 6)
{
    const glm::vec3 d = glm::normalize(b - a);
    const glm::vec3 side = glm::normalize(std::abs(d.y) < 0.9f ? glm::cross(d, glm::vec3(0, 1, 0)) : glm::cross(d, glm::vec3(1, 0, 0)));
    mb.loft({{a, r, r, c}, {b, r, r, c}}, side, glm::cross(side, d), seg, Material::Plain, true, true);
}

// A pier of timber cribs: plank deck, the piles along both sides, bollards; a lighthouse at the end if asked.
void pier(MeshBuilder& mb, const HarbourPier& p, uint64_t seed)
{
    Random r(seed);
    const glm::vec2 d = glm::normalize(p.to - p.from), n = perpOf(d);
    const float len = glm::length(p.to - p.from);
    const glm::vec3 plank{0.34f, 0.27f, 0.19f}, pile{0.2f, 0.16f, 0.12f}, iron{0.06f};
    const glm::vec2 mid = (p.from + p.to) * 0.5f;
    turnedBox(mb, {mid.x, kDeckY - 0.17f, mid.y}, {p.halfWidth, 0.15f, len * 0.5f}, d, plank * 0.6f, Material::Plain);
    // The planking itself: boards laid across, a hand's gap between them, each weathered its own grey-brown,
    // the odd one newer or darker with wet.
    for (float t = 0.0f; t + 0.24f < len; t += 0.3f) {
        const float tone = r.range(0.72f, 1.08f) * (r.chance(0.06f) ? 1.25f : r.chance(0.08f) ? 0.7f : 1.0f);
        const glm::vec3 c = glm::mix(plank, glm::vec3(0.3f, 0.29f, 0.27f), r.range(0.2f, 0.6f)) * tone;
        const float w = p.halfWidth - r.range(0.0f, 0.12f);
        const glm::vec2 a = p.from + d * t, b = p.from + d * (t + 0.26f);
        const float y = kDeckY + r.range(-0.006f, 0.006f);
        mb.quad({a.x - n.x * w, y, a.y - n.y * w}, {a.x + n.x * w, y, a.y + n.y * w}, {b.x + n.x * w, y, b.y + n.y * w},
                {b.x - n.x * w, y, b.y - n.y * w}, c, Material::Plain);
    }
    // The crib's face, timber down to the water, and the stringer along its edge.
    for (const float s : {-1.0f, 1.0f}) {
        const glm::vec2 e = mid + n * (s * (p.halfWidth - 0.2f));
        turnedBox(mb, {e.x, kWaterLevel + 0.1f, e.y}, {0.25f, kDeckY - kWaterLevel - 0.1f, len * 0.5f}, d, pile * 0.9f, Material::Plain);
        const glm::vec2 c = mid + n * (s * p.halfWidth);
        turnedBox(mb, {c.x, kDeckY + 0.12f, c.y}, {0.15f, 0.12f, len * 0.5f}, d, plank * 0.8f, Material::Plain);
    }
    for (float t = 2.0f; t < len; t += 4.5f)
        for (const float s : {-1.0f, 1.0f}) {
            const glm::vec2 q = p.from + d * t + n * (s * (p.halfWidth + 0.2f));
            mb.cylinder({q.x, kWaterLevel - 2.5f, q.y}, 0.2f, kDeckY + 0.6f - (kWaterLevel - 2.5f), pile, Material::Plain, 7);
            if (int(t / 4.5f) % 4 == 1) // a bollard every so often
                mb.cylinder({q.x - n.x * s * 0.8f, kDeckY, q.y - n.y * s * 0.8f}, 0.16f, 0.5f, iron, Material::Metal, 8);
        }
    // Freight on the planking: barrels, crates and timber, near the shore end.
    for (int i = 0; i < 8; ++i) {
        const glm::vec2 q = p.from + d * r.range(8.0f, std::min(len * 0.6f, 120.0f)) + n * r.range(-p.halfWidth + 1.2f, p.halfWidth - 1.2f);
        if (r.chance(0.5f))
            mb.cylinder({q.x, kDeckY, q.y}, 0.32f, 0.9f, glm::vec3(0.38f, 0.28f, 0.17f), Material::Plain, 10);
        else
            turnedBox(mb, {q.x, kDeckY + 0.4f, q.y}, {0.5f, 0.4f, 0.6f}, d, glm::vec3(0.45f, 0.36f, 0.24f), Material::Plain);
    }
    if (p.light) {
        // The pier light: a white wooden tower on the end, its lantern glazed, a red iron cap.
        const glm::vec3 base(p.to.x - d.x * 4.0f, kDeckY, p.to.y - d.y * 4.0f);
        mb.loft({{base, 1.9f, 1.9f, glm::vec3(0.82f, 0.8f, 0.74f)}, {base + glm::vec3(0, 10.0f, 0), 1.3f, 1.3f, glm::vec3(0.82f, 0.8f, 0.74f)}}, {1, 0, 0},
                {0, 0, 1}, 8, Material::Plain);
        mb.cylinder(base + glm::vec3(0, 10.0f, 0), 1.6f, 0.15f, glm::vec3(0.15f), Material::Metal, 8);
        mb.cylinder(base + glm::vec3(0, 10.15f, 0), 0.95f, 1.5f, glm::vec3(1.0f, 0.86f, 0.55f), Material::Emissive, 8);
        mb.loft({{base + glm::vec3(0, 11.65f, 0), 1.15f, 1.15f, glm::vec3(0.45f, 0.08f, 0.06f)}, {base + glm::vec3(0, 12.6f, 0), 0.1f, 0.1f, glm::vec3(0.45f, 0.08f, 0.06f)}},
                {1, 0, 0}, {0, 0, 1}, 8, Material::Metal);
    }
}

// A pile of sawn boards stacked in courses with sticks between them so it dries, or a plank shed.
void yardThing(MeshBuilder& mb, const HarbourYardThing& y)
{
    Random r(y.seed);
    const size_t first = mb.vertexCount();
    const glm::vec3 h = y.halfSize;
    if (y.shed) {
        const glm::vec3 wall{0.36f, 0.3f, 0.23f}, roof{0.2f, 0.18f, 0.17f};
        mb.box({-h.x, 0.0f, -h.z}, {h.x, 2.6f, h.z}, wall * r.range(0.8f, 1.1f), Material::Plain);
        const float ridge = 2.6f + h.x * 0.6f;
        for (const float s : {-1.0f, 1.0f}) { // the two roof slopes, a little overhang
            const glm::vec3 e(s * (h.x + 0.4f), 2.45f, 0.0f), top(0.0f, ridge, 0.0f);
            const glm::vec3 a = e + glm::vec3(0, 0, -h.z - 0.4f), b = e + glm::vec3(0, 0, h.z + 0.4f), c = top + glm::vec3(0, 0, h.z + 0.4f),
                            d = top + glm::vec3(0, 0, -h.z - 0.4f);
            if (s > 0)
                mb.quad(a, d, c, b, roof, Material::Plain);
            else
                mb.quad(a, b, c, d, roof, Material::Plain);
        }
        for (const float s : {-1.0f, 1.0f}) { // gable ends, both faces (seen from under the eaves too)
            mb.triangle({-h.x, 2.6f, s * h.z}, {h.x, 2.6f, s * h.z}, {0.0f, ridge, s * h.z}, wall, Material::Plain);
            mb.triangle({h.x, 2.6f, s * h.z}, {-h.x, 2.6f, s * h.z}, {0.0f, ridge, s * h.z}, wall, Material::Plain);
        }
        mb.box({-1.2f, 0.0f, h.z - 0.02f}, {1.2f, 2.2f, h.z + 0.04f}, wall * 0.55f, Material::Plain); // the doors
    } else {
        // Sawn boards piled in courses, sticks laid across between them so the air gets through; each
        // course its own length and colour, the board ends showing at both ends (paler, end grain), the
        // top courses stepped in where the pile is being taken down.
        const glm::vec3 pine{0.62f, 0.5f, 0.34f}, grey{0.42f, 0.4f, 0.36f}, endGrain{0.7f, 0.6f, 0.44f};
        const float weather = r.range(0.0f, 1.0f);
        mb.box({-h.x, 0.0f, -h.z}, {h.x, 0.25f, h.z}, glm::vec3(0.18f, 0.15f, 0.12f), Material::Plain); // the skids
        float y0 = 0.25f, wx = h.x;
        const float top = h.y * 2.0f;
        while (y0 < top) {
            const float board = r.range(0.05f, 0.08f);
            const int rows = int(r.range(2.0f, 4.0f)); // two or three boards thick
            const float course = board * float(rows);
            const glm::vec3 c = glm::mix(pine, grey, std::clamp(weather + r.range(-0.15f, 0.15f), 0.0f, 1.0f)) * r.range(0.85f, 1.08f);
            const float z0 = -h.z + r.range(-0.2f, 0.25f), z1 = h.z + r.range(-0.25f, 0.2f);
            if (y0 > top * 0.7f && r.chance(0.35f))
                wx = std::max(0.5f, wx - r.range(0.2f, 0.6f)); // stepped in at the top
            mb.box({-wx + 0.02f, y0, z0 + 0.03f}, {wx - 0.02f, y0 + course, z1 - 0.03f}, c * 0.8f, Material::Plain);
            // The board ends, each its own width, standing a little proud or short, a dark crack between.
            for (const float end : {-1.0f, 1.0f}) {
                const float ze = end < 0.0f ? z0 : z1;
                for (int row = 0; row < rows; ++row)
                for (float x = -wx + 0.02f; x < wx - 0.08f;) {
                    const float bw = std::min(r.range(0.15f, 0.35f), wx - 0.02f - x);
                    const float zz = ze + end * r.range(-0.02f, 0.06f);
                    const glm::vec3 ec = glm::mix(glm::mix(endGrain, c, 0.45f), grey, std::clamp(weather * 0.8f + r.range(-0.1f, 0.2f), 0.0f, 1.0f)) *
                                         r.range(0.82f, 1.0f);
                    const float yb = y0 + float(row) * board;
                    const glm::vec3 p0{x + 0.008f, yb + 0.005f, zz}, p1{x + bw - 0.008f, yb + board - 0.005f, zz};
                    if (end > 0.0f)
                        mb.quad({p0.x, p0.y, zz}, {p1.x, p0.y, zz}, {p1.x, p1.y, zz}, {p0.x, p1.y, zz}, ec, Material::Plain);
                    else
                        mb.quad({p1.x, p0.y, zz}, {p0.x, p0.y, zz}, {p0.x, p1.y, zz}, {p1.x, p1.y, zz}, ec, Material::Plain);
                    if (std::abs(zz - ze) > 0.01f) // a board standing proud: its sides
                        mb.box({p0.x, p0.y, std::min(zz, ze)}, {p1.x, p1.y, std::max(zz, ze)}, c, Material::Plain);
                    x += bw;
                }
            }
            y0 += course;
            for (const float z : {-h.z + 0.4f, 0.0f, h.z - 0.4f}) // the sticks
                mb.box({-wx - 0.04f, y0, z - 0.03f}, {wx + 0.04f, y0 + 0.035f, z + 0.03f}, glm::vec3(0.28f, 0.22f, 0.15f), Material::Plain);
            y0 += 0.035f;
        }
        // Covered or not: loose planks laid sloping on props (the water runs off), gaps between them and the
        // ends ragged; broad boards weighed down with a timber; or nothing, the top boards open to the sky.
        const int lid = int(r.range(0.0f, 3.0f));
        if (lid == 0) {
            const float lift = r.range(0.25f, 0.45f);
            for (float x = -wx - 0.15f; x < wx + 0.1f;) {
                const float pw = r.range(0.2f, 0.32f);
                const float za = -h.z - r.range(0.1f, 0.5f), zb = h.z + r.range(0.1f, 0.5f);
                const glm::vec3 pc = glm::mix(pine, grey, 0.8f) * r.range(0.5f, 0.75f);
                const float ya = y0 + 0.05f + lift * (za + h.z) / (2.0f * h.z), yb = y0 + 0.05f + lift * (zb + h.z) / (2.0f * h.z);
                const glm::vec3 a{x, ya, za}, b2{x + pw - 0.03f, ya, za}, c2{x + pw - 0.03f, yb, zb}, d{x, yb, zb};
                mb.quad(a, d, c2, b2, pc, Material::Plain);
                mb.quad(a, b2, c2, d, pc * 0.7f, Material::Plain);
                x += pw;
            }
            mb.box({-wx + 0.1f, y0, h.z - 0.3f}, {wx - 0.1f, y0 + lift, h.z}, glm::vec3(0.28f, 0.22f, 0.15f), Material::Plain); // the prop
        } else if (lid == 1) {
            mb.box({-wx - 0.1f, y0, -h.z - 0.15f}, {wx + 0.1f, y0 + 0.04f, h.z + 0.15f}, glm::mix(pine, grey, 0.9f) * 0.55f, Material::Plain);
            for (const float z : {-h.z * 0.5f, h.z * 0.5f}) // timbers laid across to hold it down
                mb.box({-wx - 0.2f, y0 + 0.04f, z - 0.1f}, {wx + 0.2f, y0 + 0.24f, z + 0.1f}, glm::vec3(0.3f, 0.24f, 0.17f), Material::Plain);
        } else {
            for (float x = -wx + 0.02f; x < wx - 0.08f;) { // the top course's boards, open
                const float bw = std::min(r.range(0.12f, 0.3f), wx - 0.02f - x);
                const glm::vec3 c = glm::mix(pine, grey, std::clamp(weather + r.range(-0.1f, 0.25f), 0.0f, 1.0f)) * r.range(0.8f, 1.05f);
                mb.box({x + 0.01f, y0, -h.z + r.range(-0.15f, 0.2f)}, {x + bw - 0.01f, y0 + 0.05f, h.z + r.range(-0.2f, 0.15f)}, c, Material::Plain);
                x += bw;
            }
        }
    }
    const glm::vec3 z(std::sin(y.yaw), 0, std::cos(y.yaw)), x(z.z, 0, -z.x);
    mb.transformFrom(first, glm::mat3(x, glm::vec3(0, 1, 0), z), {y.position.x, 0.0f, y.position.y});
}

// The river's buildings, our own after period engravings and photographs of the river before the fire:
// - a warehouse: brick or plank walls, rows of small windows, loading doors on the long sides, a low
//   gable roof;
// - a grain elevator: a tall plain timber tower, sheathed in boards, its long roof crowned by a cupola
//   that runs the length of it (the bucket elevators' head house), a low shed beside it at the dock;
// - a freight car: a wooden box car on its trucks, oxide red.
// Built along +Z (its long way) with its middle at the origin on the ground, then turned.
void harbourBuilding(MeshBuilder& mb, const HarbourBuilding& hb)
{
    Random r(hb.seed);
    const size_t first = mb.vertexCount();
    const glm::vec3 h = hb.halfSize;
    auto gable = [&](float x, float y0, float z, float rise, float over, const glm::vec3& roof, const glm::vec3& wall) {
        for (const float s : {-1.0f, 1.0f}) {
            const glm::vec3 e(s * (x + over), y0 - over * 0.4f, 0.0f), top(0.0f, y0 + rise, 0.0f);
            const glm::vec3 a = e + glm::vec3(0, 0, -z - over), b = e + glm::vec3(0, 0, z + over), c = top + glm::vec3(0, 0, z + over),
                            d = top + glm::vec3(0, 0, -z - over);
            if (s > 0)
                mb.quad(a, d, c, b, roof, Material::Plain);
            else
                mb.quad(a, b, c, d, roof, Material::Plain);
        }
        for (const float s : {-1.0f, 1.0f}) {
            mb.triangle({-x, y0, s * z}, {x, y0, s * z}, {0.0f, y0 + rise, s * z}, wall, Material::Plain);
            mb.triangle({x, y0, s * z}, {-x, y0, s * z}, {0.0f, y0 + rise, s * z}, wall, Material::Plain);
        }
    };
    auto windows = [&](float x, float z, float y0, float y1, float every, const glm::vec3& c) { // on both long sides
        for (float y = y0; y < y1; y += 3.2f)
            for (float t = -z + every * 0.5f; t < z - 1.0f; t += every)
                for (const float s : {-1.0f, 1.0f})
                    mb.box({s * x - 0.05f, y, t - 0.45f}, {s * x + 0.05f, y + 1.4f, t + 0.45f}, c, Material::Plain);
    };
    switch (hb.kind) {
    case HarbourBuildingKind::Warehouse: {
        const bool brick = r.chance(0.45f);
        const glm::vec3 wall = brick ? glm::vec3(0.4f, 0.2f, 0.14f) * r.range(0.8f, 1.05f) : glm::vec3(0.38f, 0.31f, 0.23f) * r.range(0.75f, 1.05f);
        const glm::vec3 roof{0.2f, 0.18f, 0.17f}, dark{0.06f, 0.05f, 0.05f};
        const float wallH = h.y * 2.0f;
        mb.box({-h.x, 0.0f, -h.z}, {h.x, wallH, h.z}, wall, Material::Plain);
        if (!brick) // board and batten
            for (float t = -h.z + 0.6f; t < h.z; t += 0.6f)
                for (const float s : {-1.0f, 1.0f})
                    mb.box({s * h.x - 0.03f, 0.0f, t - 0.03f}, {s * h.x + 0.03f, wallH, t + 0.03f}, wall * 0.75f, Material::Plain);
        windows(h.x, h.z, 3.6f, wallH - 1.6f, 3.5f, dark);
        for (float t = -h.z + 4.0f; t < h.z - 3.0f; t += 8.0f) // loading doors
            for (const float s : {-1.0f, 1.0f})
                mb.box({s * h.x - 0.08f, 0.0f, t - 1.4f}, {s * h.x + 0.08f, 3.0f, t + 1.4f}, glm::vec3(0.22f, 0.17f, 0.12f), Material::Plain);
        gable(h.x, wallH, h.z, h.x * 0.35f, 0.3f, roof, wall);
        mb.box({-h.x - 1.2f, 0.0f, -h.z}, {-h.x, 0.9f, h.z}, glm::vec3(0.3f, 0.25f, 0.19f), Material::Plain); // the loading platform
        break;
    }
    case HarbourBuildingKind::Elevator: {
        const glm::vec3 boards = glm::vec3(0.34f, 0.3f, 0.26f) * r.range(0.75f, 1.0f), roof{0.17f, 0.16f, 0.15f};
        const float body = h.y * 2.0f * 0.78f, cupW = h.x * 0.45f, cupH = h.y * 2.0f - body;
        mb.box({-h.x, 0.0f, -h.z}, {h.x, body, h.z}, boards, Material::Plain);
        for (float y = 0.5f; y < body; y += 0.45f) // the sheathing's courses
            for (const float s : {-1.0f, 1.0f})
                mb.box({s * h.x - 0.025f, y, -h.z}, {s * h.x + 0.025f, y + 0.04f, h.z}, boards * 0.7f, Material::Plain);
        windows(h.x, h.z, 6.0f, body - 3.0f, 5.5f, glm::vec3(0.05f));
        gable(h.x, body, h.z, h.x * 0.25f, 0.25f, roof, boards);
        // The cupola along the ridge, with its own windows and roof.
        mb.box({-cupW, body + h.x * 0.15f, -h.z * 0.85f}, {cupW, body + cupH * 0.8f, h.z * 0.85f}, boards * 0.92f, Material::Plain);
        windows(cupW, h.z * 0.85f, body + h.x * 0.25f + 0.8f, body + cupH * 0.8f - 1.4f, 3.0f, glm::vec3(0.05f));
        gable(cupW, body + cupH * 0.8f, h.z * 0.85f, cupW * 0.5f, 0.2f, roof, boards);
        // The spouts that load a ship's hold, leaning out over the dock side.
        for (float t = -h.z + 5.0f; t < h.z - 3.0f; t += 9.0f) {
            const glm::vec3 a{-h.x, body * 0.7f, t}, b{-h.x - 7.0f, 3.0f, t};
            const glm::vec3 d = glm::normalize(b - a), sd = glm::normalize(glm::cross(d, glm::vec3(0, 0, 1)));
            mb.loft({{a, 0.22f, 0.22f, boards * 0.6f}, {b, 0.18f, 0.18f, boards * 0.6f}}, sd, glm::cross(sd, d), 6, Material::Plain);
        }
        // The low shed at its foot, toward the dock.
        mb.box({-h.x - 6.0f, 0.0f, -h.z * 0.7f}, {-h.x, 4.5f, h.z * 0.7f}, boards * 0.85f, Material::Plain);
        break;
    }
    case HarbourBuildingKind::FreightCar: {
        const glm::vec3 oxide = glm::vec3(0.36f, 0.12f, 0.07f) * r.range(0.75f, 1.05f), iron{0.06f}, roof{0.2f, 0.16f, 0.13f};
        mb.box({-1.3f, 1.0f, -4.4f}, {1.3f, 3.6f, 4.4f}, oxide, Material::Plain);
        for (float t = -4.2f; t < 4.3f; t += 0.55f) // the boards' battens
            for (const float s : {-1.0f, 1.0f})
                mb.box({s * 1.3f - 0.02f, 1.0f, t - 0.02f}, {s * 1.3f + 0.02f, 3.6f, t + 0.02f}, oxide * 0.75f, Material::Plain);
        for (const float s : {-1.0f, 1.0f})
            mb.box({s * 1.3f - 0.04f, 1.2f, -0.9f}, {s * 1.3f + 0.04f, 3.4f, 0.9f}, oxide * 0.85f, Material::Plain); // the sliding door
        mb.box({-1.4f, 3.6f, -4.5f}, {1.4f, 3.75f, 4.5f}, roof, Material::Plain);
        mb.box({-0.3f, 3.75f, -4.5f}, {0.3f, 3.82f, 4.5f}, glm::vec3(0.3f, 0.24f, 0.17f), Material::Plain); // the running board
        for (const float z : {-3.0f, 3.0f}) { // the trucks and their wheels
            mb.box({-1.0f, 0.55f, z - 1.0f}, {1.0f, 1.0f, z + 1.0f}, iron, Material::Metal);
            for (const float dz : {-0.7f, 0.7f})
                for (const float x : {-0.72f, 0.72f})
                    mb.loft({{{x - 0.06f, 0.42f, z + dz}, 0.42f, 0.42f, iron}, {{x + 0.06f, 0.42f, z + dz}, 0.42f, 0.42f, iron}}, {0, 1, 0}, {0, 0, 1}, 12,
                            Material::Metal);
        }
        break;
    }
    }
    const glm::vec3 z(std::sin(hb.yaw), 0, std::cos(hb.yaw)), x(z.z, 0, -z.x);
    mb.transformFrom(first, glm::mat3(x, glm::vec3(0, 1, 0), z), {hb.position.x, 0.0f, hb.position.y});
}

// A railway siding laid on the mud: sleepers every 0.6 m and the two rails at standard gauge.
void siding(MeshBuilder& mb, glm::vec2 a, glm::vec2 b, uint64_t seed)
{
    Random r(seed);
    const glm::vec2 d = glm::normalize(b - a), n(-d.y, d.x);
    const float len = glm::length(b - a);
    for (float t = 0.3f; t < len; t += 0.6f) {
        const glm::vec2 c = a + d * t;
        const glm::vec2 p0 = c - n * 1.3f - d * 0.11f, p1 = c + n * 1.3f + d * 0.11f;
        mb.box({std::min(p0.x, p1.x), 0.02f, std::min(p0.y, p1.y)}, {std::max(p0.x, p1.x), 0.16f, std::max(p0.y, p1.y)},
               glm::vec3(0.2f, 0.16f, 0.12f) * r.range(0.8f, 1.1f), Material::Plain);
    }
    for (const float s : {-0.7175f, 0.7175f}) {
        const glm::vec2 p0 = a + n * (s - 0.035f), p1 = b + n * (s + 0.035f);
        mb.box({std::min(p0.x, p1.x), 0.16f, std::min(p0.y, p1.y)}, {std::max(p0.x, p1.x), 0.3f, std::max(p0.y, p1.y)}, glm::vec3(0.16f, 0.13f, 0.11f),
               Material::Metal);
    }
}

// A lake schooner, bow to +Z, the waterline at y = 0: a black hull with a pale sheer strake, copper below the
// water, a deckhouse aft, two masts with topmasts and the bowsprit, gaff sails furled on their booms or set.
redline::MeshData schooner(uint64_t seed, bool sails)
{
    MeshBuilder mb;
    Random r(seed);
    const float L = r.range(34.0f, 40.0f), B = r.range(3.6f, 4.1f), deck = 1.7f, keel = -2.4f;
    static const glm::vec3 hulls[] = {{0.03f, 0.03f, 0.035f}, {0.03f, 0.03f, 0.035f}, {0.18f, 0.2f, 0.16f}, {0.55f, 0.52f, 0.46f}};
    const glm::vec3 hull = hulls[r.next() % 4], strake{0.78f, 0.74f, 0.62f}, copper{0.32f, 0.2f, 0.12f}, wood{0.45f, 0.36f, 0.24f},
                    canvas{0.66f, 0.62f, 0.54f}, spar{0.36f, 0.28f, 0.18f}, line{0.1f, 0.09f, 0.08f};
    // Stations from stern to bow: how full the section is (0..1 of the beam) and how the deck edge rises.
    const int S = 14, K = 7;
    std::vector<std::vector<glm::vec3>> side(S + 1);
    for (int i = 0; i <= S; ++i) {
        const float t = float(i) / float(S), z = -L * 0.5f + L * t;
        const float full = t < 0.15f ? 0.78f + 1.4f * t : t < 0.55f ? 1.0f : std::cos((t - 0.55f) / 0.45f * kPi * 0.5f) * 0.97f + 0.03f;
        const float sheer = deck + 0.5f * (t - 0.5f) * (t - 0.5f) * 4.0f * 0.6f + (t > 0.9f ? (t - 0.9f) * 6.0f : 0.0f);
        for (int k = 0; k <= K; ++k) {
            const float a = float(k) / float(K) * kPi * 0.5f;
            const float x = B * full * std::pow(std::cos(a), 0.5f);
            const float y = sheer - (sheer - keel * (0.6f + 0.4f * full)) * std::sin(a);
            side[size_t(i)].push_back({x, y, z});
        }
    }
    for (const float s : {-1.0f, 1.0f})
        for (int i = 0; i < S; ++i)
            for (int k = 0; k < K; ++k) {
                glm::vec3 a = side[size_t(i)][size_t(k)], b = side[size_t(i + 1)][size_t(k)], c = side[size_t(i + 1)][size_t(k + 1)],
                          d = side[size_t(i)][size_t(k + 1)];
                a.x *= s, b.x *= s, c.x *= s, d.x *= s;
                const float y = (a.y + c.y) * 0.5f;
                const glm::vec3 colour = k == 0 ? strake : y < 0.1f ? copper : hull;
                if (s > 0)
                    mb.quad(a, b, c, d, colour, Material::Plain);
                else
                    mb.quad(a, d, c, b, colour, Material::Plain);
            }
    // The deck, the transom, the bulwarks.
    for (int i = 0; i < S; ++i) {
        const glm::vec3 a = side[size_t(i)][0], b = side[size_t(i + 1)][0];
        mb.quad({-b.x, b.y - 0.05f, b.z}, {b.x, b.y - 0.05f, b.z}, {a.x, a.y - 0.05f, a.z}, {-a.x, a.y - 0.05f, a.z}, wood, Material::Plain);
        for (const float s : {-1.0f, 1.0f}) {
            const glm::vec3 p(s * a.x, a.y, a.z), q(s * b.x, b.y, b.z), up(0, 0.75f, 0);
            mb.quad(p, q, q + up, p + up, hull, Material::Plain); // both faces: the bulwark is seen from the deck too
            mb.quad(q, p, p + up, q + up, s > 0 ? hull : hull, Material::Plain);
        }
    }
    {
        const auto& st = side[0];
        for (int k = 0; k < K; ++k)
            mb.quad({-st[size_t(k)].x, st[size_t(k)].y, st[0].z}, {st[size_t(k)].x, st[size_t(k)].y, st[0].z},
                    {st[size_t(k + 1)].x, st[size_t(k + 1)].y, st[0].z}, {-st[size_t(k + 1)].x, st[size_t(k + 1)].y, st[0].z}, hull, Material::Plain);
        mb.box({-st[0].x, st[0].y, st[0].z - 0.02f}, {st[0].x, st[0].y + 0.75f, st[0].z + 0.06f}, hull, Material::Plain);
    }
    // Deckhouse and hatches.
    mb.box({-1.6f, deck, -L * 0.5f + 3.0f}, {1.6f, deck + 1.9f, -L * 0.5f + 8.0f}, glm::vec3(0.72f, 0.68f, 0.58f), Material::Plain);
    mb.box({-1.8f, deck + 1.9f, -L * 0.5f + 2.8f}, {1.8f, deck + 2.0f, -L * 0.5f + 8.2f}, spar, Material::Plain);
    for (const float z : {-2.0f, 4.5f})
        mb.box({-1.3f, deck, z - 1.2f}, {1.3f, deck + 0.6f, z + 1.2f}, wood * 0.8f, Material::Plain);
    // Masts, topmasts, bowsprit and jib-boom; booms and gaffs.
    const float mastZ[2] = {L * 0.18f, -L * 0.1f}, mastH[2] = {deck + 22.0f, deck + 23.0f};
    const glm::vec3 bow(0, deck + 0.9f, L * 0.5f);
    tube(mb, bow, bow + glm::vec3(0, 2.2f, 11.0f), 0.2f, spar);
    for (int m = 0; m < 2; ++m) {
        const glm::vec3 foot(0, deck, mastZ[m]), head(0, mastH[m], mastZ[m]);
        tube(mb, foot, head, 0.3f, spar, 8);
        tube(mb, head, head + glm::vec3(0, 9.0f, 0), 0.14f, spar, 6);
        const float boomLen = m == 0 ? L * 0.26f : L * 0.42f;
        const glm::vec3 boomEnd = foot + glm::vec3(0, 2.4f, -boomLen), gaffFoot = foot + glm::vec3(0, mastH[m] - deck - 2.5f, 0);
        const glm::vec3 gaffEnd = gaffFoot + glm::vec3(0, 4.0f, -boomLen * 0.75f);
        tube(mb, foot + glm::vec3(0, 2.4f, 0), boomEnd, 0.15f, spar);
        tube(mb, gaffFoot, gaffEnd, 0.12f, spar);
        if (sails) { // the gaff sail set, both faces, a little full
            const glm::vec3 a = foot + glm::vec3(0, 2.5f, -0.3f), b = boomEnd + glm::vec3(0, 0.1f, 0), c = gaffEnd, d = gaffFoot + glm::vec3(0, 0, -0.3f);
            const glm::vec3 belly(0.5f, 0, 0);
            mb.quad(a, b, c + belly, d + belly, canvas, Material::Plain);
            mb.quad(d + belly, c + belly, b, a, canvas * 0.92f, Material::Plain);
        } else { // furled along the boom
            tube(mb, foot + glm::vec3(0, 2.7f, -0.4f), boomEnd + glm::vec3(0, 0.3f, 0.4f), 0.27f, canvas * 0.9f, 8);
        }
        // Shrouds down to the rails.
        for (const float s : {-1.0f, 1.0f})
            for (const float dz : {-0.8f, 0.4f})
                tube(mb, head + glm::vec3(0, -1.0f, 0), glm::vec3(s * B * 0.95f, deck + 0.7f, mastZ[m] + dz), 0.03f, line, 4);
    }
    // Stays from the foremast to the jib-boom; jibs set, or stowed on the bowsprit.
    const glm::vec3 foreHead(0, mastH[0] + 8.0f, mastZ[0]), jibTip = bow + glm::vec3(0, 2.2f, 11.0f);
    tube(mb, foreHead, jibTip, 0.03f, line, 4);
    tube(mb, glm::vec3(0, mastH[1], mastZ[1]), glm::vec3(0, mastH[0], mastZ[0]), 0.03f, line, 4);
    if (sails) {
        const glm::vec3 tack = bow + glm::vec3(0, 1.0f, 4.0f), clew = glm::vec3(1.2f, deck + 3.0f, mastZ[0] + 2.0f);
        mb.triangle(tack, clew, foreHead - glm::vec3(0, 6.0f, -1.0f), canvas, Material::Plain);
        mb.triangle(tack, foreHead - glm::vec3(0, 6.0f, -1.0f), clew, canvas * 0.92f, Material::Plain);
    } else {
        tube(mb, bow + glm::vec3(0, 0.4f, 0.5f), bow + glm::vec3(0, 1.9f, 9.0f), 0.2f, canvas * 0.9f, 8);
    }
    return std::move(mb.data());
}

} // namespace

bool periodHarbour(const World& world)
{
    const WorldSettings& s = world.settings();
    return s.town == Town::ShyTown && s.year > 0 && s.year < 1885 && !world.springfield();
}

glm::vec2 shipAt(const HarbourShip& ship, double seconds, float* yaw)
{
    if (yaw)
        *yaw = ship.yaw;
    if (!ship.underSail)
        return ship.position;
    const double run = std::fmod(double(kSailSpeed) * seconds + double(ship.seed % 5000), double(kSailRange) * 2.0);
    return ship.position + ship.heading * float(run - double(kSailRange));
}

Harbour planHarbour(const World& w)
{
    Harbour h;
    if (!periodHarbour(w))
        return h;
    // The river's mouth: the end of a river that opens on the lake (open water ahead and on both hands),
    // the one nearest the middle of town.
    glm::vec3 spawn, look;
    w.findSpawn(spawn, look);
    const Island::River* river = nullptr;
    bool fromEnd = false;
    float best = 1e30f;
    for (const Island::River& r : w.island().rivers()) {
        const size_t n = r.points.size();
        if (n < 2)
            continue;
        for (int end = 0; end < 2; ++end) {
            const glm::vec2 e = end ? r.points[n - 1] : r.points[0], before = end ? r.points[n - 2] : r.points[1];
            const glm::vec2 out = glm::normalize(e - before), side = perpOf(out);
            bool lake = true;
            for (const float ahead : {150.0f, 400.0f})
                for (const float across : {-300.0f, 0.0f, 300.0f})
                    lake = lake && deepWater(w, e + out * ahead + side * across);
            const float d = glm::length(e - glm::vec2(spawn.x, spawn.z));
            if (lake && d < best) {
                best = d;
                h.mouth = e;
                h.out = out;
                river = &r;
                fromEnd = end == 1;
            }
        }
    }
    if (!river || best > 6000.0f)
        return {};
    const glm::vec2 out = h.out, n = perpOf(out);
    const float channel = river->halfWidth;
    // The shore line: from the mouth back up the river's banks to the first dry ground on each hand.
    auto pierFrom = [&](glm::vec2 line, float length, float halfWidth, bool light) {
        glm::vec2 shore;
        if (!shoreAlong(w, line - out * 400.0f, out, 900.0f, shore))
            return;
        HarbourPier p;
        p.from = shore - out * 14.0f;
        p.halfWidth = halfWidth;
        float t = 0.0f;
        while (t < length && deepWater(w, shore + out * (t + 6.0f)))
            t += 6.0f;
        p.to = shore + out * t;
        p.light = light;
        if (t > 30.0f)
            h.piers.push_back(p);
    };
    // The harbour piers along both sides of the channel, the north one longer with the light on its end.
    for (const float s : {1.0f, -1.0f})
        pierFrom(h.mouth + n * (s * (channel + 5.5f)), s > 0 ? 330.0f : 250.0f, 5.0f, s > 0);
    // Wharves out from the lake shore either side, a few hundred metres apart.
    for (int k = -3; k <= 3; ++k)
        if (k != 0)
            pierFrom(h.mouth + n * (float(k) * 260.0f), 110.0f, 4.0f, false);
    Random rng(hashOf(w.settings().seed, 0x5c0, uint64_t(w.settings().year)));
    auto add = [&](glm::vec2 at, float yaw) {
        HarbourShip ship;
        ship.position = at;
        ship.yaw = yaw;
        ship.seed = rng.next();
        h.ships.push_back(ship);
    };
    // Moored two and three deep along the river walls, as the engravings show it, bows to the lake,
    // leaving the channel down the middle clear. Up to a kilometre in from the mouth.
    {
        std::vector<glm::vec2> pts = river->points;
        if (fromEnd)
            std::reverse(pts.begin(), pts.end()); // from the mouth upstream
        float walked = 0.0f;
        for (size_t i = 0; i + 1 < pts.size() && walked < 1000.0f; ++i) {
            const glm::vec2 a = pts[i], b = pts[i + 1], d = glm::normalize(b - a), side = perpOf(d);
            const float len = glm::length(b - a), yaw = std::atan2(-d.x, -d.y);
            for (float t = 60.0f; t + 25.0f < len && walked + t < 1000.0f; t += 44.0f)
                for (const float s : {-1.0f, 1.0f}) {
                    if (!rng.chance(0.72f))
                        continue;
                    const glm::vec2 at = a + d * t + side * (s * (channel - 4.6f));
                    if (deepWater(w, at) && deepWater(w, at + d * 18.0f) && deepWater(w, at - d * 18.0f))
                        add(at, yaw + rng.range(-0.01f, 0.01f));
                }
            walked += len;
        }
    }
    // Alongside the wharves, on both faces.
    for (const HarbourPier& p : h.piers) {
        if (p.halfWidth > 4.5f) // the harbour piers keep the channel clear
            continue;
        const glm::vec2 d = glm::normalize(p.to - p.from), side = perpOf(d);
        const float len = glm::length(p.to - p.from);
        if (len < 70.0f)
            continue;
        for (const float s : {-1.0f, 1.0f})
            if (rng.chance(0.7f)) {
                const glm::vec2 at = p.from + d * (len - 22.0f) + side * (s * (p.halfWidth + 4.8f));
                if (deepWater(w, at) && deepWater(w, at + d * 18.0f) && deepWater(w, at - d * 18.0f))
                    add(at, std::atan2(d.x, d.y));
            }
    }
    // Lumber yards and sheds on the open banks of the river (today's riverside lawns), back from the dock
    // face, for its first kilometre and a half: piles of boards in rows with alleys between them, a shed
    // here and there. Shy Town was the lumber market of the lakes; the yards lined its river.
    {
        // The open blocks beside the river's first kilometre and a half.
        std::vector<std::pair<int, int>> blocks;
        std::vector<glm::vec2> pts = river->points;
        if (fromEnd)
            std::reverse(pts.begin(), pts.end());
        float walked = 0.0f;
        for (size_t i = 0; i + 1 < pts.size() && walked < 1500.0f; ++i) {
            const glm::vec2 a = pts[i], b = pts[i + 1], d = glm::normalize(b - a), side = perpOf(d);
            const float len = glm::length(b - a);
            for (float t = 0.0f; t < len && walked + t < 1500.0f; t += 20.0f)
                for (const float s : {-1.0f, 1.0f})
                    for (float off = channel + 6.0f; off < channel + 150.0f; off += 20.0f) {
                        const glm::vec2 at = a + d * t + side * (s * off);
                        const std::pair<int, int> k{w.blockX(at.x), w.blockZ(at.y)};
                        if (std::find(blocks.begin(), blocks.end(), k) == blocks.end())
                            blocks.push_back(k);
                    }
            walked += len;
        }
        // Each open block by the river becomes a yard: on the side toward the river a row of warehouses
        // and grain elevators (Shy Town shipped the prairie's grain), behind them a railway siding with
        // freight cars on it, and the rest lumber piles in rows, alleys between them for the wagons. All of it
        // on trodden mud.
        auto toRiver = [&](glm::vec2 p) {
            float best = 1e9f;
            for (size_t i = 0; i + 1 < pts.size(); ++i) {
                const glm::vec2 a = pts[i], ab = pts[i + 1] - a;
                const float u = std::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
                best = std::min(best, glm::length(p - (a + ab * u)));
            }
            return best;
        };
        auto usable = [&](const BlockPlan& bp, glm::vec2 at, float r) {
            for (const glm::vec2 c : {glm::vec2(-r, -r), glm::vec2(r, -r), glm::vec2(-r, r), glm::vec2(r, r), glm::vec2(0, 0)})
                if (w.island().heightAt(at + c) < -0.4f)
                    return false;
            return bp.kind != BlockKind::Shore || w.island().shoreDistance(at) > 22.0f + r; // keep off the beach
        };
        for (const auto& [bx, bz] : blocks) {
            const BlockPlan bp = w.planBlock(bx, bz);
            if (bp.kind != BlockKind::Park && bp.kind != BlockKind::River && bp.kind != BlockKind::Shore)
                continue;
            if (bp.x1 - bp.x0 < 40.0f || bp.z1 - bp.z0 < 40.0f)
                continue;
            // The side nearest the river: 0 low z, 1 high z, 2 low x, 3 high x.
            const glm::vec2 mids[4] = {{(bp.x0 + bp.x1) * 0.5f, bp.z0}, {(bp.x0 + bp.x1) * 0.5f, bp.z1}, {bp.x0, (bp.z0 + bp.z1) * 0.5f}, {bp.x1, (bp.z0 + bp.z1) * 0.5f}};
            int side = 0;
            for (int k = 1; k < 4; ++k)
                if (toRiver(mids[k]) < toRiver(mids[side]))
                    side = k;
            const bool edgeX = side < 2;                                  // the side runs along x
            const glm::vec2 alongE = edgeX ? glm::vec2(1, 0) : glm::vec2(0, 1);
            const glm::vec2 inward = side == 0 ? glm::vec2(0, 1) : side == 1 ? glm::vec2(0, -1) : side == 2 ? glm::vec2(1, 0) : glm::vec2(-1, 0);
            const float e0 = edgeX ? bp.x0 : bp.z0, e1 = edgeX ? bp.x1 : bp.z1;
            const glm::vec2 edge = mids[side];
            const float depth = edgeX ? bp.z1 - bp.z0 : bp.x1 - bp.x0;
            const float yawAlong = std::atan2(alongE.x, alongE.y);
            // Buildings turned so their dock side (local -x) faces the river.
            const glm::vec2 localX(std::cos(yawAlong), -std::sin(yawAlong));
            const float yawDock = glm::dot(localX, inward) > 0.0f ? yawAlong : yawAlong + kPi;
            const size_t firstThing = h.yards.size(), firstBuilding = h.buildings.size();
            // The row along the river side.
            for (float t = e0 + 3.0f; t < e1 - 10.0f;) {
                HarbourBuilding hb;
                hb.seed = rng.next();
                const bool elevator = rng.chance(0.3f) && toRiver(mids[side]) < 70.0f;
                hb.kind = elevator ? HarbourBuildingKind::Elevator : HarbourBuildingKind::Warehouse;
                const float len = elevator ? rng.range(38.0f, 52.0f) : rng.range(18.0f, 40.0f);
                const float deep = elevator ? rng.range(19.0f, 24.0f) : rng.range(13.0f, 18.0f);
                if (t + len > e1 - 3.0f)
                    break;
                hb.halfSize = {deep * 0.5f, elevator ? rng.range(14.0f, 17.0f) : rng.range(4.0f, 6.5f), len * 0.5f};
                const float axisPos = t + len * 0.5f;
                hb.position = (edgeX ? glm::vec2(axisPos, edge.y) : glm::vec2(edge.x, axisPos)) + inward * (3.0f + deep * 0.5f);
                hb.yaw = yawDock;
                bool fits = true;
                for (const float u : {-1.0f, 1.0f})
                    for (const float v : {-1.0f, 0.0f, 1.0f})
                        fits = fits && usable(bp, hb.position + inward * (u * deep * 0.5f) + alongE * (v * len * 0.5f), 0.5f);
                if (fits)
                    h.buildings.push_back(hb);
                t += len + rng.range(3.0f, 9.0f);
            }
            // The siding behind them, and freight cars standing on it.
            const float trackIn = 25.0f;
            if (depth > 45.0f) {
                const glm::vec2 a = (edgeX ? glm::vec2(e0 + 1.0f, edge.y) : glm::vec2(edge.x, e0 + 1.0f)) + inward * trackIn;
                const glm::vec2 b = (edgeX ? glm::vec2(e1 - 1.0f, edge.y) : glm::vec2(edge.x, e1 - 1.0f)) + inward * trackIn;
                if (usable(bp, a, 1.0f) && usable(bp, b, 1.0f) && usable(bp, (a + b) * 0.5f, 1.0f)) {
                    h.sidings.push_back({a, b});
                    for (float t = 6.0f; t + 6.0f < glm::length(b - a); t += 10.5f)
                        if (rng.chance(0.5f)) {
                            HarbourBuilding car;
                            car.kind = HarbourBuildingKind::FreightCar;
                            car.seed = rng.next();
                            car.position = a + alongE * t;
                            car.yaw = yawAlong;
                            car.halfSize = {1.35f, 1.9f, 4.6f};
                            h.buildings.push_back(car);
                        }
                }
            }
            // Lumber piles in the rest of the block.
            const float pileStart = depth > 45.0f ? trackIn + 4.5f : 24.0f;
            for (float x = bp.x0 + 6.0f; x < bp.x1 - 6.0f; x += edgeX ? 9.0f : 8.5f)
                for (float z = bp.z0 + 6.0f; z < bp.z1 - 6.0f; z += edgeX ? 8.5f : 9.0f) {
                    const glm::vec2 at(x, z);
                    if (glm::dot(at - edge, inward) < pileStart)
                        continue;
                    if (!usable(bp, at, 4.5f) || !rng.chance(0.8f))
                        continue;
                    HarbourYardThing y;
                    y.position = at + glm::vec2(rng.range(-0.4f, 0.4f), rng.range(-0.4f, 0.4f));
                    y.yaw = yawAlong + rng.range(-0.03f, 0.03f);
                    y.seed = rng.next();
                    y.shed = rng.chance(0.07f);
                    y.halfSize = y.shed ? glm::vec3(3.4f, 3.0f, 4.0f) : glm::vec3(rng.range(1.6f, 2.5f), rng.range(1.1f, 2.7f), rng.range(2.6f, 3.4f));
                    h.yards.push_back(y);
                }
            if (h.yards.size() > firstThing || h.buildings.size() > firstBuilding || bp.kind == BlockKind::River) {
                // The whole block is trodden mud (short of the beach), and so are the strips round it where no street runs.
                h.yardGround.push_back({bp.x0, bp.z0, bp.x1, bp.z1});
                const float rw = w.roadWidth();
                // (the river side's always: no street ran along the docks then, whatever runs there later)
                if (w.roadX(bx, bz) == RoadKind::None || side == 0)
                    h.yardGround.push_back({bp.x0, bp.z0 - rw, bp.x1, bp.z0});
                if (w.roadX(bx, bz + 1) == RoadKind::None || side == 1)
                    h.yardGround.push_back({bp.x0, bp.z1, bp.x1, bp.z1 + rw});
                if (w.roadZ(bx, bz) == RoadKind::None || side == 2)
                    h.yardGround.push_back({bp.x0 - rw, bp.z0, bp.x0, bp.z1});
                if (w.roadZ(bx + 1, bz) == RoadKind::None || side == 3)
                    h.yardGround.push_back({bp.x1, bp.z0, bp.x1 + rw, bp.z1});
            }
        }
    }
    // At anchor off the harbour, all swung the same way to the wind.
    const float windYaw = std::atan2(out.x, out.y) + rng.range(-0.6f, 0.6f);
    for (int i = 0; i < 7; ++i) {
        const glm::vec2 at = h.mouth + out * rng.range(520.0f, 950.0f) + n * rng.range(-800.0f, 800.0f);
        if (deepWater(w, at))
            add(at, windYaw + rng.range(-0.15f, 0.15f));
    }
    // A few under sail along the shore, on a course clear of shoals the whole way (a hull either side of it).
    auto clearLane = [&](float d) {
        for (float t = -kSailRange - 40.0f; t <= kSailRange + 40.0f; t += 20.0f)
            for (const float off : {-30.0f, 0.0f, 30.0f})
                if (!deepWater(w, h.mouth + out * (d + off) + n * t))
                    return false;
        return true;
    };
    std::vector<float> lanes;
    for (float d = 1200.0f; d < 4000.0f && lanes.size() < 3; d += 150.0f)
        if (clearLane(d))
            lanes.push_back(d);
    for (size_t i = 0; i < lanes.size(); ++i) {
        HarbourShip ship;
        ship.underSail = true;
        ship.heading = i % 2 ? n : -n;
        ship.position = h.mouth + out * lanes[i];
        ship.yaw = std::atan2(ship.heading.x, ship.heading.y);
        ship.seed = rng.next();
        h.ships.push_back(ship);
    }
    return h;
}

void PeriodHarbour::load()
{
    if (!m_ships.empty())
        return;
    for (uint64_t i = 0; i < 3; ++i)
        m_ships.push_back(std::make_unique<redline::Mesh>(schooner(0x5c11 + i * 7919, false)));
    m_ships.push_back(std::make_unique<redline::Mesh>(schooner(0x5c11 + 3 * 7919, true)));
}

void PeriodHarbour::setWorld(const World& world, redline::physics::PhysicsWorld& physics)
{
    if (m_world == &world)
        return;
    m_world = &world;
    for (JPH::BodyID b : m_bodies)
        physics.removeAndDestroy(b);
    m_bodies.clear();
    m_piers.reset();
    m_harbour = planHarbour(world);
    if (!m_harbour.valid())
        return;
    MeshBuilder mb;
    for (size_t i = 0; i < m_harbour.piers.size(); ++i) {
        const HarbourPier& p = m_harbour.piers[i];
        pier(mb, p, hashOf(world.settings().seed, 0x9e5, i));
        // The deck to walk and drive on.
        const glm::vec2 d = glm::normalize(p.to - p.from), mid = (p.from + p.to) * 0.5f;
        const float len = glm::length(p.to - p.from);
        JPH::RefConst<JPH::Shape> deck = new JPH::BoxShape(JPH::Vec3(p.halfWidth, 0.5f, len * 0.5f));
        m_bodies.push_back(physics.addStatic(deck, {mid.x, kDeckY - 0.5f, mid.y}, glm::angleAxis(std::atan2(d.x, d.y), glm::vec3(0, 1, 0))));
    }
    {
        Random r(hashOf(world.settings().seed, 0x9a4d));
        // The trodden mud of the yards: the same photo of churned, hoof-printed mud as the 1871 streets, darker and
        // wetter down by the water. Laid in 4 m pieces only to follow the ground; the tone changes smoothly
        // across a yard (two slow waves), never piece by piece, so no squares show.
        mb.texture = surfaces().dirtRoad;
        const float phase = r.range(0.0f, 6.28f);
        for (const glm::vec4& g : m_harbour.yardGround)
            for (float x = g.x; x < g.z - 0.01f; x += 4.0f)
                for (float z = g.y; z < g.w - 0.01f; z += 4.0f) {
                    const float x1 = std::min(x + 4.0f, g.z), z1 = std::min(z + 4.0f, g.w);
                    const glm::vec2 mid(x + (x1 - x) * 0.5f, z + (z1 - z) * 0.5f);
                    const float ground = world.island().heightAt(mid);
                    if (ground < -0.3f || world.island().shoreDistance(mid) < 18.0f) // the water, the beach
                        continue;
                    const float wave = 0.5f + 0.25f * std::sin(mid.x * 0.043f + phase) + 0.25f * std::sin(mid.y * 0.037f - phase);
                    const glm::vec3 c = glm::vec3(0.4f, 0.38f, 0.36f) * glm::mix(0.75f, 1.05f, wave);
                    const float y = std::max(ground, 0.0f) + 0.05f;
                    mb.quadXZ(x, z, x1, z1, y, c, Material::Plain);
                }
        mb.texture = -1;
    }
    for (size_t i = 0; i < m_harbour.sidings.size(); ++i)
        siding(mb, m_harbour.sidings[i].first, m_harbour.sidings[i].second, hashOf(world.settings().seed, 0x51d, i));
    for (const HarbourBuilding& hb : m_harbour.buildings) {
        harbourBuilding(mb, hb);
        const float hy = hb.kind == HarbourBuildingKind::FreightCar ? 1.9f : hb.halfSize.y * (hb.kind == HarbourBuildingKind::Elevator ? 0.8f : 1.0f);
        JPH::RefConst<JPH::Shape> box = new JPH::BoxShape(JPH::Vec3(hb.halfSize.x, hy, hb.halfSize.z));
        m_bodies.push_back(physics.addStatic(box, {hb.position.x, hy, hb.position.y}, glm::angleAxis(hb.yaw, glm::vec3(0, 1, 0))));
    }
    for (const HarbourYardThing& y : m_harbour.yards) {
        yardThing(mb, y);
        JPH::RefConst<JPH::Shape> box = new JPH::BoxShape(JPH::Vec3(y.halfSize.x, y.shed ? 2.0f : y.halfSize.y + 0.1f, y.halfSize.z + 0.2f));
        m_bodies.push_back(
            physics.addStatic(box, {y.position.x, y.shed ? 2.0f : y.halfSize.y + 0.1f, y.position.y}, glm::angleAxis(y.yaw, glm::vec3(0, 1, 0))));
    }
    m_piers = std::make_unique<redline::Mesh>(mb.data());
    // The ships that stay put are solid too (the hull below the rail).
    static JPH::RefConst<JPH::Shape> hull = new JPH::BoxShape(JPH::Vec3(3.6f, 2.2f, 18.0f));
    for (const HarbourShip& s : m_harbour.ships)
        if (!s.underSail)
            m_bodies.push_back(physics.addStatic(hull, {s.position.x, kWaterLevel - 0.2f, s.position.y}, glm::angleAxis(s.yaw, glm::vec3(0, 1, 0))));
}

void PeriodHarbour::draw(glm::vec3 focus, double seconds, std::vector<redline::MeshInstance>& out) const
{
    if (!m_harbour.valid() || m_ships.empty())
        return;
    if (m_piers) {
        redline::MeshInstance i;
        i.mesh = m_piers.get();
        out.push_back(i);
    }
    for (const HarbourShip& s : m_harbour.ships) {
        float yaw = 0.0f;
        const glm::vec2 p = shipAt(s, seconds, &yaw);
        if (glm::length(p - glm::vec2(focus.x, focus.z)) > (s.underSail ? 6000.0f : 3500.0f))
            continue;
        redline::MeshInstance i;
        i.mesh = m_ships[s.underSail ? 3 : size_t(s.seed % 3)].get();
        // A slow roll and pitch on the swell.
        const float t = float(std::fmod(seconds, 1000.0)) + float(s.seed % 97);
        const glm::quat q = glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(0.012f * std::sin(t * 0.7f), glm::vec3(1, 0, 0)) *
                            glm::angleAxis((s.underSail ? 0.06f : 0.0f) + 0.02f * std::sin(t * 0.45f), glm::vec3(0, 0, 1));
        i.rotation = glm::mat3_cast(q);
        i.position = {p.x, kWaterLevel + 0.05f * std::sin(t * 0.9f), p.y};
        out.push_back(i);
    }
}

} // namespace sandbox
