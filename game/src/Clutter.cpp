#include "Clutter.h"
#include "Random.h"
#include "ShyTown.h"
#include "Streets.h"
#include "Weather.h"
#include "timetravel/Era.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using redline::Material;
using redline::MeshBuilder;
using redline::Vertex;

namespace {

constexpr float kPi = 3.14159265f;

// Where a point of the city is, for clutter.
enum class Spot { Nowhere, Gutter, Sidewalk };

struct Place {
    Spot spot = Spot::Nowhere;
    float ground = 0.0f;      // surface height there
    glm::vec2 alongKerb{1.0f, 0.0f}; // the kerb's direction (gutters: litter lines up with it)
    float kerbDistance = 0.0f;
};

// Classifies p: in a city street's gutter (within ~0.7 m of the kerb), on a
// sidewalk (within the sidewalk band of an urban block), or neither.
Place placeAt(const World& w, glm::vec2 p)
{
    Place out;
    const float pitch = w.pitch(), rw = w.roadWidth(), sw = w.settings().sidewalkWidth;
    const glm::vec2 rel = p - w.origin();
    const int bx = int(std::floor(rel.x / pitch)), bz = int(std::floor(rel.y / pitch));
    const float fx = rel.x - float(bx) * pitch, fz = rel.y - float(bz) * pitch;
    const bool roadX = fz < rw, roadZ = fx < rw;
    if (roadX && roadZ)
        return out; // intersections stay clear (traffic sweeps them)
    if (roadX || roadZ) {
        const RoadKind kind = roadX ? w.roadX(bx, bz) : w.roadZ(bx, bz);
        if (kind != RoadKind::Street)
            return out;
        const float f = roadX ? fz : fx;
        const float d = std::min(f, rw - f);
        if (d > 0.9f)
            return out;
        // The block on that side must have a kerb and sidewalk.
        const bool lowSide = f < rw * 0.5f;
        const int obx = roadX ? bx : (lowSide ? bx - 1 : bx);
        const int obz = roadX ? (lowSide ? bz - 1 : bz) : bz;
        if (!streets::hasSidewalk(w, obx, obz))
            return out;
        out.spot = Spot::Gutter;
        out.ground = streets::roadHeight(w, p);
        out.alongKerb = roadX ? glm::vec2(1.0f, 0.0f) : glm::vec2(0.0f, 1.0f);
        out.kerbDistance = d;
        return out;
    }
    if (w.blockKind(bx, bz) != BlockKind::Urban)
        return out;
    const float e = std::min({fx - rw, pitch - fx, fz - rw, pitch - fz});
    if (e > sw - 0.4f || e < 0.15f)
        return out;
    // Level with the street next to it, plus the kerb.
    glm::vec2 street = p;
    if (fx - rw == e)
        street.x -= e + 0.5f;
    else if (pitch - fx == e)
        street.x += e + 0.5f;
    else if (fz - rw == e)
        street.y -= e + 0.5f;
    else
        street.y += e + 0.5f;
    out.spot = Spot::Sidewalk;
    out.ground = streets::roadHeight(w, street) + w.settings().kerbHeight;
    out.alongKerb = (fx - rw == e || pitch - fx == e) ? glm::vec2(0.0f, 1.0f) : glm::vec2(1.0f, 0.0f);
    out.kerbDistance = e;
    return out;
}

// On a road strip (any kind), where loose litter can keep blowing.
bool onRoad(const World& w, glm::vec2 p)
{
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = p - w.origin();
    const int bx = int(std::floor(rel.x / pitch)), bz = int(std::floor(rel.y / pitch));
    const float fx = rel.x - float(bx) * pitch, fz = rel.y - float(bz) * pitch;
    if (fx < rw && fz < rw)
        return w.intersectionKind(bx, bz) != RoadKind::None;
    if (fz < rw)
        return w.roadX(bx, bz) != RoadKind::None;
    if (fx < rw)
        return w.roadZ(bx, bz) != RoadKind::None;
    return false;
}

// ---- The pieces (built around the origin, lying on y = 0) -----------------------

void paperBall(MeshBuilder& mb, Random& r)
{
    const float s = r.range(0.04f, 0.075f);
    const glm::vec3 c = glm::vec3(r.range(0.82f, 0.95f)) * glm::vec3(1.0f, 0.99f, r.range(0.9f, 1.0f));
    mb.ellipsoid({0.0f, s * 0.8f, 0.0f}, glm::vec3(s, s * 0.8f, s * r.range(0.8f, 1.1f)), c, Material::Plain, 6, 4);
}

void cup(MeshBuilder& mb, Random& r, bool crushed, int year = 0)
{
    // Lying on its side: a tapered tube along X, the open end a little wider.
    static const glm::vec3 kColours[] = {{0.92f, 0.9f, 0.86f}, {0.75f, 0.12f, 0.1f}, {0.15f, 0.35f, 0.2f}, {0.85f, 0.75f, 0.55f}};
    glm::vec3 c = kColours[r.range(0, 3)];
    if (!era::since(year, era::kThrowaway))
        c = kColours[0]; // plain waxed paper
    const float len = r.range(0.09f, 0.13f), r0 = 0.028f, r1 = 0.042f;
    const float squash = crushed ? 0.35f : 1.0f;
    std::vector<redline::LoftRing> rings = {{{-len * 0.5f, r0 * squash, 0.0f}, r0, r0 * squash, c},
                                            {{len * 0.5f, r1 * squash, 0.0f}, r1, r1 * squash, c}};
    mb.loft(rings, glm::vec3(0, 0, 1), glm::vec3(0, 1, 0), 8, Material::Plain, true, false);
}

void can(MeshBuilder& mb, Random& r)
{
    static const glm::vec3 kColours[] = {{0.7f, 0.08f, 0.08f}, {0.75f, 0.76f, 0.78f}, {0.1f, 0.25f, 0.6f}, {0.15f, 0.45f, 0.15f}};
    const glm::vec3 c = kColours[r.range(0, 3)];
    const float squash = r.chance(0.4f) ? 0.45f : 1.0f;
    std::vector<redline::LoftRing> rings = {{{-0.06f, 0.033f * squash, 0.0f}, 0.033f, 0.033f * squash, c},
                                            {{0.06f, 0.033f * squash, 0.0f}, 0.033f, 0.033f * squash, c}};
    const size_t first = mb.vertexCount();
    mb.loft(rings, glm::vec3(0, 0, 1), glm::vec3(0, 1, 0), 8, Material::Metal);
    for (size_t i = first; i < mb.vertexCount(); ++i)
        mb.data().vertices[i].uv.x = 0.35f; // painted aluminium: a dull shine
}

void bottle(MeshBuilder& mb, Random& r)
{
    const glm::vec3 c = r.chance(0.5f) ? glm::vec3(0.12f, 0.3f, 0.12f) : glm::vec3(0.35f, 0.2f, 0.08f);
    std::vector<redline::LoftRing> rings = {{{-0.11f, 0.034f, 0.0f}, 0.034f, 0.034f, c},
                                            {{0.04f, 0.034f, 0.0f}, 0.034f, 0.034f, c},
                                            {{0.09f, 0.034f, 0.0f}, 0.014f, 0.014f, c},
                                            {{0.14f, 0.034f, 0.0f}, 0.013f, 0.013f, c}};
    const size_t first = mb.vertexCount();
    mb.loft(rings, glm::vec3(0, 0, 1), glm::vec3(0, 1, 0), 8, Material::Metal);
    for (size_t i = first; i < mb.vertexCount(); ++i)
        mb.data().vertices[i].uv.x = 0.08f; // glass: glossy
}

void sheet(MeshBuilder& mb, Random& r, float w, float d, const glm::vec3& c)
{
    // Two panels with a soft fold, lifted a touch off the ground.
    const float lift = r.range(0.005f, 0.03f);
    const glm::vec3 a(-w * 0.5f, 0.004f, -d * 0.5f), b(w * 0.5f, 0.004f, -d * 0.5f);
    const glm::vec3 m0(-w * 0.5f, 0.004f + lift, 0.0f), m1(w * 0.5f, 0.004f + lift, 0.0f);
    const glm::vec3 e(-w * 0.5f, 0.004f, d * 0.5f), f(w * 0.5f, 0.004f, d * 0.5f);
    mb.quad(a, m0, m1, b, c, Material::Plain);
    mb.quad(m0, e, f, m1, c * 0.96f, Material::Plain);
}

void leaf(MeshBuilder& mb, Random& r)
{
    static const glm::vec3 kColours[] = {{0.45f, 0.25f, 0.08f}, {0.6f, 0.38f, 0.1f}, {0.55f, 0.18f, 0.06f}, {0.42f, 0.36f, 0.14f}};
    const glm::vec3 c = kColours[r.range(0, 3)] * r.range(0.8f, 1.1f);
    const float l = r.range(0.07f, 0.13f), w = l * r.range(0.45f, 0.7f);
    const float curl = r.range(0.004f, 0.015f);
    mb.quad({-l * 0.5f, 0.003f + curl, 0.0f}, {0.0f, 0.003f, w * 0.5f}, {l * 0.5f, 0.003f + curl, 0.0f}, {0.0f, 0.003f, -w * 0.5f}, c,
            Material::Plain);
}

void bag(MeshBuilder& mb, Random& r)
{
    // A plastic shopping bag, balled up and half flat.
    const glm::vec3 c = r.chance(0.6f) ? glm::vec3(0.9f, 0.9f, 0.88f) : glm::vec3(0.08f, 0.08f, 0.09f);
    const float s = r.range(0.1f, 0.16f);
    mb.ellipsoid({0.0f, s * 0.3f, 0.0f}, glm::vec3(s, s * 0.32f, s * r.range(0.7f, 1.0f)), c, Material::Plain, 7, 4);
    mb.ellipsoid({s * 0.6f, s * 0.2f, s * 0.2f}, glm::vec3(s * 0.45f, s * 0.22f, s * 0.35f), c * 0.95f, Material::Plain, 6, 3);
}

void takeaway(MeshBuilder& mb, Random& r)
{
    // A takeaway box or a crushed cardboard carton.
    if (r.chance(0.5f)) {
        const glm::vec3 c = r.chance(0.5f) ? glm::vec3(0.93f, 0.92f, 0.88f) : glm::vec3(0.75f, 0.15f, 0.1f);
        mb.box({-0.08f, 0.0f, -0.06f}, {0.08f, r.range(0.04f, 0.07f), 0.06f}, c, Material::Plain);
    } else {
        sheet(mb, r, r.range(0.3f, 0.5f), r.range(0.4f, 0.6f), glm::vec3(0.55f, 0.42f, 0.28f));
    }
}

void butts(MeshBuilder& mb, Random& r)
{
    const int n = r.range(2, 6);
    for (int i = 0; i < n; ++i) {
        const size_t first = mb.vertexCount();
        const glm::vec3 c = r.chance(0.6f) ? glm::vec3(0.85f, 0.6f, 0.3f) : glm::vec3(0.9f, 0.88f, 0.82f);
        mb.box({-0.012f, 0.0f, -0.004f}, {0.012f, 0.008f, 0.004f}, c, Material::Plain);
        const float yaw = r.range(0.0f, 2.0f * kPi);
        const glm::mat3 rot = glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0)));
        mb.transformFrom(first, rot, {r.range(-0.12f, 0.12f), 0.0f, r.range(-0.12f, 0.12f)});
    }
}

// One piece of litter at `pos`, lined up loosely with the kerb. `year` (0 = today): before the throwaway
// age, newspaper and bottles where there would be plastic bags and takeaway boxes.
void piece(MeshBuilder& mb, Random& r, Spot spot, const glm::vec3& pos, glm::vec2 kerb, int year)
{
    const size_t first = mb.vertexCount();
    const float roll = r.unit();
    if (spot == Spot::Gutter) {
        if (roll < 0.34f) {
            // A drift of leaves against the kerb.
            const int n = r.range(5, 14);
            for (int i = 0; i < n; ++i) {
                const size_t f0 = mb.vertexCount();
                leaf(mb, r);
                const glm::mat3 rot = glm::mat3_cast(glm::angleAxis(r.range(0.0f, 2.0f * kPi), glm::vec3(0, 1, 0)));
                mb.transformFrom(f0, rot, {r.range(-0.35f, 0.35f), float(i) * 0.0008f, r.range(-0.12f, 0.12f)});
            }
        } else if (roll < 0.46f) paperBall(mb, r);
        else if (roll < 0.56f) cup(mb, r, r.chance(0.5f), year);
        else if (roll < 0.64f) can(mb, r);
        else if (roll < 0.69f) bottle(mb, r);
        else if (roll < 0.78f || (roll < 0.93f && !era::since(year, era::kThrowaway))) sheet(mb, r, r.range(0.2f, 0.32f), r.range(0.25f, 0.4f), glm::vec3(r.range(0.7f, 0.85f)));
        else if (roll < 0.86f) bag(mb, r);
        else if (roll < 0.93f) takeaway(mb, r);
        else butts(mb, r);
    } else {
        if (roll < 0.3f) butts(mb, r);
        else if (roll < 0.5f) paperBall(mb, r);
        else if (roll < 0.65f) cup(mb, r, true, year);
        else if (roll < 0.8f) {
            for (int i = 0, n = r.range(1, 4); i < n; ++i) {
                const size_t f0 = mb.vertexCount();
                leaf(mb, r);
                mb.transformFrom(f0, glm::mat3_cast(glm::angleAxis(r.range(0.0f, 2.0f * kPi), glm::vec3(0, 1, 0))),
                                 {r.range(-0.3f, 0.3f), 0.0f, r.range(-0.3f, 0.3f)});
            }
        } else sheet(mb, r, r.range(0.08f, 0.14f), r.range(0.06f, 0.1f), glm::vec3(0.88f, 0.86f, 0.8f)); // a receipt or flyer
    }
    // Mostly lined up with the kerb (the water and the sweepers push it that way).
    const float kerbYaw = std::atan2(kerb.y, kerb.x);
    const float yaw = spot == Spot::Gutter && r.chance(0.7f) ? -kerbYaw + r.range(-0.4f, 0.4f) : r.range(0.0f, 2.0f * kPi);
    mb.transformFrom(first, glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0))), pos);
}

} // namespace

float litterAmount(const World& world, glm::vec2 p)
{
    float a = 0.15f + 0.55f * std::clamp(world.density(p), 0.0f, 1.0f);
    if (const District* d = world.districtAt(p)) {
        if (d->kind == DistrictKind::Industrial)
            a += 0.35f;
        else if (d->kind == DistrictKind::Bungalow)
            a -= 0.12f;
        else if (d->kind == DistrictKind::Downtown)
            a += 0.1f;
    }
    // Some streets are simply worse kept: patches a few blocks across.
    const uint64_t h = mixHash(uint64_t(int(std::floor(p.x / 230.0f)) + 100000), uint64_t(int(std::floor(p.y / 230.0f)) + 100000));
    a *= 0.7f + 0.6f * float(h & 0xFFFF) / 65535.0f;
    return std::clamp(a, 0.0f, 1.0f);
}

redline::MeshData clutterCell(const World& w, int cx, int cz, int* pieces)
{
    MeshBuilder mb;
    const float cell = ClutterField::kCell;
    const glm::vec2 lo = w.origin() + glm::vec2(float(cx), float(cz)) * cell;
    // Seeded by the cell's number in the 15 km world (Random.h legacyBlock).
    const int shift = int(std::lround(kLegacyBlockShift * 78.0f / cell));
    Random r(mixHash(mixHash(w.settings().seed, uint64_t(int64_t(cx - shift)) + 77777), uint64_t(int64_t(cz - shift)) + 31337));
    const float litter = litterAmount(w, lo + glm::vec2(cell * 0.5f));
    // Tries scatter over the cell; most land nowhere useful (roads, roofs, yards).
    const int tries = 170;
    int placed = 0;
    for (int i = 0; i < tries; ++i) {
        const glm::vec2 p = lo + glm::vec2(r.unit(), r.unit()) * cell;
        const Place at = placeAt(w, p);
        if (at.spot == Spot::Nowhere)
            continue;
        // Gutters collect most of it, hard against the kerb; sidewalks get swept.
        const float keep = at.spot == Spot::Gutter ? litter * (1.0f - 0.8f * at.kerbDistance / 0.9f) * 2.2f : litter * 0.2f;
        if (!r.chance(keep))
            continue;
        piece(mb, r, at.spot, glm::vec3(p.x, at.ground, p.y), at.alongKerb, w.settings().year);
        ++placed;
    }
    if (pieces)
        *pieces = placed;
    return std::move(mb.data());
}

ClutterField::ClutterField(bool meshes) : m_meshes(meshes)
{
    if (!meshes)
        return;
    {
        MeshBuilder mb;
        Random r(5);
        sheet(mb, r, 0.24f, 0.3f, glm::vec3(0.86f, 0.85f, 0.8f));
        m_sheet = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        Random r(9);
        cup(mb, r, false);
        mb.transformFrom(0, glm::mat3(1.0f), {0.0f, -0.035f, 0.0f}); // round its own axis, so it can roll
        m_cup = std::make_unique<redline::Mesh>(mb.data());
    }
    // Autumn leaves in the air: a maple-ish blade with a fold down the midrib,
    // both faces. Sugar-maple gold, orange, red maple red, oak brown, a late green-yellow.
    static const glm::vec3 kLeafColours[5] = {
        {0.78f, 0.55f, 0.06f}, {0.8f, 0.33f, 0.05f}, {0.62f, 0.1f, 0.05f}, {0.36f, 0.22f, 0.09f}, {0.6f, 0.6f, 0.12f}};
    for (int k = 0; k < 5; ++k) {
        MeshBuilder mb;
        const glm::vec3 c = kLeafColours[k];
        const float l = 0.12f, w = 0.1f, fold = 0.015f; // a sugar maple's 10-15 cm
        const glm::vec3 tip(0.0f, 0.0f, l * 0.55f), stem(0.0f, 0.0f, -l * 0.45f);
        const glm::vec3 left(-w * 0.5f, fold, 0.0f), right(w * 0.5f, fold, 0.0f);
        const glm::vec3 lobeL(-w * 0.32f, fold * 0.6f, l * 0.32f), lobeR(w * 0.32f, fold * 0.6f, l * 0.32f);
        mb.quad(stem, left, lobeL, tip, c, Material::Plain);
        mb.quad(stem, tip, lobeR, right, c * 0.93f, Material::Plain);
        mb.quad(stem, tip, lobeL, left, c * 0.85f, Material::Plain); // underside
        mb.quad(stem, right, lobeR, tip, c * 0.8f, Material::Plain);
        m_leafMesh[k] = std::make_unique<redline::Mesh>(mb.data());
    }
}

std::vector<glm::vec3> ClutterField::airLeafPositions() const
{
    std::vector<glm::vec3> out;
    for (const Leaf& l : m_leaves)
        if (!l.down)
            out.push_back(l.position);
    return out;
}

int ClutterField::leavesInAir() const
{
    int n = 0;
    for (const Leaf& l : m_leaves)
        n += l.down ? 0 : 1;
    return n;
}

// ---- Autumn leaves (S11) ---------------------------------------------------------
//
// A falling broadleaf leaf doesn't drop straight: it sinks at about 1 m/s,
// swinging side to side every second or so (gliding down one way, stalling,
// sliding back: the classic "falling leaf"), now and then tipping over into a
// tumble, and drifting with the wind, which it follows almost perfectly.
// Once down it lies; dry leaves start to skitter across pavement in a breeze
// of ~4 m/s and roll in eddies in a gale, gathering against kerbs and walls.
// Wet leaves stay put.

void ClutterField::updateLeaves(const World& world, const glm::vec3& view, float time, float dt)
{
    const glm::vec2 v2(view.x, view.z);
    const Autumn& a = m_autumn;
    auto groundAt = [&](glm::vec2 p, bool* blocked) {
        const Place at = placeAt(world, p);
        if (at.spot != Spot::Nowhere)
            return at.ground;
        if (onRoad(world, p))
            return streets::roadHeight(world, p);
        if (blocked)
            *blocked = true;
        return world.groundHeight(p);
    };
    m_leaves.erase(std::remove_if(m_leaves.begin(), m_leaves.end(),
                                  [&](const Leaf& l) {
                                      return (l.down && l.life <= 0.0f) ||
                                             glm::length(glm::vec2(l.position.x, l.position.z) - v2) > kLooseRange * 1.2f;
                                  }),
                   m_leaves.end());
    const glm::vec3 windHere = windAt(view, time);
    const float windSpeed = glm::length(glm::vec2(windHere.x, windHere.z));
    auto colourFor = [&](Random& r) {
        if (!r.chance(0.15f + 0.85f * a.fresh))
            return 3;
        const float u = r.range(0.0f, 1.0f);
        return u < 0.45f ? 0 : (u < 0.7f ? 1 : (u < 0.88f ? 2 : (u < 0.95f ? 4 : 3)));
    };
    // Off the trees: ~20 leaves a second in sight at a windy peak under trees.
    if (a.onTrees > 0.01f)
        // Even on a still day in the drop a leaf lets go every few seconds per tree.
        // A gust shakes loose the ripe ones (the local wind: the sim's leafFall
        // follows the weather's, this follows the gusts at the camera).
        {
            const float underway = a.onTrees < 0.97f && a.onTrees > 0.02f ? 1.0f : 0.0f;
            const float gusts = std::clamp((windSpeed - 3.0f) / 9.0f, 0.0f, 1.0f);
            m_leafSpawn += dt * 40.0f * a.trees * std::min(1.0f, a.falling + underway * (0.1f + 0.5f * gusts));
        }
    while (m_leafSpawn > 1.0f && int(m_leaves.size()) < kMaxLeaves) {
        m_leafSpawn -= 1.0f;
        Random r(mixHash(uint64_t(m_nextSeed++), 41));
        // Upwind and around, so they drift into view.
        const glm::vec2 up = windSpeed > 0.5f ? -glm::vec2(windHere.x, windHere.z) / windSpeed : glm::vec2(0.0f);
        // A leaf takes ~7 s to come down from a crown: in a wind it lets go that far upwind.
        const glm::vec2 p = v2 + up * r.range(0.0f, std::min(windSpeed * 6.0f, kLooseRange * 0.9f)) +
                            glm::vec2(r.range(-1.0f, 1.0f), r.range(-1.0f, 1.0f)) * 13.0f;
        Leaf l;
        const float g = groundAt(p, nullptr);
        l.position = glm::vec3(p.x, g + r.range(3.5f, 12.0f), p.y);
        const float ang = r.range(0.0f, 2.0f * kPi);
        l.swingDir = glm::vec2(std::cos(ang), std::sin(ang));
        l.phase = r.range(0.0f, 2.0f * kPi);
        l.rate = r.range(3.2f, 5.5f);   // rad/s: a swing every ~1.2-2 s
        l.amp = r.range(0.25f, 0.6f);   // m
        l.sink = r.range(0.8f, 1.4f);   // m/s
        l.yaw = r.range(0.0f, 2.0f * kPi);
        l.tumbleRate = r.chance(0.25f) ? r.range(6.0f, 12.0f) : 0.0f;
        l.colour = colourFor(r);
        l.seed = m_nextSeed;
        m_leaves.push_back(l);
    }
    if (m_leafSpawn > 1.0f)
        m_leafSpawn = 1.0f;
    // Off the ground: a dry breeze picks leaves up from the carpet.
    const float dryCarpet = a.onGround * (1.0f - std::clamp(a.wet, 0.0f, 1.0f));
    m_blowSpawn += dt * 14.0f * dryCarpet * std::clamp((windSpeed - 3.5f) / 6.0f, 0.0f, 1.5f);
    while (m_blowSpawn > 1.0f && int(m_leaves.size()) < kMaxLeaves) {
        m_blowSpawn -= 1.0f;
        Random r(mixHash(uint64_t(m_nextSeed++), 43));
        const glm::vec2 up = windSpeed > 0.1f ? -glm::vec2(windHere.x, windHere.z) / windSpeed : glm::vec2(1.0f, 0.0f);
        const glm::vec2 p = v2 + up * r.range(2.0f, 16.0f) + glm::vec2(-up.y, up.x) * r.range(-12.0f, 12.0f);
        bool blocked = false;
        const float g = groundAt(p, &blocked);
        if (blocked)
            continue;
        Leaf l;
        l.position = glm::vec3(p.x, g, p.y);
        l.down = true;
        l.life = r.range(4.0f, 10.0f);
        l.yaw = r.range(0.0f, 2.0f * kPi);
        l.colour = colourFor(r);
        l.seed = m_nextSeed;
        m_leaves.push_back(l);
    }
    if (m_blowSpawn > 1.0f)
        m_blowSpawn = 1.0f;

    for (Leaf& l : m_leaves) {
        const glm::vec3 wind = windAt(l.position, time);
        if (!l.down) {
            l.phase += l.rate * dt;
            const float s = std::sin(l.phase), c = std::cos(l.phase);
            // Fastest through the bottom of each swing, almost hanging at its ends.
            const float sinkNow = l.sink * (0.55f + 0.9f * c * c);
            const glm::vec2 swing = l.swingDir * (l.amp * l.rate * c);
            glm::vec3 vel(wind.x * 0.95f + swing.x, -sinkNow, wind.z * 0.95f + swing.y);
            // Gust updrafts hold a leaf aloft for a moment.
            vel.y += 0.6f * std::max(0.0f, std::sin(time * 1.3f + float(l.seed))) * std::min(1.0f, glm::length(wind) / 8.0f);
            l.tilt = 0.7f * s;
            l.tumble += l.tumbleRate * dt;
            l.yaw += 0.4f * dt * (l.seed % 2 ? 1.0f : -1.0f);
            l.velocity = vel;
            glm::vec3 next = l.position + vel * dt;
            bool blocked = false;
            const float g = groundAt(glm::vec2(next.x, next.z), &blocked);
            if (next.y <= g + 0.01f) {
                next.y = g + 0.01f;
                l.down = true;
                l.velocity = glm::vec3(0.0f);
                l.tilt = 0.0f;
                l.tumble = 0.0f;
                l.life = 3.0f + float(l.seed % 6); // then it's part of the carpet (the ground shader's leaves)
            }
            l.position = next;
            continue;
        }
        // On the ground.
        l.life -= dt;
        const float ws = glm::length(glm::vec2(wind.x, wind.z));
        const float moving = std::clamp((ws - 3.5f) / 3.0f, 0.0f, 1.0f) * (1.0f - std::clamp(a.wet, 0.0f, 1.0f));
        const glm::vec3 target(wind.x * 0.45f * moving, 0.0f, wind.z * 0.45f * moving);
        l.velocity += (target - l.velocity) * std::min(1.0f, dt * 2.0f);
        const float gust = std::sin(time * 2.1f + float(l.seed) * 1.7f) * std::sin(time * 0.7f + float(l.seed));
        if (l.hop <= 0.0f && moving > 0.5f && gust > 0.8f)
            l.hopSpeed = 0.5f + 0.15f * ws;
        l.hopSpeed -= 4.0f * dt;
        l.hop = std::max(0.0f, l.hop + l.hopSpeed * dt);
        if (l.hop <= 0.0f)
            l.hopSpeed = 0.0f;
        const float speed = glm::length(glm::vec2(l.velocity.x, l.velocity.z));
        if (speed < 0.02f)
            continue;
        if (moving > 0.0f)
            l.life = std::max(l.life, 2.0f); // a moving leaf stays in play
        glm::vec3 next = l.position + l.velocity * dt;
        bool blocked = false;
        const float g = groundAt(glm::vec2(next.x, next.z), &blocked);
        if (blocked) { // against a wall or fence: it gathers there
            l.velocity = glm::vec3(0.0f);
            continue;
        }
        next.y = g + 0.01f;
        m_leafTravel += glm::length(glm::vec2(next.x - l.position.x, next.z - l.position.z));
        l.position = next;
        l.tumble += speed * 9.0f * dt; // cartwheels along on its edge
        l.yaw = std::atan2(l.velocity.x, l.velocity.z);
    }
}

void ClutterField::update(const World& world, const glm::vec3& view, float time, float dt, int budget)
{
    const glm::vec2 o = world.origin();
    const int vx = int(std::floor((view.x - o.x) / kCell)), vz = int(std::floor((view.z - o.y) / kCell));
    const int reach = int(std::ceil(kRange / kCell)) + 1;
    for (auto it = m_cells.begin(); it != m_cells.end();) {
        const glm::vec2 c = o + (glm::vec2(float(it->first.first), float(it->first.second)) + 0.5f) * kCell;
        if (glm::length(c - glm::vec2(view.x, view.z)) > kRange + kCell * 2.5f)
            it = m_cells.erase(it);
        else
            ++it;
    }
    std::vector<std::pair<float, std::pair<int, int>>> missing;
    for (int z = vz - reach; z <= vz + reach; ++z)
        for (int x = vx - reach; x <= vx + reach; ++x) {
            const glm::vec2 c = o + (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
            const float d = glm::length(c - glm::vec2(view.x, view.z));
            if (d > kRange + kCell * 0.75f || m_cells.count({x, z}))
                continue;
            missing.push_back({d, {x, z}});
        }
    std::sort(missing.begin(), missing.end());
    for (size_t k = 0; k < missing.size() && int(k) < budget; ++k) {
        Cell cell;
        redline::MeshData data = clutterCell(world, missing[k].second.first, missing[k].second.second);
        if (!data.indices.empty() && m_meshes)
            cell.mesh = std::make_unique<redline::Mesh>(data);
        m_cells.emplace(missing[k].second, std::move(cell));
    }

    // ---- Loose paper and cups in the wind ----
    if (dt <= 0.0f)
        return;
    if (glm::length(glm::vec2(view.x, view.z) - m_leafView) > kLooseRange) // a jump: warm up again there
        m_leafWarm = false;
    m_leafView = glm::vec2(view.x, view.z);
    if (m_autumn.onTrees > 0.0f || m_autumn.onGround > 0.0f || !m_leaves.empty()) {
        // Arriving (a new game, a load, a jump): run the last ten seconds so the
        // air is already full of leaves, not filling from the treetops.
        if (!m_leafWarm)
            for (int k = 0; k < 50; ++k)
                updateLeaves(world, view, time - 10.0f + 0.2f * float(k), 0.2f);
        m_leafWarm = true;
        updateLeaves(world, view, time, dt);
    }
    const glm::vec2 v2(view.x, view.z);
    // Forget what blew away or was left behind.
    m_loose.erase(std::remove_if(m_loose.begin(), m_loose.end(),
                                 [&](const Loose& l) { return glm::length(glm::vec2(l.position.x, l.position.z) - v2) > kLooseRange * 1.3f; }),
                  m_loose.end());
    const glm::vec3 windHere = windAt(view, time);
    const float windSpeed = glm::length(windHere);
    // A breeze lifts a piece now and then; a gale keeps them coming.
    m_spawnClock += dt * std::clamp((windSpeed - 2.5f) / 4.0f, 0.0f, 3.0f);
    while (m_spawnClock > 1.0f && int(m_loose.size()) < kMaxLoose) {
        m_spawnClock -= 1.0f;
        const uint32_t seed = m_nextSeed++;
        Random r(mixHash(uint64_t(seed), 99));
        // Upwind of the camera, so it blows past.
        const glm::vec2 up = windSpeed > 0.1f ? -glm::vec2(windHere.x, windHere.z) / windSpeed : glm::vec2(1.0f, 0.0f);
        for (int attempt = 0; attempt < 12; ++attempt) {
            const float a = r.range(-1.2f, 1.2f);
            const glm::vec2 dir(up.x * std::cos(a) - up.y * std::sin(a), up.x * std::sin(a) + up.y * std::cos(a));
            const glm::vec2 p = v2 + dir * r.range(6.0f, kLooseRange * 0.8f);
            const Place at = placeAt(world, p);
            if (at.spot == Spot::Nowhere || !r.chance(0.3f + litterAmount(world, p)))
                continue;
            Loose l;
            l.position = glm::vec3(p.x, at.ground, p.y);
            l.kind = r.chance(0.7f) ? 0 : 1;
            l.yaw = r.range(0.0f, 2.0f * kPi);
            l.seed = seed;
            m_loose.push_back(l);
            break;
        }
    }
    if (m_spawnClock > 1.0f)
        m_spawnClock = 1.0f;
    for (Loose& l : m_loose) {
        const glm::vec3 wind = windAt(l.position, time);
        const float ws = glm::length(wind);
        // Paper catches the air far better than a cup; nothing moves below a light breeze.
        const float grip = l.kind == 0 ? 0.75f : 0.45f;
        const float moving = std::clamp((ws - 2.0f) / 3.0f, 0.0f, 1.0f);
        const glm::vec3 target = wind * grip * moving;
        l.velocity += (target - l.velocity) * std::min(1.0f, dt * (l.hop > 0.0f ? 2.5f : 1.2f));
        // Gusts flip a sheet up into the air for a moment.
        const float gust = std::sin(time * 1.7f + float(l.seed) * 2.3f) * std::sin(time * 0.6f + float(l.seed));
        if (l.hop <= 0.0f && l.kind == 0 && ws > 5.0f && gust > 0.85f)
            l.hopSpeed = 0.6f + 0.2f * (ws - 5.0f);
        l.hopSpeed -= 3.0f * dt; // paper falls slowly (air drag)
        l.hop = std::max(0.0f, l.hop + l.hopSpeed * dt);
        if (l.hop <= 0.0f)
            l.hopSpeed = 0.0f;
        glm::vec3 next = l.position + l.velocity * dt;
        const Place at = placeAt(world, glm::vec2(next.x, next.z));
        // Against a building or onto a lawn: it catches there.
        if (at.spot == Spot::Nowhere && !onRoad(world, glm::vec2(next.x, next.z))) {
            l.velocity = glm::vec3(0.0f);
            continue;
        }
        if (at.spot != Spot::Nowhere)
            next.y = at.ground;
        else
            next.y = streets::roadHeight(world, glm::vec2(next.x, next.z));
        m_travel += glm::length(glm::vec2(next.x - l.position.x, next.z - l.position.z));
        l.position = next;
        const float speed = glm::length(glm::vec2(l.velocity.x, l.velocity.z));
        l.spin = speed * (l.kind == 0 ? 1.5f : 6.0f);
        l.roll += l.spin * dt;
        if (speed > 0.2f)
            l.yaw = std::atan2(l.velocity.x, l.velocity.z);
    }
}

std::vector<glm::vec3> ClutterField::loosePositions() const
{
    std::vector<glm::vec3> out;
    for (const Loose& l : m_loose)
        out.push_back(l.position + glm::vec3(0.0f, l.hop, 0.0f));
    return out;
}

void ClutterField::draw(std::vector<redline::MeshInstance>& instances, const glm::vec3& view) const
{
    for (const auto& [key, cell] : m_cells) {
        if (!cell.mesh)
            continue;
        const redline::Bounds& b = cell.mesh->bounds();
        const glm::vec3 c = (b.min + b.max) * 0.5f;
        if (glm::length(glm::vec2(c.x - view.x, c.z - view.z)) > kRange + kCell)
            continue;
        instances.push_back({cell.mesh.get(), glm::mat3(1.0f), glm::vec3(0.0f), glm::vec4(0.0f, 0.0f, 0.0f, 128.0f)});
    }
    if (!m_meshes)
        return;
    for (const Loose& l : m_loose) {
        const glm::quat yaw = glm::angleAxis(l.yaw, glm::vec3(0, 1, 0));
        glm::quat q;
        if (l.kind == 0) // a sheet flutters: tips and flaps as it goes
            q = yaw * glm::angleAxis(0.35f * std::sin(l.roll), glm::vec3(1, 0, 0)) * glm::angleAxis(0.25f * std::sin(l.roll * 1.7f), glm::vec3(0, 0, 1));
        else             // a cup rolls along its side
            q = yaw * glm::angleAxis(l.roll, glm::vec3(1, 0, 0));
        const glm::vec3 lift(0.0f, l.hop + (l.kind == 1 ? 0.035f : 0.0f), 0.0f);
        instances.push_back({(l.kind == 0 ? m_sheet : m_cup).get(), glm::mat3_cast(q), l.position + lift});
    }
    for (const Leaf& l : m_leaves) {
        const glm::vec3 swingAxis(l.swingDir.y, 0.0f, -l.swingDir.x);
        glm::quat q = glm::angleAxis(l.tilt, swingAxis) * glm::angleAxis(l.yaw, glm::vec3(0, 1, 0));
        if (l.tumble != 0.0f)
            q = q * glm::angleAxis(l.tumble, glm::vec3(0, 0, 1));
        instances.push_back({m_leafMesh[l.colour].get(), glm::mat3_cast(q), l.position + glm::vec3(0.0f, l.hop, 0.0f)});
    }
}

} // namespace sandbox
