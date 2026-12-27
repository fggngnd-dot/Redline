#include "airport/Airport.h"

#include "Island.h"
#include "Surfaces.h"
#include "World.h"
#include "roads/RoadNetwork.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::airport {

using redline::Material;
using redline::MeshBuilder;

namespace {

// Pavement tops above the pad (runways stand a little proud of taxiways and aprons).
constexpr float kRunwayY = Airport::kPadY + 0.07f;
constexpr float kTaxiY = Airport::kPadY + 0.06f;
constexpr float kApronY = Airport::kPadY + 0.05f;
constexpr float kRoadY = Airport::kPadY + 0.05f;
constexpr float kPaint = 0.012f; // paint above its pavement

// The field's plan: runway and parallel taxiway centre lines (world z), the
// exits off each taxiway, and how far the holding points stand off.
constexpr int kRunways = 4, kTaxiways = 6;
constexpr float kRwyZ[kRunways] = {kAirportRunways[0].z, kAirportRunways[1].z, kAirportRunways[2].z, kAirportRunways[3].z}; // 09L, 09C, 09R, 10
constexpr float kTwyZ[kTaxiways] = {3700.0f, 4200.0f, 4580.0f, 5000.0f, 5390.0f, 4880.0f}; // A to F
constexpr const char* kTwyName[kTaxiways] = {"A", "B", "C", "D", "E", "F"};
// An exit: a straight run along z at x from a parallel taxiway, across any
// runways in between (a hold either side), to another taxiway; or (to < 0)
// a stub onto runway -to-1 only.
struct Exit {
    float x;
    int from, to;
};
constexpr Exit kExits[] = {
    // A onto 09L.
    {950.0f, 0, -1}, {1500.0f, 0, -1}, {2100.0f, 0, -1}, {2700.0f, 0, -1}, {3300.0f, 0, -1}, {3700.0f, 0, -1},
    {4100.0f, 0, -1},
    // B across 09C to C, and onto 09C's long east end.
    {1100.0f, 1, 2}, {1700.0f, 1, 2}, {2300.0f, 1, 2}, {2900.0f, 1, 2}, {3550.0f, 1, 2}, {3800.0f, 1, 2},
    {4400.0f, 1, -2}, {4880.0f, 1, -2},
    // C across 09R to D.
    {1050.0f, 2, 3}, {1600.0f, 2, 3}, {2200.0f, 2, 3}, {2800.0f, 2, 3}, {3200.0f, 2, 3},
    // D across 10/28 to E.
    {700.0f, 3, 4}, {1300.0f, 3, 4}, {1900.0f, 3, 4}, {2500.0f, 3, 4}, {3200.0f, 3, 4},
};
constexpr float kHoldOff = 75.0f;

const glm::vec3 kWhite{0.92f, 0.92f, 0.9f};
const glm::vec3 kYellow{0.93f, 0.72f, 0.12f};
const glm::vec3 kBlack{0.05f, 0.05f, 0.055f};
const glm::vec3 kRunwayAsphalt{0.36f, 0.36f, 0.37f};
const glm::vec3 kShoulder{0.48f, 0.47f, 0.45f};
const glm::vec3 kTaxiAsphalt{0.42f, 0.42f, 0.42f};
const glm::vec3 kApronConcrete{0.74f, 0.73f, 0.70f};
const glm::vec3 kRoadAsphalt{0.33f, 0.33f, 0.34f};
const glm::vec3 kWallGrey{0.70f, 0.71f, 0.72f};
const glm::vec3 kGlass{0.42f, 0.55f, 0.62f};
const glm::vec3 kSteel{0.62f, 0.64f, 0.66f};
const glm::vec3 kGalv{0.55f, 0.56f, 0.57f};

// Runway lights (FAA colours, a little hotter so they glow at night).
const glm::vec3 kEdgeLight{1.6f, 1.5f, 1.1f};
const glm::vec3 kGreen{0.3f, 1.6f, 0.5f};
const glm::vec3 kRed{1.7f, 0.15f, 0.1f};
const glm::vec3 kBlue{0.25f, 0.45f, 1.7f};
const glm::vec3 kApproach{1.7f, 1.65f, 1.4f};

// Segment font for the runway designators: segment boxes in a unit cell
// (x 0..1 across, y 0..1 along, y = 1 farthest from the threshold). Each
// entry {x0, y0, x1, y1}; t is the stroke as a share of the width.
struct Seg {
    float x0, y0, x1, y1;
};
std::vector<Seg> glyph(char c, float t, float tv)
{
    const Seg a{0, 1 - tv, 1, 1}, d{0, 0, 1, tv}, g{0, 0.5f - tv * 0.5f, 1, 0.5f + tv * 0.5f};
    const Seg f{0, 0.5f, t, 1}, e{0, 0, t, 0.5f}, b{1 - t, 0.5f, 1, 1}, cc{1 - t, 0, 1, 0.5f};
    switch (c) {
    case '0': return {a, b, cc, d, e, f};
    case '1': return {{0.5f - t * 0.5f, 0, 0.5f + t * 0.5f, 1}};
    case '2': return {a, b, g, e, d};
    case '8': return {a, b, cc, d, e, f, g};
    case '7': return {a, b, cc};
    case '9': return {a, b, cc, d, f, g};
    case 'C': return {a, f, e, d};
    case 'L': return {f, e, d};
    case 'R': return {a, f, e, g, b, {0.5f, 0.32f, 0.5f + t, 0.5f}, {0.66f, 0.16f, 0.66f + t, 0.34f}, {1 - t, 0, 1, 0.18f}};
    default: return {};
    }
}

} // namespace

bool Airport::inside(glm::vec2 p, float margin)
{
    return airportPadDistance(p.x, p.y) < margin;
}

Airport::Airport(const World& world)
{
    layout(world);
    index(world);
}

// ---------------------------------------------------------------- pieces

void Airport::flat(glm::vec2 lo, glm::vec2 hi, float y, glm::vec3 colour, int material, int texture, int extra)
{
    m_prims.push_back({{lo.x, y, lo.y}, {hi.x, y, hi.y}, colour, material, texture, Flat | NoCollide | extra});
}

void Airport::stripe(glm::vec2 a, glm::vec2 b, float width, glm::vec3 colour, float y, int extra)
{
    // An axis-aligned stripe from a to b (a straight line along x or z).
    const float h = width * 0.5f;
    const glm::vec2 lo = glm::min(a, b), hi = glm::max(a, b);
    if (std::abs(a.x - b.x) >= std::abs(a.y - b.y))
        flat({lo.x, lo.y - h}, {hi.x, hi.y + h}, y, colour, int(Material::Plain), -1, extra);
    else
        flat({lo.x - h, lo.y}, {hi.x + h, hi.y}, y, colour, int(Material::Plain), -1, extra);
}

void Airport::quad(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d, float y, glm::vec3 colour, int extra)
{
    Prim p{{a.x, y, a.y}, {a.x, y, a.y}, colour, int(Material::Plain), -1, Quad | NoCollide | extra};
    p.q[0] = a, p.q[1] = b, p.q[2] = c, p.q[3] = d;
    // lo/hi = its bounds (lo.xz picks the cell).
    p.lo = {std::min({a.x, b.x, c.x, d.x}), y, std::min({a.y, b.y, c.y, d.y})};
    p.hi = {std::max({a.x, b.x, c.x, d.x}), y, std::max({a.y, b.y, c.y, d.y})};
    m_prims.push_back(p);
}

void Airport::solid(glm::vec3 lo, glm::vec3 hi, glm::vec3 colour, int material, int texture, int extra)
{
    m_prims.push_back({lo, hi, colour, material, texture, extra});
}

void Airport::lamp(glm::vec2 at, glm::vec3 colour, float baseY, float h, float r)
{
    // A stalk and its glowing globe (frangible runway light fitting).
    m_prims.push_back({{at.x - 0.04f, baseY, at.y - 0.04f}, {at.x + 0.04f, baseY + h - r, at.y + 0.04f}, kYellow * 0.8f,
                       int(Material::Plain), -1, Detail | NoCollide});
    m_prims.push_back({{at.x - r, baseY + h - r, at.y - r}, {at.x + r, baseY + h + r * 0.4f, at.y + r}, colour,
                       int(Material::Emissive), -1, Detail | NoCollide | Emissive});
}

void Airport::post(glm::vec2 at, float baseY, float topY, float r, glm::vec3 colour)
{
    m_prims.push_back({{at.x - r, baseY, at.y - r}, {at.x + r, topY, at.y + r}, colour, int(Material::Metal), -1, Detail});
}

// ---------------------------------------------------------------- runways

void Airport::runway(const World& world, const Runway& r, float shoulder)
{
    const Surfaces& sf = surfaces();
    const float hw = r.width * 0.5f, z = r.west.y;
    const float x0 = r.west.x, x1 = r.east.x;
    const float y = kRunwayY, py = kRunwayY + kPaint;
    // Pavement, shoulders, blast pads (60 m, a lighter overrun) past each end.
    flat({x0, z - hw}, {x1, z + hw}, y, kRunwayAsphalt, int(Material::Asphalt), sf.asphalt);
    flat({x0 - 60, z - hw - shoulder}, {x1 + 60, z - hw}, y - 0.01f, kShoulder, int(Material::Asphalt), sf.asphalt);
    flat({x0 - 60, z + hw}, {x1 + 60, z + hw + shoulder}, y - 0.01f, kShoulder, int(Material::Asphalt), sf.asphalt);
    flat({x0 - 60, z - hw}, {x0, z + hw}, y - 0.005f, kShoulder, int(Material::Asphalt), sf.asphalt);
    flat({x1, z - hw}, {x1 + 60, z + hw}, y - 0.005f, kShoulder, int(Material::Asphalt), sf.asphalt);
    // Blast pad chevrons (yellow, pointing at the threshold), 45 degrees.
    for (int end = 0; end < 2; ++end) {
        const float tx = end == 0 ? x0 : x1, out = end == 0 ? -1.0f : 1.0f;
        for (int k = 0; k < 3; ++k) {
            const float apex = tx + out * (8.0f + 18.0f * float(k)); // the chevron's point, on the centre line
            for (int side = -1; side <= 1; side += 2) {
                // From the apex out to the edge, falling back away from the threshold.
                const glm::vec2 a{apex, z}, b{apex + out * hw * 0.9f, z + float(side) * hw * 0.9f};
                const glm::vec2 n = glm::normalize(glm::vec2(-(b - a).y, (b - a).x)) * 0.9f;
                quad(a - n, b - n, b + n, a + n, py - 0.003f, kYellow);
            }
        }
    }
    // Edge lines, centre line dashes (36 m paint, 24 m gaps).
    stripe({x0, z - hw + 0.45f}, {x1, z - hw + 0.45f}, 0.9f, kWhite, py);
    stripe({x0, z + hw - 0.45f}, {x1, z + hw - 0.45f}, 0.9f, kWhite, py);
    for (float x = x0 + 120.0f; x + 36.0f < x1 - 120.0f; x += 60.0f)
        stripe({x, z}, {x + 36.0f, z}, 0.9f, kWhite, py);
    // Each end in turn, as the pilot landing there sees it.
    const std::string names[2] = {r.name.substr(0, r.name.find('/')), r.name.substr(r.name.find('/') + 1)};
    for (int end = 0; end < 2; ++end) {
        const float tx = end == 0 ? x0 : x1;
        const float in = end == 0 ? 1.0f : -1.0f; // into the runway
        const glm::vec2 along{in, 0.0f};
        auto box = [&](float s0, float s1, float c0, float c1) { // along / across
            const float ax = tx + in * s0, bx = tx + in * s1;
            flat({std::min(ax, bx), z + c0}, {std::max(ax, bx), z + c1}, py, kWhite, int(Material::Plain), -1);
        };
        // Threshold bar and piano keys (6 + 6 stripes, 1.8 m wide, 45 m long).
        box(0.0f, 3.0f, -hw + 1.0f, hw - 1.0f);
        for (int k = 0; k < 6; ++k) {
            const float c = 3.0f + 3.6f * float(k);
            box(6.0f, 51.0f, -hw + c - 1.5f, -hw + c + 0.3f);
            box(6.0f, 51.0f, hw - c - 0.3f, hw - c + 1.5f);
        }
        // Designator: the letter nearer the threshold, the number beyond it.
        const std::string& nm = names[end];
        const std::string num = nm.substr(0, 2), side = nm.size() > 2 ? nm.substr(2) : "";
        const float h = 18.0f, w = 6.0f, gap = 3.0f;
        float s = 60.0f;
        // Across: the pilot's right is +z flying east, -z flying west; the
        // glyph helper lays x across from the left as the pilot sees it.
        const float leftEdge = in > 0 ? -1.0f : 1.0f; // the pilot's left, in z
        auto place = [&](char c, float s0, float c0) {
            // c0 = distance of the glyph's left edge from the centre line, toward the pilot's left.
            for (const Seg& g : glyph(c, 0.24f, 0.09f)) {
                const float a0 = s0 + g.y0 * h, a1 = s0 + g.y1 * h;
                // Across from the pilot's left edge c0 to the right.
                const float u0 = c0 - g.x0 * w, u1 = c0 - g.x1 * w; // left-positive
                const float zA = z + leftEdge * u0, zB = z + leftEdge * u1;
                const float ax = tx + in * a0, bx = tx + in * a1;
                flat({std::min(ax, bx), std::min(zA, zB)}, {std::max(ax, bx), std::max(zA, zB)}, py, kWhite,
                     int(Material::Plain), -1);
            }
        };
        if (!side.empty()) {
            place(side[0], s, w * 0.5f);
            s += h + gap * 2.0f;
        }
        place(num[0], s, w + gap * 0.5f);
        place(num[1], s, -gap * 0.5f);
        // Touchdown zone bars (pairs each side, 150 m apart from 150 m) and the aiming point.
        const int tdz[6] = {3, 3, 2, 2, 1, 1};
        for (int k = 0; k < 6; ++k) {
            const float s0 = 150.0f * float(k + 1);
            if (k == 1) { // aiming point at 300 m: two broad bars
                box(s0, s0 + 50.0f, -hw + 6.0f, -hw + 15.0f);
                box(s0, s0 + 50.0f, hw - 15.0f, hw - 6.0f);
                continue;
            }
            for (int b = 0; b < tdz[k]; ++b) {
                const float c = 4.0f + 2.7f * float(b);
                box(s0, s0 + 22.5f, -hw + c + 3.0f, -hw + c + 4.8f);
                box(s0, s0 + 22.5f, hw - c - 4.8f, hw - c - 3.0f);
            }
        }
        // Threshold lights across the end (green inward, red outward: one
        // fitting showing both), edge lights every 60 m.
        for (float c = -hw; c <= hw + 0.1f; c += 3.0f) {
            lamp({tx - in * 1.0f, z + c}, kGreen, kRunwayY - 0.07f, 0.32f, 0.16f);
            lamp({tx - in * 2.4f, z + c}, kRed, kRunwayY - 0.07f, 0.28f, 0.14f);
        }
        // PAPI: four boxes to the pilot's left at the aiming point, two showing white, two red.
        for (int k = 0; k < 4; ++k) {
            const float c = hw + 15.0f + 9.0f * float(k);
            const glm::vec2 at{tx + in * 320.0f, z + leftEdge * c};
            solid({at.x - 0.9f, Airport::kPadY, at.y - 0.6f}, {at.x + 0.9f, Airport::kPadY + 0.9f, at.y + 0.6f},
                  {0.85f, 0.85f, 0.82f}, int(Material::Metal), -1, Detail);
            const glm::vec3 col = k < 2 ? kRed : kEdgeLight;
            solid({at.x - 0.7f - in * 0.05f, Airport::kPadY + 0.45f, at.y - 0.45f},
                  {at.x + 0.7f, Airport::kPadY + 0.8f, at.y + 0.45f}, col, int(Material::Emissive), -1,
                  Detail | NoCollide | Emissive);
        }
        // Approach lights: a 900 m line of bars (fewer where land or a road
        // won't have them), each on a post, the first 300 m with side rows.
        for (int k = 1; k <= 30; ++k) {
            const float s0 = 30.0f * float(k);
            const glm::vec2 at{tx - in * s0, z};
            if (world.roads().onCorridor(at, 18.0f))
                break;
            const float g = world.groundHeight(at);
            const float base = std::max(g, kWaterLevel - 0.6f);
            const float top = std::max(Airport::kPadY + 0.6f, base + 0.6f) + s0 * 0.004f;
            post(at, base - 0.3f, top, 0.12f, {0.85f, 0.45f, 0.12f});
            solid({at.x - 0.15f, top, z - 7.0f}, {at.x + 0.15f, top + 0.15f, z + 7.0f}, kGalv, int(Material::Metal),
                  -1, Detail | NoCollide);
            for (float c = -6.0f; c <= 6.01f; c += 3.0f)
                solid({at.x - 0.22f, top + 0.15f, z + c - 0.22f}, {at.x + 0.22f, top + 0.45f, z + c + 0.22f},
                      kApproach, int(Material::Emissive), -1, Detail | NoCollide | Emissive);
            if (k == 10) // the 300 m crossbar
                for (float c = -15.0f; c <= 15.01f; c += 3.0f)
                    solid({at.x - 0.22f, top + 0.15f, z + c - 0.22f}, {at.x + 0.22f, top + 0.45f, z + c + 0.22f},
                          kApproach, int(Material::Emissive), -1, Detail | NoCollide | Emissive);
            if (k <= 10)
                for (int sd = -1; sd <= 1; sd += 2)
                    for (float c = 10.0f; c <= 13.01f; c += 1.5f)
                        solid({at.x - 0.2f, top + 0.15f, z + sd * c - 0.2f},
                              {at.x + 0.2f, top + 0.4f, z + sd * c + 0.2f}, kRed, int(Material::Emissive), -1,
                              Detail | NoCollide | Emissive);
        }
        // Localizer antenna array 150 m past the far end (it serves this
        // end's landings): a long row of dipoles on a frame.
        const float lx = (end == 0 ? x1 : x0) + in * 150.0f;
        if (inside({lx, z}, -2.0f)) {
            solid({lx - 0.6f, Airport::kPadY, z - 22.0f}, {lx + 0.6f, Airport::kPadY + 0.25f, z + 22.0f}, kGalv,
                  int(Material::Concrete), sf.concrete);
            for (float c = -21.0f; c <= 21.01f; c += 2.0f) {
                post({lx, z + c}, Airport::kPadY + 0.25f, Airport::kPadY + 2.6f, 0.05f, kGalv);
                solid({lx - 0.04f, Airport::kPadY + 2.4f, z + c - 0.9f}, {lx + 0.04f, Airport::kPadY + 2.5f, z + c + 0.9f},
                      kGalv, int(Material::Metal), -1, Detail | NoCollide);
            }
            solid({lx - 1.0f, Airport::kPadY + 2.55f, z - 21.5f}, {lx - 0.9f, Airport::kPadY + 2.65f, z + 21.5f},
                  kGalv, int(Material::Metal), -1, Detail | NoCollide);
        }
    }
    // Edge lights every 60 m both sides.
    for (float x = x0; x <= x1 + 0.1f; x += 60.0f)
        for (int sd = -1; sd <= 1; sd += 2)
            lamp({x, z + float(sd) * (hw + 1.5f)}, (x > x1 - 600.0f || x < x0 + 600.0f) ? glm::vec3{1.6f, 1.2f, 0.4f} : kEdgeLight,
                 kRunwayY - 0.07f);
    // Windsocks near each touchdown zone (to the pilot's left of both ends).
    for (int end = 0; end < 2; ++end) {
        const float tx = end == 0 ? x0 : x1, in = end == 0 ? 1.0f : -1.0f;
        const glm::vec2 at{tx + in * 400.0f, z + (in > 0 ? -1.0f : 1.0f) * (hw + 75.0f)};
        // A ring of white kerb stones round it.
        for (int k = 0; k < 12; ++k) {
            const float a = float(k) / 12.0f * 6.2832f;
            const glm::vec2 c = at + 6.0f * glm::vec2(std::cos(a), std::sin(a));
            solid({c.x - 0.6f, Airport::kPadY - 0.05f, c.y - 0.6f}, {c.x + 0.6f, Airport::kPadY + 0.12f, c.y + 0.6f},
                  kWhite, int(Material::Concrete), -1, Detail | NoCollide);
        }
        post(at, Airport::kPadY, Airport::kPadY + 6.0f, 0.09f, {0.9f, 0.9f, 0.88f});
        solid({at.x - 0.05f, Airport::kPadY + 5.4f, at.y - 0.45f}, {at.x + 0.05f, Airport::kPadY + 6.0f, at.y + 0.45f},
              kGalv, int(Material::Metal), -1, Detail | NoCollide); // the swivel frame
        // The sock, streaming downwind (east, the prevailing westerly): five
        // bands, orange and white, tapering. (Not moved by the wind yet.)
        for (int k = 0; k < 5; ++k) {
            const float s0 = 0.3f + 0.75f * float(k), r0 = 0.45f - 0.06f * float(k);
            solid({at.x + s0, Airport::kPadY + 5.7f - r0 - 0.04f * float(k), at.y - r0},
                  {at.x + s0 + 0.75f, Airport::kPadY + 5.7f + r0 - 0.04f * float(k), at.y + r0},
                  k % 2 == 0 ? glm::vec3{0.95f, 0.38f, 0.08f} : kWhite, int(Material::Plain), -1, Detail | NoCollide);
        }
    }
}

// ---------------------------------------------------------------- layout

void Airport::layout(const World& world)
{
    const Surfaces& sf = surfaces();
    // Four parallel runways, each 60 m wide (a wide-body hub's width), the
    // set sized like Miami International's: 09C/27C through the middle of
    // the field, 4 km (out over the new fill at its east end); 09L/27R on
    // the north side; 09R/27L and 10/28 on the south field (the parallel
    // that needed another number), the last out over the drained glades.
    // (Ends from kAirportRunways in Island.h, which also keeps their approaches clear.)
    static const char* const kNames[kRunways] = {"09L/27R", "09C/27C", "09R/27L", "10/28"};
    m_runways.clear();
    for (int i = 0; i < kRunways; ++i) {
        const AirportRunwayLine& l = kAirportRunways[i];
        m_runways.push_back({kNames[i], {l.x0, l.z}, {l.x1, l.z}, 60.0f});
    }
    for (const Runway& r : m_runways)
        runway(world, r, 7.5f);
    auto nearRunway = [](float z, float r) {
        for (float rz : kRwyZ)
            if (std::abs(z - rz) < r)
                return true;
        return false;
    };

    // ---- taxiways
    const float tw = 23.0f, thw = tw * 0.5f;
    struct Taxi {
        glm::vec2 a, b;
    };
    std::vector<Taxi> taxis = {
        {{950.0f, kTwyZ[0]}, {4200.0f, kTwyZ[0]}},  // A, the whole north side
        {{1000.0f, kTwyZ[1]}, {4950.0f, kTwyZ[1]}}, // B, between the terminals and 09C, on along its east end
        {{1000.0f, kTwyZ[2]}, {4280.0f, kTwyZ[2]}}, // C, between 09C and 09R, on past the fuel farm
        {{650.0f, kTwyZ[3]}, {3300.0f, kTwyZ[3]}},  // D, between 09R and 10/28
        {{650.0f, kTwyZ[4]}, {3250.0f, kTwyZ[4]}},  // E, between 10/28 and the South Terminal
        {{3300.0f, kTwyZ[5]}, {4280.0f, kTwyZ[5]}}, // F, the cargo city's taxiway
        {{3300.0f, kTwyZ[5]}, {3300.0f, kTwyZ[3]}}, // F's link to D
        {{1650.0f, kTwyZ[0]}, {1650.0f, kTwyZ[1]}}, // K, cross link between terminals 3 and 1
    };
    for (const Exit& e : kExits) {
        const float zTo = e.to >= 0 ? kTwyZ[e.to] : kRwyZ[-e.to - 1];
        taxis.push_back({{e.x, kTwyZ[e.from]}, {e.x, zTo}});
    }
    for (const Taxi& t : taxis) {
        const glm::vec2 lo = glm::min(t.a, t.b) - glm::vec2(thw), hi = glm::max(t.a, t.b) + glm::vec2(thw);
        flat(lo, hi, kTaxiY, kTaxiAsphalt, int(Material::Asphalt), sf.asphalt);
        // Paved shoulders (darker, unlit), 10 m.
        const bool alongX = std::abs(t.a.x - t.b.x) > std::abs(t.a.y - t.b.y);
        if (alongX) {
            flat({lo.x, lo.y - 10.0f}, {hi.x, lo.y}, kTaxiY - 0.01f, kShoulder, int(Material::Asphalt), sf.asphalt);
            flat({lo.x, hi.y}, {hi.x, hi.y + 10.0f}, kTaxiY - 0.01f, kShoulder, int(Material::Asphalt), sf.asphalt);
        } else {
            flat({lo.x - 10.0f, lo.y}, {lo.x, hi.y}, kTaxiY - 0.01f, kShoulder, int(Material::Asphalt), sf.asphalt);
            flat({hi.x, lo.y}, {hi.x + 10.0f, hi.y}, kTaxiY - 0.01f, kShoulder, int(Material::Asphalt), sf.asphalt);
        }
        // Yellow centre line; double yellow edge lines; blue edge lights every
        // 60 m (and the green centre-line lights where an exit crosses a runway).
        const float py = kTaxiY + kPaint;
        stripe(t.a, t.b, 0.3f, kYellow, py);
        const glm::vec2 side = alongX ? glm::vec2(0, 1) : glm::vec2(1, 0);
        for (int sd = -1; sd <= 1; sd += 2) {
            stripe(t.a + side * (float(sd) * (thw - 0.3f)), t.b + side * (float(sd) * (thw - 0.3f)), 0.15f, kYellow, py);
            stripe(t.a + side * (float(sd) * (thw - 0.6f)), t.b + side * (float(sd) * (thw - 0.6f)), 0.15f, kYellow, py);
        }
        const float len = glm::length(t.b - t.a);
        const glm::vec2 dir = (t.b - t.a) / std::max(len, 1.0f);
        for (float s = 0.0f; s <= len; s += 60.0f)
            for (int sd = -1; sd <= 1; sd += 2) {
                const glm::vec2 p = t.a + dir * s + side * (float(sd) * (thw + 1.2f));
                // Not on a runway.
                if (nearRunway(p.y, 40.0f))
                    continue;
                lamp(p, kBlue, kTaxiY - 0.06f, 0.3f, 0.14f);
            }
        if (!alongX)
            for (float s = 15.0f; s < len; s += 15.0f) {
                const glm::vec2 p = t.a + dir * s;
                if (!nearRunway(p.y, 31.0f))
                    lamp(p, kGreen, kTaxiY - 0.08f, 0.1f, 0.12f);
            }
    }
    // Holding position marks (two solid and two dashed yellow lines across the
    // exit, solid side toward the taxiway) 75 m from each runway's centre
    // line, with a red-and-white runway sign beside each, plus the red stop
    // bar lights across the exit.
    auto hold = [&](float x, float zLine, float toTaxi) {
        const float py = kTaxiY + kPaint * 2.0f;
        for (int k = 0; k < 4; ++k) {
            // Solid lines on the taxiway side, dashed toward the runway.
            const float zz = zLine + toTaxi * (0.45f * float(1 - k) + 0.7f);
            if (k < 2) {
                stripe({x - thw, zz}, {x + thw, zz}, 0.3f, kYellow, py);
            } else {
                for (float u = -thw; u < thw; u += 1.8f)
                    stripe({u + x, zz}, {std::min(u + 0.9f, thw) + x, zz}, 0.3f, kYellow, py);
            }
        }
        for (float u = -thw + 1.5f; u < thw; u += 3.0f)
            lamp({x + u, zLine + toTaxi * 3.0f}, kRed, kTaxiY - 0.08f, 0.1f, 0.1f);
        // Sign: a mandatory instruction sign (red face, white letters) on the
        // pilot's left, on legs.
        const glm::vec2 at{x - (thw + 12.0f), zLine};
        post(at + glm::vec2(-1.0f, 0.0f), Airport::kPadY, Airport::kPadY + 0.6f, 0.06f, kGalv);
        post(at + glm::vec2(1.0f, 0.0f), Airport::kPadY, Airport::kPadY + 0.6f, 0.06f, kGalv);
        solid({at.x - 1.8f, Airport::kPadY + 0.6f, at.y - 0.25f}, {at.x + 1.8f, Airport::kPadY + 1.5f, at.y + 0.25f},
              {0.75f, 0.06f, 0.05f}, int(Material::Plain), -1, Detail);
        solid({at.x - 1.4f, Airport::kPadY + 0.85f, at.y - 0.27f}, {at.x + 1.4f, Airport::kPadY + 1.25f, at.y + 0.27f},
              kWhite, int(Material::Emissive), -1, Detail | NoCollide | Emissive);
    };
    // Every exit: a hold before each runway it meets, on the taxiway side.
    for (const Exit& e : kExits) {
        const float z0 = kTwyZ[e.from], z1 = e.to >= 0 ? kTwyZ[e.to] : kRwyZ[-e.to - 1];
        for (float rz : kRwyZ) {
            const bool meets = e.to >= 0 ? (rz - z0) * (rz - z1) < 0.0f : std::abs(rz - z1) < 1.0f;
            if (!meets)
                continue;
            hold(e.x, rz + (z0 < rz ? -kHoldOff : kHoldOff), z0 < rz ? -1.0f : 1.0f);
            if (e.to >= 0)
                hold(e.x, rz + (z1 < rz ? -kHoldOff : kHoldOff), z1 < rz ? -1.0f : 1.0f);
        }
    }

    // ---- aprons
    const glm::vec2 aprLo{1100.0f, 3712.0f}, aprHi{3780.0f, 4188.0f};
    // Terminal 3's apron and terminal 2's (each split by the landside road
    // running under its hall), terminal 1's, the east hangars' door aprons,
    // the South Terminal's (off taxiway E) and the cargo city's (off F).
    struct Apron {
        glm::vec2 lo, hi;
    };
    const Apron aprons[] = {{{1100.0f, aprLo.y}, {1638.0f, 3935.0f}}, {{1100.0f, 3965.0f}, {1638.0f, aprHi.y}},
                            {{1662.0f, aprLo.y}, {2600.0f, aprHi.y}},
                            {{3080.0f, aprLo.y}, {3780.0f, 3935.0f}}, {{3080.0f, 3965.0f}, {3780.0f, aprHi.y}},
                            {{3945.0f, aprLo.y}, {4240.0f, 3740.0f}}, {{3945.0f, 4170.0f}, {4240.0f, aprHi.y}},
                            {{610.0f, 5402.0f}, {2240.0f, 5700.0f}}, {{3360.0f, 4902.0f}, {4280.0f, 5005.0f}}};
    for (const Apron& a : aprons) {
        flat(a.lo, a.hi, kApronY, kApronConcrete, int(Material::Concrete), sf.concrete);
        // Joints every 7.5 m (dark sealant), only near (Detail).
        for (float x = a.lo.x + 7.5f; x < a.hi.x; x += 7.5f)
            stripe({x, a.lo.y}, {x, a.hi.y}, 0.05f, {0.35f, 0.35f, 0.34f}, kApronY + 0.004f, Detail);
        for (float z = a.lo.y + 7.5f; z < a.hi.y; z += 7.5f)
            stripe({a.lo.x, z}, {a.hi.x, z}, 0.05f, {0.35f, 0.35f, 0.34f}, kApronY + 0.004f, Detail);
    }

    // ---- terminals: long glass halls with deep white roofs, piers (concourses)
    // reaching out north and south over the apron, gates along both sides of
    // every pier, a jet bridge at each gate. Terminal 1 (domestic) has six
    // narrow-body piers; Terminal 2 (international) six wide-body piers whose
    // gates get a second, upper-deck bridge. Terminal 2's hall is lifted over
    // the landside road, which runs through it at grade.
    const float ty = Airport::kPadY;
    struct TermSpec {
        glm::vec2 lo, hi;
        float height;
        std::vector<float> piers;
        float pierLen, pierHalfW, pierHeight;
        std::vector<float> gateOffsets; // along the pier from the hall's face
        float standOff, bridgeLen, leadLen;
        const char* letters; // north piers first, then south
        bool overRoad, wideBody;
        int sides = 3;        // piers out of the hall's north face (1), south face (2), or both
    };
    int termNo = -1;
    auto terminal = [&](const TermSpec& t) {
        ++termNo;
        const glm::vec2 termLo = t.lo, termHi = t.hi;
        const float H = t.height;
        if (t.overRoad) {
            // Two ground halls either side of the road, the upper hall bridging it.
            solid({termLo.x, ty, termLo.y}, {termHi.x, ty + H, 3935.0f}, kGlass, int(Material::Glass), -1);
            solid({termLo.x, ty, 3965.0f}, {termHi.x, ty + H, termHi.y}, kGlass, int(Material::Glass), -1);
            solid({termLo.x, ty + 8.0f, 3935.0f}, {termHi.x, ty + H, 3965.0f}, kGlass, int(Material::Glass), -1);
            solid({termLo.x, ty + 7.2f, 3935.0f}, {termHi.x, ty + 8.0f, 3965.0f}, kWallGrey, int(Material::Concrete),
                  sf.concrete); // the soffit over the road
            // Kerbside walks under the hall, the drop-off lanes' kerbs, the
            // columns carrying the upper hall, the lit signs over both portals.
            for (float z0 : {3935.0f, 3957.0f})
                solid({termLo.x, ty, z0}, {termHi.x, ty + 0.15f, z0 + 8.0f}, {0.72f, 0.72f, 0.7f},
                      int(Material::Concrete), sf.sidewalk);
            for (float x = termLo.x + 12.0f; x < termHi.x; x += 24.0f)
                for (float z : {3936.0f, 3964.0f})
                    solid({x - 0.5f, ty, z - 0.5f}, {x + 0.5f, ty + 7.2f, z + 0.5f}, {0.88f, 0.88f, 0.87f},
                          int(Material::Concrete), sf.concrete);
            for (float x : {termLo.x - 0.3f, termHi.x})
                solid({x, ty + 5.4f, 3937.0f}, {x + 0.3f, ty + 7.0f, 3963.0f}, {1.3f, 1.3f, 1.25f},
                      int(Material::Emissive), -1, NoCollide | Emissive);
            // Overhead lamps under the soffit.
            for (float x = termLo.x + 6.0f; x < termHi.x; x += 12.0f)
                solid({x - 0.6f, ty + 7.0f, 3949.4f}, {x + 0.6f, ty + 7.2f, 3950.6f}, {1.4f, 1.3f, 1.1f},
                      int(Material::Emissive), -1, Detail | NoCollide | Emissive);
        } else {
            solid({termLo.x, ty, termLo.y}, {termHi.x, ty + H, termHi.y}, kGlass, int(Material::Glass), -1);
        }
        // The roof: overhanging 8 m on every side, a raised clerestory spine.
        const float mid = (termLo.y + termHi.y) * 0.5f;
        solid({termLo.x - 8.0f, ty + H, termLo.y - 8.0f}, {termHi.x + 8.0f, ty + H + 1.6f, termHi.y + 8.0f},
              {0.93f, 0.93f, 0.92f}, int(Material::Metal), sf.metal);
        solid({termLo.x + 20.0f, ty + H + 1.6f, mid - 15.0f}, {termHi.x - 20.0f, ty + H + 5.0f, mid + 15.0f}, kGlass,
              int(Material::Glass), -1);
        solid({termLo.x + 18.0f, ty + H + 5.0f, mid - 17.0f}, {termHi.x - 18.0f, ty + H + 5.6f, mid + 17.0f},
              {0.93f, 0.93f, 0.92f}, int(Material::Metal), sf.metal);
        // Roof columns under the overhang, every 18 m (white tree columns).
        for (float x = termLo.x - 4.0f; x <= termHi.x + 4.0f; x += 18.0f)
            for (float z : {termLo.y - 5.0f, termHi.y + 5.0f})
                solid({x - 0.6f, ty, z - 0.6f}, {x + 0.6f, ty + H, z + 0.6f}, {0.9f, 0.9f, 0.9f},
                      int(Material::Concrete), sf.concrete);
        // Mullions on the long faces, every 3 m, and transoms (Detail).
        for (float x = termLo.x; x <= termHi.x; x += 3.0f)
            for (float z : {termLo.y - 0.15f, termHi.y})
                solid({x - 0.08f, ty, z}, {x + 0.08f, ty + H, z + 0.15f}, kSteel, int(Material::Metal), -1,
                      Detail | NoCollide);
        for (float yy = ty + 5.5f; yy < ty + H; yy += 5.5f)
            for (float z : {termLo.y - 0.2f, termHi.y})
                solid({termLo.x, yy - 0.12f, z}, {termHi.x, yy + 0.12f, z + 0.2f}, kSteel, int(Material::Metal), -1,
                      Detail | NoCollide);
        // Rooftop plant along the spine's sides.
        for (float x = termLo.x + 40.0f; x < termHi.x - 40.0f; x += 70.0f)
            for (float z : {mid - 40.0f, mid + 32.0f})
                solid({x, ty + H + 1.6f, z}, {x + 14.0f, ty + H + 4.2f, z + 8.0f}, kGalv, int(Material::Metal),
                      sf.metal, Detail);

        int pierNo = 0;
        const int nGates = int(t.gateOffsets.size());
        for (int sideN = 0; sideN < 2; ++sideN) {
            if (!(t.sides & (1 << sideN)))
                continue;
            for (float px : t.piers) {
                const float out = sideN == 0 ? -1.0f : 1.0f; // north piers go -z
                const float zBase = sideN == 0 ? termLo.y : termHi.y;
                const float zTip = zBase + out * t.pierLen;
                const float z0 = std::min(zBase, zTip), z1 = std::max(zBase, zTip);
                const float pw = t.pierHalfW, ph = t.pierHeight;
                solid({px - pw, ty, z0}, {px + pw, ty + ph, z1}, kGlass, int(Material::Glass), -1);
                solid({px - pw - 2.0f, ty + ph, z0 - 2.0f}, {px + pw + 2.0f, ty + ph + 1.2f, z1 + 2.0f},
                      {0.92f, 0.92f, 0.91f}, int(Material::Metal), sf.metal);
                // Ground floor: service level, concrete with roll-up doors.
                solid({px - pw - 0.05f, ty, z0}, {px + pw + 0.05f, ty + 4.0f, z1}, kWallGrey, int(Material::Concrete),
                      sf.concreteWall);
                for (float z = z0 + 12.0f; z + 4.0f < z1; z += 26.0f)
                    for (int sd = -1; sd <= 1; sd += 2) {
                        const float wx = px + float(sd) * (pw + 0.05f);
                        solid({std::min(wx, wx + float(sd) * 0.12f), ty, z}, {std::max(wx, wx + float(sd) * 0.12f),
                              ty + 3.4f, z + 4.0f}, {0.5f, 0.52f, 0.54f}, int(Material::Metal), -1, Detail | NoCollide);
                    }
                // Rooftop plant.
                for (float zc = z0 + 25.0f; zc < z1 - 10.0f; zc += 35.0f)
                    solid({px - 5.0f, ty + ph + 1.2f, zc - 4.0f}, {px + 5.0f, ty + ph + 3.4f, zc + 4.0f}, kGalv,
                          int(Material::Metal), sf.metal, Detail);
                for (int sd = -1; sd <= 1; sd += 2) {
                    for (int g = 0; g < nGates; ++g) {
                        const float gz = zBase + out * t.gateOffsets[size_t(g)];
                        const float wallX = px + float(sd) * pw;
                        // The bridges: tunnels from the pier out to the aircraft
                        // door, 4.5 m up; a wide-body gate's second one reaches
                        // the upper deck further aft.
                        const int bridges = t.wideBody ? 2 : 1;
                        for (int k = 0; k < bridges; ++k) {
                            const float bz = gz + out * 9.0f * float(k);
                            const float y0 = k == 0 ? 4.2f : 7.6f;
                            const float len = t.bridgeLen + (k == 0 ? 0.0f : 6.0f);
                            const float bx0 = std::min(wallX, wallX + float(sd) * len);
                            const float bx1 = std::max(wallX, wallX + float(sd) * len);
                            solid({bx0, ty + y0, bz - 1.6f}, {bx1, ty + y0 + 3.0f, bz + 1.6f}, {0.78f, 0.79f, 0.8f},
                                  int(Material::Metal), sf.metal);
                            solid({bx0, ty + y0 + 1.2f, bz - 1.65f}, {bx1, ty + y0 + 2.4f, bz + 1.65f}, kGlass,
                                  int(Material::Glass), -1, Detail | NoCollide);
                            // Cab at the end (the bit that meets the aircraft
                            // door) and its wheeled leg.
                            const float cx = wallX + float(sd) * len;
                            solid({std::min(cx, cx + float(sd) * 3.0f), ty + y0 - 0.2f, bz - 2.1f},
                                  {std::max(cx, cx + float(sd) * 3.0f), ty + y0 + 3.4f, bz + 2.1f},
                                  {0.7f, 0.71f, 0.72f}, int(Material::Metal), sf.metal);
                            solid({cx - 0.35f, ty, bz - 0.35f}, {cx + 0.35f, ty + y0 - 0.2f, bz + 0.35f}, kSteel,
                                  int(Material::Metal), -1);
                            solid({cx - 1.8f, ty + 0.2f, bz - 0.5f}, {cx + 1.8f, ty + 0.9f, bz + 0.5f}, kBlack,
                                  int(Material::Plain), -1, Detail);
                        }
                        // Pre-conditioned air hose box and the ground-power pit
                        // under the bridge.
                        solid({wallX + float(sd) * 6.0f - 0.6f, ty, gz + 2.5f}, {wallX + float(sd) * 6.0f + 0.6f,
                              ty + 1.4f, gz + 3.7f}, {0.2f, 0.35f, 0.55f}, int(Material::Metal), -1, Detail);
                        // The stand: a yellow lead-in line out to the taxilane,
                        // the nose-wheel stop bar, the red-boxed safety area,
                        // and the docking guidance display on the pier wall.
                        const float standX = wallX + float(sd) * t.standOff;
                        const float py = kApronY + kPaint;
                        const float wing = t.wideBody ? 36.0f : 20.0f;
                        stripe({standX, gz}, {standX + float(sd) * t.leadLen, gz}, 0.3f, kYellow, py);
                        stripe({standX, gz - 3.0f}, {standX, gz + 3.0f}, 0.5f, kYellow, py);
                        solid({std::min(wallX, wallX + float(sd) * 0.3f), ty + 8.5f, gz - 1.5f},
                              {std::max(wallX, wallX + float(sd) * 0.3f), ty + 10.5f, gz + 1.5f}, {1.2f, 1.0f, 0.3f},
                              int(Material::Emissive), -1, Detail | NoCollide | Emissive);
                        for (float c : {-wing - 6.0f, wing + 6.0f})
                            stripe({standX + float(sd) * 2.0f, gz + c}, {standX + float(sd) * (t.leadLen - 4.0f), gz + c},
                                   0.25f, {0.8f, 0.1f, 0.08f}, py);
                        m_gates.push_back({{standX, gz}, {-float(sd), 0.0f},
                                           std::string(1, t.letters[pierNo]) +
                                               std::to_string(g + 1 + (sd > 0 ? nGates : 0))});
                        m_gateTerminal.push_back(termNo);
                    }
                }
                ++pierNo;
            }
        }
    };
    // Their taxilanes (between the piers) go to taxiGraph, terminal by terminal.
    terminal({{1850.0f, 3880.0f}, {2560.0f, 4020.0f}, 22.0f, {1950.0f, 2200.0f, 2450.0f}, 125.0f, 15.0f, 12.0f,
              {30.0f, 68.0f, 106.0f}, 34.0f, 22.0f, 50.0f, "ABCDEF", false, false});
    terminal({{3120.0f, 3880.0f}, {3720.0f, 4020.0f}, 26.0f, {3200.0f, 3400.0f, 3600.0f}, 140.0f, 16.0f, 14.0f,
              {32.0f, 102.0f}, 42.0f, 28.0f, 42.0f, "GHJKLM", true, true});
    // Terminal 3 (west midfield, where the cargo apron was): two piers, its
    // hall over the west landside road's drop-off.
    terminal({{1160.0f, 3880.0f}, {1590.0f, 4020.0f}, 22.0f, {1250.0f, 1500.0f}, 125.0f, 15.0f, 12.0f,
              {30.0f, 68.0f, 106.0f}, 34.0f, 22.0f, 50.0f, "NPQR", true, false});
    // The South Terminal (Terminal 4) on the south field: one long hall,
    // six piers reaching north over its apron to taxiway E, four gates a side.
    terminal({{720.0f, 5700.0f}, {2080.0f, 5800.0f}, 22.0f, {800.0f, 1050.0f, 1300.0f, 1550.0f, 1800.0f, 2050.0f},
              160.0f, 15.0f, 12.0f, {30.0f, 68.0f, 106.0f, 144.0f}, 34.0f, 22.0f, 50.0f, "STUVWX", false, false, 1});
    m_laneSets = {{{1825.0f, 2075.0f, 2325.0f, 2575.0f}, kTwyZ[0], kTwyZ[1], 3950.0f},
                  {{3100.0f, 3300.0f, 3500.0f, 3700.0f}, kTwyZ[0], kTwyZ[1], 3950.0f},
                  {{1125.0f, 1375.0f, 1650.0f}, kTwyZ[0], kTwyZ[1], 3950.0f},
                  {{675.0f, 925.0f, 1175.0f, 1425.0f, 1675.0f, 1925.0f, 2175.0f}, kTwyZ[4], 1e9f, 5700.0f}};
    // Terminal 1's landside headhouse: the curbside drive under the canopy at
    // its east end.
    const glm::vec2 termHi{2560.0f, 4020.0f};
    solid({termHi.x, ty, 3870.0f}, {termHi.x + 30.0f, ty + 14.0f, 4030.0f}, kWallGrey, int(Material::Concrete),
          sf.concreteWall);
    solid({termHi.x + 30.0f, ty + 9.0f, 3860.0f}, {termHi.x + 62.0f, ty + 9.8f, 4040.0f}, {0.92f, 0.92f, 0.9f},
          int(Material::Metal), sf.metal); // canopy over the curb
    for (float z = 3870.0f; z <= 4030.0f; z += 20.0f)
        solid({termHi.x + 58.0f, ty, z - 0.35f}, {termHi.x + 58.7f, ty + 9.0f, z + 0.35f}, kSteel, int(Material::Metal),
              -1);
    // Big lit sign on the headhouse: the airport's name as a white band.
    solid({termHi.x + 30.0f, ty + 10.5f, 3905.0f}, {termHi.x + 30.4f, ty + 13.0f, 3995.0f}, {1.4f, 1.4f, 1.35f},
          int(Material::Emissive), -1, NoCollide | Emissive);

    // The South Terminal's landside: the curb road along its south face (in
    // from the south-west gate), the walk and canopy, a lit name band, the
    // garage at its east end, a turning loop.
    {
        // (the curb road along its south face, out through the south gate)
        const float hz = 5800.0f, rz0 = 5810.0f, rz1 = 5824.0f, rx0 = 640.0f, rx1 = 2240.0f;
        flat({rx0, rz0}, {rx1, rz1}, kRoadY, kRoadAsphalt, int(Material::Asphalt), sf.asphalt);
        flat({1393.0f, rz1}, {1407.0f, kAirportBoxes[5].z1}, kRoadY, kRoadAsphalt, int(Material::Asphalt), sf.asphalt);
        flat({rx0, hz + 4.0f}, {rx0 + 30.0f, 5838.0f}, kRoadY, kRoadAsphalt, int(Material::Asphalt), sf.asphalt);
        flat({2208.0f, hz + 4.0f}, {rx1, 5838.0f}, kRoadY, kRoadAsphalt, int(Material::Asphalt), sf.asphalt);
        solid({720.0f, ty, hz}, {2080.0f, ty + 0.15f, rz0}, {0.72f, 0.72f, 0.7f}, int(Material::Concrete), sf.sidewalk);
        solid({720.0f, ty + 9.0f, hz}, {2080.0f, ty + 9.8f, rz0 + 8.0f}, {0.92f, 0.92f, 0.9f}, int(Material::Metal),
              sf.metal); // canopy over the curb
        for (float x = 730.0f; x < 2080.0f; x += 24.0f)
            solid({x - 0.35f, ty, rz0 + 7.3f}, {x + 0.35f, ty + 9.0f, rz0 + 8.0f}, kSteel, int(Material::Metal), -1);
        solid({1250.0f, ty + 10.5f, hz + 0.1f}, {1550.0f, ty + 13.0f, hz + 0.5f}, {1.4f, 1.4f, 1.35f},
              int(Material::Emissive), -1, NoCollide | Emissive);
        const float py = kRoadY + kPaint;
        for (float x = rx0 + 10.0f; x < rx1 - 30.0f; x += 12.0f)
            stripe({x, 5817.0f}, {x + 3.0f, 5817.0f}, 0.12f, kWhite, py, Detail);
        for (float x = 1380.0f; x < 1420.0f; x += 40.0f)
            for (float z : {rz0 - 1.5f, rz1 + 1.5f}) {
                post({x, z}, ty, ty + 9.0f, 0.1f, kGalv);
                solid({x - 0.5f, ty + 8.8f, z - 0.2f}, {x + 0.5f, ty + 9.05f, z + 0.2f}, {1.5f, 1.35f, 1.0f},
                      int(Material::Emissive), -1, Detail | NoCollide | Emissive);
            }
        // Garage: five decks over the hall's east end.
        const glm::vec2 lo{2100.0f, 5705.0f}, hi{2240.0f, 5800.0f};
        for (int d = 0; d < 6; ++d) {
            const float y0 = ty + 3.2f * float(d);
            solid({lo.x, y0, lo.y}, {hi.x, y0 + 0.45f, hi.y}, {0.72f, 0.71f, 0.68f}, int(Material::Concrete),
                  sf.concrete);
            if (d > 0)
                for (float z : {lo.y, hi.y - 0.3f})
                    solid({lo.x, y0 + 0.45f, z}, {hi.x, y0 + 1.5f, z + 0.3f}, {0.75f, 0.74f, 0.71f},
                          int(Material::Concrete), sf.concrete);
        }
        for (float x = lo.x; x <= hi.x + 0.1f; x += 10.0f)
            for (float z = lo.y; z <= hi.y + 0.1f; z += 19.0f)
                solid({x - 0.35f, ty, z - 0.35f}, {x + 0.35f, ty + 16.0f, z + 0.35f}, {0.7f, 0.7f, 0.67f},
                      int(Material::Concrete), sf.concrete);
        solid({lo.x, ty, lo.y}, {lo.x + 8.0f, ty + 19.5f, lo.y + 8.0f}, kWallGrey, int(Material::Concrete),
              sf.concreteWall);
    }

    // ---- control tower: a tapering concrete shaft, a glazed cab, an antenna mast
    {
        const glm::vec2 c{3000.0f, 3850.0f};
        m_towerCab = {c.x, ty + 75.0f, c.y};
        solid({c.x - 18.0f, ty, c.y - 12.0f}, {c.x + 18.0f, ty + 9.0f, c.y + 12.0f}, kWallGrey, int(Material::Concrete),
              sf.concreteWall); // base building (TRACON)
        m_prims.push_back({{c.x, ty, c.y}, {5.5f, ty + 70.0f, 0}, {0.82f, 0.82f, 0.8f}, int(Material::Concrete),
                           sf.concrete, Cyl});
        m_prims.push_back({{c.x, ty + 70.0f, c.y}, {9.0f, ty + 72.5f, 0}, {0.85f, 0.85f, 0.84f}, int(Material::Concrete),
                           sf.concrete, Cyl}); // the cab's floor
        m_prims.push_back({{c.x, ty + 72.5f, c.y}, {9.5f, ty + 78.0f, 0}, {0.2f, 0.3f, 0.36f}, int(Material::Glass), -1,
                           Cyl}); // the cab glass
        m_prims.push_back({{c.x, ty + 78.0f, c.y}, {10.5f, ty + 79.2f, 0}, {0.88f, 0.88f, 0.87f}, int(Material::Metal),
                           sf.metal, Cyl}); // roof
        post(c, ty + 79.2f, ty + 90.0f, 0.18f, {0.85f, 0.2f, 0.15f});
        solid({c.x - 0.25f, ty + 89.8f, c.y - 0.25f}, {c.x + 0.25f, ty + 90.4f, c.y + 0.25f}, kRed,
              int(Material::Emissive), -1, NoCollide | Emissive); // obstruction light
        // The rotating beacon on top of the TRACON (green/white).
        solid({c.x + 14.0f, ty + 9.0f, c.y - 2.0f}, {c.x + 15.0f, ty + 10.3f, c.y - 1.0f}, kGreen,
              int(Material::Emissive), -1, NoCollide | Emissive);
    }
    // ---- parking garage (5 decks, open sides) and the surface lot
    {
        const glm::vec2 lo{2650.0f, 3785.0f}, hi{2880.0f, 3925.0f};
        for (int d = 0; d < 6; ++d) {
            const float y0 = ty + 3.2f * float(d);
            solid({lo.x, y0, lo.y}, {hi.x, y0 + 0.45f, hi.y}, {0.72f, 0.71f, 0.68f}, int(Material::Concrete),
                  sf.concrete);
            if (d > 0)
                for (float z : {lo.y, hi.y - 0.3f})
                    solid({lo.x, y0 + 0.45f, z}, {hi.x, y0 + 1.5f, z + 0.3f}, {0.75f, 0.74f, 0.71f},
                          int(Material::Concrete), sf.concrete); // parapet
        }
        for (float x = lo.x; x <= hi.x + 0.1f; x += 10.0f)
            for (float z = lo.y; z <= hi.y + 0.1f; z += 17.5f)
                solid({x - 0.35f, ty, z - 0.35f}, {x + 0.35f, ty + 16.0f, z + 0.35f}, {0.7f, 0.7f, 0.67f},
                      int(Material::Concrete), sf.concrete);
        // Stair/lift cores at the corners.
        for (glm::vec2 c : {lo, glm::vec2(hi.x - 8.0f, hi.y - 8.0f)})
            solid({c.x, ty, c.y}, {c.x + 8.0f, ty + 19.5f, c.y + 8.0f}, kWallGrey, int(Material::Concrete),
                  sf.concreteWall);
        // Surface lot south of the road: asphalt, stalls, lamp posts.
        const glm::vec2 plo{2650.0f, 3975.0f}, phi{3040.0f, 4100.0f};
        flat(plo, phi, kRoadY - 0.01f, kRoadAsphalt, int(Material::Asphalt), sf.asphalt);
        for (float z = plo.y + 6.0f; z + 5.5f < phi.y; z += 17.0f)
            for (float x = plo.x + 3.0f; x < phi.x - 3.0f; x += 2.7f) {
                stripe({x, z}, {x, z + 5.5f}, 0.12f, kWhite, kRoadY + 0.002f, Detail);
            }
        for (float x = plo.x + 20.0f; x < phi.x; x += 40.0f)
            for (float z = plo.y + 20.0f; z < phi.y; z += 34.0f) {
                post({x, z}, ty, ty + 10.0f, 0.12f, kGalv);
                solid({x - 0.6f, ty + 9.7f, z - 0.25f}, {x + 0.6f, ty + 9.95f, z + 0.25f}, {1.5f, 1.35f, 1.0f},
                      int(Material::Emissive), -1, Detail | NoCollide | Emissive);
            }
    }
    // ---- landside road: four lanes from the east gate, under Terminal 2,
    // to Terminal 1's curb loop
    {
        const float z0 = 3943.0f, z1 = 3957.0f, xEnd = kAirportBoxes[1].x1;
        const float xs = termHi.x + 30.0f;
        flat({xs, z0}, {xEnd, z1}, kRoadY, kRoadAsphalt, int(Material::Asphalt), sf.asphalt);
        // Curb loop: up the face of the headhouse and round.
        flat({xs, 3860.0f}, {xs + 28.0f, 4040.0f}, kRoadY, kRoadAsphalt, int(Material::Asphalt), sf.asphalt);
        flat({xs + 28.0f, 3860.0f}, {2650.0f, 3876.0f}, kRoadY, kRoadAsphalt, int(Material::Asphalt), sf.asphalt);
        flat({xs + 28.0f, 4024.0f}, {2650.0f, 4040.0f}, kRoadY, kRoadAsphalt, int(Material::Asphalt), sf.asphalt);
        flat({2630.0f, 3876.0f}, {2650.0f, 4024.0f}, kRoadY, kRoadAsphalt, int(Material::Asphalt), sf.asphalt);
        // Kerbside walk and its kerb.
        solid({termHi.x + 30.0f, ty, 3870.0f}, {xs + 0.0f + 1.0f, ty + 0.15f, 4030.0f}, {0.72f, 0.72f, 0.7f},
              int(Material::Concrete), sf.sidewalk);
        const float py = kRoadY + kPaint;
        stripe({xs, 3950.0f - 0.2f}, {xEnd, 3950.0f - 0.2f}, 0.12f, kYellow, py);
        stripe({xs, 3950.0f + 0.2f}, {xEnd, 3950.0f + 0.2f}, 0.12f, kYellow, py);
        for (float x = xs + 10.0f; x < xEnd; x += 12.0f) {
            stripe({x, 3946.5f}, {x + 3.0f, 3946.5f}, 0.12f, kWhite, py, Detail);
            stripe({x, 3953.5f}, {x + 3.0f, 3953.5f}, 0.12f, kWhite, py, Detail);
        }
        // Street lamps every 40 m both sides (not under Terminal 2's hall).
        for (float x = xs + 40.0f; x < xEnd; x += 40.0f)
            for (float z : {z0 - 1.5f, z1 + 1.5f}) {
                if (x > 3110.0f && x < 3730.0f)
                    continue;
                post({x, z}, ty, ty + 9.0f, 0.1f, kGalv);
                solid({x - 0.5f, ty + 8.8f, z - 0.2f}, {x + 0.5f, ty + 9.05f, z + 0.2f}, {1.5f, 1.35f, 1.0f},
                      int(Material::Emissive), -1, Detail | NoCollide | Emissive);
            }
        // The big welcome sign by the gate.
        solid({4170.0f, ty, 3920.0f}, {4210.0f, ty + 1.2f, 3935.0f}, {0.6f, 0.58f, 0.55f}, int(Material::Concrete),
              sf.concreteWall);
        solid({4172.0f, ty + 1.2f, 3926.0f}, {4208.0f, ty + 5.5f, 3929.0f}, {0.12f, 0.2f, 0.32f}, int(Material::Plain),
              -1);
        solid({4174.0f, ty + 2.4f, 3929.0f}, {4206.0f, ty + 4.4f, 3929.2f}, {1.3f, 1.3f, 1.25f},
              int(Material::Emissive), -1, Detail | NoCollide | Emissive);
        // Overhead direction gantry before the terminals split.
        for (float z : {z0 - 2.5f, z1 + 2.5f})
            post({3850.0f, z}, ty, ty + 7.5f, 0.2f, kGalv);
        solid({3849.6f, ty + 6.4f, z0 - 2.5f}, {3850.4f, ty + 7.6f, z1 + 2.5f}, kGalv, int(Material::Metal), -1);
        solid({3849.2f, ty + 5.4f, z0 + 0.5f}, {3849.6f, ty + 7.4f, 3949.0f}, {0.05f, 0.35f, 0.15f},
              int(Material::Plain), -1, Detail);
        solid({3849.2f, ty + 5.4f, 3951.0f}, {3849.6f, ty + 7.4f, z1 - 0.5f}, {0.05f, 0.35f, 0.15f},
              int(Material::Plain), -1, Detail);
        // The west landside road: in from the west gate to Terminal 3's
        // drop-off under its hall, a turning loop at the far end.
        const float wx0 = kAirportBoxes[0].x0 + 6.0f, wx1 = 1612.0f;
        flat({wx0, z0}, {wx1, z1}, kRoadY, kRoadAsphalt, int(Material::Asphalt), sf.asphalt);
        flat({1588.0f, 3935.0f}, {wx1, 3965.0f}, kRoadY, kRoadAsphalt, int(Material::Asphalt), sf.asphalt);
        stripe({wx0, 3950.0f - 0.2f}, {1160.0f, 3950.0f - 0.2f}, 0.12f, kYellow, py);
        stripe({wx0, 3950.0f + 0.2f}, {1160.0f, 3950.0f + 0.2f}, 0.12f, kYellow, py);
        for (float x = wx0 + 20.0f; x < 1150.0f; x += 40.0f)
            for (float z : {z0 - 1.5f, z1 + 1.5f}) {
                post({x, z}, ty, ty + 9.0f, 0.1f, kGalv);
                solid({x - 0.5f, ty + 8.8f, z - 0.2f}, {x + 0.5f, ty + 9.05f, z + 0.2f}, {1.5f, 1.35f, 1.0f},
                      int(Material::Emissive), -1, Detail | NoCollide | Emissive);
            }
    }
    // ---- the people mover: an elevated guideway along the road's median,
    // linking Terminal 1, the garage and Terminal 2 (which it enters at its
    // upper level), with a two-car train standing at the garage station.
    {
        const float gy = ty + 11.0f, gz0 = 3946.0f, gz1 = 3954.0f, gx0 = 2600.0f, gx1 = 3120.0f;
        solid({gx0, gy, gz0}, {gx1, gy + 1.6f, gz1}, {0.86f, 0.86f, 0.85f}, int(Material::Concrete), sf.concrete);
        for (float z : {gz0 + 0.1f, gz1 - 0.5f}) // parapets
            solid({gx0, gy + 1.6f, z}, {gx1, gy + 2.6f, z + 0.4f}, {0.86f, 0.86f, 0.85f}, int(Material::Concrete),
                  sf.concrete, Detail);
        solid({gx0, gy + 1.6f, 3949.8f}, {gx1, gy + 2.0f, 3950.2f}, kSteel, int(Material::Metal), -1, Detail); // guide beam
        for (float x = 2666.0f; x < gx1 - 10.0f; x += 36.0f) {
            for (float z : {3939.0f, 3961.0f})
                solid({x - 0.6f, ty, z - 0.6f}, {x + 0.6f, gy - 0.9f, z + 0.6f}, {0.84f, 0.84f, 0.83f},
                      int(Material::Concrete), sf.concrete);
            solid({x - 0.8f, gy - 0.9f, 3938.2f}, {x + 0.8f, gy, 3961.8f}, {0.84f, 0.84f, 0.83f},
                  int(Material::Concrete), sf.concrete);
        }
        // Stations: glass boxes on the guideway with a lit name band.
        for (float sx : {2625.0f, 2765.0f, 3090.0f}) {
            solid({sx - 25.0f, gy + 1.6f, 3943.0f}, {sx + 25.0f, gy + 6.4f, 3943.4f}, kGlass, int(Material::Glass), -1);
            solid({sx - 25.0f, gy + 1.6f, 3956.6f}, {sx + 25.0f, gy + 6.4f, 3957.0f}, kGlass, int(Material::Glass), -1);
            solid({sx - 26.0f, gy + 6.4f, 3942.0f}, {sx + 26.0f, gy + 7.0f, 3958.0f}, {0.93f, 0.93f, 0.92f},
                  int(Material::Metal), sf.metal);
            solid({sx - 25.0f, gy, 3942.0f}, {sx + 25.0f, gy + 1.6f, 3946.0f}, {0.8f, 0.8f, 0.79f},
                  int(Material::Concrete), sf.concrete); // platform widening
            solid({sx - 10.0f, gy + 5.2f, 3942.9f}, {sx + 10.0f, gy + 6.0f, 3943.0f}, {1.3f, 1.3f, 1.25f},
                  int(Material::Emissive), -1, Detail | NoCollide | Emissive);
        }
        for (int c = 0; c < 2; ++c) {
            const float x0 = 2742.0f + 12.5f * float(c), x1 = x0 + 12.0f;
            solid({x0, gy + 2.0f, 3947.2f}, {x1, gy + 5.4f, 3952.8f}, {0.9f, 0.9f, 0.9f}, int(Material::Metal),
                  sf.metal);
            for (float z : {3947.15f, 3952.8f})
                solid({x0 + 1.0f, gy + 3.4f, z}, {x1 - 1.0f, gy + 4.7f, z + 0.05f}, {0.9f, 0.95f, 1.0f},
                      int(Material::Emissive), -1, Detail | NoCollide | Emissive);
        }
    }
    // ---- cargo city on the south-east fill: three big sheds between the
    // cargo apron (off taxiway F) and the truck court, its gate out east.
    for (int k = 0; k < 3; ++k) {
        const float x0 = 3400.0f + 300.0f * float(k), x1 = x0 + 260.0f;
        const float z0 = 5005.0f, z1 = 5100.0f;
        solid({x0, ty, z0}, {x1, ty + 14.0f, z1}, {0.78f, 0.79f, 0.8f}, int(Material::Metal), sf.metal);
        solid({x0 - 0.5f, ty + 14.0f, z0 - 0.5f}, {x1 + 0.5f, ty + 14.6f, z1 + 0.5f}, {0.6f, 0.6f, 0.6f},
              int(Material::Concrete), sf.roofGravel);
        for (float x = x0 + 8.0f; x + 5.0f < x1; x += 11.0f) // airside doors
            solid({x, ty, z0 - 0.15f}, {x + 5.0f, ty + 6.0f, z0}, {0.42f, 0.44f, 0.46f}, int(Material::Metal), -1,
                  Detail | NoCollide);
        for (float x = x0 + 6.0f; x + 3.2f < x1; x += 9.0f) // truck docks, levellers and bumpers
            solid({x, ty + 1.2f, z1}, {x + 3.2f, ty + 4.6f, z1 + 0.15f}, {0.36f, 0.38f, 0.4f}, int(Material::Metal),
                  -1, Detail | NoCollide);
        // Unit load device racks + dollies in front (low boxes).
        for (float x = x0 + 10.0f; x + 4.0f < x1; x += 14.0f)
            solid({x, ty, z0 - 14.0f}, {x + 3.2f, ty + 1.6f, z0 - 10.8f}, {0.7f, 0.7f, 0.72f}, int(Material::Metal), -1,
                  Detail);
        // Sign band.
        solid({x0 + 20.0f, ty + 11.0f, z0 - 0.2f}, {x0 + 120.0f, ty + 13.0f, z0}, {0.1f, 0.25f, 0.5f},
              int(Material::Plain), -1, Detail | NoCollide);
    }
    flat({3360.0f, 5104.0f}, {4294.0f, 5136.0f}, kRoadY, kRoadAsphalt, int(Material::Asphalt), sf.asphalt); // truck court
    // ---- maintenance hangars on the east strip: two rows of two either side
    // of the access road, big doors onto taxiway A (north row) and B (south
    // row), curved-roof look (stepped), workshops on the back. Doors 128 m wide
    // and 26 m high: a four-engine wide-body's 68 m span and 19-24 m tail fit.
    for (int row = 0; row < 2; ++row)
        for (int k = 0; k < 2; ++k) {
            const float x0 = 3955.0f + 150.0f * float(k), x1 = x0 + 140.0f;
            const float z0 = row == 0 ? 3740.0f : 4010.0f, z1 = z0 + 160.0f;
            const float out = row == 0 ? -1.0f : 1.0f;
            const float doorZ = row == 0 ? z0 : z1;
            m_hangars.push_back({{(x0 + x1) * 0.5f, doorZ}, x1 - x0 - 12.0f, 26.0f, {0.0f, out}});
            solid({x0, ty, z0}, {x1, ty + 30.0f, z1}, {0.86f, 0.87f, 0.88f}, int(Material::Metal), sf.metal);
            // Stepped barrel roof (its ridge runs across, door to back).
            for (int st = 0; st < 4; ++st) {
                const float in = 10.0f + 12.0f * float(st);
                solid({x0 + in - 10.0f, ty + 30.0f + 1.6f * float(st), z0}, {x1 - in + 10.0f, ty + 31.6f + 1.6f * float(st), z1},
                      {0.8f, 0.81f, 0.82f}, int(Material::Metal), sf.metal);
            }
            // Door: big grey leaves, the gaps between them, the door track.
            const float dz0 = std::min(doorZ, doorZ + out * 0.3f), dz1 = std::max(doorZ, doorZ + out * 0.3f);
            solid({x0 + 6.0f, ty, dz0}, {x1 - 6.0f, ty + 26.0f, dz1}, {0.5f, 0.53f, 0.56f}, int(Material::Metal), -1,
                  NoCollide);
            for (float x = x0 + 6.0f + 16.0f; x < x1 - 6.0f; x += 16.0f)
                solid({x - 0.1f, ty, std::min(doorZ, doorZ + out * 0.35f)},
                      {x + 0.1f, ty + 26.0f, std::max(doorZ, doorZ + out * 0.35f)}, {0.2f, 0.2f, 0.22f},
                      int(Material::Plain), -1, Detail | NoCollide);
            stripe({x0 + 4.0f, doorZ + out * 0.6f}, {x1 - 4.0f, doorZ + out * 0.6f}, 0.3f, kSteel, kApronY + kPaint,
                   Detail); // the door track in the apron
            // A hangar number in big lit figures above the door.
            solid({x0 + 50.0f, ty + 26.6f, std::min(doorZ, doorZ + out * 0.4f)},
                  {x1 - 50.0f, ty + 28.4f, std::max(doorZ, doorZ + out * 0.4f)}, {1.3f, 1.3f, 1.25f},
                  int(Material::Emissive), -1, Detail | NoCollide | Emissive);
            // Lean-to workshops on the back.
            const float backZ = row == 0 ? z1 : z0;
            solid({x0 + 20.0f, ty, std::min(backZ, backZ - out * 18.0f)},
                  {x1 - 20.0f, ty + 8.0f, std::max(backZ, backZ - out * 18.0f)}, kWallGrey, int(Material::Concrete),
                  sf.concreteWall);
        }
    // ---- ARFF fire stations midfield: one between 09L and taxiway A, one
    // between taxiway C and 09R, bay doors facing their runways.
    auto arff = [&](glm::vec2 lo, glm::vec2 hi, float toRunway) {
        const float doorZ = toRunway < 0.0f ? lo.y : hi.y;
        solid({lo.x, ty, lo.y}, {hi.x, ty + 9.0f, hi.y}, {0.82f, 0.32f, 0.26f}, int(Material::Concrete), sf.brickRed);
        solid({lo.x - 1.0f, ty + 9.0f, lo.y - 1.0f}, {hi.x + 1.0f, ty + 9.5f, hi.y + 1.0f}, {0.55f, 0.55f, 0.55f},
              int(Material::Concrete), sf.roofGravel);
        for (int d = 0; d < 4; ++d) { // bay doors facing the runway
            const float x = lo.x + 8.0f + 20.0f * float(d);
            solid({x, ty, std::min(doorZ, doorZ + toRunway * 0.2f)}, {x + 14.0f, ty + 6.5f, std::max(doorZ, doorZ + toRunway * 0.2f)},
                  {0.85f, 0.85f, 0.83f}, int(Material::Metal), -1, NoCollide);
        }
        // Watch room on top + a drill tower.
        solid({hi.x - 20.0f, ty + 9.5f, lo.y + 10.0f}, {hi.x - 4.0f, ty + 13.5f, hi.y - 10.0f}, kGlass,
              int(Material::Glass), -1);
        solid({lo.x - 14.0f, ty, lo.y + 10.0f}, {lo.x - 6.0f, ty + 18.0f, lo.y + 18.0f}, {0.7f, 0.68f, 0.64f},
              int(Material::Concrete), sf.concreteWall);
        const float az0 = std::min(doorZ, doorZ + toRunway * 30.0f), az1 = std::max(doorZ, doorZ + toRunway * 30.0f);
        flat({lo.x - 5.0f, az0}, {hi.x + 5.0f, az1}, kApronY, kApronConcrete, int(Material::Concrete), sf.concrete);
    };
    arff({2330.0f, 3600.0f}, {2420.0f, 3650.0f}, -1.0f);
    arff({2480.0f, 4640.0f}, {2570.0f, 4690.0f}, 1.0f);
    arff({2600.0f, 5425.0f}, {2690.0f, 5470.0f}, -1.0f); // the south field's, onto E and 10/28
    // ---- fuel farm on the fill east of the field: tanks in a bund, pipes to the apron
    {
        const glm::vec2 lo{3420.0f, 4600.0f}, hi{3610.0f, 4730.0f};
        // Bund wall.
        solid({lo.x, ty, lo.y}, {hi.x, ty + 1.6f, lo.y + 0.6f}, {0.7f, 0.69f, 0.66f}, int(Material::Concrete), sf.concrete);
        solid({lo.x, ty, hi.y - 0.6f}, {hi.x, ty + 1.6f, hi.y}, {0.7f, 0.69f, 0.66f}, int(Material::Concrete), sf.concrete);
        solid({lo.x, ty, lo.y}, {lo.x + 0.6f, ty + 1.6f, hi.y}, {0.7f, 0.69f, 0.66f}, int(Material::Concrete), sf.concrete);
        solid({hi.x - 0.6f, ty, lo.y}, {hi.x, ty + 1.6f, hi.y}, {0.7f, 0.69f, 0.66f}, int(Material::Concrete), sf.concrete);
        flat(lo, hi, kApronY - 0.02f, {0.6f, 0.59f, 0.56f}, int(Material::Concrete), sf.concrete);
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 2; ++j) {
                const glm::vec2 c{lo.x + 35.0f + 60.0f * float(i), lo.y + 35.0f + 60.0f * float(j)};
                m_prims.push_back({{c.x, ty, c.y}, {22.0f, ty + 16.0f, 0}, {0.9f, 0.9f, 0.88f}, int(Material::Metal),
                                   sf.metal, Cyl});
                m_prims.push_back({{c.x, ty + 16.0f, c.y}, {20.0f, ty + 17.2f, 0}, {0.86f, 0.86f, 0.84f},
                                   int(Material::Metal), sf.metal, Cyl}); // shallow cone roof (step)
                // Spiral stair + rail suggestion: a stair tower on one side.
                solid({c.x + 21.5f, ty, c.y - 1.0f}, {c.x + 23.0f, ty + 17.0f, c.y + 1.0f}, kGalv, int(Material::Metal),
                      -1, Detail);
            }
        // Hydrant pipe rack running north to Terminal 2's apron. It dives
        // under taxiways C and B and runway 09C.
        const float rx = 3520.0f;
        auto buried = [&](float z) {
            return std::abs(z - kTwyZ[1]) < 28.0f || std::abs(z - kRwyZ[1]) < 50.0f || std::abs(z - kTwyZ[2]) < 28.0f;
        };
        float runStart = aprHi.y;
        for (float z = aprHi.y; z < lo.y + 20.0f; z += 6.0f) {
            const bool b = buried(z);
            if (!b && int((z - aprHi.y) / 6.0f) % 2 == 0)
                post({rx, z}, ty, ty + 1.2f, 0.12f, kGalv);
            if (b || z + 6.0f >= lo.y + 20.0f) {
                if (z > runStart + 1.0f)
                    solid({rx - 0.4f, ty + 1.2f, runStart}, {rx + 0.4f, ty + 1.7f, b ? z : lo.y + 20.0f},
                          {0.78f, 0.7f, 0.2f}, int(Material::Metal), -1, Detail);
                runStart = z + 6.0f;
            }
        }
    }
    // ---- helipad beside the tower: a concrete square, the white H in a
    // circle, a yellow perimeter, edge lights.
    {
        const glm::vec2 c{3050.0f, 3765.0f};
        m_helipad = c;
        flat({c.x - 9.0f, aprLo.y}, {c.x + 9.0f, c.y - 16.0f}, kApronY, kApronConcrete, int(Material::Concrete),
             sf.concrete); // its path to taxiway A
        flat(c - glm::vec2(16.0f), c + glm::vec2(16.0f), kApronY + 0.01f, kApronConcrete, int(Material::Concrete), sf.concrete);
        const float py = kApronY + 0.01f + kPaint;
        // Circle (24 segments as quads).
        for (int k = 0; k < 24; ++k) {
            const float a0 = float(k) / 24.0f * 6.2832f, a1 = float(k + 1) / 24.0f * 6.2832f;
            const glm::vec2 u0{std::cos(a0), std::sin(a0)}, u1{std::cos(a1), std::sin(a1)};
            quad(c + u0 * 11.0f, c + u1 * 11.0f, c + u1 * 12.0f, c + u0 * 12.0f, py, kWhite);
        }
        flat(c + glm::vec2(-4.0f, -5.0f), c + glm::vec2(-2.6f, 5.0f), py, kWhite, int(Material::Plain), -1);
        flat(c + glm::vec2(2.6f, -5.0f), c + glm::vec2(4.0f, 5.0f), py, kWhite, int(Material::Plain), -1);
        flat(c + glm::vec2(-2.6f, -0.7f), c + glm::vec2(2.6f, 0.7f), py, kWhite, int(Material::Plain), -1);
        stripe(c + glm::vec2(-15.5f, -15.5f), c + glm::vec2(15.5f, -15.5f), 0.4f, kYellow, py);
        stripe(c + glm::vec2(-15.5f, 15.5f), c + glm::vec2(15.5f, 15.5f), 0.4f, kYellow, py);
        stripe(c + glm::vec2(-15.5f, -15.5f), c + glm::vec2(-15.5f, 15.5f), 0.4f, kYellow, py);
        stripe(c + glm::vec2(15.5f, -15.5f), c + glm::vec2(15.5f, 15.5f), 0.4f, kYellow, py);
        for (int k = 0; k < 16; ++k) {
            const float a = float(k) / 16.0f * 6.2832f;
            lamp(c + glm::vec2(std::cos(a), std::sin(a)) * 15.0f, {0.3f, 1.4f, 0.5f}, kApronY, 0.25f, 0.12f);
        }
    }
    taxiGraph();

    // ---- perimeter fence: 2.4 m chain link (posts every 3 m, rails, barbed top)
    {
        const float in = 6.0f;
        auto run = [&](glm::vec2 a, glm::vec2 b) {
            const float len = glm::length(b - a);
            const glm::vec2 d = (b - a) / len;
            for (float s = 0.0f; s <= len; s += 3.0f) {
                const glm::vec2 p = a + d * s;
                post(p, ty, ty + 2.4f, 0.04f, kGalv);
                // Barbed arm.
                solid({p.x - 0.03f, ty + 2.4f, p.y - 0.03f}, {p.x + 0.03f, ty + 2.85f, p.y + 0.03f}, kGalv,
                      int(Material::Metal), -1, Detail | NoCollide);
            }
            // The mesh: a see-through-ish dark panel (collides: it's a fence)
            // with top rail and barbed strands.
            const bool alongX = std::abs(d.x) > 0.5f;
            const glm::vec2 lo2 = glm::min(a, b), hi2 = glm::max(a, b);
            auto bar = [&](float y0, float y1, float t, glm::vec3 col, int extra) {
                if (alongX)
                    solid({lo2.x, ty + y0, lo2.y - t}, {hi2.x, ty + y1, lo2.y + t}, col, int(Material::Metal), -1, extra);
                else
                    solid({lo2.x - t, ty + y0, lo2.y}, {lo2.x + t, ty + y1, hi2.y}, col, int(Material::Metal), -1, extra);
            };
            bar(0.05f, 2.35f, 0.006f, {0.34f, 0.35f, 0.36f}, 0);
            bar(2.35f, 2.42f, 0.03f, kGalv, Detail | NoCollide);
            for (float y : {2.55f, 2.7f, 2.85f})
                bar(y, y + 0.012f, 0.006f, kGalv, Detail | NoCollide);
        };
        // The pad is a union of boxes (Island.h kAirportBoxes); the fence
        // follows that union's outline 6 m in, open where runways run out
        // through the ends (blast pads and approach lights) and at the
        // landside gates. The outline: every edge line of the inset boxes,
        // split at every other box's edge coordinate, kept where the inset
        // pad lies on one side only.
        auto inInset = [&](float x, float z) {
            for (float dx : {-in, 0.0f, in})
                for (float dz : {-in, 0.0f, in})
                    if (!onAirportPad(x + dx, z + dz))
                        return false;
            return true;
        };
        std::vector<float> xs, zs;
        for (const AirportBox& b : kAirportBoxes) {
            xs.push_back(b.x0 + in);
            xs.push_back(b.x1 - in);
            zs.push_back(b.z0 + in);
            zs.push_back(b.z1 - in);
        }
        std::sort(xs.begin(), xs.end());
        std::sort(zs.begin(), zs.end());
        xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
        zs.erase(std::unique(zs.begin(), zs.end()), zs.end());
        // The landside gates (centre on the fence, half width): east and west
        // of the midfield road, the South Terminal's, the cargo city's.
        const std::vector<glm::vec2> gates = {{kAirportBoxes[1].x1 - in, 3950.0f},
                                              {kAirportBoxes[0].x0 + in, 3950.0f},
                                              {1400.0f, kAirportBoxes[5].z1 - in},
                                              {kAirportBoxes[4].x1 - in, 5120.0f}};
        const float gap = 45.0f;
        // One straight line of fence (alongX: z = c, else x = c) from s0 to s1, broken at its gaps.
        auto line = [&](bool alongX, float c, float s0, float s1) {
            std::vector<glm::vec2> gp; // (centre, half width) along the line
            if (!alongX)
                for (float rz : kRwyZ)
                    gp.push_back({rz, gap});
            for (glm::vec2 g : gates)
                if (std::abs((alongX ? g.y : g.x) - c) < 1.0f)
                    gp.push_back({alongX ? g.x : g.y, 14.0f});
            std::sort(gp.begin(), gp.end(), [](glm::vec2 p, glm::vec2 q) { return p.x < q.x; });
            auto at = [&](float u) { return alongX ? glm::vec2(u, c) : glm::vec2(c, u); };
            float u = s0;
            for (glm::vec2 g : gp) {
                if (g.x + g.y < s0 || g.x - g.y > s1)
                    continue;
                if (g.x - g.y > u)
                    run(at(u), at(g.x - g.y));
                u = std::max(u, g.x + g.y);
            }
            if (s1 > u)
                run(at(u), at(s1));
        };
        for (int axis = 0; axis < 2; ++axis) {
            const std::vector<float>& cs = axis == 0 ? zs : xs; // the lines
            const std::vector<float>& us = axis == 0 ? xs : zs; // the cuts along them
            for (float c : cs) {
                float runStart = 0.0f;
                bool open = false;
                for (size_t i = 0; i + 1 < us.size(); ++i) {
                    const float m = (us[i] + us[i + 1]) * 0.5f;
                    const bool a = axis == 0 ? inInset(m, c - 0.5f) : inInset(c - 0.5f, m);
                    const bool b = axis == 0 ? inInset(m, c + 0.5f) : inInset(c + 0.5f, m);
                    const bool edge = a != b;
                    if (edge && !open) {
                        runStart = us[i];
                        open = true;
                    }
                    if (open && (!edge || i + 2 == us.size())) {
                        line(axis == 0, c, runStart, edge ? us[i + 1] : us[i]);
                        open = false;
                    }
                }
            }
        }
        // Gate houses and barrier arms at each landside gate (on the pad side).
        for (size_t k = 0; k < gates.size(); ++k) {
            const glm::vec2 g = gates[k];
            const float inward = g.x > 2000.0f ? -1.0f : 1.0f;
            if (k == 2) { // the South Terminal's: the fence runs east-west there
                solid({g.x + 12.0f, ty, g.y - 14.0f}, {g.x + 18.0f, ty + 3.2f, g.y - 8.0f}, kWallGrey,
                      int(Material::Concrete), sf.plaster);
                solid({g.x + 11.0f, ty + 3.2f, g.y - 15.0f}, {g.x + 19.0f, ty + 3.6f, g.y - 7.0f}, {0.85f, 0.85f, 0.84f},
                      int(Material::Metal), sf.metal);
                for (float x : {g.x - 6.5f, g.x + 6.5f}) {
                    post({x, g.y - 3.0f}, ty, ty + 1.1f, 0.15f, {0.9f, 0.85f, 0.2f});
                    solid({std::min(x, g.x), ty + 1.0f, g.y - 3.1f}, {std::max(x, g.x), ty + 1.12f, g.y - 2.9f}, kWhite,
                          int(Material::Plain), -1, Detail | NoCollide);
                }
                continue;
            }
            {
                const float ex = g.x;
                solid({std::min(ex + inward * 8.0f, ex + inward * 14.0f), ty, g.y + 12.0f},
                      {std::max(ex + inward * 8.0f, ex + inward * 14.0f), ty + 3.2f, g.y + 18.0f}, kWallGrey,
                      int(Material::Concrete), sf.plaster);
                solid({std::min(ex + inward * 7.0f, ex + inward * 15.0f), ty + 3.2f, g.y + 11.0f},
                      {std::max(ex + inward * 7.0f, ex + inward * 15.0f), ty + 3.6f, g.y + 19.0f}, {0.85f, 0.85f, 0.84f},
                      int(Material::Metal), sf.metal);
                for (float z : {g.y - 6.5f, g.y + 6.5f}) {
                    post({ex + inward * 3.0f, z}, ty, ty + 1.1f, 0.15f, {0.9f, 0.85f, 0.2f});
                    solid({ex + inward * 3.0f - 0.1f, ty + 1.0f, std::min(z, g.y)},
                          {ex + inward * 3.0f + 0.1f, ty + 1.12f, std::max(z, g.y)}, kWhite, int(Material::Plain), -1,
                          Detail | NoCollide);
                }
            }
        }
    }
}

// ---------------------------------------------------------------- taxi graph

std::vector<int> Airport::holdPoints() const
{
    std::vector<int> out;
    for (int i = 0; i < int(m_nodes.size()); ++i)
        if (m_nodes[size_t(i)].kind == TaxiNode::Hold)
            out.push_back(i);
    return out;
}

void Airport::taxiGraph()
{
    // A node at p (or the one already there).
    auto node = [&](glm::vec2 p, TaxiNode::Kind kind = TaxiNode::Taxiway, int ref = -1) {
        for (int i = 0; i < int(m_nodes.size()); ++i)
            if (glm::distance(m_nodes[size_t(i)].p, p) < 1.0f) {
                if (kind != TaxiNode::Taxiway) {
                    m_nodes[size_t(i)].kind = kind;
                    m_nodes[size_t(i)].ref = ref;
                }
                return i;
            }
        m_nodes.push_back({p, kind, ref});
        return int(m_nodes.size()) - 1;
    };
    auto edge = [&](int a, int b, const std::string& name) {
        if (a != b)
            m_edges.push_back({a, b, name});
    };
    // The points along each parallel taxiway where something joins it.
    std::vector<float> on[kTaxiways] = {{950.0f, 1650.0f, 4200.0f}, {1000.0f, 1650.0f, 4950.0f},
                                        {1000.0f, 4280.0f},         {650.0f, 3300.0f},
                                        {650.0f, 3250.0f},          {3300.0f, 4280.0f}};
    // Exits: taxiway -> hold -> runway entry -> hold -> taxiway beyond, in
    // order along z. Named for the taxiway they leave and their number on it.
    int count[kTaxiways] = {};
    for (const Exit& e : kExits) {
        const float z0 = kTwyZ[e.from], z1 = e.to >= 0 ? kTwyZ[e.to] : kRwyZ[-e.to - 1];
        const std::string name = std::string(kTwyName[e.from]) + std::to_string(++count[e.from]);
        const float dir = z1 > z0 ? 1.0f : -1.0f;
        on[e.from].push_back(e.x);
        int prev = node({e.x, z0});
        for (int r = 0; r < kRunways; ++r) {
            const float rz = kRwyZ[r];
            const bool meets = e.to >= 0 ? (rz - z0) * (rz - z1) < 0.0f : std::abs(rz - z1) < 1.0f;
            if (!meets)
                continue;
            const int h = node({e.x, rz - dir * kHoldOff}, TaxiNode::Hold, r), en = node({e.x, rz}, TaxiNode::RunwayEntry, r);
            edge(prev, h, name);
            edge(h, en, name);
            prev = en;
            if (e.to >= 0) {
                const int h2 = node({e.x, rz + dir * kHoldOff}, TaxiNode::Hold, r);
                edge(prev, h2, name);
                prev = h2;
            }
        }
        if (e.to >= 0) {
            on[e.to].push_back(e.x);
            edge(prev, node({e.x, z1}), name);
        }
    }
    // The cross link between A and B (between terminals 3 and 1), and F's link to D.
    edge(node({1650.0f, kTwyZ[0]}), node({1650.0f, kTwyZ[1]}), "K");
    edge(node({3300.0f, kTwyZ[3]}), node({3300.0f, kTwyZ[5]}), "F");
    // Terminal taxilanes between the piers, from the taxiway to the gates
    // (both ways for the midfield terminals: A to the north gates, B to the
    // south ones); each gate's lead-in off the nearest lane out on its side.
    for (const LaneSet& ls : m_laneSets)
        for (float x : ls.xs)
            for (int t = 0; t < kTaxiways; ++t)
                if (kTwyZ[t] == ls.north || kTwyZ[t] == ls.south)
                    on[t].push_back(x);
    for (int g = 0; g < int(m_gates.size()); ++g) {
        const Gate& gt = m_gates[size_t(g)];
        const float sd = -gt.facing.x; // which side of its pier the gate is on
        float lane = 1e9f;
        for (float x : m_laneSets[size_t(m_gateTerminal[size_t(g)])].xs)
            if ((x - gt.stand.x) * sd > 0.0f && std::abs(x - gt.stand.x) < std::abs(lane - gt.stand.x))
                lane = x;
        const int st = node(gt.stand, TaxiNode::Gate, g), ln = node({lane, gt.stand.y});
        edge(st, ln, "lead-in");
    }
    for (const LaneSet& ls : m_laneSets)
        for (float x : ls.xs) {
            std::vector<std::pair<float, int>> pts;
            for (int i = 0; i < int(m_nodes.size()); ++i)
                if (std::abs(m_nodes[size_t(i)].p.x - x) < 0.5f && m_nodes[size_t(i)].p.y > ls.north + 1.0f &&
                    m_nodes[size_t(i)].p.y < ls.south - 1.0f)
                    pts.push_back({m_nodes[size_t(i)].p.y, i});
            std::sort(pts.begin(), pts.end());
            int prev = node({x, ls.north});
            for (const auto& [z, i] : pts)
                if (z < ls.split) {
                    edge(prev, i, "lane");
                    prev = i;
                }
            if (ls.south > 1e8f)
                continue;
            prev = node({x, ls.south});
            for (auto it = pts.rbegin(); it != pts.rend(); ++it)
                if (it->first > ls.split) {
                    edge(prev, it->second, "lane");
                    prev = it->second;
                }
        }
    // Hangars: their doors straight onto A (north row) or B (south row).
    for (int h = 0; h < int(m_hangars.size()); ++h) {
        const HangarDoor& d = m_hangars[size_t(h)];
        const int t = d.facing.y < 0.0f ? 0 : 1;
        on[t].push_back(d.centre.x);
        edge(node(d.centre, TaxiNode::Hangar, h), node({d.centre.x, kTwyZ[t]}), "apron");
    }
    // The cargo city's stands, off F (noses toward the sheds).
    for (float x : {3530.0f, 3830.0f, 4130.0f}) {
        on[5].push_back(x);
        edge(node({x, kTwyZ[5]}), node({x, 4960.0f}), "cargo");
    }
    // The helipad, off A by the tower.
    on[0].push_back(m_helipad.x);
    edge(node(m_helipad, TaxiNode::Helipad), node({m_helipad.x, kTwyZ[0]}), "apron");
    // Finally the taxiways themselves, node to node in order.
    for (int t = 0; t < kTaxiways; ++t) {
        std::vector<float>& xs = on[t];
        std::sort(xs.begin(), xs.end());
        xs.erase(std::unique(xs.begin(), xs.end(), [](float a, float b) { return std::abs(a - b) < 1.0f; }), xs.end());
        for (size_t i = 1; i < xs.size(); ++i)
            edge(node({xs[i - 1], kTwyZ[t]}), node({xs[i], kTwyZ[t]}), kTwyName[t]);
    }
}

std::vector<Airport::MapRect> Airport::mapPlan() const
{
    std::vector<MapRect> out;
    for (const Prim& p : m_prims) {
        if (p.flags & (Emissive | Quad))
            continue;
        if (p.flags & Cyl) {
            out.push_back({{p.lo.x - p.hi.x, p.lo.z - p.hi.x}, {p.lo.x + p.hi.x, p.lo.z + p.hi.x}, 3});
            continue;
        }
        const glm::vec2 lo{p.lo.x, p.lo.z}, hi{p.hi.x, p.hi.z};
        if (p.flags & Flat) {
            if (p.material == int(Material::Plain) || (p.flags & Detail))
                continue; // paint
            const int kind = p.hi.y > kRunwayY - 0.003f ? 0 : p.hi.y > kTaxiY - 0.015f ? 1 : 2;
            out.push_back({lo, hi, kind});
        } else if (!(p.flags & Detail) && p.hi.y - p.lo.y > 3.0f && (hi.x - lo.x) > 4.0f && (hi.y - lo.y) > 4.0f) {
            out.push_back({lo, hi, 3});
        }
    }
    return out;
}

// ---------------------------------------------------------------- cells

void Airport::index(const World& world)
{
    const int n = world.blocksPerSide();
    m_blocksPerSide = n;
    const float pitch = world.pitch();
    const glm::vec2 o = world.origin();
    for (int i = 0; i < int(m_prims.size()); ++i) {
        const Prim& p = m_prims[size_t(i)];
        if (p.flags & (Cyl | Quad)) {
            // Not cut: the cell its centre (cylinder) or first corner is in.
            const glm::vec2 c = (p.flags & Cyl) ? glm::vec2(p.lo.x, p.lo.z) : (glm::vec2(p.lo.x, p.lo.z) + glm::vec2(p.hi.x, p.hi.z)) * 0.5f;
            const int bx = std::clamp(world.blockX(c.x), 0, n - 1), bz = std::clamp(world.blockZ(c.y), 0, n - 1);
            m_byBlock[bz * n + bx].push_back({i, {p.lo.x, p.lo.z}, {p.hi.x, p.hi.z}});
            continue;
        }
        const glm::vec2 lo{p.lo.x, p.lo.z}, hi{p.hi.x, p.hi.z};
        const int bx0 = std::clamp(world.blockX(lo.x), 0, n - 1), bx1 = std::clamp(world.blockX(hi.x - 0.001f), 0, n - 1);
        const int bz0 = std::clamp(world.blockZ(lo.y), 0, n - 1), bz1 = std::clamp(world.blockZ(hi.y - 0.001f), 0, n - 1);
        for (int bz = bz0; bz <= bz1; ++bz)
            for (int bx = bx0; bx <= bx1; ++bx) {
                const glm::vec2 cLo = o + glm::vec2(float(bx), float(bz)) * pitch;
                const glm::vec2 cHi = cLo + glm::vec2(pitch);
                const glm::vec2 a = glm::max(lo, cLo), b = glm::min(hi, cHi);
                if (b.x - a.x < 1e-3f || b.y - a.y < 1e-3f)
                    continue;
                m_byBlock[bz * n + bx].push_back({i, a, b});
            }
    }
}

void Airport::buildForBlock(MeshBuilder& mb, int bx, int bz, bool far, bool collision) const
{
    const auto it = m_byBlock.find(bz * m_blocksPerSide + bx);
    if (it == m_byBlock.end())
        return;
    const int keepTexture = mb.texture;
    for (const Cut& c : it->second) {
        const Prim& p = m_prims[size_t(c.prim)];
        if (far && (p.flags & Detail))
            continue;
        if (collision && (p.flags & NoCollide))
            continue;
        mb.texture = p.texture;
        const Material mat = Material(p.material);
        if (p.flags & Cyl) {
            mb.cylinder({p.lo.x, p.lo.y, p.lo.z}, p.hi.x, p.hi.y - p.lo.y, p.colour, mat, far ? 10 : 28);
        } else if (p.flags & Quad) {
            const float y = p.hi.y;
            // Either winding: draw the side that faces up.
            const glm::vec2 e1 = p.q[1] - p.q[0], e2 = p.q[2] - p.q[0];
            const bool up = e1.x * e2.y - e1.y * e2.x < 0.0f; // x/z cross: negative = counter-clockwise from above
            if (up)
                mb.quad({p.q[0].x, y, p.q[0].y}, {p.q[1].x, y, p.q[1].y}, {p.q[2].x, y, p.q[2].y}, {p.q[3].x, y, p.q[3].y},
                        p.colour, mat);
            else
                mb.quad({p.q[3].x, y, p.q[3].y}, {p.q[2].x, y, p.q[2].y}, {p.q[1].x, y, p.q[1].y}, {p.q[0].x, y, p.q[0].y},
                        p.colour, mat);
        } else if (p.flags & Flat) {
            mb.quadXZ(c.lo.x, c.lo.y, c.hi.x, c.hi.y, p.hi.y, p.colour, mat);
        } else {
            mb.box({c.lo.x, p.lo.y, c.lo.y}, {c.hi.x, p.hi.y, c.hi.y}, p.colour, mat);
        }
    }
    mb.texture = keepTexture;
}

} // namespace sandbox::airport
