#include "GroundMeshes.h"
#include "trees/Coast.h"
#include "Foliage.h"
#include "Random.h"
#include "Surfaces.h"
#include "coast/CoastFeatures.h"
#include "roads/RoadNetwork.h"
#include "wild/WildCountry.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <glm/glm.hpp>
#include <vector>

using redline::Material;
using redline::MeshBuilder;
using redline::Vertex;

namespace sandbox {

namespace {

const glm::vec3 kMarkingWhite{0.86f, 0.86f, 0.84f};
const glm::vec3 kMarkingYellow{0.90f, 0.70f, 0.18f};
const glm::vec3 kElSteel{0.20f, 0.23f, 0.22f};   // the El's dark green-grey paint
const glm::vec3 kBridgeSteel{0.16f, 0.22f, 0.19f};
const glm::vec3 kRailMetal{0.45f, 0.42f, 0.40f};

float smooth(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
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

bool inCity(const World& w, glm::vec2 p)
{
    if (w.springfield())
        return w.districtAt(p) != nullptr;
    const glm::vec2 m = shytown::toMap(p, w.origin());
    return m.x > -40.0f && m.y > -40.0f && m.x < 1040.0f && m.y < 1440.0f;
}

// Is this spot close to the walled city river (so the ground needs fine detail)?
bool nearWalledRiver(const World& w, glm::vec2 lo, glm::vec2 hi)
{
    const glm::vec2 c = (lo + hi) * 0.5f;
    if (!inCity(w, c))
        return false;
    const RiverInfo r = w.island().river(c);
    return r.walled && r.distance - r.halfWidth < glm::length(hi - lo) * 0.5f + 6.0f;
}

glm::vec3 terrainNormal(const World& w, glm::vec2 p, float e)
{
    const float hx = groundAt(w, p + glm::vec2(e, 0)) - groundAt(w, p - glm::vec2(e, 0));
    const float hz = groundAt(w, p + glm::vec2(0, e)) - groundAt(w, p - glm::vec2(0, e));
    return glm::normalize(glm::vec3(-hx, 2.0f * e, -hz));
}

// Beach and dune sand at p (0..1): the beach, a river's sandy banks, the sea's dunes.
float sandAt(const World& w, glm::vec2 p, float h)
{
    const Island& isl = w.island();
    float sand = 0.0f;
    if (h < 2.5f) {
        const float shore = isl.shoreDistance(p);
        if (shore < 70.0f)
            sand = smooth(1.6f, 0.2f, h) * smooth(70.0f, 25.0f, shore); // a beach, then lawns
        else {
            const RiverInfo r = isl.river(p);
            if (!r.walled && r.distance < r.halfWidth + 22.0f) // (feathered: a hard line saws along the mesh)
                sand = smooth(1.2f, 0.0f, h) * 0.85f * smooth(r.halfWidth + 22.0f, r.halfWidth + 6.0f, r.distance);
        }
    }
    if (h < 14.0f && sand < 0.9f) {
        // The sea's dunes (trees/Coast.h): bare sand between the beachgrass
        // on the foredune, sandy in the swale behind it.
        if (isl.shoreDistance(p) < 200.0f) {
            const trees::CoastHere c = trees::coastAt(w, p, h, false);
            const float dune = c.zone == trees::CoastZone::Beach      ? 1.0f
                               : c.zone == trees::CoastZone::Foredune ? 0.8f
                               : c.zone == trees::CoastZone::BackDune ? 0.45f * smooth(200.0f, 90.0f, c.shore)
                                                                      : 0.0f;
            sand = std::max(sand, dune);
        }
    }
    // Inland dunes (Island::dune): bare where they blow, sandy under the pines.
    if (const float d = isl.dune(p); d > 0.0f)
        sand = std::max(sand, d < 0.55f ? 0.3f * d / 0.55f : 0.3f + 0.7f * smooth(0.55f, 0.8f, d));
    return sand * (1.0f - w.seawall(p)); // (no beach along a city's seawall)
}

// Fields: the open, gentle, low country is farmed in a patchwork of fields a
// couple of blocks each, every one its own crop and stage (young and green,
// hay, ripe and pale); seen from the air and from far off as much as close up.
// `lush`: the grass's own green there, which the fields take over.
float fieldLush(const World& w, glm::vec2 p, float lush, float h, float steep, float mountain, float cover)
{
    const float open = smooth(0.35f, 0.15f, cover) * smooth(0.08f, 0.02f, mountain) * smooth(0.25f, 0.12f, steep) *
                       smooth(170.0f, 120.0f, h) * smooth(4.0f, 10.0f, h);
    if (open <= 0.0f)
        return lush;
    const glm::vec2 g = (p - w.origin()) / w.pitch();
    // Thinning out toward a town over a block or so (not block by block, which steps from the air).
    const float rural = open * smooth(0.06f, 0.02f, w.densitySmooth(p));
    if (rural <= 0.0f)
        return lush;
    const int fz = int(std::floor(g.y / 2.0f));
    const int fx = int(std::floor((g.x + float(fz & 1) * 1.5f) / 3.0f));
    constexpr float kCrops[] = {0.04f, 0.22f, 0.5f, 0.8f, 1.0f, 0.12f};
    const float crop = kCrops[hashOf(w.settings().seed, 977, fx, fz) % 6];
    return glm::mix(lush, crop, rural * 0.85f);
}

// Everything a terrain vertex carries (see Material::Terrain).
Vertex terrainVertex(const World& w, glm::vec2 p, float h, const glm::vec3& n, int base, bool paved, bool sandy = true)
{
    const Surfaces& sf = surfaces();
    const Island& isl = w.island();
    const float sand = !paved && sandy ? sandAt(w, p, h) : 0.0f;
    const float steep = std::sqrt(std::max(0.0f, 1.0f - n.y * n.y)) / std::max(n.y, 0.05f); // tan(slope)
    const float mountain = isl.mountainAmount(p);
    float rock = smooth(0.5f, 0.95f, steep) + mountain * smooth(280.0f, 470.0f, h) * 0.7f;
    if (paved)
        rock = smooth(0.8f, 1.2f, steep); // the river walls' faces
    float lush = std::clamp(0.35f + 0.6f * noise2(p / 900.0f, 41) - mountain * 0.35f, 0.0f, 1.0f);
    Vertex v;
    v.position = {p.x, h, p.y};
    v.normal = n;
    // Under the woods the ground is old leaves, needles and moss, not lawn
    // (the shader paints it); kept off road corridors and cleared shores.
    float forestFloor = 0.0f;
    const glm::vec2 cell = glm::floor((p - w.origin()) / w.pitch());
    // Out in the country (the river's banks and the highways' verges too: a gate block by block
    // there showed as stair steps from the air); not in town blocks.
    const BlockKind kind = w.blockKind(int(cell.x), int(cell.y));
    if (!paved && sand < 0.5f && (kind == BlockKind::Rural || kind == BlockKind::River || kind == BlockKind::Corridor)) {
        const float cover = wild::forestCover(w, p);
        lush = fieldLush(w, p, lush, h, steep, mountain, cover);
        forestFloor = smooth(0.22f, 0.55f, cover);
        // A grassy bank between the water and the woods (wide enough to read the same in the far
        // chunks' coarse mesh, where a narrow one saws along the vertices).
        if (const RiverInfo r = isl.river(p); !r.walled && forestFloor > 0.0f)
            forestFloor *= smooth(r.halfWidth + 10.0f, r.halfWidth + 70.0f, r.distance);
        if (forestFloor > 0.0f && (w.roads().onCorridor(p, 4.0f) || w.coast().clearing(p)))
            forestFloor = 0.0f;
    }
    v.color = {sand, lush, forestFloor};
    v.material = float(Material::Terrain);
    const int rockLayer = paved ? sf.concrete : sf.rock;
    v.uv = {float(std::max(rockLayer, 0) + 256 * std::max(sf.sand, 0)), std::clamp(rock, 0.0f, 1.0f)};
    v.layer = float(base);
    return v;
}

// A road segment's frame: "along" runs with traffic, "across" runs kerb to kerb.
struct RoadFrame {
    bool alongX;
    float centre; // across-coordinate of the centre line

    void rect(MeshBuilder& mb, float a0, float a1, float c0, float c1, float y, const glm::vec3& color, Material m) const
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
    glm::vec2 at(float a, float c) const { return alongX ? glm::vec2(a, centre + c) : glm::vec2(centre + c, a); }
};

// Lane markings and crosswalks for one road between two intersections, at height y.
void roadMarkings(MeshBuilder& mb, const RoadFrame& f, float a0, float a1, bool town, const WorldSettings& s, float y)
{
    const float half = s.laneWidth * 2.0f;
    const float side = f.alongX ? 1.0f : -1.0f; // traffic drives on the right
    if (s.town == Town::Springfield && s.year != 0 && s.year < 1970) {
        // Before the 1971 manual centre lines were white, and a crossing was two
        // plain lines (springfield/SOURCES.md). Before the 1920s, no paint at all.
        if (s.year < 1924)
            return;
        f.rect(mb, a0 + 4.5f, a1 - 4.5f, -0.065f, 0.065f, y, kMarkingWhite, Material::Plain);
        if (!town)
            return;
        for (float at : {0.6f, 3.2f}) {
            f.rect(mb, a0 + at, a0 + at + 0.15f, -half + 0.3f, half - 0.3f, y, kMarkingWhite, Material::Plain);
            f.rect(mb, a1 - at - 0.15f, a1 - at, -half + 0.3f, half - 0.3f, y, kMarkingWhite, Material::Plain);
        }
        f.rect(mb, a1 - 4.6f, a1 - 4.3f, side * 0.3f, side * half, y, kMarkingWhite, Material::Plain);
        f.rect(mb, a0 + 4.3f, a0 + 4.6f, -side * 0.3f, -side * half, y, kMarkingWhite, Material::Plain);
        return;
    }
    f.rect(mb, a0 + 4.5f, a1 - 4.5f, 0.08f, 0.2f, y, kMarkingYellow, Material::Plain);
    f.rect(mb, a0 + 4.5f, a1 - 4.5f, -0.2f, -0.08f, y, kMarkingYellow, Material::Plain);
    for (float a = a0 + 6.0f; a + 3.0f < a1 - 5.0f; a += 9.0f) {
        f.rect(mb, a, a + 3.0f, s.laneWidth - 0.07f, s.laneWidth + 0.07f, y, kMarkingWhite, Material::Plain);
        f.rect(mb, a, a + 3.0f, -s.laneWidth - 0.07f, -s.laneWidth + 0.07f, y, kMarkingWhite, Material::Plain);
    }
    if (!town)
        return;
    for (float c = -half + 0.4f; c + 0.55f <= half - 0.3f; c += 1.1f) {
        f.rect(mb, a0 + 0.6f, a0 + 3.4f, c, c + 0.55f, y, kMarkingWhite, Material::Plain);
        f.rect(mb, a1 - 3.4f, a1 - 0.6f, c, c + 0.55f, y, kMarkingWhite, Material::Plain);
    }
    f.rect(mb, a1 - 4.3f, a1 - 3.9f, side * 0.3f, side * half, y, kMarkingWhite, Material::Plain);
    f.rect(mb, a0 + 3.9f, a0 + 4.3f, -side * 0.3f, -side * half, y, kMarkingWhite, Material::Plain);
}

// A strip of paint that follows the hills: split into short pieces.
void drapedPaint(MeshBuilder& mb, const World& w, const RoadFrame& f, float a0, float a1, float c0, float c1,
                 const glm::vec3& color)
{
    const int pieces = std::max(1, int(std::ceil((a1 - a0) / 4.0f)));
    for (int i = 0; i < pieces; ++i) {
        const float s0 = glm::mix(a0, a1, float(i) / float(pieces)), s1 = glm::mix(a0, a1, float(i + 1) / float(pieces));
        auto pt = [&](float a, float c) {
            const glm::vec2 p = f.at(a, c);
            return glm::vec3(p.x, groundAt(w, p) + 0.06f, p.y);
        };
        glm::vec3 q[4] = {pt(s0, c0), pt(s1, c0), pt(s1, c1), pt(s0, c1)};
        if (glm::cross(q[1] - q[0], q[2] - q[0]).y < 0.0f)
            std::swap(q[1], q[3]);
        mb.quad(q[0], q[1], q[2], q[3], color, Material::Plain);
    }
}

void drapedRoad(MeshBuilder& mb, const World& w, glm::vec2 lo, glm::vec2 hi, int axis, bool far)
{
    const int along = far ? 4 : 8, across = far ? 1 : 2;
    const int nx = axis == 0 ? along : axis == 1 ? across : across;
    const int nz = axis == 0 ? across : axis == 1 ? along : across;
    const float e = far ? 4.0f : 2.0f;
    const auto first = uint32_t(mb.vertexCount());
    for (int j = 0; j <= nz; ++j)
        for (int i = 0; i <= nx; ++i) {
            const glm::vec2 p = glm::mix(lo, hi, glm::vec2(float(i) / float(nx), float(j) / float(nz)));
            const glm::vec3 n = terrainNormal(w, p, e);
            Vertex v;
            v.position = {p.x, groundAt(w, p), p.y};
            v.normal = n;
            v.color = glm::vec3(1.0f);
            v.material = float(Material::Asphalt);
            v.uv = {p.x, -p.y};
            v.layer = float(surfaces().asphalt);
            mb.vertex(v);
        }
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            const uint32_t a = first + uint32_t(j * (nx + 1) + i);
            mb.addTriangle(a, a + uint32_t(nx + 1), a + uint32_t(nx + 2));
            mb.addTriangle(a, a + uint32_t(nx + 2), a + 1);
        }
    if (far || axis < 0)
        return;
    const RoadFrame f{axis == 0, axis == 0 ? (lo.y + hi.y) * 0.5f : (lo.x + hi.x) * 0.5f};
    const float a0 = axis == 0 ? lo.x : lo.y, a1 = axis == 0 ? hi.x : hi.y;
    const int year = w.settings().year;
    if (w.springfield() && year != 0 && year < 1970) {
        if (year >= 1924)
            drapedPaint(mb, w, f, a0, a1, -0.065f, 0.065f, kMarkingWhite);
        return; // edge lines came later too
    }
    drapedPaint(mb, w, f, a0, a1, 0.08f, 0.2f, kMarkingYellow);
    drapedPaint(mb, w, f, a0, a1, -0.2f, -0.08f, kMarkingYellow);
    const float edge = w.roadWidth() * 0.5f - 0.5f;
    drapedPaint(mb, w, f, a0, a1, edge - 0.15f, edge, kMarkingWhite);
    drapedPaint(mb, w, f, a0, a1, -edge, -edge + 0.15f, kMarkingWhite);
}

// Railings: a top rail on posts.
void railing(MeshBuilder& mb, glm::vec2 a, glm::vec2 b, float y, float height, const glm::vec3& color)
{
    const float len = glm::length(b - a);
    if (len < 0.2f)
        return;
    mb.texture = -1;
    orientedBox(mb, a, b, 0.03f, y + height - 0.06f, y + height, color, Material::Metal);
    orientedBox(mb, a, b, 0.02f, y + height * 0.5f - 0.03f, y + height * 0.5f + 0.02f, color, Material::Metal);
    const int posts = std::max(1, int(len / 2.0f));
    for (int i = 0; i <= posts; ++i) {
        const glm::vec2 p = glm::mix(a, b, float(i) / float(posts));
        mb.box({p.x - 0.03f, y, p.y - 0.03f}, {p.x + 0.03f, y + height, p.y + 0.03f}, color, Material::Metal);
    }
}

void bridgePiece(MeshBuilder& mb, const World& w, glm::vec2 lo, glm::vec2 hi, int axis, float deck, bool far,
                 const bool openSides[4])
{
    const Surfaces& sf = surfaces();
    // The ground (and the river) under it.
    {
        TerrainOptions t;
        // (In the other states' towns the deck is at street level over a river's natural banks:
        // the ground only just under its slab, so the water keeps to its own channel instead of
        // filling the whole strip under the bridge, square-edged.)
        t.maxHeight = w.neighbourState() ? deck - 0.85f : deck - 1.7f;
        const bool fine = !far && nearWalledRiver(w, lo, hi);
        const glm::vec2 size = hi - lo;
        const float step = fine ? 2.0f : far ? 16.0f : 8.0f;
        terrainPatch(mb, w, lo, hi, std::max(1, int(std::round(size.x / step))), std::max(1, int(std::round(size.y / step))), t);
        if (!far)
            riverWalls(mb, w, lo, hi, deck - 1.7f, false);
    }
    // Deck: asphalt on a concrete slab, steel girders underneath.
    mb.texture = sf.asphalt;
    mb.quadXZ(lo.x, lo.y, hi.x, hi.y, deck, glm::vec3(1.0f), Material::Asphalt);
    mb.texture = sf.concrete;
    mb.box({lo.x, deck - 0.8f, lo.y}, {hi.x, deck - 0.02f, hi.y}, glm::vec3(0.85f), Material::Concrete, false);
    mb.texture = sf.metal;
    if (axis >= 0) {
        const RoadFrame f{axis == 0, axis == 0 ? (lo.y + hi.y) * 0.5f : (lo.x + hi.x) * 0.5f};
        const float a0 = axis == 0 ? lo.x : lo.y, a1 = axis == 0 ? hi.x : hi.y;
        const float half = w.roadWidth() * 0.5f;
        for (float c : {-4.5f, 0.0f, 4.5f})
            f.box(mb, a0, a1, c - 0.25f, c + 0.25f, deck - 2.1f, deck - 0.8f, kBridgeSteel, Material::Plain);
        // Parapets with a railing along both edges.
        mb.texture = sf.concrete;
        for (float s : {-1.0f, 1.0f}) {
            f.box(mb, a0, a1, s * half - (s > 0 ? 0.4f : 0.0f), s * half + (s < 0 ? 0.4f : 0.0f), deck, deck + 0.55f,
                  glm::vec3(0.88f), Material::Concrete);
            if (!far)
                railing(mb, f.at(a0, s * (half - 0.2f)), f.at(a1, s * (half - 0.2f)), deck + 0.55f, 0.55f, kBridgeSteel);
        }
        if (!far)
            roadMarkings(mb, f, a0, a1, false, w.settings(), deck + 0.03f);
    } else {
        // A deck square: parapets on the sides where no road carries on.
        mb.texture = sf.concrete;
        const float t = 0.4f;
        const glm::vec2 c0 = lo, c1 = hi;
        const glm::vec4 sides[4] = {{c0.x, c0.y, c1.x, c0.y + t}, {c0.x, c1.y - t, c1.x, c1.y}, {c0.x, c0.y, c0.x + t, c1.y},
                                    {c1.x - t, c0.y, c1.x, c1.y}};
        for (int i = 0; i < 4; ++i)
            if (!openSides[i])
                mb.box({sides[i].x, deck, sides[i].y}, {sides[i].z, deck + 0.55f, sides[i].w}, glm::vec3(0.88f), Material::Concrete);
    }
    mb.texture = -1;
}

// ---- The El ---------------------------------------------------------------------

constexpr float kElGirderTop = kElSteelTop; // top of the steel the ties sit on
constexpr float kElRailTop = kElGirderTop + 0.35f;
constexpr float kElColumnInset = kElColumnOffset; // columns stand at the kerbs

void elTrack(MeshBuilder& mb, const RoadFrame& f, float a0, float a1, float trackC, bool far)
{
    if (far)
        return;
    // Ties every 65 cm, and two rails.
    mb.texture = surfaces().wood;
    for (float a = a0 + 0.3f; a < a1 - 0.2f; a += 0.65f)
        f.box(mb, a, a + 0.24f, trackC - 1.3f, trackC + 1.3f, kElGirderTop, kElGirderTop + 0.18f, glm::vec3(0.5f, 0.42f, 0.36f),
              Material::Plain);
    mb.texture = -1;
    for (float r : {-0.72f, 0.72f})
        f.box(mb, a0, a1, trackC + r - 0.04f, trackC + r + 0.04f, kElGirderTop + 0.18f, kElRailTop, kRailMetal, Material::Metal);
}

void elStrip(MeshBuilder& mb, const World& w, glm::vec2 lo, glm::vec2 hi, int axis, bool far, bool station, uint64_t seed,
             uint8_t bentsDown)
{
    const Surfaces& sf = surfaces();
    const RoadFrame f{axis == 0, axis == 0 ? (lo.y + hi.y) * 0.5f : (lo.x + hi.x) * 0.5f};
    const float a0 = axis == 0 ? lo.x : lo.y, a1 = axis == 0 ? hi.x : hi.y;
    // Spans brought down (destruction/Spans.h) aren't part of the city any more:
    // a bent that's down takes the spans either side of it with it.
    float cut[6] = {a0, 0, 0, 0, 0, a1};
    for (int k = 0; k < World::kElBents; ++k)
        cut[k + 1] = elBentAt(a0, k);
    auto spanUp = [&](int j) { return !((j > 0 && (bentsDown >> (j - 1)) & 1) || (j < World::kElBents && (bentsDown >> j) & 1)); };
    // Calls fn(lo, hi) for each stretch of [from, to] still standing (neighbouring spans merged).
    auto standing = [&](float from, float to, auto&& fn) {
        float runLo = 0.0f, runHi = -1e9f;
        bool inRun = false;
        for (int j = 0; j <= World::kElBents; ++j) {
            const float s0 = std::max(cut[j], from), s1 = std::min(cut[j + 1], to);
            if (s1 <= s0)
                continue;
            if (!spanUp(j)) {
                if (inRun)
                    fn(runLo, runHi);
                inRun = false;
                continue;
            }
            if (!inRun)
                runLo = s0;
            runHi = s1;
            inRun = true;
        }
        if (inRun)
            fn(runLo, runHi);
    };
    mb.texture = sf.metal;
    // Columns at the kerbs, with cross girders over the street.
    for (int k = 0; k < World::kElBents; ++k) {
        if ((bentsDown >> k) & 1)
            continue;
        const float a = elBentAt(a0, k);
        for (float s : {-1.0f, 1.0f}) {
            const float c = s * kElColumnInset;
            f.box(mb, a - 0.25f, a + 0.25f, c - 0.25f, c + 0.25f, 0.0f, 6.2f, kElSteel, Material::Plain);
            if (!far) {
                f.box(mb, a - 0.4f, a + 0.4f, c - 0.4f, c + 0.4f, 0.0f, 0.5f, glm::vec3(0.6f), Material::Concrete); // footing
                f.box(mb, a - 0.32f, a + 0.32f, c - 0.32f, c + 0.32f, 5.6f, 6.2f, kElSteel, Material::Plain); // capital
            }
        }
        f.box(mb, a - 0.3f, a + 0.3f, -kElColumnInset - 0.3f, kElColumnInset + 0.3f, 5.7f, 6.4f, kElSteel, Material::Plain);
    }
    // Plate girders under each track and along the edges.
    standing(a0, a1, [&](float s0, float s1) {
        for (float c : {-3.9f, -1.9f, 1.9f, 3.9f}) {
            const bool edge = std::abs(c) > 3.0f;
            f.box(mb, s0, s1, c - (edge ? 0.12f : 0.2f), c + (edge ? 0.12f : 0.2f), 6.4f, kElGirderTop + (edge ? 0.5f : 0.0f),
                  kElSteel, Material::Plain);
        }
        if (far)
            f.box(mb, s0, s1, -3.9f, 3.9f, 6.9f, kElGirderTop, kElSteel, Material::Plain);
    });
    if (far) {
        mb.texture = -1;
        return;
    }
    // Lattice bracing between the girders, seen from the street below.
    standing(a0, a1, [&](float s0, float s1) {
        for (float a = a0 + 2.0f; a < a1 - 2.0f; a += 4.0f)
            if (a - 0.06f >= s0 && a + 0.06f <= s1)
                f.box(mb, a - 0.06f, a + 0.06f, -3.9f, 3.9f, 6.5f, 6.62f, kElSteel, Material::Plain);
    });
    mb.texture = -1;
    standing(a0, a1, [&](float s0, float s1) {
        elTrack(mb, f, s0, s1, -1.9f, false);
        elTrack(mb, f, s0, s1, 1.9f, false);
    });

    if (!station)
        return;
    // A station: platforms either side under canopies, stairs to the sidewalk.
    const float p0 = a0 + 8.0f, p1 = a1 - 8.0f, top = kElGirderTop + 0.6f;
    for (float s : {-1.0f, 1.0f}) {
        standing(p0, p1, [&](float q0, float q1) {
            mb.texture = sf.concrete;
            f.box(mb, q0, q1, s * 3.55f, s * 6.8f, 6.4f, top, glm::vec3(0.75f), Material::Concrete);
            mb.texture = sf.wood;
            f.box(mb, q0, q1, s * 6.8f, s * 6.9f, top, top + 1.1f, glm::vec3(0.45f, 0.35f, 0.28f), Material::Plain);
            mb.texture = sf.metal;
            for (float a = p0 + 2.0f; a < p1; a += 6.0f)
                if (a >= q0 && a <= q1)
                    f.box(mb, a - 0.08f, a + 0.08f, s * 6.2f - 0.08f, s * 6.2f + 0.08f, top, top + 3.0f, kElSteel, Material::Plain);
            f.box(mb, q0, q1, s * 3.7f, s * 7.0f, top + 3.0f, top + 3.25f, kElSteel, Material::Plain);
            mb.texture = -1;
            // Yellow safety edge.
            f.rect(mb, q0, q1, s * 3.55f, s * 3.95f, top + 0.01f, {0.95f, 0.8f, 0.15f}, Material::Plain);
        });
        if (bentsDown)
            continue; // (no name boards or stairs on a station that's half gone)
        // The station's name boards hang under the canopy, facing the tracks and the street.
        if (const SignRef* sign = signNamed("Shy Town Transit Authority")) {
            for (float a : {glm::mix(p0, p1, 0.3f), glm::mix(p0, p1, 0.7f)}) {
                const glm::vec2 c = f.at(a, s * 7.02f);
                const glm::vec3 out = f.alongX ? glm::vec3(0, 0, s) : glm::vec3(s, 0, 0);
                wallSign(mb, {c.x, top + 2.45f, c.y}, out, 0.6f, *sign);
            }
        }
        // Stairs down to the sidewalk at one end: a landing, then 40 steps of 18 cm.
        const float sa = p0 + 1.0f;
        mb.texture = sf.concrete;
        f.box(mb, sa, sa + 2.0f, s * 6.8f, s * 10.2f, top - 0.25f, top, glm::vec3(0.7f), Material::Concrete);
        const int steps = int(std::ceil((top - 0.18f) / 0.18f));
        for (int k = 0; k < steps; ++k) {
            const float y = top - 0.18f * float(k + 1);
            const float a = sa + 2.0f + 0.3f * float(k);
            f.box(mb, a, a + 0.3f, s * 8.6f, s * 10.2f, std::max(y - 0.25f, 0.0f), std::max(y, 0.19f), glm::vec3(0.7f), Material::Concrete);
        }
    }
    mb.texture = -1;
    (void)seed;
    (void)w;
}

void elJunction(MeshBuilder& mb, const World& w, glm::vec2 lo, glm::vec2 hi, int bx, int bz, bool far)
{
    const Surfaces& sf = surfaces();
    mb.texture = sf.metal;
    const glm::vec2 c = (lo + hi) * 0.5f;
    // Columns at the corners where the kerbs meet.
    for (float sx : {-1.0f, 1.0f})
        for (float sz : {-1.0f, 1.0f}) {
            const glm::vec2 p = c + glm::vec2(sx, sz) * kElColumnInset;
            mb.box({p.x - 0.28f, 0.0f, p.y - 0.28f}, {p.x + 0.28f, 6.4f, p.y + 0.28f}, kElSteel, Material::Plain);
        }
    // A steel deck over the whole crossing.
    mb.box({c.x - 7.6f, 6.4f, c.y - 7.6f}, {c.x + 7.6f, kElGirderTop, c.y + 7.6f}, kElSteel, Material::Plain);
    mb.texture = -1;
    if (far)
        return;
    // Track from each side that has El, into the middle.
    const bool dirs[4] = {w.elX(bx - 1, bz), w.elX(bx, bz), w.elZ(bx, bz - 1), w.elZ(bx, bz)}; // -X +X -Z +Z
    for (int d = 0; d < 4; ++d) {
        if (!dirs[d])
            continue;
        const bool alongX = d < 2;
        const RoadFrame f{alongX, alongX ? c.y : c.x};
        const float mid = alongX ? c.x : c.y;
        const float edge = (d % 2 == 0) ? (alongX ? lo.x : lo.y) : (alongX ? hi.x : hi.y);
        const float a0 = std::min(mid, edge), a1 = std::max(mid, edge);
        // Run each track past the middle so turns close up.
        elTrack(mb, f, a0 - (d % 2 == 1 ? 2.0f : 0.0f), a1 + (d % 2 == 0 ? 2.0f : 0.0f), -1.9f, false);
        elTrack(mb, f, a0 - (d % 2 == 1 ? 2.0f : 0.0f), a1 + (d % 2 == 0 ? 2.0f : 0.0f), 1.9f, false);
    }
}

// Debtroit's loop (World::layDebtroitLoop): one track on a concrete box girder down the street's
// middle, on concrete bents at the kerbs every 16 m, with a parapet each side; now and then a
// glass-walled station at the girder's side, a stair and lift tower down to the sidewalk.
constexpr float kGuideFoot = 7.0f, kGuideDeck = 8.2f, kGuideColumn = 5.9f;
const glm::vec3 kGuideConcrete{0.74f, 0.73f, 0.7f};

void guidewayStrip(MeshBuilder& mb, glm::vec2 lo, glm::vec2 hi, int axis, bool far, bool station)
{
    const Surfaces& sf = surfaces();
    const RoadFrame f{axis == 0, axis == 0 ? (lo.y + hi.y) * 0.5f : (lo.x + hi.x) * 0.5f};
    const float a0 = axis == 0 ? lo.x : lo.y, a1 = axis == 0 ? hi.x : hi.y;
    mb.texture = sf.concreteWall;
    for (int k = 0; k < World::kElBents; ++k) {
        const float a = elBentAt(a0, k);
        // (In the parking lane, which the loop's streets give up: the sidewalks stay clear.)
        for (const float c : {-kGuideColumn, kGuideColumn})
            f.box(mb, a - 0.4f, a + 0.4f, c - 0.4f, c + 0.4f, 0.0f, kGuideFoot, kGuideConcrete * 0.95f, Material::Concrete);
        f.box(mb, a - 0.6f, a + 0.6f, -kGuideColumn - 0.5f, kGuideColumn + 0.5f, kGuideFoot - 0.9f, kGuideFoot, kGuideConcrete,
              Material::Concrete);
    }
    // The box girder and its parapets.
    f.box(mb, a0, a1, -1.9f, 1.9f, kGuideFoot, kGuideDeck, kGuideConcrete, Material::Concrete);
    for (const float s : {-1.0f, 1.0f})
        f.box(mb, a0, a1, s * 1.65f, s * 1.9f, kGuideDeck, kGuideDeck + 0.9f, kGuideConcrete * 1.03f, Material::Concrete);
    mb.texture = -1;
    if (!far) {
        // Running pads and the power rail.
        for (const float c : {-0.75f, 0.75f})
            f.box(mb, a0, a1, c - 0.25f, c + 0.25f, kGuideDeck, kGuideDeck + 0.12f, {0.5f, 0.5f, 0.5f}, Material::Concrete);
        f.box(mb, a0, a1, 1.3f, 1.38f, kGuideDeck + 0.2f, kGuideDeck + 0.35f, {0.3f, 0.3f, 0.32f}, Material::Metal);
    }
    if (!station)
        return;
    // The station: a platform on the girder's +side under a glass box.
    const float p0 = a0 + 10.0f, p1 = a1 - 10.0f, pf = kGuideDeck + 0.15f;
    mb.texture = sf.concrete;
    f.box(mb, p0, p1, 1.9f, 6.2f, kGuideFoot, pf, glm::vec3(0.78f), Material::Concrete);
    f.box(mb, p0 - 0.3f, p1 + 0.3f, 1.6f, 6.5f, pf + 3.6f, pf + 4.0f, kGuideConcrete, Material::Concrete); // roof
    mb.texture = -1;
    if (!far) {
        f.rect(mb, p0, p1, 1.9f, 2.3f, pf + 0.01f, {0.95f, 0.8f, 0.15f}, Material::Plain);
        // Glass on the street side and the ends, mullions every 3 m.
        const glm::vec3 glass{0.5f, 0.6f, 0.65f};
        f.box(mb, p0, p1, 6.1f, 6.2f, pf, pf + 3.6f, glass, Material::Glass);
        for (const float a : {p0, p1})
            f.box(mb, a - 0.05f, a + 0.05f, 1.9f, 6.2f, pf, pf + 3.6f, glass, Material::Glass);
        for (float a = p0; a <= p1 + 0.01f; a += 3.0f)
            f.box(mb, a - 0.06f, a + 0.06f, 6.05f, 6.3f, pf, pf + 3.6f, {0.2f, 0.22f, 0.24f}, Material::Metal);
    }
    // The stair and lift tower down to the sidewalk at one end.
    mb.texture = sf.concreteWall;
    f.box(mb, p0, p0 + 4.5f, 4.9f, 6.9f, 0.0f, kGuideFoot, kGuideConcrete * 0.97f, Material::Concrete); // (in the parking lane)
    mb.texture = -1;
    if (!far) {
        f.box(mb, p0 + 1.2f, p0 + 3.3f, 6.9f, 6.95f, 0.0f, 2.4f, {0.15f, 0.16f, 0.17f}, Material::Plain); // its door, onto the kerb
        // A train of two cars waiting at the platform (the loop's trains run with the rails, S7).
        const glm::vec3 body{0.86f, 0.88f, 0.9f}, stripe{0.12f, 0.32f, 0.62f}, glassC{0.25f, 0.3f, 0.34f};
        const float t0 = (p0 + p1) * 0.5f - 12.4f;
        for (int car = 0; car < 2; ++car) {
            const float c0 = t0 + float(car) * 12.4f + 0.2f, c1 = c0 + 12.0f;
            f.box(mb, c0, c1, -1.3f, 1.3f, kGuideDeck + 0.5f, kGuideDeck + 3.6f, body, Material::Plain);
            f.box(mb, c0 + 0.1f, c1 - 0.1f, -1.32f, 1.32f, kGuideDeck + 2.0f, kGuideDeck + 3.0f, glassC, Material::Glass);
            f.box(mb, c0, c1, -1.33f, 1.33f, kGuideDeck + 1.3f, kGuideDeck + 1.6f, stripe, Material::Plain);
            f.box(mb, c0 + 0.5f, c1 - 0.5f, -1.1f, 1.1f, kGuideDeck + 0.2f, kGuideDeck + 0.5f, {0.15f, 0.15f, 0.16f}, Material::Metal); // bogies
            for (const float d : {c0 + 4.0f, c1 - 5.5f}) // doors
                f.box(mb, d, d + 1.5f, 1.31f, 1.34f, kGuideDeck + 0.6f, kGuideDeck + 3.0f, body * 0.8f, Material::Plain);
        }
    }
}

void guidewayJunction(MeshBuilder& mb, const World& w, glm::vec2 lo, glm::vec2 hi, int bx, int bz)
{
    const glm::vec2 c = (lo + hi) * 0.5f;
    mb.texture = surfaces().concreteWall;
    // No columns in the crossing: the girder spans it from the bents either side (30 m).
    const bool dirs[4] = {w.elX(bx - 1, bz), w.elX(bx, bz), w.elZ(bx, bz - 1), w.elZ(bx, bz)}; // -X +X -Z +Z
    mb.box({c.x - 1.9f, kGuideFoot, c.y - 1.9f}, {c.x + 1.9f, kGuideDeck, c.y + 1.9f}, kGuideConcrete, Material::Concrete);
    for (int d = 0; d < 4; ++d) {
        if (!dirs[d])
            continue;
        const bool alongX = d < 2;
        const RoadFrame f{alongX, alongX ? c.y : c.x};
        const float mid = alongX ? c.x : c.y, edge = (d % 2 == 0) ? (alongX ? lo.x : lo.y) : (alongX ? hi.x : hi.y);
        f.box(mb, std::min(mid, edge), std::max(mid, edge), -1.9f, 1.9f, kGuideFoot, kGuideDeck, kGuideConcrete, Material::Concrete);
        // The parapet on the outside of the turn only (the corner is open on the inside).
        for (const float s : {-1.0f, 1.0f})
            f.box(mb, std::min(mid, edge) + (d % 2 == 0 ? 0.0f : 1.9f), std::max(mid, edge) - (d % 2 == 0 ? 1.9f : 0.0f), s * 1.65f, s * 1.9f,
                  kGuideDeck, kGuideDeck + 0.9f, kGuideConcrete * 1.03f, Material::Concrete);
    }
    mb.texture = -1;
}

bool insideLandmark(const World& w, glm::vec2 p)
{
    for (const LandmarkPlacement& l : w.landmarks())
        if (p.x > l.min.x && p.y > l.min.y && p.x < l.max.x && p.y < l.max.y)
            return true;
    return false;
}

} // namespace

float groundAt(const World& world, glm::vec2 p)
{
    const Island& isl = world.island();
    const float h = isl.heightAt(p);
    if (h > 0.5f || !inCity(world, p))
        return h;
    const RiverInfo r = isl.river(p);
    if (!r.walled || r.distance > r.halfWidth + 12.0f)
        return h;
    if (r.distance < r.halfWidth)
        return std::min(h, -5.0f);
    return isl.shoreDistance(p) > 0.0f ? 0.0f : h;
}

void orientedBox(MeshBuilder& mb, glm::vec2 a, glm::vec2 b, float halfWidth, float y0, float y1, const glm::vec3& color,
                 Material material)
{
    const glm::vec2 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f)
        return;
    const glm::vec2 t = d / len, n{-t.y, t.x};
    const glm::vec2 c[4] = {a - n * halfWidth, b - n * halfWidth, b + n * halfWidth, a + n * halfWidth};
    auto P = [&](int i, float y) { return glm::vec3(c[i].x, y, c[i].y); };
    // Top, then the four sides, each facing out.
    auto face = [&](glm::vec3 p0, glm::vec3 p1, glm::vec3 p2, glm::vec3 p3, glm::vec3 out) {
        if (glm::dot(glm::cross(p1 - p0, p2 - p0), out) < 0.0f)
            std::swap(p1, p3);
        mb.quad(p0, p1, p2, p3, color, material);
    };
    face(P(0, y1), P(1, y1), P(2, y1), P(3, y1), {0, 1, 0});
    face(P(0, y0), P(1, y0), P(1, y1), P(0, y1), glm::vec3(-n.x, 0, -n.y));
    face(P(2, y0), P(3, y0), P(3, y1), P(2, y1), glm::vec3(n.x, 0, n.y));
    face(P(1, y0), P(2, y0), P(2, y1), P(1, y1), glm::vec3(t.x, 0, t.y));
    face(P(3, y0), P(0, y0), P(0, y1), P(3, y1), glm::vec3(-t.x, 0, -t.y));
}

void signQuad(MeshBuilder& mb, const glm::vec3& bl, const glm::vec3& br, const glm::vec3& tr, const glm::vec3& tl,
              const SignRef& sign)
{
    const int saved = mb.texture;
    mb.texture = sign.layer;
    const size_t first = mb.vertexCount();
    mb.quad(bl, br, tr, tl, glm::vec3(1.0f), sign.layer >= 0 ? Material::Sign : Material::Plain);
    auto& v = mb.data().vertices;
    v[first + 0].uv = {sign.uv0.x, sign.uv1.y};
    v[first + 1].uv = {sign.uv1.x, sign.uv1.y};
    v[first + 2].uv = {sign.uv1.x, sign.uv0.y};
    v[first + 3].uv = {sign.uv0.x, sign.uv0.y};
    mb.texture = saved;
}

void wallSign(MeshBuilder& mb, const glm::vec3& centre, const glm::vec3& normal, float height, const SignRef& sign,
              float maxWidth)
{
    const glm::vec3 right = glm::normalize(glm::cross(glm::vec3(0, 1, 0), normal));
    float h = height, wdt = height * sign.aspect;
    if (wdt > maxWidth) {
        wdt = maxWidth;
        h = wdt / sign.aspect;
    }
    const glm::vec3 c = centre + normal * 0.03f;
    const glm::vec3 r = right * (wdt * 0.5f), u = glm::vec3(0, h * 0.5f, 0);
    // Seen from the front, "right" runs left to right only if it is up x normal; flip if needed.
    signQuad(mb, c + r * -1.0f - u, c + r - u, c + r + u, c - r + u, sign);
    // Make sure it faces out of the wall (quad corners count counter-clockwise from the front).
    auto& v = mb.data().vertices;
    const size_t f = mb.vertexCount() - 4;
    if (glm::dot(v[f].normal, normal) < 0.0f) {
        for (size_t k = 0; k < 4; ++k)
            v[f + k].normal = -v[f + k].normal;
        auto& idx = mb.data().indices;
        const size_t i = idx.size() - 6;
        std::swap(idx[i + 1], idx[i + 2]);
        std::swap(idx[i + 4], idx[i + 5]);
    }
}

void terrainPatch(MeshBuilder& mb, const World& w, glm::vec2 lo, glm::vec2 hi, int nx, int nz, const TerrainOptions& o)
{
    nx = std::max(nx, 1);
    nz = std::max(nz, 1);
    const int base = o.baseLayer >= 0 ? o.baseLayer : (o.paved ? surfaces().sidewalk : surfaces().grass);
    std::vector<float> hs(size_t(nx + 1) * size_t(nz + 1));
    float top = -1e9f;
    for (int j = 0; j <= nz; ++j)
        for (int i = 0; i <= nx; ++i) {
            const glm::vec2 p = glm::mix(lo, hi, glm::vec2(float(i) / float(nx), float(j) / float(nz)));
            const float h = std::min(groundAt(w, p), o.maxHeight);
            hs[size_t(j) * size_t(nx + 1) + size_t(i)] = h;
            top = std::max(top, h);
        }
    if (o.skipDeepWater && top < kWaterLevel - 3.0f)
        return; // deep under the water: nobody sees it
    const float e = std::max(1.0f, std::min((hi.x - lo.x) / float(nx), (hi.y - lo.y) / float(nz)));
    const auto first = uint32_t(mb.vertexCount());
    for (int j = 0; j <= nz; ++j)
        for (int i = 0; i <= nx; ++i) {
            const glm::vec2 p = glm::mix(lo, hi, glm::vec2(float(i) / float(nx), float(j) / float(nz)));
            const float h = hs[size_t(j) * size_t(nx + 1) + size_t(i)];
            glm::vec3 n = terrainNormal(w, p, e);
            if (h >= o.maxHeight - 0.01f)
                n = {0, 1, 0};
            mb.vertex(terrainVertex(w, p, h, n, base, o.paved, o.sand));
        }
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            const uint32_t a = first + uint32_t(j * (nx + 1) + i);
            mb.addTriangle(a, a + uint32_t(nx + 1), a + uint32_t(nx + 2));
            mb.addTriangle(a, a + uint32_t(nx + 2), a + 1);
        }
}

void riverWalls(MeshBuilder& mb, const World& w, glm::vec2 lo, glm::vec2 hi, float top, bool rail)
{
    const Island& isl = w.island();
    const Surfaces& sf = surfaces();
    for (const Island::River& r : isl.rivers()) {
        if (!r.walled)
            continue;
        for (size_t k = 0; k + 1 < r.points.size(); ++k) {
            const glm::vec2 a = r.points[k], b = r.points[k + 1];
            const glm::vec2 t = glm::normalize(b - a), n{-t.y, t.x};
            for (float side : {-1.0f, 1.0f}) {
                const float off = (r.halfWidth + 0.3f) * side;
                // The wall line, run a little past the ends so bends close up.
                glm::vec2 p0 = a + n * off - t * r.halfWidth, p1 = b + n * off + t * r.halfWidth;
                // Clip to the rectangle (Liang-Barsky).
                const glm::vec2 d = p1 - p0;
                float t0 = 0.0f, t1 = 1.0f;
                bool inside = true;
                auto clip = [&](float p, float q) {
                    if (std::abs(p) < 1e-6f) {
                        if (q < 0.0f) inside = false;
                        return;
                    }
                    const float s = q / p;
                    if (p < 0.0f) t0 = std::max(t0, s);
                    else t1 = std::min(t1, s);
                };
                clip(-d.x, p0.x - lo.x);
                clip(d.x, hi.x - p0.x);
                clip(-d.y, p0.y - lo.y);
                clip(d.y, hi.y - p0.y);
                if (!inside || t0 >= t1)
                    continue;
                // Walk it in 1 m steps, leaving gaps where another channel opens or the lake begins.
                const float len = glm::length(d) * (t1 - t0);
                const int steps = std::max(1, int(std::ceil(len)));
                int runStart = -1;
                for (int s = 0; s <= steps; ++s) {
                    bool keep = false;
                    if (s < steps) {
                        const glm::vec2 m = p0 + d * glm::mix(t0, t1, (float(s) + 0.5f) / float(steps));
                        keep = true;
                        for (const Island::River& o : isl.rivers()) {
                            if (!o.walled) continue;
                            for (size_t q = 0; q + 1 < o.points.size() && keep; ++q) {
                                if (&o == &r && q == k) continue;
                                const glm::vec2 oa = o.points[q], ob = o.points[q + 1];
                                const glm::vec2 ab = ob - oa;
                                const float u = std::clamp(glm::dot(m - oa, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
                                if (glm::length(m - (oa + ab * u)) < o.halfWidth - 0.05f)
                                    keep = false;
                            }
                        }
                        if (keep && isl.shoreDistance(m) < 0.0f)
                            keep = false;
                    }
                    if (keep && runStart < 0)
                        runStart = s;
                    if (!keep && runStart >= 0) {
                        const glm::vec2 q0 = p0 + d * glm::mix(t0, t1, float(runStart) / float(steps));
                        const glm::vec2 q1 = p0 + d * glm::mix(t0, t1, float(s) / float(steps));
                        mb.texture = sf.concreteWall;
                        orientedBox(mb, q0, q1, 0.3f, -5.5f, top, glm::vec3(0.82f, 0.8f, 0.76f), Material::Concrete);
                        if (rail) {
                            const glm::vec2 inward = -n * side * 0.1f;
                            railing(mb, q0 + inward, q1 + inward, top, 1.0f, {0.12f, 0.13f, 0.13f});
                        }
                        runStart = -1;
                    }
                }
            }
        }
    }
    mb.texture = -1;
}

void conifer(MeshBuilder& mb, const glm::vec3& base, float height, uint64_t seed, bool far)
{
    if (!far) { // up close: a real tree with branches and needle sprays (Foliage.cpp)
        coniferTree(mb, base, height, seed, false);
        return;
    }
    Random rng(seed);
    // Each tree its own shade: blue-green spruce to yellow-green pine.
    const float hue = rng.range(0.0f, 1.0f);
    const glm::vec3 needles = glm::mix(glm::vec3(0.10f, 0.21f, 0.15f), glm::vec3(0.16f, 0.25f, 0.10f), hue) * rng.range(0.85f, 1.12f);
    const float r = height * rng.range(0.19f, 0.25f);
    if (far) {
        // Two jagged tiers: a spiky silhouette, a few dozen triangles.
        for (int t = 0; t < 2; ++t) {
            const float y0 = height * (t == 0 ? 0.12f : 0.5f), y1 = height * (t == 0 ? 0.68f : 1.0f);
            const float rr = r * (t == 0 ? 1.0f : 0.62f);
            const uint32_t apex = mb.vertex({base + glm::vec3(0, y1, 0), {0, 1, 0}, needles, float(Material::Foliage)});
            const int n = 7;
            uint32_t first = 0;
            for (int i = 0; i < n; ++i) {
                const float a = 6.2831853f * float(i) / float(n) + float(t) * 0.4f;
                const glm::vec3 radial(std::cos(a), 0.0f, std::sin(a));
                const uint32_t v = mb.vertex({base + radial * rr * rng.range(0.85f, 1.1f) + glm::vec3(0, y0, 0),
                                              glm::normalize(radial + glm::vec3(0, 0.7f, 0)), needles * 0.8f,
                                              float(Material::Foliage)});
                if (i == 0)
                    first = v;
                else
                    mb.addTriangle(apex, v, v - 1);
            }
            mb.addTriangle(apex, first, first + uint32_t(n - 1));
        }
        return;
    }
    // A tapered trunk, slightly leaning.
    const glm::vec3 lean(rng.range(-0.02f, 0.02f) * height, 0.0f, rng.range(-0.02f, 0.02f) * height);
    const glm::vec3 bark(0.27f, 0.19f, 0.13f);
    mb.loft({{base + glm::vec3(0, -0.3f, 0), height * 0.022f + 0.06f, height * 0.022f + 0.06f, bark},
             {base + lean * 0.5f + glm::vec3(0, height * 0.5f, 0), height * 0.012f + 0.03f, height * 0.012f + 0.03f, bark},
             {base + lean + glm::vec3(0, height * 0.95f, 0), 0.03f, 0.03f, bark}},
            {1, 0, 0}, {0, 0, -1}, 7, Material::Plain, false, false);
    // Whorls of drooping branches, ragged at the tips, getting smaller up the
    // trunk: each a skirt from the trunk out to jagged tips, dark underneath.
    const int tiers = 7;
    for (int t = 0; t < tiers; ++t) {
        const float u = float(t) / float(tiers - 1);
        const float y0 = height * (0.16f + 0.7f * u), y1 = y0 + height * (0.2f - 0.07f * u) + (t == tiers - 1 ? height * 0.08f : 0.0f);
        const float rr = r * (1.05f - 0.82f * u) * rng.range(0.9f, 1.08f);
        const glm::vec3 c = base + lean * (y0 / height);
        const glm::vec3 top = base + lean * (y1 / height);
        const glm::vec3 tint = needles * (0.82f + 0.3f * u);
        const uint32_t apex = mb.vertex({glm::vec3(top.x, base.y + y1, top.z), {0, 1, 0}, tint, float(Material::Foliage)});
        const uint32_t under = mb.vertex({glm::vec3(c.x, base.y + y0 + (y1 - y0) * 0.28f, c.z), {0, -1, 0}, tint * 0.45f,
                                          float(Material::Foliage)});
        const int n = 9;
        const float twist = rng.range(0.0f, 6.2831853f);
        std::vector<uint32_t> ring;
        for (int i = 0; i < n * 2; ++i) {
            const bool tip = i % 2 == 0;
            const float a = twist + 3.14159265f * float(i) / float(n) + (tip ? rng.range(-0.12f, 0.12f) : 0.0f);
            const glm::vec3 radial(std::cos(a), 0.0f, std::sin(a));
            const float reach = tip ? rr * rng.range(0.82f, 1.15f) : rr * rng.range(0.55f, 0.7f);
            const float droop = tip ? -reach * rng.range(0.1f, 0.24f) : reach * 0.05f;
            const glm::vec3 p = glm::vec3(c.x, base.y + y0 + droop, c.z) + radial * reach;
            const glm::vec3 col = tip ? tint * rng.range(1.0f, 1.25f) : tint * 0.8f;
            ring.push_back(mb.vertex({p, glm::normalize(radial * 0.9f + glm::vec3(0, 0.75f, 0)), col, float(Material::Foliage)}));
        }
        const uint32_t m = uint32_t(ring.size());
        for (uint32_t i = 0; i < m; ++i) {
            const uint32_t a = ring[i], b = ring[(i + 1) % m];
            mb.addTriangle(apex, b, a);  // the top, facing out and up
            mb.addTriangle(under, a, b); // the shaded underside
        }
    }
}

void naturalGround(MeshBuilder& mb, const World& w, glm::vec2 lo, glm::vec2 hi, bool far)
{
    const glm::vec2 size = hi - lo;
    const bool fine = !far && nearWalledRiver(w, lo, hi);
    float step = fine ? 2.0f : far ? 16.0f : 8.0f;
    // The other states' rivers run every way across the grid: on the usual mesh their banks saw
    // along its triangles, seen from the air. Twice as fine within a block of one.
    if (!fine && w.neighbourState()) {
        const RiverInfo r = w.island().river((lo + hi) * 0.5f);
        if (r.distance < r.halfWidth + w.pitch())
            step *= 0.5f;
    }
    TerrainOptions t;
    t.paved = fine;
    terrainPatch(mb, w, lo, hi, std::max(1, int(std::round(size.x / step))), std::max(1, int(std::round(size.y / step))), t);
    if (fine)
        riverWalls(mb, w, lo, hi, 0.25f, true);
}

bool elStationAt(const World& w, int bx, int bz, int axis)
{
    // A station every so often, where the line runs straight.
    const bool straight = axis == 0 ? (w.elX(bx - 1, bz) && w.elX(bx + 1, bz)) : (w.elZ(bx, bz - 1) && w.elZ(bx, bz + 1));
    const RoadKind kind = axis == 0 ? w.roadX(bx, bz) : w.roadZ(bx, bz);
    return straight && kind == RoadKind::Street && hashOf(w.settings().seed, 909, legacyBlock(bx), legacyBlock(bz), axis) % 5 == 0;
}

// Debtroit's seawall (World::seawall): a concrete wall along the shore's line, its face from
// below the water to a coping at the walk's edge, with a rail along the top close up. Traced in
// this block's cell from the shore's zero line (marching squares, every 3 m).
void seawall(MeshBuilder& mb, const World& w, int bx, int bz, bool far)
{
    const float pitch = w.pitch();
    const glm::vec2 lo = w.origin() + glm::vec2(float(bx), float(bz)) * pitch;
    const glm::vec2 mid = lo + glm::vec2(pitch * 0.5f);
    const Island& isl = w.island();
    if (w.seawall(mid) < 0.5f || std::abs(isl.shoreDistance(mid)) > pitch)
        return;
    const float step = far ? 6.0f : 3.0f;
    const int n = int(std::ceil(pitch / step));
    std::vector<float> d(size_t(n + 1) * size_t(n + 1));
    for (int j = 0; j <= n; ++j)
        for (int i = 0; i <= n; ++i)
            d[size_t(j) * size_t(n + 1) + size_t(i)] = isl.shoreDistance(lo + glm::vec2(float(i), float(j)) * step);
    const float foot = -6.0f, coping = 0.7f;
    const glm::vec3 concrete{0.7f, 0.69f, 0.66f}, rail{0.12f, 0.13f, 0.14f};
    mb.texture = surfaces().concreteWall;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const float v[4] = {d[size_t(j) * size_t(n + 1) + size_t(i)], d[size_t(j) * size_t(n + 1) + size_t(i + 1)],
                                d[size_t(j + 1) * size_t(n + 1) + size_t(i + 1)], d[size_t(j + 1) * size_t(n + 1) + size_t(i)]};
            const glm::vec2 q[4] = {lo + glm::vec2(float(i), float(j)) * step, lo + glm::vec2(float(i + 1), float(j)) * step,
                                    lo + glm::vec2(float(i + 1), float(j + 1)) * step, lo + glm::vec2(float(i), float(j + 1)) * step};
            glm::vec2 cut[2];
            int nc = 0;
            for (int e = 0; e < 4 && nc < 2; ++e) {
                const float a = v[e], b = v[(e + 1) % 4];
                if ((a >= 0.0f) != (b >= 0.0f))
                    cut[nc++] = glm::mix(q[e], q[(e + 1) % 4], a / (a - b));
            }
            if (nc < 2 || glm::distance(cut[0], cut[1]) < 0.05f)
                continue;
            // Face out to the water: the side the shore distance falls toward.
            const glm::vec2 along = glm::normalize(cut[1] - cut[0]);
            glm::vec2 out(-along.y, along.x);
            if (isl.shoreDistance((cut[0] + cut[1]) * 0.5f + out) > isl.shoreDistance((cut[0] + cut[1]) * 0.5f - out))
                out = -out;
            const glm::vec2 a0 = cut[0], a1 = cut[1], b0 = a0 - out * coping, b1 = a1 - out * coping;
            // The coping sits a little over the walk behind it, at each end.
            const float t0 = std::max(groundAt(w, b0 - out * 0.5f), 0.4f) + 0.2f, t1 = std::max(groundAt(w, b1 - out * 0.5f), 0.4f) + 0.2f;
            auto P = [](glm::vec2 p, float y) { return glm::vec3(p.x, y, p.y); };
            const glm::vec3 n3(out.x, 0.0f, out.y);
            // The face, then the coping's top.
            glm::vec3 f[4] = {P(a0, foot), P(a1, foot), P(a1, t1), P(a0, t0)};
            const bool flip = glm::dot(glm::cross(f[1] - f[0], f[2] - f[0]), n3) < 0.0f;
            if (flip)
                std::swap(f[1], f[3]);
            mb.quad(f[0], f[1], f[2], f[3], concrete, Material::Concrete);
            glm::vec3 t[4] = {P(a0, t0), P(a1, t1), P(b1, t1), P(b0, t0)};
            if (glm::cross(t[1] - t[0], t[2] - t[0]).y < 0.0f)
                std::swap(t[1], t[3]);
            mb.quad(t[0], t[1], t[2], t[3], concrete * 1.05f, Material::Concrete);
            // The back of the coping down into the walk (hides any gap to the ground).
            glm::vec3 k[4] = {P(b0, t0 - 0.6f), P(b1, t1 - 0.6f), P(b1, t1), P(b0, t0)};
            if (glm::dot(glm::cross(k[1] - k[0], k[2] - k[0]), -n3) < 0.0f)
                std::swap(k[1], k[3]);
            mb.quad(k[0], k[1], k[2], k[3], concrete * 0.95f, Material::Concrete);
            if (!far) {
                // The rail: a post at each cut and a top rail between.
                const glm::vec2 r0 = a0 - out * 0.3f, r1 = a1 - out * 0.3f;
                mb.box(P(r0, t0) - glm::vec3(0.04f, 0.0f, 0.04f), P(r0, t0 + 1.05f) + glm::vec3(0.04f, 0.0f, 0.04f), rail, Material::Metal);
                const glm::vec3 up{0.0f, 0.05f, 0.0f};
                glm::vec3 r[4] = {P(r0, t0 + 1.0f), P(r1, t1 + 1.0f), P(r1, t1 + 1.0f) + up, P(r0, t0 + 1.0f) + up};
                mb.quad(r[0], r[1], r[2], r[3], rail, Material::Metal);
                mb.quad(r[1], r[0], r[3], r[2], rail, Material::Metal);
            }
        }
}

void cellGround(MeshBuilder& mb, const World& w, int bx, int bz, bool far)
{
    const WorldSettings& s = w.settings();
    const float rw = w.roadWidth(), pitch = w.pitch();
    const glm::vec2 c = w.origin() + glm::vec2(float(bx), float(bz)) * pitch;
    const Surfaces& sf = surfaces();

    struct Piece {
        glm::vec2 lo, hi;
        RoadKind kind;
        int axis; // 0 along X, 1 along Z, -1 the crossing
        float deck;
        bool el;
    };
    float crossDeck = 0.0f;
    if (w.intersectionKind(bx, bz) == RoadKind::Bridge)
        crossDeck = std::max({w.bridgeDeckX(bx - 1, bz), w.bridgeDeckX(bx, bz), w.bridgeDeckZ(bx, bz - 1), w.bridgeDeckZ(bx, bz)});
    const Piece pieces[3] = {
        {c, c + glm::vec2(rw), w.intersectionKind(bx, bz), -1, crossDeck, w.elAt(bx, bz)},
        {c + glm::vec2(rw, 0), c + glm::vec2(pitch, rw), w.roadX(bx, bz), 0, w.bridgeDeckX(bx, bz), w.elX(bx, bz)},
        {c + glm::vec2(0, rw), c + glm::vec2(rw, pitch), w.roadZ(bx, bz), 1, w.bridgeDeckZ(bx, bz), w.elZ(bx, bz)},
    };
    for (const Piece& p : pieces) {
        const glm::vec2 mid = (p.lo + p.hi) * 0.5f;
        if (insideLandmark(w, mid))
            continue;
        switch (p.kind) {
        case RoadKind::Street: {
            mb.texture = sf.asphalt;
            mb.quadXZ(p.lo.x, p.lo.y, p.hi.x, p.hi.y, 0.0f, glm::vec3(1.0f), Material::Asphalt);
            mb.texture = -1;
            // Over water (where a street crosses a river bend) or over an
            // expressway's trench: a slab underneath.
            bool overHole = groundAt(w, mid) < -0.3f;
            for (int q = 0; q <= 6 && !overHole; ++q) {
                const float t = float(q) / 6.0f;
                const glm::vec2 at = p.axis == 0 ? glm::vec2(glm::mix(p.lo.x, p.hi.x, t), mid.y)
                                     : p.axis == 1 ? glm::vec2(mid.x, glm::mix(p.lo.y, p.hi.y, t))
                                                   : glm::mix(p.lo, p.hi, t);
                overHole = groundAt(w, at) < -1.0f;
            }
            if (overHole) {
                mb.texture = sf.concrete;
                mb.box({p.lo.x, -0.8f, p.lo.y}, {p.hi.x, -0.02f, p.hi.y}, glm::vec3(0.85f), Material::Concrete, false);
                mb.texture = -1;
            }
            if (!far && p.axis >= 0) {
                const RoadFrame f{p.axis == 0, p.axis == 0 ? mid.y : mid.x};
                roadMarkings(mb, f, p.axis == 0 ? p.lo.x : p.lo.y, p.axis == 0 ? p.hi.x : p.hi.y, true, s, 0.03f);
            }
            break;
        }
        case RoadKind::Country:
            drapedRoad(mb, w, p.lo, p.hi, p.axis, far);
            break;
        case RoadKind::Bridge: {
            bool open[4] = {false, false, false, false};
            if (p.axis < 0) {
                open[0] = w.roadZ(bx, bz - 1) != RoadKind::None; // -Z side
                open[1] = w.roadZ(bx, bz) != RoadKind::None;     // +Z side
                open[2] = w.roadX(bx - 1, bz) != RoadKind::None; // -X side
                open[3] = w.roadX(bx, bz) != RoadKind::None;     // +X side
            }
            bridgePiece(mb, w, p.lo, p.hi, p.axis, p.deck, far, open);
            break;
        }
        case RoadKind::None:
            naturalGround(mb, w, p.lo, p.hi, far);
            break;
        }
        if (p.el && w.state() == states::State::Mittengan) {
            if (p.axis < 0)
                guidewayJunction(mb, w, p.lo, p.hi, bx, bz);
            else {
                // A station every fourth block along the loop (the real one: 13 in 4.7 km).
                const glm::ivec4 L = w.loopLines();
                const int along = p.axis == 0 ? bx - L.x : bz - L.y;
                guidewayStrip(mb, p.lo, p.hi, p.axis, far, along % 4 == 2);
            }
        } else if (p.el) {
            if (p.axis < 0)
                elJunction(mb, w, p.lo, p.hi, bx, bz, far);
            else {
                // A station every so often, where the line runs straight.
                const bool station = elStationAt(w, bx, bz, p.axis);
                const uint8_t down = p.axis == 0 ? w.elBentsDown(0, bz, bx) : w.elBentsDown(1, bx, bz);
                elStrip(mb, w, p.lo, p.hi, p.axis, far, station, hashOf(s.seed, 910, legacyBlock(bx), legacyBlock(bz)), down);
            }
        }
    }
    seawall(mb, w, bx, bz, far);
    mb.texture = -1;
}

redline::MeshData buildHorizonTerrain(const World& w)
{
    // The whole island on a 64 m grid. Each corner is lowered by how far the
    // coarse surface could poke above the real ground near it, so close up
    // the detailed ground always covers it.
    // Inland, the land goes on past the map's edge into the haze.
    const float cell = 64.0f;
    const int past = w.island().inland() ? 110 : 0;
    const int n = int(w.sizeMetres() / cell) + past * 2;
    const glm::vec2 o = w.origin() - glm::vec2(float(past) * cell);
    const Island& isl = w.island();
    std::vector<float> h(size_t(n + 1) * size_t(n + 1)), drop(size_t(n + 1) * size_t(n + 1), 0.5f);
    for (int j = 0; j <= n; ++j)
        for (int i = 0; i <= n; ++i)
            h[size_t(j) * size_t(n + 1) + size_t(i)] = isl.heightAt(o + glm::vec2(float(i), float(j)) * cell);
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const float h00 = h[size_t(j) * size_t(n + 1) + size_t(i)], h10 = h[size_t(j) * size_t(n + 1) + size_t(i + 1)];
            const float h01 = h[size_t(j + 1) * size_t(n + 1) + size_t(i)], h11 = h[size_t(j + 1) * size_t(n + 1) + size_t(i + 1)];
            float dev = 0.0f;
            for (int b = 0; b <= 8; ++b)
                for (int a = 0; a <= 8; ++a) {
                    const float fx = float(a) / 8.0f, fz = float(b) / 8.0f;
                    const float coarse = fx + fz <= 1.0f ? h00 + (h10 - h00) * fx + (h01 - h00) * fz
                                                          : h11 + (h01 - h11) * (1.0f - fx) + (h10 - h11) * (1.0f - fz);
                    dev = std::max(dev, coarse - isl.heightAt(o + (glm::vec2(float(i), float(j)) + glm::vec2(fx, fz)) * cell));
                }
            for (int k = 0; k < 4; ++k) {
                float& d = drop[size_t(j + k / 2) * size_t(n + 1) + size_t(i + k % 2)];
                d = std::max(d, dev + 0.5f);
            }
        }
    MeshBuilder mb;
    const Surfaces& sf = surfaces();
    std::vector<uint32_t> index(size_t(n + 1) * size_t(n + 1), UINT32_MAX);
    auto vert = [&](int i, int j) {
        uint32_t& id = index[size_t(j) * size_t(n + 1) + size_t(i)];
        if (id != UINT32_MAX)
            return id;
        const glm::vec2 p = o + glm::vec2(float(i), float(j)) * cell;
        auto H = [&](int a, int b) {
            a = std::clamp(a, 0, n);
            b = std::clamp(b, 0, n);
            return h[size_t(b) * size_t(n + 1) + size_t(a)];
        };
        const glm::vec3 nrm = glm::normalize(glm::vec3(-(H(i + 1, j) - H(i - 1, j)), 2.0f * cell, -(H(i, j + 1) - H(i, j - 1))));
        float y = H(i, j) - drop[size_t(j) * size_t(n + 1) + size_t(i)];
        const RiverInfo river = isl.river(p);
        if (H(i, j) > kWaterLevel + 0.3f && river.distance > river.halfWidth + 1.5f * cell)
            y = std::max(y, kWaterLevel + 0.3f); // dry land never sinks under the sea (seen as thin "canals" from afar)
        Vertex v;
        v.position = {p.x, y, p.y};
        v.normal = nrm;
        const float hh = H(i, j);
        // The same beaches, dunes, fields and woods as the ground close up, so an island seen
        // across the water (or Kaskaw's own far side) isn't one flat green.
        const float sand = std::max(sandAt(w, p, hh), hh < 2.0f ? smooth(1.6f, 0.2f, hh) * smooth(90.0f, 30.0f, isl.shoreDistance(p)) : 0.0f);
        const float steep = std::sqrt(std::max(0.0f, 1.0f - nrm.y * nrm.y)) / std::max(nrm.y, 0.05f);
        const float mountain = isl.mountainAmount(p);
        const float rock = std::clamp(smooth(0.45f, 0.9f, steep) + mountain * smooth(280.0f, 470.0f, hh) * 0.7f, 0.0f, 1.0f);
        float lush = std::clamp(0.35f + 0.6f * noise2(p / 900.0f, 41) - mountain * 0.35f, 0.0f, 1.0f);
        float woods = 0.0f;
        const glm::vec2 cellAt = glm::floor((p - w.origin()) / w.pitch());
        const BlockKind cellKind = w.blockKind(int(cellAt.x), int(cellAt.y));
        if (sand < 0.5f && hh > kWaterLevel &&
            (cellKind == BlockKind::Rural || cellKind == BlockKind::River || cellKind == BlockKind::Corridor)) {
            const float cover = wild::forestCover(w, p);
            lush = fieldLush(w, p, lush, hh, steep, mountain, cover);
            woods = smooth(0.22f, 0.55f, cover); // far off the shader shows it as the canopy's shaded green
            if (const RiverInfo r = isl.river(p); !r.walled && woods > 0.0f) // (the grassy bank, as close up)
                woods *= smooth(r.halfWidth + 10.0f, r.halfWidth + 70.0f, r.distance);
        }
        v.color = {sand, lush, woods};
        v.material = float(Material::Terrain);
        v.uv = {float(std::max(sf.rock, 0) + 256 * std::max(sf.sand, 0)), rock};
        v.layer = float(sf.grass);
        id = mb.vertex(v);
        return id;
    };
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const float hmax = std::max({h[size_t(j) * size_t(n + 1) + size_t(i)], h[size_t(j) * size_t(n + 1) + size_t(i + 1)],
                                         h[size_t(j + 1) * size_t(n + 1) + size_t(i)], h[size_t(j + 1) * size_t(n + 1) + size_t(i + 1)]});
            if (hmax < kWaterLevel - 4.0f)
                continue; // under deep water
            const uint32_t a = vert(i, j), b = vert(i + 1, j), c = vert(i, j + 1), d = vert(i + 1, j + 1);
            mb.addTriangle(a, c, d);
            mb.addTriangle(a, d, b);
        }
    return std::move(mb.data());
}

redline::MeshData buildWavePatch()
{
    MeshBuilder mb;
    const int rings = 80, segments = 160;
    const float radius = 290.0f;
    for (int r = 0; r <= rings; ++r) {
        const float t = float(r) / float(rings);
        const float rr = radius * t * t; // about 4 cm apart in the middle, 7 m at the edge
        for (int k = 0; k < segments; ++k) {
            const float a = 6.2831853f * float(k) / float(segments);
            mb.vertex({{std::cos(a) * rr, 0.0f, std::sin(a) * rr}, {0, 1, 0}, glm::vec3(1.0f), float(Material::Water)});
        }
    }
    for (int r = 0; r < rings; ++r)
        for (int k = 0; k < segments; ++k) {
            const uint32_t a = uint32_t(r * segments + k), b = uint32_t(r * segments + (k + 1) % segments);
            const uint32_t c = a + uint32_t(segments), d = b + uint32_t(segments);
            mb.addTriangle(a, b, d); // facing up
            mb.addTriangle(a, d, c);
        }
    return std::move(mb.data());
}

redline::MeshData buildWaterPlane(const World& w)
{
    MeshBuilder mb;
    if (w.island().inland())
        return mb.data(); // no sea
    const glm::vec2 c = w.origin() + glm::vec2(w.sizeMetres() * 0.5f);
    const float r = 60000.0f;
    // A grid rather than one quad, so the far edge isn't one enormous triangle,
    // split finer round the city's trenches, which are dug below the lake's
    // level and get holes (roads::RoadNetwork::dryBelowSea).
    const roads::RoadNetwork& net = w.roads();
    std::function<void(float, float, float, float)> cell = [&](float x0, float z0, float x1, float z1) {
        const glm::vec2 lo{x0, z0}, hi{x1, z1}, mid = (lo + hi) * 0.5f;
        if (!net.trenchNear(mid, glm::length(hi - lo) * 0.5f)) {
            mb.quadXZ(x0, z0, x1, z1, kWaterLevel, glm::vec3(1.0f), Material::Water);
            return;
        }
        if (x1 - x0 <= 8.5f) {
            if (!net.dryBelowSea(mid) && !net.dryBelowSea(lo) && !net.dryBelowSea(hi) && !net.dryBelowSea({x0, z1}) &&
                !net.dryBelowSea({x1, z0}))
                mb.quadXZ(x0, z0, x1, z1, kWaterLevel, glm::vec3(1.0f), Material::Water);
            return;
        }
        const float hx = (x0 + x1) * 0.5f, hz = (z0 + z1) * 0.5f;
        cell(x0, z0, hx, hz);
        cell(hx, z0, x1, hz);
        cell(x0, hz, hx, z1);
        cell(hx, hz, x1, z1);
    };
    const int n = 12;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const float x0 = c.x - r + 2.0f * r * float(i) / float(n), x1 = c.x - r + 2.0f * r * float(i + 1) / float(n);
            const float z0 = c.y - r + 2.0f * r * float(j) / float(n), z1 = c.y - r + 2.0f * r * float(j + 1) / float(n);
            cell(x0, z0, x1, z1);
        }
    // Mountain lakes, each at its own level, and the streams running out of them.
    const Island& island = w.island();
    for (const Island::Tarn& t : island.tarns()) {
        const int n = 48;
        const uint32_t centre = mb.vertex({{t.centre.x, t.level, t.centre.y}, {0, 1, 0}, glm::vec3(1.0f), float(Material::Water)});
        for (int i = 0; i < n; ++i) {
            const float a = 6.2831853f * float(i) / float(n);
            const float r = t.radius + 6.0f; // reaches under the shore
            mb.vertex({{t.centre.x + std::cos(a) * r, t.level, t.centre.y + std::sin(a) * r}, {0, 1, 0}, glm::vec3(1.0f),
                       float(Material::Water)});
        }
        for (int i = 0; i < n; ++i)
        {
            mb.addTriangle(centre, centre + 1 + uint32_t((i + 1) % n), centre + 1 + uint32_t(i));
            mb.addTriangle(centre, centre + 1 + uint32_t(i), centre + 1 + uint32_t((i + 1) % n));
        }
    }
    for (const Island::Stream& s : island.streams()) {
        const float hw = s.halfWidth + 1.2f;
        uint32_t prevL = 0, prevR = 0;
        for (size_t i = 0; i < s.points.size(); ++i) {
            const glm::vec2 a = s.points[i > 0 ? i - 1 : 0], b = s.points[std::min(i + 1, s.points.size() - 1)];
            glm::vec2 dir = b - a;
            dir = glm::length(dir) > 1e-4f ? glm::normalize(dir) : glm::vec2(1, 0);
            const glm::vec2 side(-dir.y, dir.x);
            const glm::vec2 p = s.points[i];
            const float y = s.levels[i] - 0.05f;
            const uint32_t l = mb.vertex({{p.x + side.x * hw, y, p.y + side.y * hw}, {0, 1, 0}, glm::vec3(1.0f), float(Material::Water)});
            const uint32_t r = mb.vertex({{p.x - side.x * hw, y, p.y - side.y * hw}, {0, 1, 0}, glm::vec3(1.0f), float(Material::Water)});
            if (i > 0) {
                mb.addTriangle(prevL, l, r);
                mb.addTriangle(prevL, r, prevR);
                mb.addTriangle(prevL, r, l); // both windings: the stream's direction decides which faces up
                mb.addTriangle(prevL, prevR, r);
            }
            prevL = l;
            prevR = r;
        }
    }
    return std::move(mb.data());
}

} // namespace sandbox
