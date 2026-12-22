// The underground sites' geometry: rooms as inward-facing shells (with holes
// where they open into each other), the stairs, the fittings, and what shows
// above ground (a cellar's mound and doors' curb, the bunker's headhouse, vent
// stack, antenna and escape hatch). Built in each site's own frame, then turned
// into the world.
//
// Inside surfaces are Material::Plain, not Material::Interior: the renderer
// lights Interior as a room with its lights on, always. Plain inside one of
// the site's IndoorVolumes (UndergroundSystem::lighting) gets that room's
// light instead, so a bunker with its generator off is really dark.

#include "underground/Underground.h"
#include "underground/UgBuild.h"

#include "GroundMeshes.h"
#include "Random.h"
#include "Surfaces.h"
#include "World.h"
#include "gear/GearProps.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <string>
#include <unordered_map>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <redline/MeshBuilder.h>
#include <redline/Textures.h>

namespace sandbox::underground {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;
using redline::Vertex;

namespace {

using namespace build;

// ---- The storm cellar --------------------------------------------------------------------

void buildCellar(MeshBuilder& mb, const World& w, const Site& s, bool far)
{
    const float F = -2.3f, hw = 1.4f, z0 = 2.45f, z1 = 6.45f, spring = -0.6f, apex = 0.2f;
    const float sh = 0.65f, run = 2.2f, lowC = 0.3f, highC = 0.85f;
    const Surfaces& sf = surfaces();
    const int concrete = sf.concreteWall;

    // ---- Above ground: the mound, the stair walls and the headwall.
    {
        // An earth mound over the vault, easing back into the yard at the cut's edge.
        const float mx = 3.6f, mz0 = -0.35f, mz1 = 8.4f, step = 0.3f;
        const int nx = int(std::round(2.0f * mx / step)), nz = int(std::round((mz1 - mz0) / step));
        auto bump = [&](float x, float z) {
            auto ease = [](float t) {
                t = std::clamp(t, 0.0f, 1.0f);
                return t * t * (3.0f - 2.0f * t);
            };
            const float across = ease((mx - std::abs(x)) / 1.9f);
            const float along = std::min(ease((z - 2.0f) / 1.1f), ease((mz1 - z) / 2.0f));
            return 1.05f * across * along;
        };
        std::vector<uint32_t> ids(size_t(nx + 1) * size_t(nz + 1));
        for (int j = 0; j <= nz; ++j)
            for (int i = 0; i <= nx; ++i) {
                const float x = -mx + float(i) * step, z = mz0 + float(j) * step;
                const glm::vec3 wp = s.toWorld({x, 0.0f, z});
                const float g = groundAt(w, {wp.x, wp.z}) - s.origin.y;
                const float edge = (i == 0 || j == 0 || i == nx || j == nz) ? -0.03f : 0.0f;
                // Normal from the bump's slope (the yard round it is close to level).
                const float e = 0.15f;
                const glm::vec3 n = glm::normalize(glm::vec3(bump(x - e, z) - bump(x + e, z), 2.0f * e, bump(x, z - e) - bump(x, z + e)));
                Vertex v = groundVertex(w, {wp.x, wp.z}, 0.0f, {0.0f, 1.0f, 0.0f}); // grassed over, however steep
                v.position = {x, g + bump(x, z) + edge, z};
                v.normal = n; // turned with the rest
                ids[size_t(j) * size_t(nx + 1) + size_t(i)] = mb.vertex(v);
            }
        for (int j = 0; j < nz; ++j)
            for (int i = 0; i < nx; ++i) {
                const float cx = -mx + (float(i) + 0.5f) * step, cz = mz0 + (float(j) + 0.5f) * step;
                if (std::abs(cx) < sh + 0.25f && cz < z0)
                    continue; // the steps' well
                const uint32_t a = ids[size_t(j) * size_t(nx + 1) + size_t(i)];
                const uint32_t b = a + 1, c = a + uint32_t(nx + 1), d = c + 1;
                mb.addTriangle(a, c, d);
                mb.addTriangle(a, d, b);
            }
        // The stair well's walls: their tops follow the doors' slope; a curb across the front.
        for (int side = -1; side <= 1; side += 2) {
            const float xa = float(side) * sh, xb = float(side) * (sh + 0.25f);
            const glm::vec3 lo{std::min(xa, xb), F, 0.0f}, hi{std::max(xa, xb), lowC, run};
            if (!far)
                solid(mb, lo, {hi.x, -0.05f, hi.z}, kRawConcrete, Material::Concrete, concrete);
            // The sloped top part (above ground).
            const float x0 = lo.x, x1 = hi.x;
            const glm::vec3 c00{x0, -0.05f, 0.0f}, c10{x1, -0.05f, 0.0f}, c01{x0, -0.05f, run}, c11{x1, -0.05f, run};
            const glm::vec3 t00{x0, lowC, 0.0f}, t10{x1, lowC, 0.0f}, t01{x0, highC, run}, t11{x1, highC, run};
            mb.texture = concrete;
            faceQuad(mb, t00, t10, t11, t01, {0, 1, -0.25f}, kRawConcrete, Material::Concrete);
            faceQuad(mb, c10, c11, t11, t10, {1, 0, 0}, kRawConcrete, Material::Concrete);
            faceQuad(mb, c00, t00, t01, c01, {-1, 0, 0}, kRawConcrete, Material::Concrete);
            faceQuad(mb, c00, c10, t10, t00, {0, 0, -1}, kRawConcrete, Material::Concrete);
            mb.texture = -1;
        }
        solid(mb, {-sh - 0.25f, -0.6f, -0.25f}, {sh + 0.25f, lowC, 0.0f}, kRawConcrete, Material::Concrete, concrete);
        // The headwall where the doors meet the vault, up to their top edge.
        solid(mb, {-sh - 0.25f, 0.0f, run}, {sh + 0.25f, highC + 0.08f, z0}, kRawConcrete, Material::Concrete, concrete);
        // The vent pipe through the mound, with its rain cap.
        const glm::vec3 vent{0.6f, 0.0f, z1 - 0.6f};
        mb.cylinder({vent.x, -0.05f, vent.z}, 0.06f, 1.75f, {0.36f, 0.37f, 0.36f}, Material::Plain, 10);
        mb.cylinder({vent.x, 1.7f, vent.z}, 0.13f, 0.06f, {0.32f, 0.33f, 0.32f}, Material::Plain, 10);
        if (far)
            return;
    }

    // ---- Below: the steps, the vault, the fittings.
    Paint p;
    p.wallLow = p.wallHigh = kRawConcrete;
    p.ceiling = kRawConcrete * 0.95f;
    p.dado = 0.0f;
    p.wallTex = concrete;
    p.floorTex = sf.concrete;
    // The steps' well: walls only (the doors are its roof, the treads its floor).
    {
        const Box well{{-sh, F, 0.0f}, {sh, lowC, run}};
        Paint q = p;
        shell(mb, well, {}, q, false, (1u << 2) | (1u << 3) | (1u << 4) | (1u << 5)); // x walls only
        solid(mb, {-sh, F, -0.25f}, {sh, lowC, 0.0f}, kRawConcrete, Material::Plain, concrete); // the front's inside
        flight(mb, -sh, sh, 0.0f, 0.0f, 1.0f, 8, 2.3f / 8.0f, run / 8.0f, 0.3f, kRawConcrete * 0.92f, sf.concrete);
    }
    // The vault: straight walls up to the spring line, then a segmental arch.
    {
        const Box room{{-hw, F, z0}, {hw, spring, z1}};
        const float doorTop = 0.0f; // 2.3 m: headroom coming off the last steps
        const Box door{{-sh, F, z0 - 0.3f}, {sh, doorTop, z0 + 0.05f}};
        shell(mb, room, {door}, p, false, 1u << 3); // no ceiling: the arch
        reveal(mb, {{-sh, F, run}, {sh, doorTop, z0}}, kRawConcrete, concrete);
        // The arch: a circle through both springings and the crown.
        const float rise = apex - spring;
        const float R = (hw * hw + rise * rise) / (2.0f * rise);
        const float cy = apex - R;
        const float half = std::asin(hw / R);
        const int segs = 12;
        mb.texture = concrete;
        for (int k = 0; k < segs; ++k) {
            const float a0 = -half + 2.0f * half * float(k) / float(segs), a1 = -half + 2.0f * half * float(k + 1) / float(segs);
            const glm::vec3 p0{R * std::sin(a0), cy + R * std::cos(a0), 0.0f}, p1{R * std::sin(a1), cy + R * std::cos(a1), 0.0f};
            const glm::vec3 n = -glm::normalize(glm::vec3((p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f - cy, 0.0f));
            faceQuad(mb, p0 + glm::vec3(0, 0, z0), p1 + glm::vec3(0, 0, z0), p1 + glm::vec3(0, 0, z1), p0 + glm::vec3(0, 0, z1), n,
                     kRawConcrete * 0.97f, Material::Plain);
            // The end walls' lunettes (the arch's ends), front and back.
            // The front one has the doorway cut out of it, up to doorTop.
            for (int e = 0; e < 2; ++e) {
                const float z = e ? z1 : z0;
                auto archY = [&](float x) { return p0.y + (x - p0.x) / (p1.x - p0.x) * (p1.y - p0.y); };
                float cuts[4] = {p0.x, std::clamp(-sh, p0.x, p1.x), std::clamp(sh, p0.x, p1.x), p1.x};
                for (int c = 0; c < 3; ++c) {
                    const float xa = cuts[c], xb = cuts[c + 1];
                    if (xb - xa < 1e-4f)
                        continue;
                    const bool overDoor = e == 0 && (xa + xb) * 0.5f > -sh && (xa + xb) * 0.5f < sh;
                    const float bottom = overDoor ? doorTop : spring;
                    if (bottom >= std::min(archY(xa), archY(xb)))
                        continue;
                    faceQuad(mb, {xa, bottom, z}, {xb, bottom, z}, {xb, archY(xb), z}, {xa, archY(xa), z}, {0, 0, e ? -1.0f : 1.0f},
                             kRawConcrete, Material::Plain);
                }
            }
        }
        mb.texture = -1;
        // Benches down both sides, the shelves across the back.
        for (int side = -1; side <= 1; side += 2) {
            const float xa = float(side) * hw, xb = float(side) * (hw - 0.42f);
            solid(mb, {std::min(xa, xb), F + 0.42f, z0 + 0.5f}, {std::max(xa, xb), F + 0.47f, z1 - 0.7f}, kWood, Material::Plain, sf.wood);
            for (float z : {z0 + 0.6f, (z0 + z1) * 0.5f, z1 - 0.85f})
                solid(mb, {std::min(xa, xb) + 0.05f, F, z}, {std::max(xa, xb) - 0.05f, F + 0.42f, z + 0.08f}, kWood * 0.8f, Material::Plain,
                      sf.wood);
        }
        shelves(mb, {-hw + 0.05f, F, z1 - 0.38f}, {hw - 0.05f, F + 1.9f, z1 - 0.02f}, 5, hashOf(s.id, 3), true, {0, 0, -1});
        // Water jugs, a crate of supplies, the battery radio, a broom.
        for (int k = 0; k < 3; ++k)
            mb.cylinder({-hw + 0.25f + 0.24f * float(k), F, z0 + 0.25f}, 0.1f, 0.32f, {0.85f, 0.88f, 0.9f}, Material::Plain, 10);
        if (!prop(mb, "ration_crate", {hw - 0.42f, F, z0 + 0.32f}, {0, 0, 1}))
            solid(mb, {hw - 0.7f, F, z0 + 0.1f}, {hw - 0.1f, F + 0.4f, z0 + 0.5f}, kWood * 0.9f, Material::Plain, sf.wood);
        if (!prop(mb, "weather_radio", {hw - 0.26f, F + 0.47f, z0 + 1.36f}, {-1, 0, 0}))
            solid(mb, {hw - 0.4f, F + 0.47f, z0 + 1.3f}, {hw - 0.12f, F + 0.65f, z0 + 1.42f}, {0.18f, 0.17f, 0.16f});
        // The lantern on its hook (the flame is glowMesh's).
        const Lamp& l = s.lamps.front();
        cylinderAlong(mb, l.at + glm::vec3(0, 0.25f, 0), {l.at.x, apex - 0.02f, l.at.z}, 0.008f, kSteel, Material::Plain, 4);
        if (prop(mb, "lantern", l.at - glm::vec3(0, kLanternFlame, 0), {0, 0, -1})) {
            prop(mb, "lantern.globe", l.at - glm::vec3(0, kLanternFlame, 0), {0, 0, -1});
        } else {
            mb.cylinder(l.at - glm::vec3(0, 0.12f, 0), 0.075f, 0.06f, {0.35f, 0.10f, 0.08f}, Material::Plain, 10); // the fount
            mb.cylinder(l.at - glm::vec3(0, 0.06f, 0), 0.055f, 0.16f, {0.72f, 0.70f, 0.60f}, Material::Plain, 10); // the globe
            mb.cylinder(l.at + glm::vec3(0, 0.1f, 0), 0.06f, 0.05f, {0.35f, 0.10f, 0.08f}, Material::Plain, 10);
        }
        // The vent's inside end.
        mb.cylinder({0.6f, -0.2f, z1 - 0.6f}, 0.07f, 0.2f, {0.3f, 0.31f, 0.3f}, Material::Plain, 8);
    }
}

// ---- The bunker -------------------------------------------------------------------------------

void buildBunker(MeshBuilder& mb, const World& w, const Site& s, bool far)
{
    (void)w;
    const Surfaces& sf = surfaces();
    const float F = -9.0f;
    const int concrete = sf.concreteWall;
    // ---- Above ground: the headhouse, its apron, the vent stack and antenna, the escape hatch's collar.
    {
        const Box house{{-1.7f, -0.5f, 0.0f}, {1.7f, 2.7f, 5.2f}};
        const Box doorHole{{-0.5f, 0.0f, -0.05f}, {0.5f, 2.1f, 0.35f}};
        Paint ext;
        ext.wallLow = ext.wallHigh = glm::vec3(0.60f, 0.59f, 0.55f);
        ext.dado = 0.0f;
        ext.wallTex = concrete;
        ext.material = Material::Concrete;
        shell(mb, house, {doorHole}, ext, true, (1u << 2) | (1u << 3));
        // The roof slab, overhanging, and a drip edge.
        solid(mb, {-1.9f, 2.7f, -0.25f}, {1.9f, 2.95f, 5.4f}, {0.55f, 0.54f, 0.50f}, Material::Concrete, sf.concrete);
        // The apron in front of the door.
        solid(mb, {-1.2f, -0.2f, -1.4f}, {1.2f, 0.04f, 0.0f}, {0.56f, 0.55f, 0.52f}, Material::Concrete, sf.concrete);
        // The vent stack with its mushroom cap, the radio mast with its whip.
        mb.cylinder({2.4f, -0.3f, 3.0f}, 0.16f, 2.5f, {0.40f, 0.41f, 0.38f}, Material::Plain, 12);
        mb.cylinder({2.4f, 2.2f, 3.0f}, 0.34f, 0.08f, {0.36f, 0.37f, 0.34f}, Material::Plain, 12);
        solid(mb, {2.1f, -0.2f, 2.7f}, {2.7f, 0.15f, 3.3f}, {0.55f, 0.54f, 0.50f}, Material::Concrete, sf.concrete);
        cylinderAlong(mb, {-1.2f, 2.95f, 4.6f}, {-1.2f, 8.5f, 4.6f}, 0.035f, {0.5f, 0.5f, 0.48f}, Material::Plain, 6);
        cylinderAlong(mb, {-1.2f, 8.5f, 4.6f}, {-1.2f, 11.0f, 4.6f}, 0.008f, {0.6f, 0.6f, 0.58f}, Material::Plain, 4);
        // The fallout shelter sign over the door (Blender kit: yellow enamel, the disc and three triangles).
        if (!prop(mb, "shelter_sign", {0.0f, 2.43f - 0.0f, -0.002f}, {0, 0, -1})) {
            const glm::vec3 c{0.0f, 2.42f, -0.012f};
            solid(mb, c - glm::vec3(0.25f, 0.18f, 0.0f), c + glm::vec3(0.25f, 0.18f, 0.01f), {0.95f, 0.74f, 0.08f});
        }
        // The escape hatch's collar in the woods (the lid is a door).
        const glm::vec3 col{0.45f, 0.45f, 0.42f};
        solid(mb, {-34.4f, -0.3f, -0.9f}, {-32.7f, 0.12f, -0.6f}, col, Material::Concrete, sf.concrete);
        solid(mb, {-34.4f, -0.3f, 0.6f}, {-32.7f, 0.12f, 0.9f}, col, Material::Concrete, sf.concrete);
        solid(mb, {-34.4f, -0.3f, -0.6f}, {-34.1f, 0.12f, 0.6f}, col, Material::Concrete, sf.concrete);
        solid(mb, {-33.0f, -0.3f, -0.6f}, {-32.7f, 0.12f, 0.6f}, col, Material::Concrete, sf.concrete);
        if (far)
            return;
    }

    Paint p;
    p.wallTex = concrete;
    p.floorTex = sf.concrete;
    // Where the rooms open into each other.
    const std::vector<Box> openings = {
        {{-1.4f, -0.6f, 0.3f}, {1.4f, -0.4f, 4.9f}},       // headhouse over the shaft
        {{-1.75f, F, -0.65f}, {-1.35f, F + 2.1f, 0.45f}},  // the blast door
        {{-5.05f, F, -1.2f}, {-4.95f, F + 2.4f, 1.2f}},    // decon into the tunnel
        {{-17.65f, F, -1.2f}, {-17.55f, F + 2.6f, 1.2f}},  // the tunnel into the hall
        {{-23.1f, F, 3.95f}, {-22.1f, F + 2.1f, 4.35f}},   // the generator room
        {{-24.0f, F, -4.35f}, {-23.0f, F + 2.1f, -3.95f}}, // the radio room
        {{-19.9f, F, -4.35f}, {-18.9f, F + 2.1f, -3.95f}}, // the stores
        {{-27.95f, F, -0.5f}, {-27.55f, F + 1.9f, 0.5f}},  // the escape crawlway
        {{-33.05f, F, -0.6f}, {-32.95f, F + 2.0f, 0.6f}},  // ... into the ladder shaft
        {{-34.1f, -0.1f, -0.6f}, {-33.0f, 0.2f, 0.6f}},    // the ladder shaft's top
    };
    // Every doorway's floor is one poured strip with the rooms' floors either side (same grey, same
    // texture, 2 mm proud so it never flickers against them): it covers the seams where the rooms'
    // floors meet, so nothing below ever shows through, and reads as plain floor.
    for (const Box& o : openings)
        if (o.lo.y <= F + 0.01f) {
            const bool alongX = (o.hi.x - o.lo.x) < (o.hi.z - o.lo.z); // the wall it passes runs along z
            const glm::vec3 grow = alongX ? glm::vec3(0.12f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 0.12f);
            solid(mb, {o.lo.x - grow.x, F - 0.1f, o.lo.z - grow.z}, {o.hi.x + grow.x, F + 0.002f, o.hi.z + grow.z}, kFloorGrey,
                  Material::Plain, sf.concrete);
        }
    // The side rooms' doorways through the hall's 0.3 m walls; floors across the tunnel's ends.
    reveal(mb, {{-23.1f, F, 4.0f}, {-22.1f, F + 2.1f, 4.3f}}, kRawConcrete, concrete);
    reveal(mb, {{-24.0f, F, -4.3f}, {-23.0f, F + 2.1f, -4.0f}}, kRawConcrete, concrete);
    reveal(mb, {{-19.9f, F, -4.3f}, {-18.9f, F + 2.1f, -4.0f}}, kRawConcrete, concrete);
    solid(mb, {-5.35f, F - 0.3f, -1.2f}, {-4.95f, F, 1.2f}, kRawConcrete, Material::Plain, sf.concrete);
    solid(mb, {-17.65f, F - 0.3f, -1.2f}, {-17.25f, F, 1.2f}, kRawConcrete, Material::Plain, sf.concrete);
    // The headhouse inside, the shaft below it.
    {
        Paint h = p;
        h.wallLow = glm::vec3(0.55f, 0.55f, 0.52f);
        h.wallHigh = glm::vec3(0.62f, 0.61f, 0.57f);
        shell(mb, {{-1.4f, -0.5f, 0.3f}, {1.4f, 2.7f, 4.9f}}, {openings[0], {{-0.5f, 0.0f, 0.25f}, {0.5f, 2.1f, 0.35f}}}, h);
        reveal(mb, {{-0.5f, 0.0f, 0.0f}, {0.5f, 2.1f, 0.3f}}, h.wallHigh, concrete);
        shell(mb, {{-1.4f, F, -1.2f}, {1.4f, -0.5f, 9.1f}}, openings, p);
        reveal(mb, {{-1.7f, F, -0.65f}, {-1.4f, F + 2.1f, 0.45f}}, kRawConcrete, concrete);
        // The top landing, the two flights and the half landing; the core wall between the flights.
        const int ctex = sf.concrete;
        const glm::vec3 stair = kRawConcrete * 0.9f;
        solid(mb, {-1.4f, -0.3f, 0.3f}, {1.4f, 0.0f, 1.2f}, stair, Material::Plain, ctex);
        flight(mb, -1.4f, -0.08f, 1.2f, 0.0f, 1.0f, 24, 0.18f, 0.26f, 0.45f, stair, ctex);
        solid(mb, {-1.4f, -4.8f, 7.44f}, {1.4f, -4.5f, 9.1f}, stair, Material::Plain, ctex);
        flight(mb, 0.08f, 1.4f, 7.44f, -4.5f, -1.0f, 24, 0.18f, 0.26f, 0.45f, stair, ctex);
        solid(mb, {-0.08f, F, 1.2f}, {0.08f, 2.7f, 7.44f}, kRawConcrete, Material::Plain, concrete);
        // Rails: along the open side of each flight, and across the top landing's drop.
        const glm::vec3 rail{0.25f, 0.26f, 0.24f};
        solid(mb, {0.08f, 0.0f, 1.17f}, {1.4f, 1.0f, 1.23f}, rail);
        for (int k = 0; k <= 4; ++k) {
            const float z = 1.2f + 1.5f * float(k);
            const float y1 = -0.18f * (z - 1.2f) / 0.26f, y2 = -4.5f - 0.18f * (7.44f - z) / 0.26f;
            cylinderAlong(mb, {-1.33f, y1, z}, {-1.33f, y1 + 0.95f, z}, 0.02f, rail, Material::Plain, 6);
            cylinderAlong(mb, {1.33f, y2, z}, {1.33f, y2 + 0.95f, z}, 0.02f, rail, Material::Plain, 6);
        }
        cylinderAlong(mb, {-1.33f, 0.95f, 1.2f}, {-1.33f, -4.5f + 0.95f, 7.44f}, 0.022f, rail, Material::Plain, 6);
        cylinderAlong(mb, {1.33f, -4.5f + 0.95f, 7.44f}, {1.33f, F + 0.95f, 1.2f}, 0.022f, rail, Material::Plain, 6);
    }
    // Decontamination.
    {
        shell(mb, {{-5.0f, F, -1.4f}, {-1.7f, F + 2.4f, 1.4f}}, openings, p);
        // The shower: a pipe down from the ceiling, a rose, a floor drain; the bench; suits on hooks.
        cylinderAlong(mb, {-4.6f, F + 2.4f, 1.2f}, {-4.6f, F + 2.05f, 1.2f}, 0.02f, kSteel, Material::Plain, 6);
        mb.cylinder({-4.6f, F + 2.0f, 1.2f}, 0.09f, 0.05f, kSteel, Material::Plain, 10);
        mb.cylinder({-4.6f, F + 0.001f, 1.0f}, 0.12f, 0.005f, {0.15f, 0.15f, 0.14f}, Material::Plain, 10);
        solid(mb, {-4.0f, F + 0.42f, 1.0f}, {-2.2f, F + 0.47f, 1.38f}, kWood, Material::Plain, sf.wood);
        for (float x : {-3.8f, -2.4f})
            solid(mb, {x, F, 1.05f}, {x + 0.06f, F + 0.42f, 1.33f}, kWood * 0.8f);
        for (int k = 0; k < 3; ++k) {
            const float x = -4.3f + 0.55f * float(k);
            solid(mb, {x, F + 0.55f, -1.38f}, {x + 0.42f, F + 1.75f, -1.18f}, {0.44f, 0.39f, 0.17f}); // yellow suits, faded
            solid(mb, {x + 0.18f, F + 1.75f, -1.4f}, {x + 0.24f, F + 1.82f, -1.25f}, kSteel);
        }
        // A shelf with the survey meter and dosimeters.
        solid(mb, {-2.5f, F + 1.3f, -1.4f}, {-1.75f, F + 1.33f, -1.15f}, kWood, Material::Plain, sf.wood);
        solid(mb, {-2.4f, F + 1.33f, -1.35f}, {-2.12f, F + 1.47f, -1.2f}, {0.85f, 0.72f, 0.12f}); // the meter: CD yellow
    }
    // The culvert tunnel: corrugated steel, an arch on short walls.
    {
        const float x0 = -17.6f, x1 = -5.0f, hw = 1.2f, wallTop = F + 1.4f, apex = F + 2.6f;
        const glm::vec3 steel{0.55f, 0.56f, 0.55f};
        const int segs = 14;
        std::vector<glm::vec2> prof; // (z, y) round the inside, floor excluded
        prof.push_back({-hw, F});
        for (int k = 0; k <= segs; ++k) {
            const float a = kPi * float(k) / float(segs);
            prof.push_back({-hw * std::cos(a), wallTop + (apex - wallTop) * std::sin(a)});
        }
        prof.push_back({hw, F});
        // Ribbed: a corrugation every 0.15 m (alternating in and out), a heavier rib every 0.6 m.
        const float pitch = 0.15f;
        const int n = int((x1 - x0) / pitch);
        for (int i = 0; i < n; ++i) {
            const float xa = x0 + pitch * float(i), xb = xa + pitch;
            const float din = (i % 2) ? 0.025f : 0.0f;
            const float shade = (i % 4 == 0) ? 0.85f : (i % 2 ? 0.95f : 1.0f);
            for (size_t k = 0; k + 1 < prof.size(); ++k) {
                const glm::vec2 a = prof[k], b = prof[k + 1];
                const glm::vec2 t = glm::normalize(b - a + glm::vec2(1e-6f));
                const glm::vec2 inw{-t.y, t.x}; // toward the tunnel's middle (the profile runs anticlockwise)
                const glm::vec2 c = (a + b) * 0.5f;
                const glm::vec2 into = glm::dot(glm::vec2(0.0f, (F + apex) * 0.5f) - c, inw) > 0.0f ? inw : -inw;
                const glm::vec2 a2 = a + into * din, b2 = b + into * din;
                faceQuad(mb, {xa, a2.y, a2.x}, {xb, a2.y, a2.x}, {xb, b2.y, b2.x}, {xa, b2.y, b2.x}, {0, into.y, into.x}, steel * shade,
                         Material::Plain);
            }
        }
        // The floor: a poured slab down the middle.
        solid(mb, {x0, F - 0.05f, -hw}, {x1, F, hw}, kFloorGrey, Material::Plain, sf.concrete);
        // The ends: fill between the arch and the next room's doorway rectangle.
        for (int e = 0; e < 2; ++e) {
            const float x = e ? x1 : x0;
            const float top = e ? F + 2.4f : F + 2.6f;
            const glm::vec3 n{e ? 1.0f : -1.0f, 0, 0};
            for (size_t k = 1; k + 2 < prof.size(); ++k) {
                const glm::vec2 a = prof[k], b = prof[k + 1];
                if (std::min(a.y, b.y) >= top)
                    continue;
                faceQuad(mb, {x, a.y, a.x}, {x, b.y, b.x}, {x, top, b.x}, {x, top, a.x}, n, steel * 0.8f, Material::Plain);
            }
        }
        // A cable tray along the crown, conduit to the lamps.
        solid(mb, {x0, apex - 0.18f, -0.12f}, {x1, apex - 0.14f, 0.12f}, kSteel);
    }
    // The hall.
    {
        shell(mb, {{-27.6f, F, -4.0f}, {-17.6f, F + 3.1f, 4.0f}}, openings, p);
        // Two triple bunks either side of the generator room's door, against the north wall.
        bunk(mb, {-27.4f, F, 3.05f}, 2.0f, 0.9f, 3, hashOf(s.id, 11));
        bunk(mb, {-25.3f, F, 3.05f}, 2.0f, 0.9f, 3, hashOf(s.id, 12));
        bunk(mb, {-21.9f, F, 3.05f}, 2.0f, 0.9f, 3, hashOf(s.id, 13));
        // The mess table and benches.
        solid(mb, {-24.6f, F + 0.72f, -1.0f}, {-21.4f, F + 0.76f, 0.4f}, kWood * 0.9f, Material::Plain, sf.wood);
        for (float x : {-24.45f, -21.6f})
            for (float z : {-0.85f, 0.2f})
                solid(mb, {x, F, z}, {x + 0.06f, F + 0.72f, z + 0.06f}, kSteel);
        for (float z : {-1.45f, 0.85f}) {
            solid(mb, {-24.4f, F + 0.43f, z}, {-21.6f, F + 0.47f, z + 0.3f}, kWood * 0.85f, Material::Plain, sf.wood);
            for (float x : {-24.3f, -21.75f})
                solid(mb, {x, F, z + 0.1f}, {x + 0.05f, F + 0.43f, z + 0.2f}, kSteel);
        }
        // The kitchen along the west wall: counter, two-ring stove, sink, cupboards over.
        solid(mb, {-27.6f, F, -3.8f}, {-27.0f, F + 0.88f, -1.0f}, {0.70f, 0.68f, 0.60f});
        solid(mb, {-27.62f, F + 0.88f, -3.82f}, {-26.95f, F + 0.92f, -0.98f}, {0.40f, 0.42f, 0.40f});
        solid(mb, {-27.5f, F + 0.92f, -3.6f}, {-27.05f, F + 1.0f, -3.0f}, {0.18f, 0.18f, 0.17f}); // the stove
        for (float z : {-3.45f, -3.15f})
            mb.cylinder({-27.27f, F + 1.0f, z}, 0.09f, 0.01f, {0.08f, 0.08f, 0.08f}, Material::Plain, 10);
        solid(mb, {-27.5f, F + 0.86f, -2.2f}, {-27.1f, F + 0.92f, -1.7f}, {0.62f, 0.64f, 0.64f}); // the sink
        solid(mb, {-27.6f, F + 1.5f, -3.8f}, {-27.25f, F + 2.2f, -1.0f}, {0.72f, 0.70f, 0.62f});
        mb.cylinder({-27.3f, F + 1.0f, -2.6f}, 0.1f, 0.2f, {0.55f, 0.56f, 0.56f}, Material::Plain, 10); // a coffee pot
        // Water drums and a ration crate stack in the south-east corner.
        // (17.5-gallon drums, two high; the crates three high.)
        {
            Random r(hashOf(s.id, 14));
            bool kit = true;
            for (int k = 0; k < 6 && kit; ++k) {
                const int col = k % 3, row = (k % 6) / 3;
                const glm::vec3 at{-18.05f - 0.41f * float(row), F, -3.75f + 0.41f * float(col)}; // clear of the stores' door
                kit = prop(mb, "water_drum", at, glm::normalize(glm::vec3(-1.0f, 0, 0.5f + r.range(-0.4f, 0.4f))));
                if (kit && k < 3)
                    prop(mb, "water_drum", at + glm::vec3(0, 0.59f, 0), glm::normalize(glm::vec3(-1.0f, 0, 0.5f + r.range(-0.4f, 0.4f))));
            }
            for (int k = 0; k < 3 && kit; ++k)
                prop(mb, "ration_crate", {-21.05f + r.range(-0.03f, 0.03f), F + 0.352f * float(k), -3.72f}, {0, 0, 1});
            if (kit)
                prop(mb, "cracker_tin", {-20.4f, F, -3.7f}, glm::normalize(glm::vec3(-0.3f, 0, 1)));
            if (!kit) {
                for (int k = 0; k < 4; ++k)
                    mb.cylinder({-18.2f - 0.62f * float(k % 2), F, -3.4f + 0.62f * float(k / 2)}, 0.29f, 0.88f, {0.16f, 0.24f, 0.36f},
                                Material::Plain, 14);
                for (int k = 0; k < 3; ++k)
                    solid(mb, {-20.4f, F + 0.36f * float(k), -3.95f}, {-19.6f, F + 0.36f * float(k + 1) - 0.01f, -3.4f}, kOlive);
            }
        }
        // The map of Kaskaw County on the east wall, the clock above the door.
        solid(mb, {-17.62f, F + 1.1f, 1.6f}, {-17.6f, F + 2.4f, 3.6f}, {0.86f, 0.84f, 0.74f});
        solid(mb, {-17.64f, F + 1.25f, 1.8f}, {-17.62f, F + 2.25f, 3.4f}, {0.55f, 0.68f, 0.52f});
        solid(mb, {-17.65f, F + 1.6f, 2.3f}, {-17.63f, F + 1.9f, 2.7f}, {0.40f, 0.55f, 0.75f});
        mb.cylinder({-17.62f, F + 2.8f, 0.0f}, 0.15f, 0.02f, {0.9f, 0.9f, 0.88f}, Material::Plain, 16);
        // The red emergency lamps (battery: always lit, so in the static mesh).
        for (const Lamp& l : s.lamps)
            if (l.kind == LightKind::Emergency) {
                solid(mb, l.at - glm::vec3(0.08f, 0.06f, 0.08f), l.at + glm::vec3(0.08f, 0.06f, 0.08f), {0.2f, 0.2f, 0.2f});
                mb.ellipsoid(l.at - glm::vec3(0, 0.07f, 0), glm::vec3(0.05f), {1.0f, 0.12f, 0.08f}, Material::Emissive, 8, 6);
            }
    }
    // The generator room: the diesel set on its skid, the day tank, the blower and filter.
    {
        shell(mb, {{-25.6f, F, 4.3f}, {-19.6f, F + 2.8f, 8.6f}}, openings, p);
        const glm::vec3 g = s.generator;
        // The set (Blender kit): its panel toward the door (-z), the radiator toward the room's east end.
        // Its exhaust leaves the manifold at kit (0.05, 1.18, 0.3): turned, (-0.05, 1.18, -0.3).
        if (prop(mb, "genset", {g.x, F, g.z}, {0, 0, -1})) {
            const glm::vec3 ex{g.x - 0.05f, F + 1.18f, g.z - 0.3f};
            cylinderAlong(mb, ex, ex + glm::vec3(0, 0.12f, 0), 0.062f, {0.25f, 0.24f, 0.22f}, Material::Plain, 12); // the flex section
            cylinderAlong(mb, ex + glm::vec3(0, 0.12f, 0), {ex.x, F + 2.8f, ex.z}, 0.085f, {0.55f, 0.54f, 0.50f}, Material::Plain, 12);
            for (float y : {F + 1.6f, F + 2.2f}) // lagging bands
                cylinderAlong(mb, {ex.x, y, ex.z}, {ex.x, y + 0.03f, ex.z}, 0.09f, kSteel, Material::Plain, 12);
            // Power: the set's cable comes off its skid at the west end into a conduit, up the wall to
            // the switchboard, and from there along the ceiling to the hall.
            const float wx = -25.58f;
            solid(mb, {wx, F, g.z + 0.4f}, {wx + 0.06f, F + 0.08f, g.z + 0.55f}, kSteel * 0.8f);
            cylinderAlong(mb, {wx + 0.05f, F + 0.04f, g.z + 0.47f}, {wx + 0.05f, F + 1.3f, g.z + 0.47f}, 0.03f, kSteel, Material::Plain, 8);
            solid(mb, {wx, F + 1.3f, g.z + 0.1f}, {wx + 0.18f, F + 2.0f, g.z + 0.85f}, {0.30f, 0.33f, 0.29f}); // the switchboard
            solid(mb, {wx + 0.18f, F + 1.75f, g.z + 0.35f}, {wx + 0.2f, F + 1.9f, g.z + 0.6f}, {0.85f, 0.84f, 0.78f});
            cylinderAlong(mb, {wx + 0.2f, F + 1.55f, g.z + 0.3f}, {wx + 0.26f, F + 1.55f, g.z + 0.3f}, 0.03f, {0.08f, 0.08f, 0.08f},
                          Material::Plain, 8); // the changeover handle's boss
            solid(mb, {wx + 0.25f, F + 1.45f, g.z + 0.28f}, {wx + 0.28f, F + 1.6f, g.z + 0.32f}, {0.6f, 0.08f, 0.06f});
            cylinderAlong(mb, {wx + 0.09f, F + 2.0f, g.z + 0.47f}, {wx + 0.09f, F + 2.7f, g.z + 0.47f}, 0.03f, kSteel, Material::Plain, 8);
            cylinderAlong(mb, {wx + 0.09f, F + 2.7f, g.z + 0.47f}, {-23.4f, F + 2.7f, g.z + 0.47f}, 0.03f, kSteel, Material::Plain, 8);
            cylinderAlong(mb, {-23.4f, F + 2.7f, g.z + 0.47f}, {-23.4f, F + 2.7f, 4.0f}, 0.03f, kSteel, Material::Plain, 8);
        } else {
            const glm::vec3 olive{0.20f, 0.25f, 0.18f}, oliveDark{0.15f, 0.19f, 0.14f}, black{0.07f, 0.07f, 0.07f};
            // The skid on four rubber mounts, the battery strapped to it.
            solid(mb, {g.x - 1.25f, F + 0.06f, g.z - 0.5f}, {g.x + 1.25f, F + 0.2f, g.z - 0.4f}, black);
            solid(mb, {g.x - 1.25f, F + 0.06f, g.z + 0.4f}, {g.x + 1.25f, F + 0.2f, g.z + 0.5f}, black);
            for (float x : {g.x - 1.0f, g.x + 1.0f})
                for (float z : {g.z - 0.45f, g.z + 0.45f})
                    mb.cylinder({x, F, z}, 0.07f, 0.06f, {0.05f, 0.05f, 0.05f}, Material::Plain, 8);
            solid(mb, {g.x - 1.25f, F + 0.06f, g.z - 0.4f}, {g.x + 1.25f, F + 0.1f, g.z + 0.4f}, black * 1.4f);
            solid(mb, {g.x + 0.6f, F + 0.1f, g.z + 0.18f}, {g.x + 0.95f, F + 0.32f, g.z + 0.38f}, {0.1f, 0.1f, 0.11f}); // battery
            // The engine: crankcase and sump, the block, two cylinder heads under rocker covers.
            solid(mb, {g.x - 0.85f, F + 0.2f, g.z - 0.28f}, {g.x + 0.35f, F + 0.42f, g.z + 0.28f}, oliveDark);
            solid(mb, {g.x - 0.85f, F + 0.42f, g.z - 0.34f}, {g.x + 0.35f, F + 0.92f, g.z + 0.34f}, olive);
            for (int k = 0; k < 2; ++k) {
                const float x0 = g.x - 0.8f + 0.58f * float(k);
                solid(mb, {x0, F + 0.92f, g.z - 0.26f}, {x0 + 0.52f, F + 1.04f, g.z + 0.26f}, oliveDark);
                solid(mb, {x0 + 0.03f, F + 1.04f, g.z - 0.2f}, {x0 + 0.49f, F + 1.12f, g.z + 0.2f}, {0.30f, 0.31f, 0.29f});
            }
            // Exhaust manifold down one side, injector lines and the fuel filter on the other.
            solid(mb, {g.x - 0.8f, F + 0.78f, g.z + 0.34f}, {g.x + 0.3f, F + 0.88f, g.z + 0.42f}, {0.30f, 0.22f, 0.17f});
            for (int k = 0; k < 4; ++k)
                cylinderAlong(mb, {g.x - 0.65f + 0.28f * float(k), F + 1.0f, g.z - 0.22f}, {g.x - 0.65f + 0.28f * float(k), F + 0.7f, g.z - 0.38f},
                              0.008f, kSteel, Material::Plain, 5);
            mb.cylinder({g.x - 0.2f, F + 0.45f, g.z - 0.42f}, 0.055f, 0.2f, {0.62f, 0.55f, 0.20f}, Material::Plain, 10); // fuel filter
            mb.cylinder({g.x + 0.1f, F + 0.25f, g.z - 0.4f}, 0.05f, 0.16f, {0.45f, 0.12f, 0.08f}, Material::Plain, 10);  // oil filter
            // The air cleaner, a drum on top.
            mb.cylinder({g.x - 0.1f, F + 1.12f, g.z - 0.05f}, 0.14f, 0.2f, olive * 1.1f, Material::Plain, 14);
            // The radiator: core, fan shroud, a guard of bars in front of the fan.
            solid(mb, {g.x - 1.2f, F + 0.2f, g.z - 0.45f}, {g.x - 1.12f, F + 1.18f, g.z + 0.45f}, oliveDark);
            solid(mb, {g.x - 1.12f, F + 0.28f, g.z - 0.4f}, {g.x - 0.98f, F + 1.1f, g.z + 0.4f}, {0.13f, 0.13f, 0.12f});
            for (int k = 0; k < 9; ++k)
                solid(mb, {g.x - 1.235f, F + 0.3f + 0.09f * float(k), g.z - 0.4f}, {g.x - 1.2f, F + 0.315f + 0.09f * float(k), g.z + 0.4f},
                      kSteel * 0.8f);
            cylinderAlong(mb, {g.x - 0.98f, F + 0.95f, g.z}, {g.x - 0.85f, F + 0.95f, g.z}, 0.06f, black, Material::Plain, 10); // water pump
            // Flywheel housing and the alternator, with its louvred end.
            cylinderAlong(mb, {g.x + 0.35f, F + 0.6f, g.z}, {g.x + 0.5f, F + 0.6f, g.z}, 0.36f, oliveDark, Material::Plain, 18);
            cylinderAlong(mb, {g.x + 0.5f, F + 0.6f, g.z}, {g.x + 1.1f, F + 0.6f, g.z}, 0.31f, olive, Material::Plain, 18);
            for (int k = 0; k < 5; ++k)
                solid(mb, {g.x + 1.1f, F + 0.42f + 0.08f * float(k), g.z - 0.2f}, {g.x + 1.13f, F + 0.45f + 0.08f * float(k), g.z + 0.2f}, black);
            // Exhaust: up from the manifold through the ceiling to the stack, lagged with asbestos-grey wrap.
            cylinderAlong(mb, {g.x + 0.1f, F + 0.88f, g.z + 0.42f}, {g.x + 0.1f, F + 1.2f, g.z + 0.42f}, 0.06f, {0.30f, 0.22f, 0.17f},
                          Material::Plain, 10);
            cylinderAlong(mb, {g.x + 0.1f, F + 1.2f, g.z + 0.42f}, {g.x + 0.1f, F + 2.8f, g.z + 0.42f}, 0.085f, {0.55f, 0.54f, 0.50f},
                          Material::Plain, 12);
            // The control panel on its post: two gauges, the start button, the run/stop switch.
            solid(mb, {g.x + 1.3f, F, g.z - 0.04f}, {g.x + 1.36f, F + 1.1f, g.z + 0.04f}, black);
            solid(mb, {g.x + 1.36f, F + 1.0f, g.z - 0.25f}, {g.x + 1.5f, F + 1.45f, g.z + 0.25f}, {0.30f, 0.32f, 0.29f});
            for (float z : {g.z - 0.12f, g.z + 0.12f}) {
                cylinderAlong(mb, {g.x + 1.5f, F + 1.32f, z}, {g.x + 1.52f, F + 1.32f, z}, 0.055f, {0.85f, 0.84f, 0.78f}, Material::Plain, 12);
                solid(mb, {g.x + 1.52f, F + 1.31f, z - 0.035f}, {g.x + 1.525f, F + 1.33f, z + 0.005f}, black);
            }
            cylinderAlong(mb, {g.x + 1.5f, F + 1.12f, g.z - 0.1f}, {g.x + 1.54f, F + 1.12f, g.z - 0.1f}, 0.025f, {0.6f, 0.08f, 0.06f},
                          Material::Plain, 10);
            solid(mb, {g.x + 1.5f, F + 1.09f, g.z + 0.08f}, {g.x + 1.55f, F + 1.15f, g.z + 0.14f}, black);
        }
        // Fuel line from the day tank along the floor.
        cylinderAlong(mb, {-20.9f, F + 0.03f, 7.6f}, {g.x + 0.2f, F + 0.03f, 7.6f}, 0.012f, kSteel, Material::Plain, 5);
        cylinderAlong(mb, {g.x + 0.2f, F + 0.03f, 7.6f}, {g.x + 0.2f, F + 0.2f, g.z + 0.42f}, 0.012f, kSteel, Material::Plain, 5);
        solid(mb, {-20.9f, F, 7.4f}, {-19.7f, F + 1.3f, 8.5f}, {0.35f, 0.38f, 0.30f});                                     // day tank
        // The blower and filter (hand crank for when the power's out), ducts along the ceiling.
        solid(mb, {-21.4f, F, 4.45f}, {-19.8f, F + 1.0f, 5.2f}, {0.45f, 0.48f, 0.42f});
        mb.cylinder({-20.6f, F + 1.0f, 4.8f}, 0.25f, 0.4f, {0.40f, 0.42f, 0.38f}, Material::Plain, 14);
        cylinderAlong(mb, {-21.45f, F + 0.6f, 4.8f}, {-21.7f, F + 0.6f, 4.8f}, 0.015f, kSteel, Material::Plain, 6);
        solid(mb, {-20.75f, F + 1.4f, 4.65f}, {-20.45f, F + 2.55f, 4.95f}, {0.6f, 0.6f, 0.58f});
        solid(mb, {-25.4f, F + 2.45f, 4.65f}, {-20.45f, F + 2.7f, 4.95f}, {0.6f, 0.6f, 0.58f});
        // Jerrycans.
        for (int k = 0; k < 3; ++k)
            solid(mb, {-25.5f, F, 8.0f - 0.2f * float(k)}, {-25.05f, F + 0.47f, 8.17f - 0.2f * float(k)}, {0.25f, 0.33f, 0.18f});
    }
    // The radio room.
    {
        shell(mb, {{-25.6f, F, -8.6f}, {-21.4f, F + 2.6f, -4.3f}}, openings, p);
        solid(mb, {-25.5f, F + 0.72f, -8.55f}, {-21.5f, F + 0.76f, -7.75f}, kSteel * 1.3f);
        for (float x : {-25.45f, -21.6f})
            solid(mb, {x, F, -8.5f}, {x + 0.06f, F + 0.72f, -7.8f}, kSteel);
        // The sets: a transceiver, a receiver, the teletype; dials and meters.
        solid(mb, {-25.3f, F + 0.76f, -8.55f}, {-24.3f, F + 1.25f, -8.1f}, {0.28f, 0.30f, 0.26f});
        solid(mb, {-24.2f, F + 0.76f, -8.55f}, {-23.4f, F + 1.15f, -8.15f}, {0.20f, 0.21f, 0.20f});
        solid(mb, {-22.9f, F + 0.76f, -8.55f}, {-21.7f, F + 1.05f, -7.9f}, {0.55f, 0.52f, 0.42f});
        for (int k = 0; k < 4; ++k)
            mb.cylinder({-25.15f + 0.25f * float(k), F + 1.0f, -8.1f}, 0.04f, 0.02f, {0.85f, 0.82f, 0.7f}, Material::Plain, 10);
        solid(mb, {-24.0f, F + 0.76f, -7.95f}, {-23.9f, F + 0.95f, -7.85f}, {0.1f, 0.1f, 0.1f}); // the microphone
        // The status board and the county map.
        solid(mb, {-25.58f, F + 1.2f, -7.4f}, {-25.56f, F + 2.3f, -4.8f}, {0.12f, 0.14f, 0.12f});
        solid(mb, {-24.6f, F + 1.3f, -8.58f}, {-22.2f, F + 2.3f, -8.56f}, {0.84f, 0.82f, 0.72f});
        // A chair.
        solid(mb, {-24.0f, F + 0.45f, -7.5f}, {-23.55f, F + 0.5f, -7.05f}, kSteel);
        solid(mb, {-24.0f, F + 0.5f, -7.05f}, {-23.55f, F + 0.95f, -7.0f}, kSteel);
        solid(mb, {-23.8f, F, -7.3f}, {-23.75f, F + 0.45f, -7.25f}, kSteel);
    }
    // The stores: shelving down both sides, the locked cage and its safe in the corner.
    {
        shell(mb, {{-21.1f, F, -8.6f}, {-17.6f, F + 2.6f, -4.3f}}, openings, p);
        shelves(mb, {-21.05f, F, -8.55f}, {-19.2f, F + 2.2f, -8.05f}, 5, hashOf(s.id, 21), false, {0, 0, 1});
        shelves(mb, {-21.05f, F, -6.3f}, {-20.55f, F + 2.2f, -4.4f}, 5, hashOf(s.id, 22), false, {1, 0, 0});
        shelves(mb, {-18.15f, F, -6.6f}, {-17.65f, F + 2.2f, -4.4f}, 5, hashOf(s.id, 23), false, {-1, 0, 0});
        // The cage: steel mesh (bars), a door with a padlock, the floor safe inside.
        const glm::vec3 bar{0.30f, 0.31f, 0.30f};
        for (float z = -8.55f; z <= -7.0f; z += 0.1f)
            cylinderAlong(mb, {-19.05f, F, z}, {-19.05f, F + 2.2f, z}, 0.008f, bar, Material::Plain, 4);
        for (float x = -19.05f; x <= -17.65f; x += 0.1f)
            cylinderAlong(mb, {x, F, -7.0f}, {x, F + 2.2f, -7.0f}, 0.008f, bar, Material::Plain, 4);
        for (float y : {F + 0.05f, F + 1.1f, F + 2.2f}) {
            solid(mb, {-19.08f, y - 0.02f, -8.6f}, {-19.02f, y + 0.02f, -7.0f}, bar);
            solid(mb, {-19.08f, y - 0.02f, -7.03f}, {-17.6f, y + 0.02f, -6.97f}, bar);
        }
        solid(mb, {-18.75f, F, -8.35f}, {-18.05f, F + 0.6f, -7.6f}, {0.16f, 0.17f, 0.16f}); // the safe
        mb.cylinder({-18.4f, F + 0.3f, -7.6f}, 0.06f, 0.02f, {0.7f, 0.7f, 0.65f}, Material::Plain, 12);
        // Shelf for the cash: a board across the back wall at 1 m.
        solid(mb, {-21.0f, F + 0.97f, -8.58f}, {-19.2f, F + 1.0f, -8.0f}, kWood, Material::Plain, sf.wood);
    }
    // The escape crawlway and the ladder shaft.
    {
        Paint e = p;
        e.dado = 0.0f;
        e.wallLow = e.wallHigh = e.ceiling = kRawConcrete;
        shell(mb, {{-33.0f, F, -0.6f}, {-27.9f, F + 2.0f, 0.6f}}, openings, e);
        reveal(mb, {{-27.9f, F, -0.5f}, {-27.6f, F + 1.9f, 0.5f}}, kRawConcrete, concrete);
        shell(mb, {{-34.1f, F, -0.6f}, {-33.0f, 0.0f, 0.6f}}, openings, e);
        // The shaft's upper part, from the ceiling slab to the collar.
        ladder(mb, {-34.0f, F, 0.0f}, {0, 0, 0.45f}, -F + 0.05f, {0.35f, 0.25f, 0.18f});
        // A spray-painted arrow and "UP" would be cute: an arrow will do.
        solid(mb, {-27.62f, F + 1.0f, -0.05f}, {-27.6f, F + 1.5f, 0.05f}, {0.9f, 0.85f, 0.75f});
    }
    // The light fittings.
    for (const Lamp& l : s.lamps)
        if (l.kind == LightKind::Tube)
            tubeFitting(mb, l);
    // A slab under every room on the bottom floor: seams where floors meet show concrete, never the sea's plane below.
    for (const Room& r : s.rooms)
        if (r.box.lo.y <= F + 0.01f)
            solid(mb, {r.box.lo.x - 0.35f, F - 0.3f, r.box.lo.z - 0.35f}, {r.box.hi.x + 0.35f, F - 0.015f, r.box.hi.z + 0.35f}, kRawConcrete,
                  Material::Plain, -1);
}

} // namespace

void buildSitesForBlock(MeshBuilder& mb, const World& w, int bx, int bz, bool far, bool collision)
{
    (void)collision;
    for (const Site& s : sitesInBlock(w, bx, bz)) {
        const size_t first = mb.vertexCount();
        const int tex = mb.texture;
        if (s.kind == SiteKind::StormCellar)
            buildCellar(mb, w, s, far);
        else if (s.kind == SiteKind::Speakeasy)
            buildSpeakeasy(mb, w, s, far);
        else if (s.kind == SiteKind::FreightTunnel)
            buildFreightTunnel(mb, w, s, far);
        else if (s.kind == SiteKind::Battery)
            buildBattery(mb, w, s, far);
        else
            buildBunker(mb, w, s, far);
        mb.texture = tex;
        mb.transformFrom(first, s.rotation(), s.origin);
    }
}

// ---- Cutting the ground -------------------------------------------------------------------

namespace {

Vertex lerpVertex(const Vertex& a, const Vertex& b, float t)
{
    Vertex v = a;
    v.position = glm::mix(a.position, b.position, t);
    const glm::vec3 n = glm::mix(a.normal, b.normal, t);
    v.normal = glm::length(n) > 1e-6f ? glm::normalize(n) : a.normal;
    v.color = glm::mix(a.color, b.color, t);
    v.uv = glm::mix(a.uv, b.uv, t);
    return v;
}

using Poly = std::vector<Vertex>;

// Keeps the part of a polygon on one side of an axis line (axis 0 = x, 2 = z): keepAbove: >= value.
Poly clip(const Poly& in, int axis, float value, bool keepAbove)
{
    Poly out;
    if (in.empty())
        return out;
    auto inside = [&](const Vertex& v) { return keepAbove ? v.position[axis] >= value : v.position[axis] <= value; };
    for (size_t i = 0; i < in.size(); ++i) {
        const Vertex& a = in[i];
        const Vertex& b = in[(i + 1) % in.size()];
        const bool ia = inside(a), ib = inside(b);
        if (ia)
            out.push_back(a);
        if (ia != ib) {
            const float t = (value - a.position[axis]) / (b.position[axis] - a.position[axis]);
            out.push_back(lerpVertex(a, b, t));
        }
    }
    return out;
}

} // namespace

void carveGround(MeshData& data, const World& w, glm::vec2 lo, glm::vec2 hi)
{
    std::vector<const Site*> sites;
    sitesNear(w, (lo + hi) * 0.5f, glm::length(hi - lo) * 0.5f + 2.0f, sites);
    if (sites.empty())
        return;
    const glm::vec3 org = data.origin;
    for (const Site* s : sites)
        for (const Box& c : s->cuts) {
            const redline::Bounds b = s->worldBox(c);
            const float x0 = b.min.x, x1 = b.max.x, z0 = b.min.z, z1 = b.max.z;
            if (x1 < lo.x - 1.0f || x0 > hi.x + 1.0f || z1 < lo.y - 1.0f || z0 > hi.y + 1.0f)
                continue;
            const float yLo = s->origin.y - 6.0f, yHi = s->origin.y + 6.0f;
            std::vector<uint32_t> kept;
            kept.reserve(data.indices.size());
            for (size_t t = 0; t + 2 < data.indices.size(); t += 3) {
                const uint32_t ia = data.indices[t], ib = data.indices[t + 1], ic = data.indices[t + 2];
                const Vertex* v[3] = {&data.vertices[ia], &data.vertices[ib], &data.vertices[ic]};
                bool ground = int(v[0]->material + 0.5f) == int(Material::Terrain);
                float minX = 1e30f, maxX = -1e30f, minZ = 1e30f, maxZ = -1e30f, minY = 1e30f, maxY = -1e30f;
                for (const Vertex* q : v) {
                    const glm::vec3 p = q->position + org;
                    minX = std::min(minX, p.x), maxX = std::max(maxX, p.x);
                    minZ = std::min(minZ, p.z), maxZ = std::max(maxZ, p.z);
                    minY = std::min(minY, p.y), maxY = std::max(maxY, p.y);
                }
                // In town: the sidewalk's slab too (flat, at the way in's level; never a wall or the street).
                if (!ground && s->paved)
                    ground = (int(v[0]->material + 0.5f) == int(Material::Concrete) || int(v[0]->material + 0.5f) == int(Material::Plain) ||
                              int(v[0]->material + 0.5f) == int(Material::Asphalt)) && // or the road, for a manhole
                             maxY - minY < 0.02f && std::abs(maxY - s->origin.y) < 0.25f;
                const bool touches = ground && maxX > x0 && minX < x1 && maxZ > z0 && minZ < z1 && maxY > yLo && minY < yHi;
                if (!touches) {
                    kept.insert(kept.end(), {ia, ib, ic});
                    continue;
                }
                // The parts outside the hole: left of it, right of it, then (between) in front and behind.
                Poly cur;
                for (const Vertex* q : v) {
                    Vertex r = *q;
                    r.position += org;
                    cur.push_back(r);
                }
                auto emit = [&](const Poly& piece) {
                    for (size_t j = 1; j + 1 < piece.size(); ++j) {
                        const auto base = uint32_t(data.vertices.size());
                        for (const Vertex* q : {&piece[0], &piece[j], &piece[j + 1]}) {
                            Vertex r = *q;
                            r.position -= org;
                            data.vertices.push_back(r);
                        }
                        kept.insert(kept.end(), {base, base + 1, base + 2});
                    }
                };
                emit(clip(cur, 0, x0, false));
                cur = clip(cur, 0, x0, true);
                emit(clip(cur, 0, x1, true));
                cur = clip(cur, 0, x1, false);
                emit(clip(cur, 2, z0, false));
                cur = clip(cur, 2, z0, true);
                emit(clip(cur, 2, z1, true));
            }
            data.indices.swap(kept);
        }
}

// ---- Doors and glows -----------------------------------------------------------------------

MeshData doorMesh(const Door& d)
{
    MeshBuilder mb;
    const float W = glm::length(d.across), H = glm::length(d.up);
    const glm::vec3 X = d.across / W, Y = d.up / H, Z = glm::cross(X, Y);
    (void)Y;
    const float t = glm::dot(Z, d.inward) >= 0.0f ? d.thickness : -d.thickness;
    const float z0 = std::min(0.0f, t), z1 = std::max(0.0f, t);
    const Surfaces& sf = surfaces();
    switch (d.kind) {
    case DoorKind::CellarLeaf: {
        // Planks across the slope, two steel straps, a pull handle near the free edge.
        mb.texture = sf.wood;
        const int planks = 7;
        for (int k = 0; k < planks; ++k) {
            const float y0 = H * float(k) / float(planks) + 0.004f, y1 = H * float(k + 1) / float(planks) - 0.004f;
            const float shade = 0.9f + 0.1f * float((k * 7) % 3) / 2.0f;
            mb.box({0.0f, y0, z0}, {W, y1, z1}, d.colour * shade, Material::Plain, false);
        }
        mb.texture = -1;
        const float outer = t > 0.0f ? z0 - 0.006f : z1;
        for (float y : {H * 0.2f, H * 0.8f})
            mb.box({0.02f, y - 0.03f, std::min(outer, outer + 0.006f)}, {W * 0.8f, y + 0.03f, std::max(outer, outer + 0.006f)}, kSteel,
                   Material::Plain, false);
        // Bare battens on the underside (never painted), seen when the leaf is thrown open.
        const float inner = t > 0.0f ? z1 : z0;
        mb.texture = sf.wood;
        for (float y : {H * 0.15f, H * 0.5f, H * 0.85f})
            mb.box({0.05f, y - 0.05f, std::min(inner, inner + (t > 0.0f ? 0.04f : -0.04f))},
                   {W - 0.05f, y + 0.05f, std::max(inner, inner + (t > 0.0f ? 0.04f : -0.04f))}, kWood, Material::Plain, false);
        mb.texture = -1;
        const float hz = t > 0.0f ? z0 - 0.05f : z1 + 0.05f;
        mb.box({W - 0.14f, H * 0.45f, std::min(hz, z0)}, {W - 0.11f, H * 0.55f, std::max(hz, z1)}, kSteel, Material::Plain, false);
        break;
    }
    case DoorKind::Blast: {
        mb.box({0.0f, 0.0f, z0}, {W, H, z1}, d.colour, Material::Plain, false);
        // The rim of the face, the locking wheel, its spokes, two heavy hinges.
        const float face = t > 0.0f ? z1 : z0, out = t > 0.0f ? 0.04f : -0.04f;
        for (const glm::vec4& r : {glm::vec4(0.0f, 0.0f, W, 0.06f), glm::vec4(0.0f, H - 0.06f, W, H), glm::vec4(0.0f, 0.0f, 0.06f, H),
                                   glm::vec4(W - 0.06f, 0.0f, W, H)})
            mb.box({r.x, r.y, std::min(face, face + out)}, {r.z, r.w, std::max(face, face + out)}, d.colour * 0.8f, Material::Plain, false);
        const glm::vec3 c{W * 0.5f, H * 0.5f, face};
        const int n = 16;
        for (int k = 0; k < n; ++k) {
            const float a0 = 2.0f * kPi * float(k) / float(n), a1 = 2.0f * kPi * float(k + 1) / float(n);
            const glm::vec3 p0 = c + glm::vec3(std::cos(a0) * 0.28f, std::sin(a0) * 0.28f, out * 3.0f);
            const glm::vec3 p1 = c + glm::vec3(std::cos(a1) * 0.28f, std::sin(a1) * 0.28f, out * 3.0f);
            cylinderAlong(mb, p0, p1, 0.02f, {0.55f, 0.12f, 0.1f}, Material::Plain, 6);
        }
        for (int k = 0; k < 3; ++k) {
            const float a = 2.0f * kPi * float(k) / 3.0f;
            cylinderAlong(mb, c + glm::vec3(0, 0, out * 3.0f), c + glm::vec3(std::cos(a) * 0.28f, std::sin(a) * 0.28f, out * 3.0f), 0.015f,
                          {0.55f, 0.12f, 0.1f}, Material::Plain, 6);
        }
        cylinderAlong(mb, c, c + glm::vec3(0, 0, out * 3.0f), 0.04f, kSteel, Material::Plain, 8);
        for (float y : {0.35f, H - 0.35f})
            cylinderAlong(mb, {-0.06f, y - 0.15f, (z0 + z1) * 0.5f}, {-0.06f, y + 0.15f, (z0 + z1) * 0.5f}, 0.07f, kSteel, Material::Plain, 10);
        break;
    }
    case DoorKind::Pavement: {
        // Diamond-plate steel: the leaf, a raised lattice of small diamonds, a lifting ring sunk in
        // a pocket, angle-iron ribs and the safety stay on the underside.
        mb.box({0.0f, 0.0f, z0}, {W, H, z1}, d.colour, Material::Plain, false);
        const float top = t > 0.0f ? z0 : z1, up = t > 0.0f ? -0.004f : 0.004f;
        // The tread pattern: short raised ribs, each crossing its neighbours at right angles.
        int row = 0;
        for (float y = 0.05f; y < H - 0.04f; y += 0.045f, ++row)
            for (float x = 0.045f + (row % 2 ? 0.0225f : 0.0f); x < W - 0.035f; x += 0.045f) {
                const float s45 = (int((x - 0.045f) / 0.045f + 0.5f) + row) % 2 ? 1.0f : -1.0f;
                const glm::vec3 c{x, y, top + up * 0.5f};
                cylinderAlong(mb, c - glm::vec3(0.012f, 0.012f * s45, 0.0f), c + glm::vec3(0.012f, 0.012f * s45, 0.0f), 0.0035f, d.colour * 1.25f,
                              Material::Plain, 4);
            }
        mb.box({W - 0.16f, H * 0.5f - 0.07f, std::min(top, top + up * 0.5f)}, {W - 0.04f, H * 0.5f + 0.07f, std::max(top, top + up * 0.5f)},
               d.colour * 0.55f, Material::Plain, false);
        cylinderAlong(mb, {W - 0.1f, H * 0.5f - 0.05f, top + up}, {W - 0.1f, H * 0.5f + 0.05f, top + up}, 0.008f, kSteel * 1.4f,
                      Material::Plain, 6);
        const float under = t > 0.0f ? z1 : z0, down = t > 0.0f ? 0.05f : -0.05f;
        for (float y : {0.15f, H * 0.5f, H - 0.15f})
            mb.box({0.03f, y - 0.025f, std::min(under, under + down)}, {W - 0.03f, y + 0.025f, std::max(under, under + down)},
                   d.colour * 0.7f, Material::Plain, false);
        for (float y : {0.25f, H - 0.25f})
            mb.box({-0.04f, y - 0.06f, std::min(top, under)}, {0.03f, y + 0.06f, std::max(top, under)}, kSteel, Material::Plain, false);
        break;
    }
    case DoorKind::Shelf: {
        // A plank shelf unit like the others round the room: uprights, a back of boards, five shelves of
        // jars, tins and bottles. Its back, seen from the passage once it's swung, is bare boards and a
        // steel strap hinge.
        const Surfaces& sfs = surfaces();
        const float front = t > 0.0f ? z0 : z1, back = t > 0.0f ? z1 : z0, depth = back - front;
        const glm::vec3 wood = d.colour;
        mb.texture = sfs.wood;
        mb.box({0.0f, 0.0f, std::min(front, back)}, {0.04f, H, std::max(front, back)}, wood, Material::Plain, false);
        mb.box({W - 0.04f, 0.0f, std::min(front, back)}, {W, H, std::max(front, back)}, wood, Material::Plain, false);
        mb.box({0.0f, 0.0f, std::min(back, back - depth * 0.08f)}, {W, H, std::max(back, back - depth * 0.08f)}, wood * 0.85f,
               Material::Plain, false);
        for (int k = 0; k < 5; ++k) {
            const float y = 0.08f + float(k) * 0.47f;
            mb.box({0.04f, y - 0.025f, std::min(front, back)}, {W - 0.04f, y, std::max(front, back)}, wood, Material::Plain, false);
        }
        mb.texture = -1;
        // Its stock, the same jumble as on the real shelves: cases, tins, bottles, gaps, a film of dust.
        MeshBuilder stock;
        Random r(hashOf(uint64_t(W * 1000.0f), 77));
        const float face = t > 0.0f ? -1.0f : 1.0f;
        for (int k = 0; k < 4; ++k) {
            const float y = 0.08f + float(k) * 0.47f;
            stock.box({0.045f, y, std::min(front, back) + 0.01f}, {W - 0.045f, y + 0.0015f, std::max(front, back) - 0.03f},
                      {0.21f, 0.20f, 0.18f}, Material::Plain, false);
            float x = 0.06f + 0.1f * r.unit();
            while (x < W - 0.12f) {
                const float pick = r.unit();
                if (pick < 0.15f) {
                    x += 0.15f + 0.2f * r.unit();
                    continue;
                }
                if (pick < 0.42f && x + 0.4f < W - 0.05f) {
                    const float w = 0.28f + 0.12f * r.unit(), h = 0.18f + 0.12f * r.unit(), dz = 0.22f + 0.06f * r.unit();
                    const float zc = front + depth * 0.5f;
                    stock.box({x, y, zc - dz * 0.5f}, {x + w, y + h, zc + dz * 0.5f}, glm::vec3(0.50f, 0.38f, 0.25f) * (0.75f + 0.3f * r.unit()),
                              Material::Plain, false);
                    x += w + 0.02f;
                    continue;
                }
                static const char* kinds[] = {"can_beans", "can_tomato", "can_milk", "bottle_rye", "bottle_gin", "bottle_green", "cracker_tin", "jar_pickle"};
                const int kind = std::min(7, int(r.unit() * 8.0f));
                const float w = kind == 6 ? 0.31f : kind >= 3 && kind <= 5 ? 0.09f : 0.17f;
                const int count = kind == 6 ? 1 : 2 + int(r.unit() * 3.0f);
                for (int c = 0; c < count && x + w < W - 0.05f; ++c) {
                    const glm::vec3 at{x + w * 0.5f, y, front - face * (w * 0.5f + 0.03f + 0.08f * r.unit())};
                    if (!prop(stock, kinds[kind], at, glm::normalize(glm::vec3(0.2f * (r.unit() - 0.5f), 0, face))))
                        stock.cylinder(at, 0.045f, 0.16f, {0.6f, 0.25f, 0.15f}, Material::Plain, 8);
                    x += w + 0.01f;
                }
                x += 0.04f + 0.06f * r.unit();
            }
        }
        mb.append(stock.data(), glm::mat3(1.0f), glm::vec3(0.0f));
        for (float y : {0.3f, H - 0.3f})
            mb.box({-0.01f, y - 0.03f, std::min(back, back + (t > 0.0f ? 0.01f : -0.01f))}, {0.45f, y + 0.03f,
                   std::max(back, back + (t > 0.0f ? 0.01f : -0.01f))}, kSteel, Material::Plain, false);
        break;
    }
    case DoorKind::Hatch: {
        if (d.look == 1) {
            // A round cast-iron manhole lid: raised rings and a cross-hatched grip pattern, a pick hole.
            const glm::vec3 c0{W * 0.5f, H * 0.5f, z0}, c1{W * 0.5f, H * 0.5f, z1};
            const float R = std::min(W, H) * 0.48f;
            cylinderAlong(mb, c0, c1, R, d.colour, Material::Plain, 28);
            const float face = t > 0.0f ? z0 : z1, out = t > 0.0f ? -1.0f : 1.0f;
            auto ring = [&](float r0, float r1, float hgt, glm::vec3 col) {
                const int seg = 28;
                for (int i = 0; i < seg; ++i) {
                    const float a0 = 2.0f * kPi * float(i) / float(seg), a1 = 2.0f * kPi * float(i + 1) / float(seg);
                    const glm::vec3 e0{std::cos(a0), std::sin(a0), 0.0f}, e1{std::cos(a1), std::sin(a1), 0.0f};
                    const glm::vec3 m{W * 0.5f, H * 0.5f, face + out * hgt};
                    faceQuad(mb, m + e0 * r0, m + e1 * r0, m + e1 * r1, m + e0 * r1, {0, 0, out}, col, Material::Plain);
                }
            };
            ring(R * 0.86f, R * 0.95f, 0.006f, d.colour * 1.6f);
            ring(R * 0.45f, R * 0.52f, 0.006f, d.colour * 1.6f);
            for (int k = -3; k <= 3; ++k) // the grip: raised bars across the middle
                for (int dir = 0; dir < 2; ++dir) {
                    const float o = float(k) * R * 0.2f, l = std::sqrt(std::max(0.0f, R * R * 0.7f - o * o));
                    const glm::vec3 m{W * 0.5f, H * 0.5f, face + out * 0.004f};
                    const glm::vec3 a = dir ? glm::vec3(o, -l, 0.0f) : glm::vec3(-l, o, 0.0f), b = dir ? glm::vec3(o, l, 0.0f) : glm::vec3(l, o, 0.0f);
                    const glm::vec3 sd = dir ? glm::vec3(0.008f, 0, 0) : glm::vec3(0, 0.008f, 0);
                    faceQuad(mb, m + a - sd, m + b - sd, m + b + sd, m + a + sd, {0, 0, out}, d.colour * 1.35f, Material::Plain);
                }
            break;
        }
        mb.box({0.0f, 0.0f, z0}, {W, H, z1}, d.colour, Material::Plain, false);
        const float face = t > 0.0f ? z0 : z1, out = t > 0.0f ? -0.03f : 0.03f;
        mb.box({W * 0.7f, H * 0.45f, std::min(face, face + out)}, {W * 0.9f, H * 0.55f, std::max(face, face + out)}, kSteel, Material::Plain, false);
        break;
    }
    case DoorKind::Hinged:
    default: {
        // The Blender kit's steel leaf (1.0 x 2.1 m, hinge at x = 0, its outside face toward kit +z
        // and its slab behind, at z -0.06..0): mirrored through its back so the outside looks away
        // from `inward` here, with the triangles' winding turned to match.
        if (d.look == 3) {
            // A steel bulkhead door: a riveted plate on an angle-iron frame, a handwheel in the middle
            // working six dogs round its edge, painted a dull green gone dark.
            const float outF = t > 0.0f ? z0 : z1, inF = t > 0.0f ? z1 : z0, dir = t > 0.0f ? -1.0f : 1.0f;
            mb.box({0.0f, 0.0f, z0}, {W, H, z1}, d.colour * 0.55f, Material::Plain, false);
            for (float face : {outF, inF}) {
                const float f = face == outF ? dir : -dir;
                auto slab = [&](float x0, float y0, float x1, float y1, float depth, glm::vec3 c) {
                    mb.box({x0, y0, std::min(face, face + f * depth)}, {x1, y1, std::max(face, face + f * depth)}, c, Material::Plain, false);
                };
                const glm::vec3 frame = d.colour * 0.42f;
                slab(0.0f, 0.0f, 0.06f, H, 0.025f, frame);
                slab(W - 0.06f, 0.0f, W, H, 0.025f, frame);
                slab(0.0f, 0.0f, W, 0.06f, 0.025f, frame);
                slab(0.0f, H - 0.06f, W, H, 0.025f, frame);
                slab(0.06f, H * 0.5f - 0.03f, W - 0.06f, H * 0.5f + 0.03f, 0.02f, frame); // a stiffener across
                for (float x = 0.1f; x < W - 0.05f; x += 0.12f)
                    for (float y : {0.03f, H - 0.03f})
                        mb.ellipsoid({x, y, face + f * 0.028f}, {0.011f, 0.011f, 0.006f}, d.colour * 0.5f, Material::Plain, 6, 3);
                // The handwheel and its hub.
                const glm::vec3 hc{W * 0.5f, H * 0.5f + 0.15f, face + f * 0.11f};
                const int n = 14;
                for (int k = 0; k < n; ++k) {
                    const float a0 = 2.0f * kPi * float(k) / float(n), a1 = 2.0f * kPi * float(k + 1) / float(n);
                    cylinderAlong(mb, hc + glm::vec3(std::cos(a0), std::sin(a0), 0.0f) * 0.17f, hc + glm::vec3(std::cos(a1), std::sin(a1), 0.0f) * 0.17f,
                                  0.014f, {0.10f, 0.10f, 0.10f}, Material::Plain, 5);
                }
                for (int k = 0; k < 3; ++k) {
                    const float a = kPi * float(k) / 3.0f;
                    cylinderAlong(mb, hc - glm::vec3(std::cos(a), std::sin(a), 0.0f) * 0.17f, hc + glm::vec3(std::cos(a), std::sin(a), 0.0f) * 0.17f,
                                  0.01f, {0.10f, 0.10f, 0.10f}, Material::Plain, 4);
                }
                cylinderAlong(mb, {hc.x, hc.y, face}, hc, 0.035f, {0.12f, 0.12f, 0.12f}, Material::Plain, 8);
                // The dogs: wedge levers over the frame, three each side.
                for (float y : {0.35f, H * 0.5f, H - 0.35f})
                    for (float x : {0.0f, W - 0.14f})
                        slab(x, y - 0.03f, x + 0.14f, y + 0.03f, 0.05f, {0.14f, 0.14f, 0.13f});
            }
            break;
        }
        if (d.look == 1 || d.look == 2) {
            // 1: oak planks over a steel sheet (12-gauge, bolted through), strap hinges, a sliding peephole at
            // eye height. 2: a low door panelled like the wainscot round it, a little brass knob.
            const Surfaces& sfs = surfaces();
            const float outF = t > 0.0f ? z0 : z1, inF = t > 0.0f ? z1 : z0, dir = t > 0.0f ? -1.0f : 1.0f;
            mb.texture = sfs.wood;
            if (d.look == 1) {
                const int planks = 5;
                for (int k = 0; k < planks; ++k) {
                    const float x0 = W * float(k) / float(planks) + 0.003f, x1 = W * float(k + 1) / float(planks) - 0.003f;
                    mb.box({x0, 0.0f, z0}, {x1, H, z1}, d.colour * (0.92f + 0.08f * float(k % 2)), Material::Plain, false);
                }
                // The room's side: the steel cased in walnut, stiles and rails round two raised panels
                // like the wainscot, so from the bar it's only a door (rubbed darker round the bolts).
                {
                    const float g = -dir; // out of the inside face, into the room
                    auto skin = [&](float x0, float y0, float x1, float y1, float a, float b, const glm::vec3& c) {
                        mb.box({x0, y0, std::min(inF + g * a, inF + g * b)}, {x1, y1, std::max(inF + g * a, inF + g * b)}, c, Material::Plain, false);
                    };
                    const glm::vec3 wal = d.colour * 0.85f;
                    skin(0.0f, 0.0f, W, H, 0.0f, 0.012f, wal * 0.9f);
                    skin(0.0f, 0.0f, 0.11f, H, 0.012f, 0.03f, wal);            // the stiles
                    skin(W - 0.11f, 0.0f, W, H, 0.012f, 0.03f, wal);
                    for (const glm::vec2& r : {glm::vec2(0.0f, 0.18f), glm::vec2(0.92f, 1.1f), glm::vec2(H - 0.14f, H)})
                        skin(0.11f, r.x, W - 0.11f, r.y, 0.012f, 0.03f, wal); // the rails
                    for (const glm::vec2& r : {glm::vec2(0.24f, 0.86f), glm::vec2(1.16f, H - 0.2f)}) {
                        skin(0.17f, r.x, W - 0.17f, r.y, 0.012f, 0.022f, wal * 1.15f); // the raised fields
                        skin(0.2f, r.x + 0.03f, W - 0.2f, r.y - 0.03f, 0.022f, 0.026f, wal * 1.25f);
                    }
                }
                mb.texture = -1;
                for (float y : {0.3f, H - 0.3f}) {
                    mb.box({-0.03f, y - 0.035f, std::min(outF, outF + dir * 0.008f)}, {W * 0.75f, y + 0.035f, std::max(outF, outF + dir * 0.008f)},
                           {0.12f, 0.12f, 0.12f}, Material::Plain, false);
                    for (float x = 0.1f; x < W * 0.75f; x += 0.15f)
                        mb.ellipsoid({x, y, outF + dir * 0.008f}, {0.012f, 0.012f, 0.006f}, {0.2f, 0.2f, 0.2f}, Material::Plain, 6, 3);
                }
                // The peephole: a dark slot behind a brass grille and a slide.
                const float ey = 1.55f;
                mb.box({W * 0.5f - 0.11f, ey - 0.045f, std::min(outF, outF + dir * 0.004f)}, {W * 0.5f + 0.11f, ey + 0.045f,
                       std::max(outF, outF + dir * 0.004f)}, {0.03f, 0.025f, 0.02f}, Material::Plain, false);
                for (float x = -0.08f; x <= 0.081f; x += 0.04f)
                    mb.box({W * 0.5f + x - 0.004f, ey - 0.045f, std::min(outF, outF + dir * 0.012f)},
                           {W * 0.5f + x + 0.004f, ey + 0.045f, std::max(outF, outF + dir * 0.012f)}, kBrass, Material::Plain, false);
                mb.box({W * 0.5f - 0.15f, ey - 0.07f, std::min(outF + dir * 0.012f, outF + dir * 0.018f)},
                       {W * 0.5f - 0.1f, ey + 0.07f, std::max(outF + dir * 0.012f, outF + dir * 0.018f)}, kBrass * 0.8f, Material::Plain, false);
                for (float face : {outF, inF}) {
                    const float f = face == outF ? dir : -dir;
                    mb.box({W - 0.16f, 0.98f, std::min(face, face + f * 0.06f)}, {W - 0.08f, 1.08f, std::max(face, face + f * 0.06f)}, kBrass,
                           Material::Plain, false);
                }
                // The bolts on the inside, top and bottom.
                for (float y : {0.25f, H - 0.25f})
                    mb.box({W - 0.3f, y - 0.02f, std::min(inF, inF - dir * 0.045f)}, {W - 0.02f, y + 0.02f, std::max(inF, inF - dir * 0.045f)},
                           kSteel * 1.3f, Material::Plain, false);
            } else {
                mb.box({0.0f, 0.0f, z0}, {W, H, z1}, d.colour, Material::Plain, false);
                for (float face : {outF, inF}) {
                    const float f = face == outF ? dir : -dir;
                    for (const glm::vec4& pnl : {glm::vec4(0.1f, 0.12f, W - 0.1f, 0.9f), glm::vec4(0.1f, 1.02f, W - 0.1f, H - 0.12f)})
                        mb.box({pnl.x, pnl.y, std::min(face, face + f * 0.012f)}, {pnl.z, pnl.w, std::max(face, face + f * 0.012f)}, d.colour * 1.2f,
                               Material::Plain, false);
                    mb.texture = -1;
                    mb.ellipsoid({W - 0.1f, 0.9f, face + f * 0.03f}, {0.025f, 0.025f, 0.02f}, kBrass, Material::Plain, 8, 5);
                    mb.box({W - 0.12f, 0.88f, std::min(face, face + f * 0.03f)}, {W - 0.08f, 0.92f, std::max(face, face + f * 0.03f)}, kBrass,
                           Material::Plain, false);
                    mb.texture = sfs.wood;
                }
                mb.texture = -1;
            }
            break;
        }
        if (const MeshData* kit = kitMesh("steel_door"); kit && std::abs(W - 1.0f) < 0.05f && std::abs(H - 2.1f) < 0.05f) {
            const float sgn = t > 0.0f ? -1.0f : 1.0f;
            const auto base = uint32_t(mb.data().vertices.size());
            MeshData md = *kit;
            for (Vertex& v : md.vertices) {
                v.position = (v.position + md.origin) * glm::vec3(1, 1, sgn);
                v.normal.z *= sgn;
            }
            md.origin = glm::vec3(0.0f);
            if (sgn < 0.0f)
                for (size_t i = 0; i + 2 < md.indices.size(); i += 3)
                    std::swap(md.indices[i + 1], md.indices[i + 2]);
            mb.append(md, glm::mat3(1.0f), glm::vec3(0.0f));
            (void)base;
            // The inside: a lever and a push plate.
            const float in = t > 0.0f ? z1 : z0, out = t > 0.0f ? 0.06f : -0.06f;
            mb.box({W - 0.26f, 1.0f, std::min(in, in + out)}, {W - 0.06f, 1.04f, std::max(in, in + out)}, {0.6f, 0.6f, 0.58f}, Material::Plain,
                   false);
            break;
        }
        mb.box({0.0f, 0.0f, z0}, {W, H, z1}, d.colour, Material::Plain, false);
        // Panels pressed into the steel, a lever handle both sides.
        for (float y : {0.25f, 1.15f})
            for (float face : {z0 - 0.004f, z1})
                mb.box({0.12f, y, face}, {W - 0.12f, y + 0.7f, face + 0.004f}, d.colour * 0.85f, Material::Plain, false);
        for (float face : {z0 - 0.06f, z1})
            mb.box({W - 0.2f, 1.0f, face}, {W - 0.06f, 1.04f, face + 0.06f}, {0.6f, 0.6f, 0.58f}, Material::Metal, false);
        break;
    }
    }
    // (In the door's own frame: UndergroundSystem::doorTransform turns it into place.)
    return std::move(mb.data());
}

MeshData glowMesh(const Site& s, LightKind kind)
{
    MeshBuilder mb;
    for (const Lamp& l : s.lamps) {
        if (l.kind != kind)
            continue;
        if (kind == LightKind::Tube) {
            const glm::vec3 h = l.lineHalf;
            // Two 38 mm tubes under the fitting's open diffuser, bright enough to read as lit
            // (emissive is scaled by the renderer; >1 keeps them white against the lit ceiling).
            const glm::vec3 across = std::abs(h.x) > std::abs(h.z) ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0);
            for (float off : {-0.045f, 0.045f})
                cylinderAlong(mb, l.at - h * 0.97f + across * off, l.at + h * 0.97f + across * off, 0.019f, {2.2f, 2.35f, 2.5f},
                              Material::Emissive, 10);
        } else if (kind == LightKind::Bulb) {
            if (s.kind == SiteKind::Battery)
                continue; // the explorers' lamps glow in their own meshes
            // A clear pear bulb, its filament glowing through.
            mb.ellipsoid(l.at - glm::vec3(0, 0.035f, 0), {0.03f, 0.045f, 0.03f}, {2.6f, 2.0f, 1.3f}, Material::Emissive, 10, 7);
        } else if (kind == LightKind::Sconce) {
            // The flame-shaped bulb inside the shade, and the shade lit from within.
            mb.ellipsoid(l.at - glm::vec3(0, 0.0f, 0), {0.016f, 0.03f, 0.016f}, {2.4f, 1.7f, 0.9f}, Material::Emissive, 8, 6);
        } else if (kind == LightKind::Lantern) {
            // The kit's lit globe and flame where they're found, else a bare flame.
            const glm::vec3 foot = l.at - glm::vec3(0, kLanternFlame, 0);
            const bool kit = prop(mb, "lantern.globe_lit", foot, {0, 0, -1});
            if (kit)
                prop(mb, "lantern.flame", foot, {0, 0, -1});
            else
                mb.ellipsoid(l.at - glm::vec3(0, 0.02f, 0), {0.018f, 0.035f, 0.018f}, {1.0f, 0.62f, 0.25f}, Material::Emissive, 8, 6);
        }
    }
    MeshData out = std::move(mb.data());
    const glm::mat3 R = s.rotation();
    out.bounds = redline::Bounds{};
    for (Vertex& v : out.vertices) {
        v.position = s.origin + R * v.position;
        v.normal = R * v.normal;
        out.bounds.include(v.position); // (in the world now: the renderer culls by these)
    }
    return out;
}

} // namespace sandbox::underground
