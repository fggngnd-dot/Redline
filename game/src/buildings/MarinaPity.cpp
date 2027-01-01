#include "buildings/MarinaPity.h"
#include "buildings/MarinaGarage.h"
#include "buildings/Collection.h"

#include "Foliage.h"
#include "GroundMeshes.h"
#include "Signs.h"
#include "Surfaces.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <memory>
#include <mutex>
#include <redline/MeshBuilder.h>

namespace sandbox::buildings {

namespace {

using redline::Bounds;
using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;

constexpr float kPi = 3.14159265f;
constexpr float kTwoPi = 2.0f * kPi;

// The site: two blocks (x -71..-7 and 7..71) either side of the street that becomes the plaza
// between them; the river is south (+Z).
const glm::vec2 kCob[2] = {{-39.0f, -4.0f}, {39.0f, -4.0f}};
constexpr float kShaftHalf = 1.7f;       // lift shaft, outside of its walls
constexpr float kInner = 1.85f;          // the spiral's inner edge: a square just outside the shaft
constexpr float kLaneOut = 8.8f;         // the driving lane's outer edge (bays beyond)
constexpr float kPetalIn = 14.6f;        // outer edge: scalloped, 14.6 m between petals...
constexpr float kPetalOut = 1.6f;        // ...16.2 m at a petal's tip
constexpr float kSlab = 0.3f;
constexpr float kParapet = 1.05f;
constexpr int kSegs = 48;                // spiral segments a turn (7.5 degrees)
// Where each spiral starts (world-frame angle; both start just past south so the
// lifts, whose doors face south, have headroom at the street).
constexpr float kStart[2] = {kPi * 0.5f + 0.1f, kPi * 0.5f - 0.1f};
constexpr float kDir[2] = {1.0f, -1.0f}; // west turns anticlockwise from above (+angle), east clockwise
constexpr float kDoorAngle = kPi * 0.5f; // lift doors face south

const glm::vec3 kConcrete{0.86f, 0.84f, 0.79f};
const glm::vec3 kUnderside{0.62f, 0.6f, 0.57f};
const glm::vec3 kLane{0.5f, 0.5f, 0.5f};
const glm::vec3 kGold{0.86f, 0.64f, 0.22f};
const glm::vec3 kAmberGlass{0.92f, 0.72f, 0.38f};

float wrap(float a)
{
    a = std::fmod(a, kTwoPi);
    return a < 0.0f ? a + kTwoPi : a;
}

float innerRadius(float phi) { return kInner / std::max(std::abs(std::cos(phi)), std::abs(std::sin(phi))); }
float outerRadius(float phi) { return kPetalIn + kPetalOut * std::abs(std::cos(8.0f * phi)); }

float roofY(int cob) { return float(kCobTurns[cob] + 1) * kCobPitch; }
constexpr float kHuskHeight = 7.6f;

struct Ctx {
    MeshBuilder& mb;
    TowerFrame F;
    glm::vec3 P(float x, float y, float z) const { return F.local(x, y, z); }
    // Polar about a cob: angle (world frame), radius, height.
    glm::vec3 Q(int cob, float phi, float r, float y) const
    {
        return P(kCob[cob].x + std::cos(phi) * r, y, kCob[cob].y + std::sin(phi) * r);
    }
};

void quadFacing(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, const glm::vec3& n, const glm::vec3& color,
                Material m)
{
    if (glm::dot(glm::cross(b - a, c - a), n) < 0.0f)
        std::swap(b, d);
    mb.quad(a, b, c, d, color, m);
}

void boxL(const Ctx& c, glm::vec3 lo, glm::vec3 hi, const glm::vec3& color, Material m, bool skipBottom = true)
{
    c.mb.box(c.P(lo.x, lo.y, lo.z), c.P(hi.x, hi.y, hi.z), color, m, skipBottom);
}

void signAt(const Ctx& c, const char* name, glm::vec3 local, const glm::vec3& out, float height, float maxWidth = 1e9f)
{
    if (const SignRef* s = signNamed(name))
        wallSign(c.mb, c.P(local.x, local.y, local.z), out, height, *s, maxWidth);
}

// A ring between two radius functions at a height (flat), facing up or down: a roof, a floor.
template <typename RIn, typename ROut>
void flatRing(const Ctx& c, int cob, float y, RIn rin, ROut rout, const glm::vec3& col, Material m, bool down, int segs = 96)
{
    for (int i = 0; i < segs; ++i) {
        const float a0 = kTwoPi * float(i) / float(segs), a1 = kTwoPi * float(i + 1) / float(segs);
        quadFacing(c.mb, c.Q(cob, a0, rin(a0), y), c.Q(cob, a0, rout(a0), y), c.Q(cob, a1, rout(a1), y), c.Q(cob, a1, rin(a1), y),
                   {0, down ? -1.0f : 1.0f, 0}, col, m);
    }
}

// A vertical band along an outline (radius function) between two heights, facing out (or in).
template <typename R>
void band(const Ctx& c, int cob, float a0, float a1, float y0a, float y1a, float y0b, float y1b, R r, bool in, const glm::vec3& col,
          Material m)
{
    const glm::vec3 n = glm::normalize(glm::vec3(std::cos((a0 + a1) * 0.5f), 0.0f, std::sin((a0 + a1) * 0.5f))) * (in ? -1.0f : 1.0f);
    quadFacing(c.mb, c.Q(cob, a0, r(a0), y0a), c.Q(cob, a1, r(a1), y0b), c.Q(cob, a1, r(a1), y1b), c.Q(cob, a0, r(a0), y1a), n, col, m);
}

bool bridgeGap(int cob, int turn, float phi)
{
    if (turn != kBridgeTurn)
        return false;
    const float at = cob == 0 ? 0.0f : kPi;
    const float d = std::abs(wrap(phi - at + kPi) - kPi);
    return d < 0.14f;
}

// One turn of a cob's spiral: lane and bays, the slab's underside and edges, the petal parapet.
void spiralTurn(const Ctx& c, int cob, int turn, bool top)
{
    const Surfaces& sf = surfaces();
    const float dTheta = kTwoPi / float(kSegs);
    for (int i = 0; i < kSegs; ++i) {
        const float t0 = float(i) * dTheta, t1 = float(i + 1) * dTheta;
        const float a0 = kStart[cob] + kDir[cob] * t0, a1 = kStart[cob] + kDir[cob] * t1;
        const float y0 = kCobPitch * (float(turn) + t0 / kTwoPi), y1 = kCobPitch * (float(turn) + t1 / kTwoPi);
        auto at = [&](float a, float r, float y) { return c.Q(cob, a, r, y); };
        // Top: the lane, then the bays.
        c.mb.texture = sf.concrete;
        quadFacing(c.mb, at(a0, innerRadius(a0), y0), at(a0, kLaneOut, y0), at(a1, kLaneOut, y1), at(a1, innerRadius(a1), y1), {0, 1, 0},
                   kLane, Material::Concrete);
        quadFacing(c.mb, at(a0, kLaneOut, y0), at(a0, outerRadius(a0), y0), at(a1, outerRadius(a1), y1), at(a1, kLaneOut, y1), {0, 1, 0},
                   kConcrete, Material::Concrete);
        // Underneath (the ceiling of the turn below).
        quadFacing(c.mb, at(a0, innerRadius(a0), y0 - kSlab), at(a0, outerRadius(a0), y0 - kSlab), at(a1, outerRadius(a1), y1 - kSlab),
                   at(a1, innerRadius(a1), y1 - kSlab), {0, -1, 0}, kUnderside, Material::Concrete);
        c.mb.texture = -1;
        // The slab's edges.
        band(c, cob, a0, a1, y0 - kSlab, y0, y1 - kSlab, y1, outerRadius, false, kConcrete, Material::Concrete);
        band(c, cob, a0, a1, y0 - kSlab, y0, y1 - kSlab, y1, innerRadius, true, kUnderside, Material::Concrete);
        // The petal parapet: concrete with an amber glass rail on top (the cob's kernels).
        if (!bridgeGap(cob, turn, a0) && !bridgeGap(cob, turn, a1)) {
            auto rIn = [](float a) { return outerRadius(a) - 0.18f; };
            c.mb.texture = sf.concreteWall;
            band(c, cob, a0, a1, y0, y0 + kParapet - 0.35f, y1, y1 + kParapet - 0.35f, outerRadius, false, kConcrete, Material::Concrete);
            band(c, cob, a0, a1, y0, y0 + kParapet - 0.35f, y1, y1 + kParapet - 0.35f, rIn, true, kConcrete, Material::Concrete);
            c.mb.texture = -1;
            quadFacing(c.mb, at(a0, rIn(a0), y0 + kParapet - 0.35f), at(a0, outerRadius(a0), y0 + kParapet - 0.35f),
                       at(a1, outerRadius(a1), y1 + kParapet - 0.35f), at(a1, rIn(a1), y1 + kParapet - 0.35f), {0, 1, 0}, kConcrete,
                       Material::Concrete);
            band(c, cob, a0, a1, y0 + kParapet - 0.35f, y0 + kParapet, y1 + kParapet - 0.35f, y1 + kParapet, outerRadius, false, kAmberGlass,
                 Material::Glass);
            band(c, cob, a0, a1, y0 + kParapet - 0.35f, y0 + kParapet, y1 + kParapet - 0.35f, y1 + kParapet, outerRadius, true, kAmberGlass,
                 Material::Glass);
        }
        // Bay lines: white paint at the petal valleys.
        for (int k = 0; k < kCobBays; ++k) {
            const float valley = (float(k) + 0.5f) * kTwoPi / float(kCobBays);
            const float d = wrap(valley - std::min(a0, a1));
            if (d >= std::abs(a1 - a0))
                continue;
            const float frac = d / std::abs(a1 - a0);
            const float y = y0 + (y1 - y0) * frac + 0.012f;
            const glm::vec3 side = glm::vec3(-std::sin(valley), 0.0f, std::cos(valley)) * 0.06f;
            const glm::vec3 p0 = at(valley, kLaneOut + 0.3f, y), p1 = at(valley, outerRadius(valley) - 0.5f, y);
            quadFacing(c.mb, p0 - side, p1 - side, p1 + side, p0 + side, {0, 1, 0}, glm::vec3(0.92f), Material::Plain);
        }
    }
    // The end of the top turn: a wall across the spiral (you'd drop onto the start of this turn below).
    if (top) {
        const float a = kStart[cob] + kDir[cob] * kTwoPi, y = kCobPitch * float(turn + 1);
        const glm::vec3 n{std::sin(a) * kDir[cob], 0.0f, -std::cos(a) * kDir[cob]};
        for (float s : {-1.0f, 1.0f})
            quadFacing(c.mb, c.Q(cob, a, innerRadius(a), y - kCobPitch), c.Q(cob, a, outerRadius(a), y - kCobPitch),
                       c.Q(cob, a, outerRadius(a), y + kParapet), c.Q(cob, a, innerRadius(a), y + kParapet), n * s, kConcrete,
                       Material::Concrete);
        // A yellow-and-black barrier stripe at the end.
        const glm::vec3 nOff = n * 0.03f;
        quadFacing(c.mb, c.Q(cob, a, innerRadius(a), y + 0.4f) - nOff, c.Q(cob, a, outerRadius(a), y + 0.4f) - nOff,
                   c.Q(cob, a, outerRadius(a), y + 0.9f) - nOff, c.Q(cob, a, innerRadius(a), y + 0.9f) - nOff, -n,
                   glm::vec3(0.95f, 0.78f, 0.1f), Material::Plain);
    }
}

// The lift stops of a cob: heights above the street, and their labels.
void cobStops(int cob, std::vector<float>& heights, std::vector<std::string>& labels)
{
    heights.push_back(garage::kFloor); // the big-vehicle garage under the plaza (MarinaGarage.h)
    labels.push_back("Garage (big vehicles)");
    heights.push_back(0.0f);
    labels.push_back("Street");
    const int n = kCobTurns[cob];
    for (int t = 0; t < n; t += 2) {
        heights.push_back(cobHeight(cob, kDoorAngle, t));
        labels.push_back("Level " + std::to_string(t + 1));
    }
    if ((n - 1) % 2 != 0) {
        heights.push_back(cobHeight(cob, kDoorAngle, n - 1));
        labels.push_back("Level " + std::to_string(n) + "  (top)");
    }
    heights.push_back(roofY(cob));
    labels.push_back(cob == 0 ? "Roof deck" : "The Husk  (penthouse)");
}

// The lift shaft: four walls, the front (south) one open at each stop.
void shaft(const Ctx& c, int cob)
{
    const Surfaces& sf = surfaces();
    const glm::vec2 o = kCob[cob];
    const float h = kShaftHalf, t = 0.15f;
    const float top = roofY(cob) + (cob == 0 ? 3.6f : kHuskHeight);
    std::vector<float> stops;
    std::vector<std::string> labels;
    cobStops(cob, stops, labels);
    const glm::vec3 col{0.78f, 0.76f, 0.72f};
    c.mb.texture = sf.concreteWall;
    const float bottom = stops.front(); // down to the garage
    boxL(c, {o.x - h, bottom, o.y - h}, {o.x + h, top, o.y - h + t}, col, Material::Concrete);
    boxL(c, {o.x - h, bottom, o.y - h}, {o.x - h + t, top, o.y + h}, col, Material::Concrete);
    boxL(c, {o.x + h - t, bottom, o.y - h}, {o.x + h, top, o.y + h}, col, Material::Concrete);
    boxL(c, {o.x - h, bottom, o.y + h - t}, {o.x - 0.7f, top, o.y + h}, col, Material::Concrete);
    boxL(c, {o.x + 0.7f, bottom, o.y + h - t}, {o.x + h, top, o.y + h}, col, Material::Concrete);
    float y = bottom;
    for (float s : stops) {
        if (s > y + 0.01f)
            boxL(c, {o.x - 0.7f, y, o.y + h - t}, {o.x + 0.7f, s, o.y + h}, col, Material::Concrete);
        y = s + 2.4f;
    }
    if (top > y)
        boxL(c, {o.x - 0.7f, y, o.y + h - t}, {o.x + 0.7f, top, o.y + h}, col, Material::Concrete);
    boxL(c, {o.x - h, top, o.y - h}, {o.x + h, top + 0.25f, o.y + h}, col, Material::Concrete);
    c.mb.texture = -1;
    // At each stop: a level landing in front of the doors, the frame, the level painted on the wall.
    for (size_t i = 0; i < stops.size(); ++i) {
        const float s = stops[i];
        if (i > 1 && i + 1 < stops.size()) // (the garage and the street have their own floors)
            boxL(c, {o.x - 1.6f, s - 0.55f, o.y + h}, {o.x + 1.6f, s, o.y + h + 1.9f}, kLane, Material::Concrete);
        boxL(c, {o.x - 0.82f, s, o.y + h}, {o.x - 0.7f, s + 2.52f, o.y + h + 0.05f}, glm::vec3(0.8f), Material::Metal);
        boxL(c, {o.x + 0.7f, s, o.y + h}, {o.x + 0.82f, s + 2.52f, o.y + h + 0.05f}, glm::vec3(0.8f), Material::Metal);
        boxL(c, {o.x - 0.82f, s + 2.4f, o.y + h}, {o.x + 0.82f, s + 2.52f, o.y + h + 0.05f}, glm::vec3(0.8f), Material::Metal);
        boxL(c, {o.x + 1.0f, s + 1.0f, o.y + h}, {o.x + 1.12f, s + 1.25f, o.y + h + 0.03f}, glm::vec3(0.9f, 0.85f, 0.6f),
             Material::Emissive);
        boxL(c, {o.x - 1.55f, s + 2.6f, o.y + h}, {o.x + 1.55f, s + 2.9f, o.y + h + 0.02f}, kGold, Material::Plain);
    }
}

void roof(const Ctx& c, int cob)
{
    const Surfaces& sf = surfaces();
    const float y = roofY(cob);
    c.mb.texture = sf.concrete;
    flatRing(c, cob, y, innerRadius, outerRadius, kConcrete, Material::Concrete, false);
    flatRing(c, cob, y - kSlab, innerRadius, outerRadius, kUnderside, Material::Concrete, true);
    c.mb.texture = -1;
    for (int i = 0; i < 96; ++i) {
        const float a0 = kTwoPi * float(i) / 96.0f, a1 = kTwoPi * float(i + 1) / 96.0f;
        band(c, cob, a0, a1, y - kSlab, y + kParapet, y - kSlab, y + kParapet, outerRadius, false, kConcrete, Material::Concrete);
        auto rIn = [](float a) { return outerRadius(a) - 0.18f; };
        band(c, cob, a0, a1, y, y + kParapet, y, y + kParapet, rIn, true, kConcrete, Material::Concrete);
        quadFacing(c.mb, c.Q(cob, a0, rIn(a0), y + kParapet), c.Q(cob, a0, outerRadius(a0), y + kParapet),
                   c.Q(cob, a1, outerRadius(a1), y + kParapet), c.Q(cob, a1, rIn(a1), y + kParapet), {0, 1, 0}, kConcrete,
                   Material::Concrete);
    }
}

// The Husk: the east cob's crown. Gold fins round a glass drum, a gold ring on top.
void husk(const Ctx& c, bool far)
{
    const float y = roofY(1);
    const glm::vec2 o = kCob[1];
    if (far) {
        c.mb.cylinder(c.P(o.x, y, o.y), 15.4f, kHuskHeight + 1.6f, kGold, Material::Metal, 16);
        return;
    }
    // The drum's roof (and its ceiling inside).
    flatRing(c, 1, y + kHuskHeight, [](float) { return 0.0f; }, [](float) { return 15.6f; }, glm::vec3(0.3f), Material::Concrete, false, 48);
    flatRing(c, 1, y + kHuskHeight - 0.25f, [](float) { return 0.0f; }, [](float) { return 15.2f; }, glm::vec3(0.92f, 0.9f, 0.86f),
             Material::Interior, true, 48);
    // Fins: 32 of them, leaning out a little toward the top like a husk opening.
    for (int i = 0; i < 32; ++i) {
        const float a = kTwoPi * (float(i) + 0.5f) / 32.0f;
        const glm::vec3 r{std::cos(a), 0.0f, std::sin(a)}, t{-std::sin(a), 0.0f, std::cos(a)};
        const glm::vec3 b0 = c.P(o.x, y, o.y) + r * 15.5f, b1 = c.P(o.x, y, o.y) + r * 17.0f + glm::vec3(0, kHuskHeight + 2.4f, 0);
        const float w = 0.16f;
        for (float s : {-1.0f, 1.0f}) {
            const glm::vec3 n = t * s;
            quadFacing(c.mb, b0 + t * (w * s), b0 + r * 0.6f + t * (w * s), b1 + r * 0.6f + t * (w * s), b1 + t * (w * s), n, kGold,
                       Material::Metal);
        }
        quadFacing(c.mb, b0 + r * 0.6f - t * w, b0 + r * 0.6f + t * w, b1 + r * 0.6f + t * w, b1 + r * 0.6f - t * w, r, kGold,
                   Material::Metal);
    }
    // The ring the fins meet, lit at night.
    for (int i = 0; i < 64; ++i) {
        const float a0 = kTwoPi * float(i) / 64.0f, a1 = kTwoPi * float(i + 1) / 64.0f;
        auto R = [](float) { return 17.6f; };
        band(c, 1, a0, a1, y + kHuskHeight + 2.0f, y + kHuskHeight + 2.6f, y + kHuskHeight + 2.0f, y + kHuskHeight + 2.6f, R, false, kGold,
             Material::Metal);
        band(c, 1, a0, a1, y + kHuskHeight + 1.85f, y + kHuskHeight + 2.0f, y + kHuskHeight + 1.85f, y + kHuskHeight + 2.0f, R, false,
             glm::vec3(1.0f, 0.75f, 0.3f), Material::Emissive);
    }
    signAt(c, "THE HUSK", {o.x, y + kHuskHeight + 0.6f, o.y + 15.75f}, {0, 0, 1}, 0.9f);
}

void bridge(const Ctx& c)
{
    const Surfaces& sf = surfaces();
    const float yw = cobHeight(0, 0.0f, kBridgeTurn), ye = cobHeight(1, kPi, kBridgeTurn);
    const float x0 = kCob[0].x + outerRadius(0.0f) - 0.3f, x1 = kCob[1].x - outerRadius(kPi) + 0.3f;
    const float z0 = kCob[0].y - 1.6f, z1 = kCob[0].y + 1.6f;
    c.mb.texture = sf.concrete;
    quadFacing(c.mb, c.P(x0, yw, z0), c.P(x1, ye, z0), c.P(x1, ye, z1), c.P(x0, yw, z1), {0, 1, 0}, kConcrete, Material::Concrete);
    quadFacing(c.mb, c.P(x0, yw - 0.6f, z0), c.P(x1, ye - 0.6f, z0), c.P(x1, ye - 0.6f, z1), c.P(x0, yw - 0.6f, z1), {0, -1, 0},
               kUnderside, Material::Concrete);
    for (float z : {z0, z1})
        quadFacing(c.mb, c.P(x0, yw - 0.6f, z), c.P(x1, ye - 0.6f, z), c.P(x1, ye + 0.3f, z), c.P(x0, yw + 0.3f, z),
                   {0, 0, z < kCob[0].y ? -1.0f : 1.0f}, kConcrete, Material::Concrete);
    c.mb.texture = -1;
    // Gold ribs every 3 m, and a gold handrail.
    const int ribs = int((x1 - x0) / 3.0f);
    for (int i = 0; i <= ribs; ++i) {
        const float f = float(i) / float(ribs), x = x0 + (x1 - x0) * f, y = yw + (ye - yw) * f;
        boxL(c, {x - 0.08f, y, z0 - 0.1f}, {x + 0.08f, y + 2.9f, z0}, kGold, Material::Metal);
        boxL(c, {x - 0.08f, y, z1}, {x + 0.08f, y + 2.9f, z1 + 0.1f}, kGold, Material::Metal);
        boxL(c, {x - 0.08f, y + 2.9f, z0 - 0.1f}, {x + 0.08f, y + 3.0f, z1 + 0.1f}, kGold, Material::Metal);
    }
}

void plazaDressing(const Ctx& c, bool far)
{
    if (far)
        return;
    // The drive in from the plaza between the cobs: painted arrows on a dark lane, and the name.
    for (int cob = 0; cob < 2; ++cob) {
        const float s = cob == 0 ? -1.0f : 1.0f;
        const float z = kCob[cob].y + 5.6f;
        const float xa = 0.0f, xb = kCob[cob].x;
        const float x0 = std::min(xa, xb), x1 = std::max(xa, xb);
        c.mb.texture = surfaces().asphalt;
        boxL(c, {x0, 0.0f, z - 3.0f}, {x1, 0.012f, z + 3.0f}, glm::vec3(0.35f), Material::Asphalt);
        c.mb.texture = -1;
        for (float x = 4.0f; x < std::abs(xb) - 18.0f; x += 7.0f)
            boxL(c, {s * x - 1.0f, 0.012f, z - 0.12f}, {s * x + 1.0f, 0.02f, z + 0.12f}, glm::vec3(0.92f), Material::Plain);
    }
    signAt(c, "MARINA TOWERS", {0.0f, 6.0f, kCob[0].y - 12.0f}, {0, 0, -1}, 1.6f);
    signAt(c, "THE COLLECTION", {kCob[0].x + 3.0f, 3.4f, kCob[0].y + kShaftHalf + 0.04f}, {0, 0, 1}, 0.5f);
    signAt(c, "THE COLLECTION", {kCob[1].x - 3.0f, 3.4f, kCob[1].y + kShaftHalf + 0.04f}, {0, 0, 1}, 0.5f);
    // Trees along the river side.
    int n = 0;
    for (float x = -66.0f; x <= 66.0f; x += 11.0f)
        if (std::abs(x) > 9.0f && x > -57.0f) // (not on the garage stairs' head-house)
            broadleafTree(c.mb, c.P(x, 0.0f, 27.0f), 0xC0BB5ull + uint64_t(++n) * 104729ull, 0.8f, false);
}

void addFitting(TowerLayout& L, FurnitureId id, glm::vec3 local, float yaw)
{
    Fitting f;
    f.model = id;
    f.position = L.frame.local(local.x, local.y, local.z);
    f.yaw = yaw;
    L.fittings.push_back(f);
}

TowerLayout makeLayout(const World& world)
{
    TowerLayout L;
    const LandmarkPlacement* site = marinaPlacement(world);
    if (!site)
        return L;
    L.frame.centre = (site->min + site->max) * 0.5f;
    L.frame.base = world.settings().kerbHeight;
    L.halfExtent = (site->max - site->min) * 0.5f;
    L.floorHeight = kCobPitch;
    L.glass = [&world] { return marinaGlass(world); };
    addMarinaGarageLayout(L); // the big-vehicle garage's lamps and room (before the cobs: it's the lowest level)
    const char* names[2] = {"West cob lift", "East cob lift"};
    for (int cob = 0; cob < 2; ++cob) {
        BankSpec b;
        b.name = names[cob];
        cobStops(cob, b.heights, b.labels);
        for (size_t i = 0; i < b.heights.size(); ++i)
            b.floors.push_back(int(i));
        b.cars = 1;
        b.motion.maxSpeed = 5.0f;
        b.motion.dwell = 8.0f;
        L.banks.push_back(b);
        ShaftSpec s;
        s.bank = cob;
        s.car = 0;
        s.centre = L.frame.centre + kCob[cob] + glm::vec2(0.0f, 0.13f);
        s.doorSide = 1.0f;
        L.shafts.push_back(s);
    }
    // The Husk: furniture round the drum, a room for the lights.
    const float y = roofY(1);
    const glm::vec2 o = kCob[1];
    TowerRoom room;
    room.box.include(L.frame.local(o.x - 15.2f, y, o.y - 15.2f));
    room.box.include(L.frame.local(o.x + 15.2f, y + kHuskHeight - 0.25f, o.y + 15.2f));
    room.daylit = true;
    room.light = {1.0f, 0.88f, 0.7f};
    room.name = "The Husk";
    L.rooms.push_back(room);
    addFitting(L, FurnitureId::SofaSectional, {o.x + 6.0f, y, o.y + 7.5f}, kPi);
    addFitting(L, FurnitureId::ModernCoffeeTable, {o.x + 6.0f, y, o.y + 5.0f}, 0.0f);
    addFitting(L, FurnitureId::LoungeChair, {o.x + 9.5f, y, o.y + 3.5f}, -kPi * 0.6f);
    addFitting(L, FurnitureId::LoungeChair, {o.x + 2.5f, y, o.y + 3.5f}, kPi * 0.6f);
    addFitting(L, FurnitureId::DiningTable, {o.x - 7.0f, y, o.y + 6.0f}, kPi * 0.5f);
    for (float dz : {-1.0f, 0.0f, 1.0f}) {
        addFitting(L, FurnitureId::DiningChair, {o.x - 7.9f, y, o.y + 6.0f + dz}, kPi * 0.5f);
        addFitting(L, FurnitureId::DiningChair, {o.x - 6.1f, y, o.y + 6.0f + dz}, -kPi * 0.5f);
    }
    addFitting(L, FurnitureId::Bed, {o.x - 6.0f, y, o.y - 8.0f}, 0.0f);
    addFitting(L, FurnitureId::Nightstand, {o.x - 7.6f, y, o.y - 9.2f}, 0.0f);
    addFitting(L, FurnitureId::Nightstand, {o.x - 4.4f, y, o.y - 9.2f}, 0.0f);
    for (int i = 0; i < 4; ++i)
        addFitting(L, FurnitureId::BarStool, {o.x + 4.0f + float(i) * 1.0f, y, o.y - 6.2f}, kPi);
    for (float a : {0.3f, 1.9f, 3.5f, 5.1f})
        addFitting(L, FurnitureId::PlantCalathea, {o.x + std::cos(a) * 13.5f, y, o.y + std::sin(a) * 13.5f}, a);
    addFitting(L, FurnitureId::Chandelier, {o.x + 6.0f, y + kHuskHeight - 1.6f, o.y + 5.0f}, 0.0f);
    // Glass you can't walk through: the Husk's drum, the bridge's sides.
    const glm::vec3 C = L.frame.local(o.x, y, o.y);
    for (int i = 0; i < 32; ++i) {
        const float a0 = kTwoPi * float(i) / 32.0f, a1 = kTwoPi * float(i + 1) / 32.0f;
        Bounds b;
        for (float r : {15.2f, 15.45f})
            for (float a : {a0, a1}) {
                b.include(C + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r));
                b.include(C + glm::vec3(std::cos(a) * r, kHuskHeight, std::sin(a) * r));
            }
        L.glassSolids.push_back(b);
    }
    const float yw = cobHeight(0, 0.0f, kBridgeTurn), ye = cobHeight(1, kPi, kBridgeTurn);
    const float x0 = kCob[0].x + outerRadius(0.0f) - 0.3f, x1 = kCob[1].x - outerRadius(kPi) + 0.3f;
    for (float z : {kCob[0].y - 1.6f, kCob[0].y + 1.6f}) {
        Bounds b;
        b.include(L.frame.local(x0, std::min(yw, ye), z - 0.06f));
        b.include(L.frame.local(x1, std::max(yw, ye) + 2.9f, z + 0.06f));
        L.glassSolids.push_back(b);
    }
    return L;
}

} // namespace

// ---- Public -------------------------------------------------------------------------

glm::vec2 cobCentre(int cob) { return kCob[cob & 1]; }

float cobHeight(int cob, float angle, int turn)
{
    cob &= 1;
    const float theta = wrap((angle - kStart[cob]) * kDir[cob]);
    return kCobPitch * (float(turn) + theta / kTwoPi);
}

const LandmarkPlacement* marinaPlacement(const World& world)
{
    for (const LandmarkPlacement& l : world.landmarks())
        if (l.id == LandmarkId::MarinaPity)
            return &l;
    return nullptr;
}

const TowerLayout& marinaLayout(const World& world)
{
    static std::mutex lock;
    static std::vector<std::pair<const World*, std::unique_ptr<TowerLayout>>> cache;
    std::lock_guard<std::mutex> g(lock);
    for (auto& e : cache)
        if (e.first == &world)
            return *e.second;
    cache.push_back({&world, std::make_unique<TowerLayout>(makeLayout(world))});
    return *cache.back().second;
}

glm::vec3 cobBay(const World& world, int cob, int turn, int bay, float* yaw)
{
    const TowerLayout& L = marinaLayout(world);
    const float phi = float(bay) * kTwoPi / float(kCobBays);
    const float r = (kLaneOut + kPetalIn) * 0.5f + 0.4f;
    if (yaw)
        *yaw = std::atan2(std::cos(phi), std::sin(phi));
    const glm::vec2 c = kCob[cob & 1];
    return L.frame.local(c.x + std::cos(phi) * r, cobHeight(cob, phi, turn), c.y + std::sin(phi) * r);
}

// The Collection's plaques: a bronze panel on a black post at the lane end of each bay.
void collectionPlaques(const Ctx& c, const World& world)
{
    for (const OneOff& car : collection()) {
        if (marinaGarageReserved(world, car.id) >= 0)
            continue; // parked down in the big-vehicle garage, its plaque there (MarinaGarage.cpp)
        glm::vec3 facing{0.0f};
        const glm::vec3 at = collectionPlaque(world, car, &facing);
        const float floorY = at.y - 1.05f;
        const glm::vec3 side(facing.z, 0.0f, -facing.x);
        // The post, then a backing board a little bigger than the plate.
        c.mb.box(glm::vec3(at.x - 0.04f, floorY, at.z - 0.04f) - facing * 0.06f, glm::vec3(at.x + 0.04f, at.y - 0.12f, at.z + 0.04f) - facing * 0.06f,
                 glm::vec3(0.03f), Material::Metal);
        const glm::vec3 b0 = at - facing * 0.04f - side * 0.62f - glm::vec3(0, 0.13f, 0), b1 = at - facing * 0.08f + side * 0.62f + glm::vec3(0, 0.13f, 0);
        c.mb.box(glm::min(b0, b1), glm::max(b0, b1), glm::vec3(0.05f, 0.04f, 0.03f), Material::Metal);
        if (const SignRef* s = signNamed(car.plaque))
            wallSign(c.mb, at, facing, 0.15f, *s, 1.2f);
    }
}

void buildMarinaPity(MeshBuilder& mb, const World& world, const LandmarkPlacement& site, bool far)
{
    Ctx c{mb, marinaLayout(world).frame};
    if (!marinaPlacement(world))
        return;
    buildMarinaGarage(mb, world, site, far); // the plaza over the big-vehicle garage, its ramp, the garage
    if (far) {
        for (int cob = 0; cob < 2; ++cob) {
            const glm::vec2 o = kCob[cob];
            c.mb.texture = surfaces().concreteWall;
            c.mb.cylinder(c.P(o.x, 0.0f, o.y), 15.4f, roofY(cob) + kParapet, kConcrete, Material::Concrete, 16);
            c.mb.texture = -1;
        }
        husk(c, true);
        return;
    }
    for (int cob = 0; cob < 2; ++cob) {
        for (int t = 0; t < kCobTurns[cob]; ++t)
            spiralTurn(c, cob, t, t == kCobTurns[cob] - 1);
        shaft(c, cob);
        roof(c, cob);
    }
    husk(c, false);
    bridge(c);
    plazaDressing(c, false);
    collectionPlaques(c, world);
}

void buildMarinaInteriors(MeshBuilder& mb, const World& world, const LandmarkPlacement& site)
{
    (void)site;
    Ctx c{mb, marinaLayout(world).frame};
    // The Husk's floor: oak inside the drum, over the roof's concrete.
    const float y = roofY(1) + 0.02f;
    c.mb.texture = surfaces().wood;
    flatRing(c, 1, y, innerRadius, [](float) { return 15.2f; }, glm::vec3(0.56f, 0.5f, 0.45f), Material::Interior, false, 64);
    c.mb.texture = -1;
    // The lift core clad in pale stone, gold trim round the doors.
    {
        const glm::vec2 k = kCob[1];
        const float h = kShaftHalf + 0.06f, top = roofY(1) + kHuskHeight - 0.25f;
        const glm::vec3 stone{0.9f, 0.88f, 0.84f};
        c.mb.texture = surfaces().marble;
        boxL(c, {k.x - h, y, k.y - h}, {k.x + h, top, k.y - h + 0.06f}, stone, Material::Interior);
        boxL(c, {k.x - h, y, k.y - h}, {k.x - h + 0.06f, top, k.y + h}, stone, Material::Interior);
        boxL(c, {k.x + h - 0.06f, y, k.y - h}, {k.x + h, top, k.y + h}, stone, Material::Interior);
        boxL(c, {k.x - h, y, k.y + h - 0.06f}, {k.x - 0.9f, top, k.y + h}, stone, Material::Interior);
        boxL(c, {k.x + 0.9f, y, k.y + h - 0.06f}, {k.x + h, top, k.y + h}, stone, Material::Interior);
        boxL(c, {k.x - 0.9f, y + 2.7f, k.y + h - 0.06f}, {k.x + 0.9f, top, k.y + h}, stone, Material::Interior);
        c.mb.texture = -1;
        boxL(c, {k.x - 0.9f, y + 2.55f, k.y + h}, {k.x + 0.9f, y + 2.7f, k.y + h + 0.03f}, kGold, Material::Metal);
    }
    // A kitchen island and a bar along the north side, a low wall screening the bed.
    const glm::vec2 o = kCob[1];
    boxL(c, {o.x + 3.5f, y, o.y - 5.6f}, {o.x + 8.5f, y + 1.0f, o.y - 4.6f}, glm::vec3(0.12f), Material::Interior);
    boxL(c, {o.x + 3.5f, y + 1.0f, o.y - 5.7f}, {o.x + 8.5f, y + 1.05f, o.y - 4.5f}, kGold, Material::Metal);
    boxL(c, {o.x - 10.0f, y, o.y - 5.0f}, {o.x - 2.5f, y + 1.4f, o.y - 4.8f}, glm::vec3(0.82f, 0.8f, 0.76f), Material::Interior);
}

MeshData marinaGlass(const World& world)
{
    MeshBuilder mb;
    if (!marinaPlacement(world))
        return std::move(mb.data());
    Ctx c{mb, marinaLayout(world).frame};
    // The Husk's drum.
    const float y = roofY(1);
    const glm::vec3 tint{0.86f, 0.8f, 0.66f};
    for (int i = 0; i < 64; ++i) {
        const float a0 = kTwoPi * float(i) / 64.0f, a1 = kTwoPi * float(i + 1) / 64.0f;
        auto R = [](float) { return 15.3f; };
        band(c, 1, a0, a1, y, y + kHuskHeight - 0.25f, y, y + kHuskHeight - 0.25f, R, false, tint, Material::Glass);
        band(c, 1, a0, a1, y, y + kHuskHeight - 0.25f, y, y + kHuskHeight - 0.25f, R, true, tint, Material::Glass);
    }
    // The skybridge: glass sides and roof.
    const float yw = cobHeight(0, 0.0f, kBridgeTurn), ye = cobHeight(1, kPi, kBridgeTurn);
    const float x0 = kCob[0].x + outerRadius(0.0f) - 0.3f, x1 = kCob[1].x - outerRadius(kPi) + 0.3f;
    const float z0 = kCob[0].y - 1.6f, z1 = kCob[0].y + 1.6f;
    const glm::vec3 clear{0.82f, 0.9f, 0.92f};
    for (float z : {z0, z1})
        for (float s : {-1.0f, 1.0f})
            quadFacing(mb, c.P(x0, yw + 0.3f, z), c.P(x1, ye + 0.3f, z), c.P(x1, ye + 2.9f, z), c.P(x0, yw + 2.9f, z), {0, 0, s}, clear,
                       Material::Glass);
    for (float s : {-1.0f, 1.0f})
        quadFacing(mb, c.P(x0, yw + 2.95f, z0), c.P(x1, ye + 2.95f, z0), c.P(x1, ye + 2.95f, z1), c.P(x0, yw + 2.95f, z1), {0, s, 0},
                   clear, Material::Glass);
    return std::move(mb.data());
}

void marinaColliders(const World& world, std::vector<Bounds>& out)
{
    if (!marinaPlacement(world))
        return;
    const TowerLayout& L = marinaLayout(world);
    out.insert(out.end(), L.glassSolids.begin(), L.glassSolids.end());
    for (const Fitting& f : L.fittings) {
        if (furnitureInfo(f.model).hangs)
            continue;
        Bounds b = fittingBounds(f);
        b.max.y = std::min(b.max.y, b.min.y + 2.2f);
        out.push_back(b);
    }
}

} // namespace sandbox::buildings
