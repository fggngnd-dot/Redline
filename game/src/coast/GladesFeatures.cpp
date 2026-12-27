// The Neverglades' landmarks (map milestone 8): the Grassriver Lookout (a
// concrete observation tower with a spiral ramp, out where the sawgrass is
// widest), Pike's Landing's airboat dock on the Cedar River, backcountry
// chickees (thatched platforms on stilts over the sloughs) and the old
// missile site out on its filled hammock. Placed when the coast is (Coast's
// constructor), built per block like the rest of the coast.
#include "coast/CoastFeatures.h"
#include "coast/GladesFeatures.h"

#include "Island.h"
#include "Random.h"
#include "Surfaces.h"
#include "World.h"
#include "roads/RoadNetwork.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::coast {

using redline::Material;
using redline::MeshBuilder;

namespace {

constexpr float kTau = 6.2831853f;

const glm::vec3 kConcreteCol{0.74f, 0.73f, 0.69f};
const glm::vec3 kThatch{0.56f, 0.47f, 0.29f};
const glm::vec3 kThatchDark{0.42f, 0.35f, 0.22f};
const glm::vec3 kCypressWood{0.52f, 0.4f, 0.29f};
const glm::vec3 kRust{0.45f, 0.3f, 0.2f};

void setLayer(MeshBuilder& mb, size_t first, int layer)
{
    for (size_t i = first; i < mb.data().vertices.size(); ++i)
        mb.data().vertices[i].layer = float(layer);
}

// Frame: x = side, y = up, z = toward `front` (unit, world x/z).
glm::mat3 frameFacing(glm::vec2 front)
{
    const glm::vec2 side(front.y, -front.x);
    return glm::mat3(glm::vec3(side.x, 0, side.y), glm::vec3(0, 1, 0), glm::vec3(front.x, 0, front.y));
}

// A hip roof of palm thatch over (lo..hi) at eave height y, ridge `rise` above.
void thatchRoof(MeshBuilder& mb, glm::vec2 lo, glm::vec2 hi, float y, float rise, bool far)
{
    const glm::vec2 c = (lo + hi) * 0.5f;
    const float ridge = std::max(0.0f, (hi.x - lo.x) - (hi.y - lo.y)) * 0.5f; // along x
    const glm::vec3 r0{c.x - ridge, y + rise, c.y}, r1{c.x + ridge, y + rise, c.y};
    const glm::vec3 a{lo.x, y, lo.y}, b{hi.x, y, lo.y}, d{hi.x, y, hi.y}, e{lo.x, y, hi.y};
    // Outside and underside of each slope (thatch is seen from beneath too).
    auto slope = [&](glm::vec3 p0, glm::vec3 p1, glm::vec3 q1, glm::vec3 q0) {
        mb.quad(p0, p1, q1, q0, kThatch, Material::Plain);
        mb.quad(q0, q1, p1, p0, kThatchDark, Material::Plain);
    };
    slope(b, a, r0, r1); // low-z side
    slope(e, d, r1, r0); // high-z side
    mb.triangle(a, e, r0, kThatch, Material::Plain);
    mb.triangle(r0, e, a, kThatchDark, Material::Plain);
    mb.triangle(d, b, r1, kThatch, Material::Plain);
    mb.triangle(r1, b, d, kThatchDark, Material::Plain);
    if (far)
        return;
    // Ragged fringe: frond tips hanging off the eaves.
    for (float x = lo.x; x < hi.x; x += 0.35f)
        for (float z : {lo.y, hi.y})
            mb.box({x, y - 0.25f, z - 0.03f}, {x + 0.22f, y, z + 0.03f}, kThatchDark, Material::Plain);
    for (float z = lo.y; z < hi.y; z += 0.35f)
        for (float x : {lo.x, hi.x})
            mb.box({x - 0.03f, y - 0.25f, z}, {x + 0.03f, y, z + 0.22f}, kThatchDark, Material::Plain);
}

} // namespace

// ---------------------------------------------------------------- placing

void placeGladesFeatures(const World& world, std::vector<Feature>& out)
{
    const Island& isl = world.island();
    const float water = kWaterLevel;
    auto clearOfRoads = [&](glm::vec2 p, float r) { return !world.roads().onCorridor(p, r); };

    // Pike's Landing's airboat dock: on the Cedar River's east bank, the
    // point of the bank nearest the town's middle.
    if (const Settlement* town = world.settlementAt({1100.0f, 6617.0f})) {
        float best = 1e9f;
        Feature f;
        f.kind = FeatureKind::AirboatDock;
        f.name = "Pike's Landing Airboat Rides";
        for (float a = 0.0f; a < kTau; a += kTau / 180.0f)
            for (float r = 40.0f; r < town->radius + 260.0f; r += 4.0f) {
                const glm::vec2 p = town->centre + r * glm::vec2(std::cos(a), std::sin(a));
                const RiverInfo ri = isl.river(p);
                const float bank = ri.distance - ri.halfWidth;
                if (bank < 3.0f || bank > 7.0f || isl.heightAt(p) < water + 0.2f || !clearOfRoads(p, 10.0f))
                    continue;
                if (r < best) {
                    best = r;
                    f.at = p;
                    // Toward the water: down the river's distance.
                    const RiverInfo rx = isl.river(p + glm::vec2(2.0f, 0.0f)), rz = isl.river(p + glm::vec2(0.0f, 2.0f));
                    const glm::vec2 g{rx.distance - ri.distance, rz.distance - ri.distance};
                    f.seaward = glm::length(g) > 1e-4f ? -glm::normalize(g) : glm::vec2(-1.0f, 0.0f);
                }
                break;
            }
        if (best < 1e8f) {
            f.ground = isl.heightAt(f.at);
            f.size = 26.0f;
            out.push_back(f);
        }
    }

    // The lookout: on the driest ground near the middle of the open sawgrass.
    {
        Feature f;
        f.kind = FeatureKind::LookoutTower;
        f.name = "Grassriver Lookout";
        float best = -1e9f;
        for (float z = 5300.0f; z <= 6100.0f; z += 10.0f)
            for (float x = 1500.0f; x <= 2700.0f; x += 10.0f) {
                const glm::vec2 p{x, z};
                const Island::Glades g = isl.glades(p);
                if (g.wet < 0.9f || !clearOfRoads(p, 40.0f))
                    continue;
                // High enough to stand in (it fills its own footing), far
                // from the middle's want point a little.
                const float h = isl.heightAt(p);
                const float score = h - glm::distance(p, {2050.0f, 5700.0f}) * 0.001f;
                if (h > water + 0.15f && score > best) {
                    best = score;
                    f.at = p;
                }
            }
        if (best > -1e8f) {
            f.ground = isl.heightAt(f.at);
            f.size = 19.5f;
            f.seaward = {0.0f, -1.0f};
            out.push_back(f);
        }
    }

    // Chickees: backcountry camping platforms out on the sloughs, well apart.
    {
        Random rng(0x6C1EEu);
        std::vector<glm::vec2> placed;
        for (int tries = 0; tries < 6000 && placed.size() < 9; ++tries) {
            const glm::vec2 p{rng.range(-1500.0f, 3300.0f), rng.range(5000.0f, 8300.0f)};
            const Island::Glades g = isl.glades(p);
            if (g.slough < 0.7f || g.wet < 0.9f || isl.shoreDistance(p) < 150.0f || !clearOfRoads(p, 60.0f))
                continue;
            const float h = isl.heightAt(p);
            if (h > water - 0.3f || h < water - 1.6f)
                continue;
            bool near = World::airportAt(p, 300.0f);
            for (const glm::vec2& q : placed)
                near = near || glm::distance(p, q) < 700.0f;
            if (near)
                continue;
            placed.push_back(p);
            Feature f;
            f.kind = FeatureKind::Chickee;
            f.name = "Chickee " + std::to_string(placed.size());
            f.at = p;
            f.ground = h;
            f.size = rng.chance(0.35f) ? 2.0f : 1.0f; // single or double
            const float a = rng.range(0.0f, kTau);
            f.seaward = {std::cos(a), std::sin(a)};
            out.push_back(f);
        }
    }

    // The old missile site: a Cold War air-defence battery on a filled hammock
    // in the eastern glades, given up in the 1970s and left to the swamp.
    {
        Feature f;
        f.kind = FeatureKind::MissileSite;
        f.name = "Old Missile Site HM-96";
        float best = 1e9f;
        for (float z = 5200.0f; z <= 6400.0f; z += 20.0f)
            for (float x = 1800.0f; x <= 3300.0f; x += 20.0f) {
                const glm::vec2 p{x, z};
                const Island::Glades g = isl.glades(p);
                if (g.wet < 0.9f || isl.shoreDistance(p) < 350.0f || !clearOfRoads(p, 130.0f))
                    continue;
                const float d = glm::distance(p, {2900.0f, 5500.0f});
                if (d < best && glm::distance(p, {1100.0f, 6617.0f}) > 900.0f) {
                    best = d;
                    f.at = p;
                }
            }
        if (best < 1e8f) {
            f.ground = water + 0.9f; // its fill (Coast::carve)
            f.size = 70.0f;          // the compound's half size
            f.seaward = {0.0f, -1.0f};
            out.push_back(f);
        }
    }
}

float gladesFillRadius(const Feature& f)
{
    switch (f.kind) {
    case FeatureKind::MissileSite: return f.size + 15.0f;
    case FeatureKind::LookoutTower: return 26.0f;
    default: return 0.0f;
    }
}

// ---------------------------------------------------------------- building

void buildAirboatDock(MeshBuilder& mb, const World& world, const Feature& f, bool far)
{
    const Surfaces& sf = surfaces();
    const float water = kWaterLevel;
    const float deck = water + 0.45f; // a floating dock riding on the river
    const size_t first = mb.vertexCount();
    // Built in the dock's frame: z out over the water, x along the bank.
    // Gangway from the bank down to the float, the float along the bank.
    const float bankY = f.ground;
    mb.quad({-0.8f, bankY + 0.1f, -2.0f}, {0.8f, bankY + 0.1f, -2.0f}, {0.8f, deck + 0.3f, 4.0f}, {-0.8f, deck + 0.3f, 4.0f},
            kCypressWood, Material::Plain);
    mb.box({-f.size * 0.5f, deck, 4.0f}, {f.size * 0.5f, deck + 0.3f, 7.0f}, kCypressWood, Material::Plain);
    if (!far) {
        // Float drums, cleats, pilings that hold it.
        for (float x = -f.size * 0.5f + 1.0f; x < f.size * 0.5f; x += 3.0f) {
            mb.box({x - 0.5f, deck - 0.45f, 4.3f}, {x + 0.5f, deck, 6.7f}, {0.2f, 0.3f, 0.5f}, Material::Plain);
            mb.box({x + 1.2f, deck + 0.3f, 6.7f}, {x + 1.5f, deck + 0.42f, 6.85f}, {0.25f, 0.25f, 0.26f}, Material::Metal);
        }
        for (float x : {-f.size * 0.5f, f.size * 0.5f})
            for (float z : {4.0f, 7.0f})
                mb.cylinder({x, water - 2.5f, z}, 0.18f, 5.0f, {0.33f, 0.26f, 0.19f}, Material::Plain, 8);
        // Gangway hand rails.
        for (float x : {-0.8f, 0.8f})
            mb.quad({x, bankY + 1.0f, -2.0f}, {x, bankY + 1.1f, -2.0f}, {x, deck + 1.3f, 4.0f}, {x, deck + 1.2f, 4.0f},
                    kCypressWood, Material::Plain);
    }
    // The ticket chickee on the bank behind it: four cypress posts, a thatch
    // roof, a counter, the hand-painted sign.
    const float g = bankY - 0.1f;
    for (float x : {-2.5f, 2.5f})
        for (float z : {-9.0f, -4.0f})
            mb.cylinder({x, g, z}, 0.14f, 2.7f, kCypressWood, Material::Plain, 7);
    thatchRoof(mb, {-3.2f, -9.8f}, {3.2f, -3.2f}, g + 2.6f, 1.9f, far);
    mb.box({-2.2f, g, -5.0f}, {2.2f, g + 1.05f, -4.4f}, kCypressWood, Material::Plain); // counter
    if (!far) {
        // Sign on two posts by the gangway: white board, red lettering band.
        for (float x : {-2.2f, 2.2f})
            mb.box({x - 0.07f, g, -2.6f}, {x + 0.07f, g + 3.0f, -2.46f}, kCypressWood, Material::Plain);
        mb.box({-2.4f, g + 1.9f, -2.62f}, {2.4f, g + 3.0f, -2.52f}, {0.92f, 0.9f, 0.84f}, Material::Plain);
        mb.box({-2.1f, g + 2.25f, -2.66f}, {2.1f, g + 2.7f, -2.62f}, {0.75f, 0.12f, 0.08f}, Material::Plain);
        // Benches for the queue, a cooler, life vests on a rail.
        mb.box({-6.0f, g + 0.42f, -7.0f}, {-3.6f, g + 0.48f, -6.6f}, kCypressWood, Material::Plain);
        mb.box({3.6f, g + 0.42f, -7.0f}, {6.0f, g + 0.48f, -6.6f}, kCypressWood, Material::Plain);
        mb.box({1.2f, g, -8.6f}, {1.9f, g + 0.5f, -8.1f}, {0.85f, 0.2f, 0.15f}, Material::Plain);
        for (float x = -2.0f; x < 2.0f; x += 0.5f)
            mb.box({x, g + 1.5f, -9.06f}, {x + 0.36f, g + 2.1f, -8.98f}, {0.98f, 0.45f, 0.05f}, Material::Plain);
    }
    setLayer(mb, first, sf.wood);
    mb.transformFrom(first, frameFacing(f.seaward), glm::vec3(f.at.x, 0.0f, f.at.y));
    (void)world;
}

void buildLookoutTower(MeshBuilder& mb, const World& world, const Feature& f, bool far)
{
    const Surfaces& sf = surfaces();
    const float g = std::max(world.island().heightAt(f.at), kWaterLevel + 0.6f) - 0.4f;
    const float top = f.size; // deck height above ground
    const size_t first = mb.vertexCount();
    // The core: a tapering concrete column with the stair inside.
    mb.cylinder({0.0f, 0.0f, 0.0f}, 3.2f, top + 3.0f, kConcreteCol, Material::Concrete, far ? 10 : 24);
    // The deck: a round slab, wider than the ramp, with its parapet and the
    // sun shade over the middle.
    mb.cylinder({0.0f, top - 0.7f, 0.0f}, 12.0f, 0.7f, kConcreteCol, Material::Concrete, far ? 12 : 40);
    mb.cylinder({0.0f, top, 0.0f}, 12.0f, 1.15f, kConcreteCol, Material::Concrete, far ? 12 : 40, false, false);
    mb.cylinder({0.0f, top + 3.0f, 0.0f}, 5.0f, 0.4f, kConcreteCol, Material::Concrete, far ? 10 : 24);
    if (!far) {
        // The parapet's inside face (the outer cylinder faces out only).
        const int n = 40;
        for (int k = 0; k < n; ++k) {
            const float a0 = float(k) / float(n) * kTau, a1 = float(k + 1) / float(n) * kTau;
            const glm::vec3 p0{11.85f * std::cos(a0), top, 11.85f * std::sin(a0)};
            const glm::vec3 p1{11.85f * std::cos(a1), top, 11.85f * std::sin(a1)};
            mb.quad(p0, p1, p1 + glm::vec3(0, 1.15f, 0), p0 + glm::vec3(0, 1.15f, 0), kConcreteCol, Material::Concrete);
            mb.quad(p1 + glm::vec3(0, 1.15f, 0), p0 + glm::vec3(0, 1.15f, 0),
                    glm::vec3(12.0f * std::cos(a0), top + 1.15f, 12.0f * std::sin(a0)),
                    glm::vec3(12.0f * std::cos(a1), top + 1.15f, 12.0f * std::sin(a1)), kConcreteCol, Material::Concrete);
        }
    }
    // The spiral ramp: one and a half turns round the core from the ground
    // to the deck, on columns, with a solid parapet on its outer edge.
    const int segs = far ? 24 : 72;
    const float turns = 1.5f, rin = 6.4f, rout = 9.2f;
    for (int k = 0; k < segs; ++k) {
        const float t0 = float(k) / float(segs), t1 = float(k + 1) / float(segs);
        const float a0 = t0 * turns * kTau, a1 = t1 * turns * kTau;
        const float y0 = 0.3f + t0 * (top - 1.0f), y1 = 0.3f + t1 * (top - 1.0f);
        auto P = [](float r, float a, float y) { return glm::vec3(r * std::cos(a), y, r * std::sin(a)); };
        // Top, underside, outer edge, inner edge.
        mb.quad(P(rin, a0, y0), P(rin, a1, y1), P(rout, a1, y1), P(rout, a0, y0), kConcreteCol, Material::Concrete);
        mb.quad(P(rout, a0, y0 - 0.45f), P(rout, a1, y1 - 0.45f), P(rin, a1, y1 - 0.45f), P(rin, a0, y0 - 0.45f),
                kConcreteCol * 0.85f, Material::Concrete);
        mb.quad(P(rout, a0, y0 - 0.45f), P(rout, a0, y0 + 1.1f), P(rout, a1, y1 + 1.1f), P(rout, a1, y1 - 0.45f),
                kConcreteCol, Material::Concrete);
        mb.quad(P(rout - 0.15f, a1, y1), P(rout - 0.15f, a1, y1 + 1.1f), P(rout - 0.15f, a0, y0 + 1.1f),
                P(rout - 0.15f, a0, y0), kConcreteCol, Material::Concrete);
        mb.quad(P(rin, a1, y1 - 0.45f), P(rin, a1, y1), P(rin, a0, y0), P(rin, a0, y0 - 0.45f), kConcreteCol,
                Material::Concrete);
        if (!far && k % 6 == 3 && y0 > 1.5f) {
            const glm::vec3 c = P((rin + rout) * 0.5f, (a0 + a1) * 0.5f, 0.0f);
            mb.cylinder({c.x, 0.0f, c.z}, 0.35f, (y0 + y1) * 0.5f - 0.45f, kConcreteCol, Material::Concrete, 10);
        }
        // Inner hand rail (steel tube on posts).
        if (!far && k % 3 == 0) {
            const glm::vec3 c = P(rin + 0.1f, a0, y0);
            mb.cylinder(c, 0.03f, 1.0f, {0.5f, 0.52f, 0.54f}, Material::Metal, 5);
        }
    }
    // A bridge from the ramp's top onto the deck, and the shade's columns.
    if (!far) {
        for (int k = 0; k < 6; ++k) {
            const float a = float(k) / 6.0f * kTau;
            mb.cylinder({4.3f * std::cos(a), top, 4.3f * std::sin(a)}, 0.18f, 3.0f, kConcreteCol, Material::Concrete, 8);
        }
        // Interpretive signs at the foot, a bench ring on the deck.
        mb.box({8.0f, 0.0f, -12.0f}, {8.1f, 1.1f, -10.6f}, {0.3f, 0.22f, 0.15f}, Material::Plain);
        mb.box({7.6f, 1.1f, -12.4f}, {8.5f, 1.9f, -10.2f}, {0.28f, 0.36f, 0.22f}, Material::Plain);
        for (int k = 0; k < 8; ++k) {
            const float a = float(k) / 8.0f * kTau + 0.2f;
            const glm::vec2 c{8.8f * std::cos(a), 8.8f * std::sin(a)};
            mb.box({c.x - 0.8f, top + 0.4f, c.y - 0.25f}, {c.x + 0.8f, top + 0.48f, c.y + 0.25f}, kConcreteCol,
                   Material::Concrete);
        }
    }
    setLayer(mb, first, sf.concrete);
    mb.transformFrom(first, glm::mat3(1.0f), glm::vec3(f.at.x, g, f.at.y));
}

void buildChickee(MeshBuilder& mb, const World& world, const Feature& f, bool far)
{
    const Surfaces& sf = surfaces();
    const float water = kWaterLevel;
    const float bed = world.island().heightAt(f.at) - 0.6f;
    const float deck = water + 0.9f;
    const size_t first = mb.vertexCount();
    const int count = int(f.size);
    for (int i = 0; i < count; ++i) {
        const float ox = float(i) * 9.0f;
        // Deck on six cypress poles, the thatch roof on four of them.
        mb.box({ox - 2.4f, deck - 0.2f, -2.4f}, {ox + 2.4f, deck, 2.4f}, kCypressWood, Material::Plain);
        for (float x : {-2.2f, 2.2f})
            for (float z : {-2.2f, 0.0f, 2.2f})
                mb.cylinder({ox + x, bed, z}, 0.13f, deck - bed + (z != 0.0f ? 2.6f : 0.0f), kCypressWood, Material::Plain, 7);
        thatchRoof(mb, {ox - 2.8f, -2.8f}, {ox + 2.8f, 2.8f}, deck + 2.5f, 1.7f, far);
        if (!far) {
            // Rail on three sides, a ladder down to the water on the fourth,
            // the portable toilet box every chickee has.
            mb.box({ox - 2.4f, deck + 0.85f, -2.45f}, {ox + 2.4f, deck + 0.95f, -2.35f}, kCypressWood, Material::Plain);
            mb.box({ox - 2.45f, deck + 0.85f, -2.4f}, {ox - 2.35f, deck + 0.95f, 2.4f}, kCypressWood, Material::Plain);
            mb.box({ox + 2.35f, deck + 0.85f, -2.4f}, {ox + 2.45f, deck + 0.95f, 2.4f}, kCypressWood, Material::Plain);
            for (float y = water - 0.3f; y < deck; y += 0.35f)
                mb.box({ox - 0.5f, y, 2.45f}, {ox + 0.5f, y + 0.05f, 2.55f}, kCypressWood, Material::Plain);
            mb.box({ox + 1.3f, deck, -2.3f}, {ox + 2.2f, deck + 1.0f, -1.4f}, {0.35f, 0.42f, 0.3f}, Material::Plain);
        }
        if (i > 0) // the boardwalk between a double chickee
            mb.box({ox - 6.6f, deck - 0.15f, -0.6f}, {ox - 2.4f, deck - 0.05f, 0.6f}, kCypressWood, Material::Plain);
    }
    setLayer(mb, first, sf.wood);
    mb.transformFrom(first, frameFacing(f.seaward), glm::vec3(f.at.x, 0.0f, f.at.y));
}

void buildMissileSite(MeshBuilder& mb, const World& world, const Feature& f, bool far)
{
    const Surfaces& sf = surfaces();
    const float g = f.ground;
    const float hs = f.size;
    const size_t start = mb.vertexCount();
    // Cracked apron, three earth-bermed missile barns, an assembly building,
    // the guard house, one missile left up on its launcher, a rusted fence.
    size_t first = mb.vertexCount();
    mb.box({-hs + 10.0f, g - 0.3f, -hs + 14.0f}, {hs - 10.0f, g + 0.05f, 10.0f}, {0.6f, 0.59f, 0.55f}, Material::Concrete);
    setLayer(mb, first, sf.concrete);
    first = mb.vertexCount();
    for (int b = 0; b < 3; ++b) {
        const float x0 = -hs + 18.0f + 37.0f * float(b);
        // The barn: a long low block, its roof doors (two leaves over the pit).
        mb.box({x0, g, -hs + 22.0f}, {x0 + 18.0f, g + 4.2f, -hs + 62.0f}, {0.66f, 0.64f, 0.58f}, Material::Concrete);
        mb.box({x0 + 1.0f, g + 4.2f, -hs + 30.0f}, {x0 + 8.9f, g + 4.5f, -hs + 52.0f}, kRust, Material::Metal);
        mb.box({x0 + 9.1f, g + 4.2f, -hs + 30.0f}, {x0 + 17.0f, g + 4.5f, -hs + 52.0f}, kRust * 0.9f, Material::Metal);
        // Earth berms between the barns (blast walls), grassed over.
        if (b < 2) {
            const glm::vec3 berm{0.36f, 0.42f, 0.22f};
            const glm::vec3 a0{x0 + 18.0f, g, -hs + 64.0f}, a1{x0 + 18.0f, g, -hs + 20.0f};
            const glm::vec3 r0{x0 + 27.5f, g + 5.5f, -hs + 20.0f}, r1{x0 + 27.5f, g + 5.5f, -hs + 64.0f};
            const glm::vec3 c0{x0 + 37.0f, g, -hs + 20.0f}, c1{x0 + 37.0f, g, -hs + 64.0f};
            mb.quad(a0, a1, r0, r1, berm, Material::Plain);
            mb.quad(r1, r0, a1, a0, berm, Material::Plain);
            mb.quad(c0, c1, r1, r0, berm, Material::Plain);
            mb.quad(r0, r1, c1, c0, berm, Material::Plain);
        }
    }
    setLayer(mb, first, sf.concreteWall);
    // The missile: a two-stage interceptor standing on its launcher rail,
    // white paint gone chalky, fins and the booster's four big fins.
    first = mb.vertexCount();
    {
        const glm::vec2 c{-hs + 18.0f + 37.0f + 9.0f, -hs + 10.0f};
        mb.box({c.x - 2.5f, g, c.y - 2.5f}, {c.x + 2.5f, g + 1.0f, c.y + 2.5f}, kRust, Material::Metal); // launcher
        mb.box({c.x - 0.25f, g + 1.0f, c.y + 0.7f}, {c.x + 0.25f, g + 12.0f, c.y + 1.0f}, kRust * 0.8f, Material::Metal); // rail
        mb.cylinder({c.x, g + 1.2f, c.y}, 0.55f, 4.2f, {0.82f, 0.8f, 0.74f}, Material::Plain, far ? 8 : 18); // booster
        mb.cylinder({c.x, g + 5.4f, c.y}, 0.42f, 6.0f, {0.86f, 0.84f, 0.78f}, Material::Plain, far ? 8 : 18); // sustainer
        float y = g + 11.4f;
        for (int k = 0; k < 4; ++k) { // the nose: stepped cone
            const float r = 0.4f - 0.09f * float(k);
            mb.cylinder({c.x, y, c.y}, r, 0.5f, {0.86f, 0.84f, 0.78f}, Material::Plain, far ? 8 : 18);
            y += 0.5f;
        }
        if (!far)
            for (int k = 0; k < 4; ++k) {
                const float a = float(k) / 4.0f * kTau + 0.785f;
                const glm::vec2 d{std::cos(a), std::sin(a)};
                const glm::vec2 s{-d.y, d.x};
                auto fin = [&](float y0, float y1, float r0, float r1, float t) {
                    const glm::vec3 b0{c.x + d.x * r0, y0, c.y + d.y * r0}, b1{c.x + d.x * r1, y0 + 0.4f, c.y + d.y * r1};
                    const glm::vec3 t0{c.x + d.x * r0, y1, c.y + d.y * r0};
                    const glm::vec3 off{s.x * t, 0.0f, s.y * t};
                    mb.triangle(b0 + off, b1 + off, t0 + off, {0.8f, 0.78f, 0.72f}, Material::Plain);
                    mb.triangle(t0 - off, b1 - off, b0 - off, {0.8f, 0.78f, 0.72f}, Material::Plain);
                };
                fin(g + 1.3f, g + 3.6f, 0.55f, 1.9f, 0.04f); // booster fins
                fin(g + 9.2f, g + 10.6f, 0.42f, 1.1f, 0.03f);
            }
    }
    setLayer(mb, first, -1);
    // Assembly building, generator house, guard house; the radar tower stub.
    first = mb.vertexCount();
    mb.box({hs - 40.0f, g, -hs + 70.0f}, {hs - 14.0f, g + 6.5f, -hs + 90.0f}, {0.7f, 0.68f, 0.6f}, Material::Concrete);
    mb.box({hs - 40.5f, g + 6.5f, -hs + 69.5f}, {hs - 13.5f, g + 6.9f, -hs + 90.5f}, {0.5f, 0.5f, 0.48f}, Material::Concrete);
    mb.box({-hs + 16.0f, g, -hs + 72.0f}, {-hs + 32.0f, g + 4.0f, -hs + 84.0f}, {0.7f, 0.68f, 0.6f}, Material::Concrete);
    mb.box({-6.0f, g, hs - 16.0f}, {0.0f, g + 3.0f, hs - 11.0f}, {0.82f, 0.8f, 0.72f}, Material::Concrete); // guard house
    setLayer(mb, first, sf.concreteWall);
    if (!far) {
        first = mb.vertexCount();
        // A dog kennel run behind the guard house, the flag pole with no flag.
        mb.box({2.0f, g, hs - 18.0f}, {10.0f, g + 1.8f, hs - 17.9f}, {0.4f, 0.4f, 0.4f}, Material::Metal);
        mb.cylinder({-10.0f, g, hs - 12.0f}, 0.08f, 9.0f, {0.6f, 0.6f, 0.6f}, Material::Metal, 6);
        // Perimeter fence: rusted posts and sagging mesh, a gap where it fell.
        auto run = [&](glm::vec2 a, glm::vec2 b) {
            const float len = glm::length(b - a);
            const glm::vec2 d = (b - a) / len;
            for (float s = 0.0f; s < len; s += 3.0f) {
                const glm::vec2 p = a + d * s;
                if (std::abs(p.x - 30.0f) < 9.0f && p.y > hs - 3.0f)
                    continue; // fallen bit
                mb.box({p.x - 0.04f, g - 0.2f, p.y - 0.04f}, {p.x + 0.04f, g + 2.2f, p.y + 0.04f}, kRust, Material::Metal);
                const glm::vec2 q = p + d * 3.0f;
                const glm::vec2 lo = glm::min(p, q), hi = glm::max(p, q);
                mb.box({lo.x - (std::abs(d.y) > 0.5f ? 0.005f : 0.0f), g + 0.1f, lo.y - (std::abs(d.x) > 0.5f ? 0.005f : 0.0f)},
                       {hi.x + (std::abs(d.y) > 0.5f ? 0.005f : 0.0f), g + 2.0f - 0.12f * std::sin(s * 0.7f),
                        hi.y + (std::abs(d.x) > 0.5f ? 0.005f : 0.0f)},
                       {0.32f, 0.28f, 0.24f}, Material::Metal);
            }
        };
        run({-hs, -hs}, {hs, -hs});
        run({hs, -hs}, {hs, hs});
        run({hs, hs}, {-hs, hs});
        run({-hs, hs}, {-hs, -hs});
        setLayer(mb, first, -1);
    }
    // Everything above was laid out round (0, 0): move it to the site.
    mb.transformFrom(start, glm::mat3(1.0f), glm::vec3(f.at.x, 0.0f, f.at.y));
    (void)world;
}

} // namespace sandbox::coast
