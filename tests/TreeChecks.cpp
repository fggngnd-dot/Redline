// Headless checks for Kaskaw's trees (trees/TreeSpots, trees/TreeField):
//
//   * a block's trees come out the same every time (the woods are never
//     stored, so they must be worked out the same way again);
//   * no tree stands on a road corridor, in a lake or stream, on a beach,
//     on a cliff or on a trail, and every tree stays inside its block;
//   * the mountains are mostly conifers, the lowland woods mostly broadleaf;
//   * the woods are thick where forestCover says so;
//   * the library's levels of detail get lighter level by level, and stay
//     within their triangle budgets;
//   * the level-of-detail picks run on without gaps: at every distance the
//     levels drawn add up to one whole tree (no flicker, no doubled trees);
//   * a block's merged far mesh holds every tree's distant shape;
//   * the wind trees and grass bend in is the weather's own, where they
//     stand: a storm's gust front far off doesn't touch a calm wood, and
//     a forced wind (--wind) overrides it;
//   * a knocked tree swings the way it was pushed and settles within seconds.
//
// Run RedlineTreeChecks; it prints what happened and returns non-zero if any check failed.

#include "GroundMeshes.h"
#include "Island.h"
#include "World.h"
#include "roads/RoadNetwork.h"
#include "trees/TreeField.h"
#include "trees/CityGreen.h"
#include "WorldMeshes.h"
#include "trees/Impostors.h"
#include "trees/Rocks.h"
#include "trees/Fields.h"
#include "trees/Meadows.h"
#include "trees/Crops.h"
#include "Grass.h"
#include "Random.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <glm/gtc/quaternion.hpp>
#include <redline/physics/PhysicsWorld.h>
#include "trees/Undergrowth.h"
#include "Foliage.h"
#include "trees/TreeSpots.h"
#include "trees/Coast.h"
#include "wild/WildCountry.h"
#include "Weather.h"
#include "weather/WeatherSystem.h"

#include <chrono>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/glm.hpp>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::trees;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

} // namespace

int main()
{
    std::printf("Kaskaw tree checks\n");
    World world{WorldSettings{}};
    const wild::WildCountry& wildPlaces = wild::wildCountry(world);

    std::printf("Placement\n");
    const int side = world.blocksPerSide();
    size_t blocks = 0, total = 0, badCorridor = 0, badWater = 0, badOutside = 0, badTrail = 0, badSlope = 0, differ = 0, inLane = 0;
    size_t mountainConifers = 0, mountainTrees = 0, lowConifers = 0, lowTrees = 0;
    size_t thickBlocks = 0, thickTrees = 0;
    double spotMs = 0.0;
    std::vector<TreeSpot> a, b;
    for (int bz = 0; bz < side; bz += 3)
        for (int bx = 0; bx < side; bx += 3) {
            const BlockPlan plan = world.planBlock(bx, bz);
            if (plan.kind != BlockKind::Rural)
                continue;
            const auto t0 = std::chrono::steady_clock::now();
            wildTreeSpots(world, plan, a);
            spotMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            wildTreeSpots(world, plan, b);
            ++blocks;
            total += a.size();
            if (a.size() != b.size())
                ++differ;
            const glm::vec2 mid{(plan.x0 + plan.x1) * 0.5f, (plan.z0 + plan.z1) * 0.5f};
            const float mountain = world.island().mountainAmount(mid);
            const float cover = wild::forestCover(world, mid);
            if (cover > 0.8f) {
                ++thickBlocks;
                thickTrees += a.size();
            }
            for (size_t i = 0; i < a.size(); ++i) {
                const TreeSpot& s = a[i];
                if (i < b.size() && (glm::distance(s.base, b[i].base) > 1e-4f || s.species != b[i].species || s.variant != b[i].variant))
                    ++differ;
                const glm::vec2 p{s.base.x, s.base.z};
                badCorridor += world.roads().onCorridor(p, 5.9f);
                badWater += world.island().inlandWater(p) || (groundAt(world, p) < 0.6f && s.species != Species::RedMangrove);
                const glm::vec2 ground = wildGroundMin(world, plan); // the block and its open lanes
                badOutside += p.x < ground.x || p.x > plan.x1 || p.y < ground.y || p.y > plan.z1;
                inLane += p.x < plan.x0 || p.y < plan.z0;
                badTrail += wildPlaces.trailDistance(p) < 2.9f;
                badSlope += glm::length(world.island().slopeAt(p)) > 1.25f;
                if (mountain > 0.3f) {
                    ++mountainTrees;
                    mountainConifers += isConifer(s.species);
                } else if (s.base.y < 60.0f && coastAt(world, p, s.base.y).zone == CoastZone::None) { // inland lowlands
                    ++lowTrees;
                    lowConifers += isConifer(s.species);
                }
                if (s.variant >= kVariants || s.scale <= 0.3f || s.scale > 2.0f)
                    ++differ;
            }
        }
    std::printf("  %zu countryside blocks sampled, %zu trees, %.3f ms per block\n", blocks, total, spotMs / double(std::max<size_t>(blocks, 1)));
    check(blocks > 300 && total > 20000, "the countryside has woods (trees)", double(total));
    check(differ == 0, "every block's trees come out the same each time (mismatches)", double(differ));
    check(badCorridor == 0, "no tree on a road corridor", double(badCorridor));
    check(badWater == 0, "no tree in a lake, a stream or on a beach", double(badWater));
    check(badOutside == 0, "every tree inside its block (or the open lane beside it)", double(badOutside));
    check(inLane > total / 20, "the woods carry on across the unused lanes between blocks (trees there)", double(inLane));
    check(badTrail == 0, "no tree on a trail", double(badTrail));
    check(badSlope == 0, "no tree on a cliff", double(badSlope));
    const double mountainShare = mountainTrees ? double(mountainConifers) / double(mountainTrees) : 0.0;
    const double lowShare = lowTrees ? double(lowConifers) / double(lowTrees) : 1.0;
    check(mountainTrees > 1000 && mountainShare > 0.8, "the mountains are mostly conifers (share)", mountainShare);
    check(lowTrees > 500 && lowShare < 0.4, "the lowland woods are mostly broadleaf (conifer share)", lowShare);
    const double thick = thickBlocks ? double(thickTrees) / double(thickBlocks) : 0.0;
    check(thick > 100.0, "thick forest blocks hold over 100 trees each (average)", thick);
    check(spotMs / double(std::max<size_t>(blocks, 1)) < 5.0, "working out a block's trees is quick (ms)", spotMs / double(std::max<size_t>(blocks, 1)));

    std::printf("Levels of detail\n");
    for (int k = 0; k < kSpecies; ++k) {
        size_t tris[kTreeLods] = {0, 0, 0};
        for (int v = 0; v < kVariants; ++v)
            for (int l = 0; l < kTreeLods; ++l)
                tris[l] += buildTree(Species(k), v, l).indices.size() / 3;
        for (int l = 0; l < kTreeLods; ++l)
            tris[l] /= kVariants;
        const char* name = speciesName(Species(k));
        std::printf("  %s: %zu / %zu / %zu triangles per tree\n", name, tris[0], tris[1], tris[2]);
        check(tris[0] > tris[1] * 3, std::string(name) + ": level 1 under a third of the full tree (level 0 tris)", double(tris[0]));
        check(tris[1] >= tris[2] && tris[2] < 200, std::string(name) + ": the distant shape is light (tris)", double(tris[2]));
        check(tris[0] < 40000, std::string(name) + ": the full tree within budget (tris)", double(tris[0]));
    }
    // At every distance the levels drawn sum to one tree.
    int gaps = 0;
    float lastLod = 0.0f;
    for (float d = 0.0f; d < 600.0f; d += 0.25f) {
        const LodPick p = pickLod(d);
        if (p.fade < 0.0f || p.fade >= 1.0f || p.lod < 0 || p.lod >= kTreeLods)
            ++gaps;
        const float level = float(p.lod) + p.fade; // runs smoothly upward
        if (level + 1e-4f < lastLod || level - lastLod > 0.1f)
            ++gaps;
        lastLod = level;
    }
    check(gaps == 0, "level picks run on smoothly from 0 to 600 m (jumps)", double(gaps));
    check(pickLod(5.0f).lod == 0 && pickLod(100.0f).lod == 1 && pickLod(kMergedFrom).lod == 2,
          "full trees close, light ones mid, distant shapes from the merge distance", 0.0);

    std::printf("Runway approaches\n");
    {
        // Off every runway end the 1 in 50 approach surface is clear: no tree pokes up through it.
        int through = 0, fanned = 0;
        float worst = -1e9f;
        const int last = world.blocksPerSide() - 1;
        for (int bz = std::clamp(world.blockZ(2500.0f), 0, last); bz <= std::clamp(world.blockZ(6300.0f), 0, last); ++bz)
            for (int bx = std::clamp(world.blockX(-2400.0f), 0, last); bx <= std::clamp(world.blockX(7950.0f), 0, last); ++bx) {
                const BlockPlan plan = world.planBlock(bx, bz);
                wildTreeSpots(world, plan, a);
                for (const TreeSpot& t : a) {
                    const float top = airportApproachSurface(t.base.x, t.base.z);
                    if (top > 1e29f)
                        continue;
                    ++fanned;
                    worst = std::max(worst, t.base.y + t.height - top);
                    through += t.base.y + t.height > top + 0.01f;
                }
            }
        std::printf("  %d trees under the approaches\n", fanned);
        check(through == 0, "no tree stands up through a runway's approach (trees above it)", double(through));
    }

    std::printf("Merged far blocks\n");
    // A thick block: its merged mesh has every tree's far shape.
    TreeLibrary none; // no meshes (no renderer): far shapes only through buildTree
    for (int bz = side / 3; bz < side; ++bz) {
        bool done = false;
        for (int bx = 0; bx < side && !done; ++bx) {
            const BlockPlan plan = world.planBlock(bx, bz);
            if (plan.kind != BlockKind::Rural || wild::forestCover(world, {(plan.x0 + plan.x1) * 0.5f, (plan.z0 + plan.z1) * 0.5f}) < 0.8f)
                continue;
            wildTreeSpots(world, plan, a);
            if (a.size() < 20)
                continue; // thick cover on the map, but steep rock or water here: not a thick block
            size_t expect = 0;
            for (const TreeSpot& s : a)
                expect += buildTree(s.species, s.variant, 2).indices.size();
            // Merge by hand from buildTree (TreeLibrary::build needs a renderer).
            redline::MeshData merged;
            for (const TreeSpot& s : a) {
                const redline::MeshData d = buildTree(s.species, s.variant, 2);
                const auto first = uint32_t(merged.vertices.size());
                const glm::mat3 r = spotRotation(s);
                for (redline::Vertex v : d.vertices) {
                    v.position = r * v.position + s.base;
                    merged.vertices.push_back(v);
                    merged.bounds.include(v.position);
                }
                for (uint32_t i : d.indices)
                    merged.indices.push_back(first + i);
            }
            std::printf("  thick block %d,%d centre %.0f %.0f ground %.0f m, %zu trees\n", bx, bz, (plan.x0 + plan.x1) * 0.5f,
                        (plan.z0 + plan.z1) * 0.5f, groundAt(world, {(plan.x0 + plan.x1) * 0.5f, (plan.z0 + plan.z1) * 0.5f}), a.size());
            check(merged.indices.size() == expect && expect > 0, "the merged block holds every tree's distant shape (tris)",
                  double(expect / 3));
            const float top = merged.bounds.max.y;
            float tallest = 0.0f;
            for (const TreeSpot& s : a)
                tallest = std::max(tallest, s.base.y + s.height);
            check(std::abs(top - tallest) < 6.0f, "scaled trees reach their own heights (m off)", double(std::abs(top - tallest)));
            done = true;
        }
        if (done)
            break;
    }

    std::printf("Far-tree pictures\n");
    {
        double ms = 0.0;
        const redline::TextureLayerDesc atlas = bakeImpostorAtlas(leafAtlas(), &ms);
        std::printf("  sheet %d x %d in %.0f ms\n", atlas.pixelsWidth, atlas.pixelsHeight, ms);
        check(ms < 5000.0, "the far-tree pictures are quick to take (ms)", ms);
        for (Season season : {Season::Summer, Season::EarlyFall, Season::PeakFall, Season::Winter}) {
            float least = 1.0f, most = 0.0f;
            for (int k = 0; k < kSpecies; ++k)
                for (int v = 0; v < kVariants; ++v)
                    for (int view = 0; view < kImpostorViews; ++view) {
                        const float c = impostorCoverage(atlas, season, Species(k), v, view);
                        least = std::min(least, c);
                        most = std::max(most, c);
                    }
            std::printf("  look %d: cells covered %.0f%% .. %.0f%%\n", impostorLook(season), least * 100.0, most * 100.0);
            for (int k = 0; k < kSpecies; ++k)
                for (int v = 0; v < kVariants; ++v)
                    for (int view = 0; view < kImpostorViews; ++view)
                        if (impostorCoverage(atlas, season, Species(k), v, view) <= 0.03f)
                            std::printf("    thin picture: %s variant %d view %d (%.3f)\n", speciesName(Species(k)), v, view,
                                        double(impostorCoverage(atlas, season, Species(k), v, view)));
            check(least > 0.03f, "every tree's picture has a tree in it (least covered share)", least);
            check(most < 0.9f, "and none is a solid block (most covered share)", most);
        }
        if (const char* dump = std::getenv("REDLINE_IMPOSTOR_DUMP")) { // to look at: PPM, colour where the outline is solid
            if (FILE* f = std::fopen(dump, "wb")) {
                std::fprintf(f, "P6 %d %d 255\n", atlas.pixelsWidth, atlas.pixelsHeight);
                for (int i = 0; i < atlas.pixelsWidth * atlas.pixelsHeight; ++i) {
                    const bool in = (*atlas.armPixels)[size_t(i) * 4] >= 128;
                    for (int c = 0; c < 3; ++c)
                        std::fputc(in ? (*atlas.albedoPixels)[size_t(i) * 4 + size_t(c)] : 255, f);
                }
                std::fclose(f);
            }
        }
        redline::MeshBuilder mb;
        impostorCards(mb, Species::BurOak, 0, 0, Season::Summer);
        check(mb.data().indices.size() / 3 == 12, "a far tree is 12 triangles", double(mb.data().indices.size() / 3));
    }


    std::printf("Rocks\n");
    {
        // The library: closed, outward-facing, finer at lower LODs, sat in the ground.
        size_t inward = 0, faces = 0;
        bool finer = true, sunk = true;
        for (int k = 0; k < kRockKinds; ++k)
            for (int v = 0; v < kRockVariants; ++v) {
                size_t prev = 0;
                for (int l = kRockLods - 1; l >= 0; --l) {
                    const redline::MeshData d = buildRock(RockKind(k), v, l);
                    finer &= d.indices.size() > prev;
                    prev = d.indices.size();
                    float lo = 1e9f;
                    glm::vec3 c(0.0f);
                    for (const auto& vx : d.vertices) {
                        lo = std::min(lo, vx.position.y);
                        c += vx.position;
                    }
                    c /= float(d.vertices.size());
                    sunk &= lo < -0.02f;
                    for (size_t i = 0; i + 2 < d.indices.size(); i += 3) {
                        const glm::vec3 a = d.vertices[d.indices[i]].position, b = d.vertices[d.indices[i + 1]].position,
                                        e = d.vertices[d.indices[i + 2]].position;
                        const glm::vec3 n = glm::cross(b - a, e - a);
                        ++faces;
                        inward += glm::dot(n, (a + b + e) / 3.0f - c) < 0.0f;
                    }
                }
            }
        check(finer, "every rock has more triangles the closer its level of detail", 0.0);
        check(sunk, "every rock sits partly in the ground", 0.0);
        check(inward < faces / 50, "rock faces point outward (inward share)", faces ? double(inward) / double(faces) : 1.0);

        // Placement.
        size_t shelves = 0, barStones = 0, gullyStones = 0;
        glm::vec3 shelfAt(0.0f), barAt(0.0f), gullyAt(0.0f);
        size_t rockBlocks = 0, rocksTotal = 0, crags = 0, badRoad = 0, badTrunk = 0, differ = 0, bestCrags = 0;
        glm::vec2 cragAt(0.0f);
        double rockMs = 0.0;
        std::vector<RockSpot> ra, rb;
        std::vector<TreeSpot> ts;
        for (int bz = 1; bz < side; bz += 3)
            for (int bx = 1; bx < side; bx += 3) {
                const BlockPlan plan = world.planBlock(bx, bz);
                if (plan.kind != BlockKind::Rural && plan.kind != BlockKind::River)
                    continue;
                const auto t0 = std::chrono::steady_clock::now();
                wildRockSpots(world, plan, ra);
                rockMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                wildRockSpots(world, plan, rb);
                ++rockBlocks;
                differ += ra.size() != rb.size();
                wildTreeSpots(world, plan, ts);
                size_t here = 0;
                for (const RockSpot& r : ra) {
                    const glm::vec2 p(r.base.x, r.base.z);
                    ++rocksTotal;
                    if (r.kind == RockKind::Crag)
                        ++crags, ++here;
                    if (r.kind == RockKind::Shelf && (shelves++ == 0 || r.size > 10.0f)) {
                        shelfAt = r.base;
                        if (std::getenv("SHELF_DEBUG")) {
                            // A camera with a clear look at it: off to one side and down the slope, no trunk in the way.
                            const glm::vec2 down(std::sin(r.yaw), -std::cos(r.yaw)), side(-down.y, down.x);
                            for (float sgn : {1.0f, -1.0f}) {
                                const glm::vec2 c = p + side * (sgn * r.size * 1.6f) + down * (r.size * 1.4f);
                                const float cy = groundAt(world, c) + 1.8f;
                                bool clear = cy < r.base.y + 6.0f;
                                for (const TreeSpot& t : ts) {
                                    const glm::vec2 tp(t.base.x, t.base.z), ab = p - c;
                                    const float u = std::clamp(glm::dot(tp - c, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
                                    clear = clear && glm::length(c + ab * u - tp) > 3.5f;
                                }
                                if (!clear)
                                    continue;
                                const glm::vec3 look = r.base + glm::vec3(0, r.size * 0.05f, 0) - glm::vec3(c.x, cy, c.y);
                                std::printf("  shelf %.0f %.1f %.0f size %.1f: --camera %.0f %.1f %.0f %.0f %.0f\n", r.base.x, r.base.y, r.base.z, r.size, c.x, cy, c.y,
                                            glm::degrees(std::atan2(look.x, -look.z)), glm::degrees(std::atan2(look.y, glm::length(glm::vec2(look.x, look.z)))));
                                break;
                            }
                        }
                    }
                    if (r.kind == RockKind::Scree || r.kind == RockKind::Boulder) {
                        const RiverInfo rv = world.island().river(p);
                        if (!rv.walled && rv.distance < rv.halfWidth + 7.5f && r.base.y < kWaterLevel + 1.5f && barStones++ == 40)
                            barAt = r.base;
                        if (world.island().gullyDepth(p) > 0.9f && gullyStones++ == 40)
                            gullyAt = r.base;
                    }
                    badRoad += world.roads().onCorridor(p, 1.0f);
                    for (const TreeSpot& t : ts)
                        badTrunk += r.kind != RockKind::Scree && glm::length(glm::vec2(t.base.x, t.base.z) - p) < t.trunkRadius + 0.05f;
                }
                if (here > bestCrags) {
                    bestCrags = here;
                    cragAt = {(plan.x0 + plan.x1) * 0.5f, (plan.z0 + plan.z1) * 0.5f};
                }
            }
        std::printf("  %zu blocks, %zu rocks, %zu crags, %.3f ms per block; most crags (%zu) round %.0f %.0f ground %.0f\n", rockBlocks, rocksTotal,
                    crags, rockMs / double(std::max<size_t>(rockBlocks, 1)), bestCrags, cragAt.x, cragAt.y, groundAt(world, cragAt));
        check(rocksTotal > 2000, "the countryside has rocks", double(rocksTotal));
        check(crags > 200, "the mountains have crags", double(crags));
        std::printf("  %zu rock shelters (one at %.0f %.0f %.0f), %zu stones on river bars (%.0f %.0f %.0f), %zu down gully floors (%.0f %.0f %.0f)\n", shelves,
                    shelfAt.x, shelfAt.y, shelfAt.z, barStones, barAt.x, barAt.y, barAt.z, gullyStones, gullyAt.x, gullyAt.y, gullyAt.z);
        check(shelves > 20, "rock shelters jut out of the cliff bands", double(shelves));
        check(barStones > 100, "gravel and cobbles on the rivers' low banks", double(barStones));
        check(gullyStones > 100, "stones washed down the gullies", double(gullyStones));
        check(differ == 0, "every block's rocks come out the same each time", double(differ));
        check(badRoad == 0, "no rock on a road corridor", double(badRoad));
        check(badTrunk == 0, "no rock through a tree trunk", double(badTrunk));
        check(rockMs / double(std::max<size_t>(rockBlocks, 1)) < 3.0, "under 3 ms to work out a block's rocks", rockMs / double(std::max<size_t>(rockBlocks, 1)));
        {
            // Where to point a camera at the crags.
            std::vector<RockSpot> spots;
            wildRockSpots(world, world.planBlock(world.blockX(cragAt.x), world.blockZ(cragAt.y)), spots);
            int shown = 0;
            for (const RockSpot& r : spots)
                if (r.kind == RockKind::Crag && shown++ < 3)
                    std::printf("  crag at %.0f %.0f %.0f, %.1f m\n", r.base.x, r.base.y, r.base.z, r.size);
        }
        redline::MeshBuilder col;
        const int cbx = world.blockX(cragAt.x), cbz = world.blockZ(cragAt.y);
        appendRockCollision(col, world, world.planBlock(cbx, cbz));
        check(col.data().indices.size() > 300 && col.data().indices.size() / 3 < 12000, "a craggy block's rocks are solid, in a light collision shape (triangles)", double(col.data().indices.size() / 3));
    }

    std::printf("The coast\n");
    if (std::getenv("COAST_DEBUG")) {
        const Island& isl = world.island();
        for (const IsleSpec& isle : isl.isles()) {
            if (isle.kind != IsleKind::Barrier)
                continue;
            int hist[8] = {};
            int kinds[16] = {};
            for (size_t k = 0; k < isle.spine.size(); ++k)
                for (int i = -20; i <= 20; ++i) {
                    const glm::vec2 side = glm::normalize(isle.seaward);
                    const glm::vec2 p = isle.spine[k] + side * (float(i) / 20.0f) * (isle.halfWidth[k] + 40.0f);
                    ++hist[int(coastAt(world, p, groundAt(world, p)).zone)];
                    ++kinds[int(world.planBlock(world.blockX(p.x), world.blockZ(p.y)).kind)];
                }
            std::printf("  %s: zones", isle.name.c_str());
            for (int z = 0; z < 8; ++z)
                std::printf(" %s=%d", coastZoneName(CoastZone(z)), hist[z]);
            std::printf(" | block kinds");
            for (int z = 0; z < 16; ++z)
                if (kinds[z])
                    std::printf(" %d:%d", z, kinds[z]);
            std::printf(" (half width %.0f)\n", isle.halfWidth[0]);
        }
    }
    {
        // Every sea island and the blocks round it: what grows where.
        const Island& isl = world.island();
        size_t mangroves = 0, mangroveOff = 0, buttonwood = 0, pines = 0, cedars = 0, onSand = 0, pruned = 0, prunedLee = 0,
               lakeCoast = 0, keyTrees = 0;
        const auto& isles = isl.isles();
        const int last = world.blocksPerSide() - 1;
        double ms = 0.0;
        size_t blocksDone = 0;
        for (size_t i = 0; i < isles.size(); ++i) {
            const IsleSpec& isle = isles[i];
            const bool lake = isl.mainlandDistance(isle.spine.front()) > 0.0f;
            glm::vec2 lo(1e9f), hi(-1e9f);
            for (size_t k = 0; k < isle.spine.size(); ++k) {
                lo = glm::min(lo, isle.spine[k] - glm::vec2(isle.halfWidth[k] + 60.0f));
                hi = glm::max(hi, isle.spine[k] + glm::vec2(isle.halfWidth[k] + 60.0f));
            }
            std::vector<TreeSpot> trees;
            for (int bz = std::max(world.blockZ(lo.y), 0); bz <= std::min(world.blockZ(hi.y), last); ++bz)
                for (int bx = std::max(world.blockX(lo.x), 0); bx <= std::min(world.blockX(hi.x), last); ++bx) {
                    if (blocksDone > 2500)
                        break;
                    const BlockPlan plan = world.planBlock(bx, bz);
                    const auto t0 = std::chrono::steady_clock::now();
                    wildTreeSpots(world, plan, trees);
                    ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                    ++blocksDone;
                    for (const TreeSpot& t : trees) {
                        const glm::vec2 p{t.base.x, t.base.z};
                        const CoastHere c = coastAt(world, p, groundAt(world, p));
                        const bool coastSp = t.species == Species::RedMangrove || t.species == Species::Buttonwood ||
                                             t.species == Species::PitchPine || t.species == Species::SaltCedar;
                        if (lake) {
                            lakeCoast += coastSp;
                            continue;
                        }
                        keyTrees += isle.kind == IsleKind::Key && isl.isleAt(p, 8.0f) == int(i);
                        mangroves += t.species == Species::RedMangrove;
                        if (std::getenv("COAST_DEBUG") && t.species == Species::RedMangrove && mangroves % 400 == 1)
                            std::printf("  mangrove at %.0f %.1f %.0f (isle %s), sea toward %.2f %.2f\n", t.base.x, t.base.y, t.base.z,
                                        isle.name.c_str(), c.seaward.x, c.seaward.y);
                        mangroveOff += t.species == Species::RedMangrove && c.zone != CoastZone::KeyFringe;
                        buttonwood += t.species == Species::Buttonwood;
                        pines += t.species == Species::PitchPine;
                        cedars += t.species == Species::SaltCedar;
                        const bool sand = c.zone == CoastZone::Beach || c.zone == CoastZone::Foredune || c.zone == CoastZone::Marsh;
                        onSand += sand;
                        if (sand && std::getenv("COAST_DEBUG"))
                            std::printf("  on the sand: %s at %.0f %.1f %.0f (block kind %d, town %d, index %d)\n", speciesName(t.species), t.base.x,
                                        t.base.y, t.base.z, int(plan.kind), int(plan.coastTown), t.index);
                        if (isSaltPruned(t.species) && c.zone != CoastZone::None) {
                            ++pruned;
                            const glm::vec2 crown(std::cos(t.yaw), -std::sin(t.yaw)); // library +x in the world
                            prunedLee += glm::dot(crown, -c.seaward) > 0.7f;
                        }
                    }
                }
        }
        std::printf("  %zu blocks round the islands (%.2f ms each): %zu mangroves, %zu buttonwood, %zu pitch pine, %zu salt-pruned cedar\n",
                    blocksDone, ms / double(std::max<size_t>(blocksDone, 1)), mangroves, buttonwood, pines, cedars);
        check(mangroves > 100, "the keys are fringed with red mangroves", double(mangroves));
        check(mangroveOff == 0, "mangroves only at the keys' waterline", double(mangroveOff));
        check(buttonwood > 30, "buttonwood above the mangroves", double(buttonwood));
        check(pines > 30 && cedars > 30, "pitch pine and salt-pruned cedar on the barrier and bluff isles", double(std::min(pines, cedars)));
        check(onSand == 0, "no trees on the beach, the foredunes or in the marsh", double(onSand));
        check(pruned > 0 && prunedLee == pruned, "salt-pruned crowns all lean away from the sea", double(prunedLee) / double(std::max<size_t>(pruned, 1)));
        check(lakeCoast == 0, "Lake Kaskaw's islands keep inland trees (no salt there)", double(lakeCoast));
        // The low plants: round the barrier isles and keys (and the marsh behind them).
        size_t counts[kPlants] = {}, inlandOnSand = 0, grassOff = 0, cordOff = 0, plantBlocks = 0;
        double plantMs = 0.0;
        std::vector<PlantSpot> plants;
        for (size_t i = 0; i < isles.size() && plantBlocks < 900; ++i) {
            const IsleSpec& isle = isles[i];
            if (isle.kind == IsleKind::Rock || isl.mainlandDistance(isle.spine.front()) > 0.0f)
                continue;
            for (size_t k = 0; k < isle.spine.size() && plantBlocks < 900; ++k)
                for (int dz = -2; dz <= 2; ++dz)
                    for (int dx = -2; dx <= 2; ++dx) {
                        const glm::vec2 q = isle.spine[k] + glm::vec2(float(dx), float(dz)) * (isle.halfWidth[k] + 150.0f) * 0.5f;
                        const BlockPlan plan = world.planBlock(std::clamp(world.blockX(q.x), 0, last), std::clamp(world.blockZ(q.y), 0, last));
                        const auto t0 = std::chrono::steady_clock::now();
                        undergrowthSpots(world, plan, plants);
                        plantMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                        ++plantBlocks;
                        const CoastGrid grid(world, wildGroundMin(world, plan), {plan.x1, plan.z1}); // what the plants were placed by
                        for (const PlantSpot& ps : plants) {
                            ++counts[int(ps.plant)];
                            const glm::vec2 p{ps.base.x, ps.base.z};
                            const CoastZone z = grid.at(p).zone;
                            const bool inlandKind = int(ps.plant) < int(Plant::DuneGrass);
                            inlandOnSand += inlandKind && (z == CoastZone::Beach || z == CoastZone::Foredune || z == CoastZone::Marsh);
                            grassOff += ps.plant == Plant::DuneGrass && z != CoastZone::Foredune && z != CoastZone::Beach && z != CoastZone::BackDune;
                            cordOff += ps.plant == Plant::Cordgrass && z != CoastZone::Marsh;
                        }
                    }
        }
        // The salt marsh behind the Outer Blanks: find it, and look at its meadow.
        {
            size_t marshBlocks = 0;
            const float size = world.blocksPerSide() * world.pitch();
            const glm::vec2 origin = world.blockMin(0, 0);
            for (float z = 0.0f; z < size && marshBlocks < 60; z += 160.0f)
                for (float x = 0.0f; x < size && marshBlocks < 60; x += 160.0f) {
                    const glm::vec2 q = origin + glm::vec2(x, z);
                    if (isl.saltMarsh(q) < 0.7f || groundAt(world, q) < kWaterLevel + 0.1f)
                        continue;
                    const BlockPlan plan = world.planBlock(world.blockX(q.x), world.blockZ(q.y));
                    undergrowthSpots(world, plan, plants);
                    ++marshBlocks;
                    const CoastGrid grid(world, wildGroundMin(world, plan), {plan.x1, plan.z1});
                    for (const PlantSpot& ps : plants) {
                        ++counts[int(ps.plant)];
                        const CoastZone zz = grid.at({ps.base.x, ps.base.z}).zone;
                        cordOff += ps.plant == Plant::Cordgrass && zz != CoastZone::Marsh;
                        inlandOnSand += int(ps.plant) < int(Plant::DuneGrass) && zz == CoastZone::Marsh;
                    }
                }
            std::printf("  %zu salt marsh blocks\n", marshBlocks);
            check(marshBlocks > 5 && counts[int(Plant::Cordgrass)] > 1000, "cordgrass meadows fill the salt marsh",
                  double(counts[int(Plant::Cordgrass)]));
        }
        std::printf("  %zu plant blocks (%.2f ms each): dune grass %zu, cordgrass %zu, bayberry %zu, beach plum %zu, rugosa rose %zu, sea grape %zu\n",
                    plantBlocks, plantMs / double(std::max<size_t>(plantBlocks, 1)), counts[int(Plant::DuneGrass)], counts[int(Plant::Cordgrass)],
                    counts[int(Plant::Bayberry)], counts[int(Plant::BeachPlum)], counts[int(Plant::RugosaRose)], counts[int(Plant::SeaGrape)]);
        check(counts[int(Plant::DuneGrass)] > 500, "beachgrass binds the dunes", double(counts[int(Plant::DuneGrass)]));
        check(counts[int(Plant::Bayberry)] > 50 && counts[int(Plant::BeachPlum)] > 30 && counts[int(Plant::RugosaRose)] > 30,
              "bayberry, beach plum and rugosa rose thickets behind them", double(counts[int(Plant::RugosaRose)]));
        check(counts[int(Plant::SeaGrape)] > 20, "sea grape on the keys", double(counts[int(Plant::SeaGrape)]));
        check(inlandOnSand == 0, "no ferns, forest shrubs or leaf litter on the sand or in the marsh", double(inlandOnSand));
        check(grassOff == 0 && cordOff == 0, "beachgrass on the dunes, cordgrass only in the marsh", double(grassOff + cordOff));
        for (int k = int(Plant::DuneGrass); k < int(Plant::Hedge); ++k)
            for (Season se : {Season::Spring, Season::Summer, Season::PeakFall, Season::Winter}) {
                const redline::MeshData d = buildPlant(Plant(k), 0, se);
                if (d.indices.empty() || d.vertices.size() > 12000)
                    check(false, std::string("coast plant ") + std::to_string(k) + " builds in every season (vertices)", double(d.vertices.size()));
            }
        // The library trees: a salt-pruned crown really leans to +x; mangroves stand on roots.
        const redline::MeshData cedar = buildTree(Species::SaltCedar, 0, 0, Season::Summer);
        double sx = 0.0, ox = 0.0;
        for (const auto& v : cedar.vertices)
            if (v.position.y > 2.0f)
                sx += v.position.x;
        const redline::MeshData ordinary = buildTree(Species::RedCedar, 0, 0, Season::Summer);
        for (const auto& v : ordinary.vertices)
            if (v.position.y > 2.0f)
                ox += v.position.x;
        sx /= double(std::max<size_t>(cedar.vertices.size(), 1));
        ox /= double(std::max<size_t>(ordinary.vertices.size(), 1));
        check(sx > ox + 0.4, "a salt-pruned cedar's crown sits well to the lee (m)", sx - ox);
        const redline::MeshData mangrove = buildTree(Species::RedMangrove, 0, 0, Season::Summer);
        size_t roots = 0;
        for (const auto& v : mangrove.vertices)
            roots += v.position.y < 0.0f && glm::length(glm::vec2(v.position.x, v.position.z)) > 0.7f;
        check(roots > 20, "a red mangrove stands on prop roots reaching out into the mud (vertices)", double(roots));
        const redline::MeshData winterMangrove = buildTree(Species::RedMangrove, 0, 0, Season::Winter);
        check(winterMangrove.vertices.size() > mangrove.vertices.size() / 2, "mangroves and buttonwood stay green in winter", 0.0);
    }

    std::printf("Snow on the boughs\n");
    {
        // A heavy snowfall (3 mm/h of water, ~4 cm/h of snow) at -6 C, no wind:
        // the crowns catch about half of it (H&P) and never go past their capacity.
        BoughWeather snowing{3.0f, -6.0f, 0.0f};
        float held = 0.0f;
        for (int i = 0; i < 4 * 60; ++i)
            held = boughSnowStep(held, snowing, 60.0f);
        const float cap = boughSnowCapacity(-6.0f);
        check(cap > 6.0f && cap < 20.0f, "a conifer crown holds 6-20 mm of water (Hedstrom-Pomeroy)", cap);
        check(held > 0.4f * cap, "four hours of heavy snow (15 cm) half fills the boughs (mm)", held);
        check(held <= cap + 1e-3f, "never more than they can hold (mm)", held);
        check(boughSnowLoad(held) > 0.6f, "laden boughs look laden (load)", boughSnowLoad(held));
        // Still cold air afterwards: most of it is still there the next morning.
        float still = held;
        for (int i = 0; i < 12 * 60; ++i)
            still = boughSnowStep(still, {0.0f, -8.0f, 0.5f}, 60.0f);
        check(still > 0.6f * held, "12 h of still cold air keeps most of it (mm)", still);
        // A breezy day (10 m/s) clears it within an hour or two.
        float windy = held;
        for (int i = 0; i < 90; ++i)
            windy = boughSnowStep(windy, {0.0f, -8.0f, 10.0f}, 60.0f);
        check(windy < 0.2f * held, "90 min of 10 m/s wind shakes it off (mm)", windy);
        // A thaw (+3 C) slumps it off within a couple of hours.
        float thaw = held;
        for (int i = 0; i < 120; ++i)
            thaw = boughSnowStep(thaw, {0.0f, 3.0f, 1.0f}, 60.0f);
        check(thaw < 0.25f * held, "2 h of thaw at +3 C slides it off (mm)", thaw);
        // Rain doesn't build snow on the boughs.
        check(boughSnowStep(0.0f, {5.0f, 4.0f, 0.0f}, 3600.0f) == 0.0f, "rain at +4 C leaves none (mm)", 0.0);
        // A fresh guess from the ground: fresh deep snow in the cold, bare in a thaw.
        check(boughSnowGuess(0.25f, 1.0f, -5.0f) > 5.0f, "fresh deep snow: laden from the start (mm)", boughSnowGuess(0.25f, 1.0f, -5.0f));
        check(boughSnowGuess(0.25f, 0.0f, -5.0f) < boughSnowGuess(0.25f, 1.0f, -5.0f) * 0.3f, "old snow: mostly shed already (mm)",
              boughSnowGuess(0.25f, 0.0f, -5.0f));
        check(boughSnowGuess(0.25f, 1.0f, 4.0f) == 0.0f, "thawing: none (mm)", 0.0);
        // The shaders unpack it again.
        const float z = packGustSnow(0.37f, 0.62f);
        check(std::abs(std::floor(z) * 0.01f - 0.62f) < 0.006f && std::abs((z - std::floor(z)) - 0.37f) < 1e-3f,
              "gust and snow load packed in one value", z);
        check(packGustSnow(1.0f, 1.0f) - 100.0f < 1.0f, "a full gust stays in the fraction", packGustSnow(1.0f, 1.0f));
    }

    std::printf("Felled trees\n");
    {
        // Struck out of the woods: the block's other trees stay as they were.
        const BlockPlan plan = world.planBlock(world.blockX(-3698.0f), world.blockZ(-2450.0f));
        std::vector<TreeSpot> before, after;
        wildTreeSpots(world, plan, before);
        check(before.size() > 20, "a wooded block to fell in (trees)", double(before.size()));
        const TreeSpot victim = before[before.size() / 2];
        markFelled(plan.bx, plan.bz, victim.index);
        wildTreeSpots(world, plan, after);
        bool gone = true, othersSame = after.size() + 1 == before.size();
        for (const TreeSpot& t : after) {
            gone &= t.index != victim.index;
            bool found = false;
            for (const TreeSpot& u : before)
                found |= u.index == t.index && glm::length(u.base - t.base) < 1e-4f;
            othersSame &= found;
        }
        check(gone, "a felled tree is gone from its block", 0.0);
        check(othersSame, "and the rest of the block's trees stay where they were", 0.0);
        clearFelled();
        wildTreeSpots(world, plan, after);
        check(after.size() == before.size(), "a new world has its trees back", double(after.size()));

        // It really falls: a trunk on flat ground, pushed east, lies down
        // east of its foot within a few seconds and stays there.
        redline::physics::PhysicsWorld phys;
        JPH::Ref<JPH::Shape> ground = new JPH::BoxShape(JPH::Vec3(200.0f, 1.0f, 200.0f));
        phys.addStatic(ground.GetPtr(), {0.0f, -1.0f, 0.0f});
        TreeSpot t = victim;
        t.base = {0.0f, 0.0f, 0.0f};
        float lift = 0.0f;
        const JPH::BodyID body = spawnFallingTrunk(phys, t, {1.0f, 0.0f}, lift);
        for (int i = 0; i < 60 * 8; ++i)
            phys.step(1.0f / 60.0f);
        JPH::RVec3 p;
        JPH::Quat q;
        phys.bodies().GetPositionAndRotation(body, p, q);
        const glm::vec3 up = glm::mat3_cast(redline::physics::toGlm(q)) * glm::vec3(0, 1, 0);
        std::printf("  a %.0f m %s: after 8 s its trunk points %.2f up, centre %.1f m east, %.1f m up\n", t.height, speciesName(t.species),
                    up.y, float(p.GetX()), float(p.GetY()));
        check(std::abs(up.y) < 0.35f, "a felled tree ends up lying down (trunk's up share)", std::abs(up.y));
        check(p.GetX() > 1.0f, "fallen the way it was pushed (metres east)", double(p.GetX()));
        check(p.GetY() < 1.5f, "and lying on the ground (centre height, m)", double(p.GetY()));
    }
    std::printf("Undergrowth\n");
    {
        // The thick block found above: a forest floor.
        size_t ferns = 0, litter = 0, shrubs = 0, saplings = 0, total = 0, inTrunk = 0;
        double ms = 0.0;
        int blocks = 0;
        for (int bz = 0; bz < world.blocksPerSide() && blocks < 40; bz += 3)
            for (int bx = 0; bx < world.blocksPerSide() && blocks < 40; bx += 3) {
                const BlockPlan plan = world.planBlock(bx, bz);
                if (plan.kind != BlockKind::Rural || wild::forestCover(world, {(plan.x0 + plan.x1) * 0.5f, (plan.z0 + plan.z1) * 0.5f}) < 0.7f)
                    continue;
                ++blocks;
                std::vector<PlantSpot> plants;
                std::vector<TreeSpot> trunks;
                wildTreeSpots(world, plan, trunks);
                const auto t0 = std::chrono::steady_clock::now();
                undergrowthSpots(world, plan, plants);
                ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                for (const PlantSpot& p : plants) {
                    ++total;
                    ferns += p.plant == Plant::Fern;
                    litter += p.plant == Plant::Litter;
                    shrubs += p.plant == Plant::Shrub;
                    saplings += p.plant == Plant::Sapling;
                    for (const TreeSpot& t : trunks)
                        if (glm::length(glm::vec2(t.base.x - p.base.x, t.base.z - p.base.z)) < t.trunkRadius)
                            ++inTrunk;
                }
            }
        std::printf("  %d deep-forest blocks: %.0f plants a block (ferns %.0f, shrubs %.0f, saplings %.0f, litter %.0f), %.2f ms a block\n",
                    blocks, double(total) / blocks, double(ferns) / blocks, double(shrubs) / blocks, double(saplings) / blocks,
                    double(litter) / blocks, ms / blocks);
        check(blocks > 0 && double(total) / blocks > 150.0, "a deep forest floor is thick with plants (a block)", double(total) / std::max(blocks, 1));
        check(inTrunk == 0, "no plant grows inside a trunk", double(inTrunk));
        check(ms / std::max(blocks, 1) < 5.0, "working out a block's undergrowth is quick (ms)", ms / std::max(blocks, 1));
        // The seasons: bracken lies down in winter, shrubs lose their leaves.
        auto height = [](const redline::MeshData& d) {
            float top = 0.0f;
            for (const auto& v : d.vertices)
                top = std::max(top, v.position.y);
            return top;
        };
        const float summerFern = height(buildPlant(Plant::Fern, 0, Season::Summer));
        const float winterFern = height(buildPlant(Plant::Fern, 0, Season::Winter));
        check(winterFern < summerFern * 0.4f, "winter bracken lies flat (share of summer height)", winterFern / summerFern);
        const size_t summerShrub = buildPlant(Plant::Shrub, 0, Season::Summer).indices.size();
        const size_t winterShrub = buildPlant(Plant::Shrub, 0, Season::Winter).indices.size();
        check(winterShrub < summerShrub / 4 && winterShrub > 0, "winter shrubs are nearly bare, a few dead leaves left (share of summer leaves)",
              double(winterShrub) / double(summerShrub));
        auto meanRed = [](const redline::MeshData& d) {
            double r = 0.0;
            for (const auto& v : d.vertices)
                r += v.color.r;
            return r / double(std::max<size_t>(d.vertices.size(), 1));
        };
        const double octoberRed = meanRed(buildPlant(Plant::Litter, 0, Season::PeakFall));
        check(octoberRed > 1.5 * meanRed(buildPlant(Plant::Litter, 0, Season::Summer)),
              "October's fallen leaves are bright (red, against summer's old litter)", octoberRed);
        std::printf("  shrub leaf triangles: summer %zu, winter %zu\n", summerShrub / 3, winterShrub / 3);
    }

    std::printf("Wind\n");
    {
        const glm::vec3 forced{4.0f, 0.0f, -2.0f};
        const glm::vec3 f = localWindAt({100.0f, 10.0f, 100.0f}, 50.0f, &forced);
        check(f.x == 4.0f && f.z == -2.0f && f.y == 0.0f, "a forced wind is used as given", 0.0);
        const glm::vec3 p{-5024.0f, 370.0f, -2450.0f};
        const glm::vec3 old = windAt(p, 50.0f), here = localWindAt(p, 50.0f, nullptr);
        check(glm::distance(glm::vec2(old.x, old.z), glm::vec2(here.x, here.z)) < 1e-4f,
              "without the weather engine: the old regional wind", 0.0);
        weather::WeatherSystem w(11);
        w.setRegime(weather::Regime::Fair, true);
        w.spawnStorm({0.0f, 0.0f}, weather::CellKind::Thunderstorm, 0.9f);
        setActiveWeather(&w);
        const weather::Cell c = w.cells().front();
        float strongest = 0.0f, deepest = 0.0f;
        for (float r = 0.0f; r < 6000.0f; r += 100.0f)
            for (float a = 0.0f; a < 6.28f; a += 0.4f) {
                const glm::vec3 q{c.pos.x + std::cos(a) * r, 5.0f, c.pos.y + std::sin(a) * r};
                const glm::vec3 lw = localWindAt(q, 50.0f, nullptr);
                if (r < 4000.0f) {
                    strongest = std::max(strongest, glm::length(glm::vec2(lw.x, lw.z)));
                    deepest = std::max(deepest, lw.y);
                }
            }
        const glm::vec3 far = localWindAt({c.pos.x + 9000.0f, 5.0f, c.pos.y + 9000.0f}, 50.0f, nullptr);
        setActiveWeather(nullptr);
        std::printf("  storm: strongest %.1f m/s, gust front %.2f; 12.7 km away %.1f m/s, gust front %.2f\n", strongest, deepest,
                    glm::length(glm::vec2(far.x, far.z)), far.y);
        check(strongest > glm::length(glm::vec2(far.x, far.z)) + 3.0f, "trees by a storm feel its winds, a far wood doesn't (m/s more)",
              strongest - glm::length(glm::vec2(far.x, far.z)));
        check(far.y < 0.05f, "no gust front far from the storm", far.y);
    }
    {
        const glm::vec2 dir{1.0f, 0.0f};
        const glm::vec2 first = shakeWind(dir, 8.0f, 0.1f);
        float peak = 0.0f, late = 0.0f;
        for (float t = 0.0f; t < 4.0f; t += 0.02f) {
            const float m = glm::length(shakeWind(dir, 8.0f, t));
            peak = std::max(peak, m);
            if (t > 3.0f)
                late = std::max(late, m);
        }
        check(first.x > 0.0f, "a knocked tree first swings the way it was pushed", first.x);
        check(late < peak * 0.05f, "and settles within 3 s (share of the first swing)", peak > 0.0f ? late / peak : 1.0);
        check(glm::length(shakeWind(dir, 8.0f, 4.5f)) == 0.0f, "and is still after 4 s", 0.0);
        check(glm::length(shakeWind(dir, 2.0f, 0.2f)) < glm::length(shakeWind(dir, 12.0f, 0.2f)), "a harder knock, a bigger swing", 0.0);
    }

    std::printf("The city\n");
    if (const char* dbg = std::getenv("CITY_LOTS")) {
        int qx = 0, qz = 0;
        std::sscanf(dbg, "%d,%d", &qx, &qz);
        const BlockPlan b = world.planBlock(qx, qz);
        std::printf("  block %.1f..%.1f x %.1f..%.1f style %d density %.2f\n", double(b.x0), double(b.x1), double(b.z0), double(b.z1), int(b.style),
                    double(b.density));
        for (const Lot& l : b.lots) {
            std::vector<BuildingBox> bx;
            buildingShape(l, b.density, bx);
            std::printf("   lot %.1f..%.1f x %.1f..%.1f shop %d house %d place %d:", double(l.x0), double(l.x1), double(l.z0), double(l.z1), int(l.shop),
                        int(l.house), int(l.place));
            for (const BuildingBox& t : bx)
                std::printf(" [%.1f..%.1f x %.1f..%.1f h%.1f]", double(t.min.x), double(t.max.x), double(t.min.y), double(t.max.y), double(t.y1));
            std::printf("\n");
        }
        for (const Lot& l : b.vacant)
            std::printf("   empty lot %.1f..%.1f x %.1f..%.1f\n", double(l.x0), double(l.x1), double(l.z0), double(l.z1));
    }
    {
        const int last = world.blocksPerSide() - 1;
        size_t blocks = 0, vacantLots = 0, pits = 0, parkways = 0, planters = 0;
        size_t inBuilding = 0, offBlock = 0, plantsInBuilding = 0, plantsOff = 0;
        size_t species[kSpecies] = {};
        size_t kinds[kPlants] = {};
        double treeMs = 0.0, plantMs = 0.0;
        std::vector<TreeSpot> trees;
        std::vector<PlantSpot> plants;
        std::vector<BuildingBox> boxes;
        for (int bz = 0; bz <= last && blocks < 1600; bz += 2)
            for (int bx = 0; bx <= last && blocks < 1600; bx += 3) {
                if (!world.isUrban(bx, bz))
                    continue;
                const BlockPlan plan = world.planBlock(bx, bz);
                ++blocks;
                vacantLots += plan.vacant.size();
                BlockGreen g;
                blockGreen(world, plan, g);
                pits += g.pits.size();
                parkways += g.parkways.size();
                planters += g.planters.size();
                auto t0 = std::chrono::steady_clock::now();
                wildTreeSpots(world, plan, trees);
                treeMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                t0 = std::chrono::steady_clock::now();
                undergrowthSpots(world, plan, plants);
                plantMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                // Solid things a tree or a bush mustn't grow through: the buildings and the planters.
                boxes.clear();
                for (const Lot& lot : plan.lots) {
                    if (lot.house && plan.coastTown == CoastTown::None) {
                        glm::vec2 lo, hi;
                        houseFootprint(lot, lo, hi);
                        boxes.push_back({lo, hi, 0.0f, 7.0f});
                    } else if (!lot.house) {
                        buildingShape(lot, plan.density, boxes);
                    }
                }
                for (const Planter& pl : g.planters)
                    boxes.push_back({pl.lo, pl.hi, 0.0f, 0.6f});
                auto inside = [&](glm::vec2 p, float margin) {
                    for (const BuildingBox& bb : boxes)
                        if (p.x > bb.min.x + margin && p.x < bb.max.x - margin && p.y > bb.min.y + margin && p.y < bb.max.y - margin)
                            return true;
                    return false;
                };
                const bool shore = plan.kind == BlockKind::Shore;
                for (const TreeSpot& t : trees) {
                    ++species[int(t.species)];
                    const glm::vec2 p{t.base.x, t.base.z};
                    inBuilding += inside(p, -t.trunkRadius);
                    offBlock += !shore && (p.x < plan.x0 || p.x > plan.x1 || p.y < plan.z0 || p.y > plan.z1);
                }
                if (std::getenv("CITY_DEBUG") && blocks % 25 == 0)
                    std::printf("  block %d,%d style %d density %.2f: %.0f..%.0f x %.0f..%.0f, %zu trees, %zu plants, %zu empty\n", bx, bz, int(plan.style),
                                double(plan.density), double(plan.x0), double(plan.x1), double(plan.z0), double(plan.z1), trees.size(), plants.size(),
                                plan.vacant.size());
                for (const PlantSpot& ps : plants) {
                    if (std::getenv("CITY_DEBUG") && ps.plant == Plant::Ivy && kinds[int(Plant::Ivy)] % 40 == 0)
                        std::printf("  ivy at %.1f %.1f %.1f yaw %.2f scale %.2f (block %d,%d)\n", double(ps.base.x), double(ps.base.y), double(ps.base.z),
                                    double(ps.yaw), double(ps.scale), bx, bz);
                    ++kinds[int(ps.plant)];
                    const glm::vec2 p{ps.base.x, ps.base.z};
                    if (ps.plant != Plant::Ivy && ps.plant != Plant::Flowers && ps.plant != Plant::Perennial) // beds sit in the planters
                        plantsInBuilding += inside(p, 0.1f);
                    plantsOff += !shore && (p.x < plan.x0 - 0.05f || p.x > plan.x1 + 0.05f || p.y < plan.z0 - 0.05f || p.y > plan.z1 + 0.05f);
                }
            }
        size_t cityTrees = 0, cityKinds = 0;
        for (int k = int(Species::HoneyLocust); k < kSpecies; ++k) {
            cityTrees += species[k];
            cityKinds += species[k] > 0;
        }
        std::printf("  %zu town blocks (%.2f ms trees, %.2f ms plants each): %zu tree pits, %zu parkway strips, %zu planters, %zu empty lots\n", blocks,
                    treeMs / double(std::max<size_t>(blocks, 1)), plantMs / double(std::max<size_t>(blocks, 1)), pits, parkways, planters, vacantLots);
        std::printf("  planted trees %zu (%zu species); hedges %zu, foundation shrubs %zu, hydrangeas %zu, perennials %zu, flower beds %zu, crack weeds %zu, "
                    "tall weeds %zu, ivy %zu\n",
                    cityTrees, cityKinds, kinds[int(Plant::Hedge)], kinds[int(Plant::Foundation)], kinds[int(Plant::Hydrangea)], kinds[int(Plant::Perennial)],
                    kinds[int(Plant::Flowers)], kinds[int(Plant::CrackWeed)], kinds[int(Plant::TallWeeds)], kinds[int(Plant::Ivy)]);
        check(cityTrees > 3000 && cityKinds == size_t(kSpecies - int(Species::HoneyLocust)), "the streets, yards and parks have their own trees, every planted species",
              double(cityKinds));
        check(inBuilding == 0, "no town tree grows inside a building or a planter", double(inBuilding));
        check(offBlock == 0, "no town tree stands in the road", double(offBlock));
        check(plantsInBuilding == 0, "no hedge, shrub or weed inside a building", double(plantsInBuilding));
        check(plantsOff == 0, "no town plant out in the road", double(plantsOff));
        check(vacantLots > 20 && kinds[int(Plant::TallWeeds)] > 500, "empty lots gone over to weeds", double(kinds[int(Plant::TallWeeds)]));
        check(kinds[int(Plant::Ivy)] > 30, "ivy up old brick walls", double(kinds[int(Plant::Ivy)]));
        check(kinds[int(Plant::Hedge)] > 100 && kinds[int(Plant::Foundation)] > 300 && kinds[int(Plant::Hydrangea)] > 50, "hedges and shrubs round the houses",
              double(kinds[int(Plant::Hedge)]));
        check(kinds[int(Plant::CrackWeed)] > 2000, "weeds in the sidewalk cracks", double(kinds[int(Plant::CrackWeed)]));
        check(parkways > 500 && pits > 2000, "parkways and tree pits along the streets", double(parkways));
        check(treeMs / double(std::max<size_t>(blocks, 1)) < 1.5, "working out a town block's trees is quick (ms)", treeMs / double(std::max<size_t>(blocks, 1)));
        check(plantMs / double(std::max<size_t>(blocks, 1)) < 4.0, "working out a town block's plants is quick (ms)", plantMs / double(std::max<size_t>(blocks, 1)));
        for (int k = int(Plant::Hedge); k < int(Plant::Bluestem); ++k) {
            const redline::MeshData summer = buildPlant(Plant(k), 0, Season::Summer);
            check(!summer.indices.empty(), std::string("town plant ") + std::to_string(k) + " builds in summer", double(summer.vertices.size()));
            for (int v = 0; v < kPlantVariants; ++v)
                for (Season se : {Season::Spring, Season::Summer, Season::EarlyFall, Season::PeakFall, Season::LateFall, Season::Winter}) {
                    const redline::MeshData d = buildPlant(Plant(k), v, se);
                    if (d.vertices.size() > 16000)
                        check(false, std::string("town plant ") + std::to_string(k) + " stays light (vertices)", double(d.vertices.size()));
                }
        }
        if (std::getenv("IVY_DUMP")) {
            const redline::MeshData d = buildPlant(Plant::Ivy, 0, Season::PeakFall);
            float top[12] = {};
            for (const redline::Vertex& vx : d.vertices)
                if (vx.material == float(redline::Material::Leaves)) {
                    const int c = std::clamp(int((vx.position.x + 1.5f) / 3.0f * 12.0f), 0, 11);
                    top[c] = std::max(top[c], vx.position.y);
                }
            for (float t : top)
                std::printf(" %.1f", double(t));
            std::printf("  (ivy top by column)\n");
        }
        // The leaves' calendar (the seasons' falling leaves read it).
        check(leafShare(Species::SugarMaple, 200) > 0.99f && leafShare(Species::SugarMaple, 20) < 0.01f, "a maple is full in July, bare in January",
              leafShare(Species::SugarMaple, 200));
        check(leafShare(Species::HoneyLocust, 290) < leafShare(Species::NorwayMaple, 290), "honey locust drops before Norway maple",
              leafShare(Species::HoneyLocust, 290));
        check(leafShare(Species::WhiteOak, 20) > 0.05f && leafShare(Species::WhiteOak, 20) < 0.2f, "oaks keep a few dead leaves all winter",
              leafShare(Species::WhiteOak, 20));
        check(leafShare(Species::BlueSpruce, 20) == 1.0f, "evergreens stay full", leafShare(Species::BlueSpruce, 20));
        float steepest = 0.0f;
        for (int d = 2; d <= 365; ++d)
            steepest = std::max(steepest, std::abs(leafShare(Species::LondonPlane, d) - leafShare(Species::LondonPlane, d - 1)));
        check(steepest < 0.1f, "and the leaves come and go smoothly (most in one day)", steepest);
        // Boston ivy: green in summer, scarlet in October, bare stems in winter.
        const redline::MeshData ivySummer = buildPlant(Plant::Ivy, 0, Season::Summer), ivyWinter = buildPlant(Plant::Ivy, 0, Season::Winter);
        const redline::MeshData ivyFall = buildPlant(Plant::Ivy, 0, Season::PeakFall);
        glm::vec3 fallLeaf(0.0f);
        size_t leaves = 0;
        for (const redline::Vertex& vx : ivyFall.vertices)
            if (vx.material == float(redline::Material::Leaves)) {
                fallLeaf += vx.color;
                ++leaves;
            }
        check(leaves > 0 && fallLeaf.x > fallLeaf.y * 3.0f, "Boston ivy turns scarlet in October (red / green)", leaves ? fallLeaf.x / std::max(fallLeaf.y, 1e-3f) : 0.0);
        size_t winterLeaves = 0, summerLeaves = 0;
        for (const redline::Vertex& vx : ivyWinter.vertices)
            winterLeaves += vx.material == float(redline::Material::Leaves);
        for (const redline::Vertex& vx : ivySummer.vertices)
            summerLeaves += vx.material == float(redline::Material::Leaves);
        check(summerLeaves > 400 && winterLeaves == 0, "and is bare stems in winter (leaf corners left)", double(winterLeaves));
    }


    std::printf("\nFarmland\n");
    {
        const Farmland& farms = farmland(world);
        const int last = world.blocksPerSide() - 1;
        const auto t0 = std::chrono::steady_clock::now();
        size_t fieldBlocks = 0, badKind = 0, badTown = 0, badCorridor = 0, badTrees = 0, cropCount[4] = {};
        struct CellCount { int cx, cz, n; glm::vec2 centre; Crop crop; };
        std::vector<CellCount> cells;
        std::vector<TreeSpot> trees;
        for (int bz = 0; bz <= last; ++bz)
            for (int bx = 0; bx <= last; ++bx) {
                if (!farms.fieldBlock(bx, bz))
                    continue;
                ++fieldBlocks;
                const Field f = farms.fieldOfBlock(bx, bz);
                ++cropCount[int(f.crop)];
                const glm::vec2 mid = world.blockMin(bx, bz) + glm::vec2(32.0f);
                badKind += world.blockKind(bx, bz) != BlockKind::Rural;
                badTown += world.density(mid) > 0.0f;
                badCorridor += world.roads().onCorridor(mid, 0.0f);
                const BlockPlan b = world.planBlock(bx, bz);
                wildTreeSpots(world, b, trees);
                for (const TreeSpot& t : trees)
                    badTrees += farms.fieldAt({t.base.x, t.base.z}).valid();
                bool found = false;
                for (CellCount& c : cells)
                    if (c.cx == f.cellX && c.cz == f.cellZ) {
                        ++c.n;
                        found = true;
                    }
                if (!found)
                    cells.push_back({f.cellX, f.cellZ, 1, (f.cellMin + f.cellMax) * 0.5f, f.crop});
            }
        const double scanMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const double km2 = double(fieldBlocks) * 64.0 * 64.0 / 1e6;
        std::printf("  %zu field blocks (%.1f km2 of blocks alone), %zu farm cells: corn %zu, soy %zu, wheat %zu, hay %zu blocks; scan %.0f ms\n",
                    fieldBlocks, km2, cells.size(), cropCount[0], cropCount[1], cropCount[2], cropCount[3], scanMs);
        std::sort(cells.begin(), cells.end(), [](const CellCount& a, const CellCount& b) { return a.n > b.n; });
        for (size_t i = 0; i < std::min<size_t>(cells.size(), 8); ++i)
            std::printf("    cell %d,%d: %d blocks of %s round %.0f %.0f (ground %.0f)\n", cells[i].cx, cells[i].cz, cells[i].n, cropName(cells[i].crop),
                        double(cells[i].centre.x), double(cells[i].centre.y), double(groundAt(world, cells[i].centre)));
        check(km2 > 4.0, "there is real farmland on the island (km2 of field blocks)", km2);
        check(cropCount[0] > 0 && cropCount[1] > 0 && cropCount[2] > 0 && cropCount[3] > 0, "corn, soybeans, wheat and hay all grow", double(cells.size()));
        check(cropCount[0] + cropCount[1] > (cropCount[2] + cropCount[3]) * 2, "mostly corn and soybeans, like Illinois (corn+soy blocks)",
              double(cropCount[0] + cropCount[1]));
        check(badKind == 0 && badTown == 0, "fields only out in the country, never in a town", double(badKind + badTown));
        check(badCorridor == 0, "no field under a highway", double(badCorridor));
        check(badTrees == 0, "no tree standing in a field (fencerows on the edges only)", double(badTrees));
        // Lanes: a field runs on across the unused lanes between its blocks.
        size_t throughLanes = 0;
        for (int bz = 1; bz <= last; ++bz)
            for (int bx = 1; bx <= last; ++bx)
                throughLanes += farms.laneInField(bx, bz, 0) + farms.laneInField(bx, bz, 1);
        check(throughLanes > fieldBlocks / 3, "fields run on across the lanes between their blocks (lanes)", double(throughLanes));

        // The crop calendar.
        Field corn, soy, wheat, hay;
        for (const CellCount& c : cells) {
            const Field f = farms.fieldOfBlock(c.cx * Farmland::kCell + 1, c.cz * Farmland::kCell + 1);
            const Field g = f.valid() ? f : farms.fieldAt(c.centre);
            if (!g.valid())
                continue;
            Field& slot = g.crop == Crop::Corn ? corn : g.crop == Crop::Soy ? soy : g.crop == Crop::Wheat ? wheat : hay;
            if (!slot.valid())
                slot = g;
        }
        auto st = [](const Field& f, float day) { return cropState(f, day, 0.5f); };
        for (const Field* f : {&corn, &soy, &wheat, &hay})
            if (f->valid()) {
                glm::vec2 inside = (f->cellMin + f->cellMax) * 0.5f;
                for (int k = 0; k < 16; ++k) {
                    const int bx = f->cellX * Farmland::kCell + k % 4, bz = f->cellZ * Farmland::kCell + k / 4;
                    if (farms.fieldBlock(bx, bz)) {
                        inside = world.blockMin(bx, bz) + glm::vec2(32.0f);
                        break;
                    }
                }
                std::printf("  a %s field: cell %d,%d, a block of it at %.0f %.0f (ground %.1f), rows along %s\n", cropName(f->crop), f->cellX, f->cellZ,
                            double(inside.x), double(inside.y), double(groundAt(world, inside)), f->alongX ? "x" : "z");
            }
        std::printf("  corn through the year:");
        for (int d = 0; d < 365; d += 15)
            std::printf(" %d:%s(%.1f)", d, cropLookName(st(corn, float(d)).look), double(st(corn, float(d)).height));
        std::printf("\n");
        check(corn.valid() && st(corn, 186).height > 0.5f && st(corn, 186).height < 2.0f, "corn is knee to head high by the Fourth of July (m)",
              st(corn, 186).height);
        check(st(corn, 210).look == CropLook::CornTassel && st(corn, 210).height > 2.3f, "and tasselled at full height by late July (m)", st(corn, 210).height);
        check(st(corn, 268).look == CropLook::CornDry, "brown and dry by late September", double(int(st(corn, 268).look)));
        check(st(corn, 320).look == CropLook::CornStubble || st(corn, 320).look == CropLook::Bare, "harvested by mid November",
              double(int(st(corn, 320).look)));
        check(soy.valid() && st(soy, 210).look == CropLook::SoyFull, "soybeans are a green canopy in late July", double(int(st(soy, 210).look)));
        bool soyGold = false;
        for (int d = 245; d < 285; ++d)
            soyGold = soyGold || st(soy, float(d)).look == CropLook::SoyYellow;
        check(soyGold, "and turn gold in September", 1.0);
        check(st(soy, 320).look == CropLook::SoyStubble, "and are stubble by November", double(int(st(soy, 320).look)));
        check(wheat.valid() && st(wheat, 30).look == CropLook::WheatShoots, "winter wheat is green shoots in January", double(int(st(wheat, 30).look)));
        check(st(wheat, 150).look == CropLook::WheatHeaded, "headed by June", double(int(st(wheat, 150).look)));
        check(st(wheat, 176).look == CropLook::WheatRipe || st(wheat, 176).look == CropLook::WheatTurning, "golden by late June",
              double(int(st(wheat, 176).look)));
        check(st(wheat, 230).residue || st(wheat, 230).look == CropLook::SoyFull || st(wheat, 230).look == CropLook::SoyBush,
              "straw stubble (or double-crop soybeans) in August", double(int(st(wheat, 230).look)));
        int cuts = 0;
        CropLook prev = st(hay, 90).look;
        for (int d = 91; d < 300; ++d) {
            const CropLook l = st(hay, float(d)).look;
            cuts += l == CropLook::HaySwath && prev != CropLook::HaySwath;
            prev = l;
        }
        check(hay.valid() && cuts == 4, "alfalfa is cut four times a summer (cuts)", double(cuts));
        check(st(hay, 20).look == CropLook::HayDormant, "and lies dormant in winter", double(int(st(hay, 20).look)));
        // The harvest sweeps across a field over a day or so.
        int sweep = 0;
        for (int d = 270; d < 310 && !sweep; ++d)
            sweep = cropState(corn, float(d), 0.0f).look != cropState(corn, float(d), 1.0f).look ? d : 0;
        check(sweep > 0, "the combine works its way across the field (harvest day)", double(sweep));
        // Driven from outside (the seasons' combines): ripe ahead of the cut, stubble behind.
        if (corn.valid()) {
            const float due = harvestDay(corn) - 3.0f;
            const uint32_t v0 = harvestVersion(corn.cellX, corn.cellZ);
            setHarvested(corn.cellX, corn.cellZ, 0.5f);
            const CropLook behind = cropState(corn, due, 0.2f).look, ahead = cropState(corn, due, 0.8f).look;
            const bool bumped = harvestVersion(corn.cellX, corn.cellZ) != v0 && harvestedShare(corn.cellX, corn.cellZ) == 0.5f;
            clearHarvest(corn.cellX, corn.cellZ);
            check(harvestDue(corn, due) && behind == CropLook::CornStubble && ahead == CropLook::CornDry && bumped &&
                      cropState(corn, due, 0.2f).look == CropLook::CornDry && harvestedShare(corn.cellX, corn.cellZ) < 0.0f,
                  "a combine can cut a field its own way (stubble behind, ripe ahead, handed back after)", double(int(behind)));
        }

        // The prepared pieces.
        setCropAtlasLayer(1);
        size_t worst = 0;
        for (int l = 1; l < kCropLooks; ++l) {
            const CropLook look = CropLook(l);
            const float spacing = l <= int(CropLook::SoyStubble) ? 0.76f : 0.19f;
            const int rows = spacing < 0.3f ? 8 : 1;
            const redline::MeshData d0 = buildCropPiece(look, spacing, rows, 0, 0), d1 = buildCropPiece(look, spacing, rows, 0, 1);
            worst = std::max(worst, d0.indices.size() / 3);
            const bool ok = !d0.indices.empty() && d1.indices.size() <= d0.indices.size();
            if (!ok || std::getenv("CROP_DEBUG"))
                std::printf("    %-18s lod0 %6zu tris, lod1 %6zu tris\n", cropLookName(look), d0.indices.size() / 3, d1.indices.size() / 3);
            check(ok, std::string(cropLookName(look)) + ": a piece with plants in it, lighter far off (tris)", double(d0.indices.size() / 3));
        }
        check(worst < 6000, "every 2 m row piece within budget (most tris)", double(worst));
        const redline::MeshData tall = buildCropPiece(CropLook::CornTassel, 0.76f, 1, 0, 0);
        check(tall.bounds.max.y > 2.3f && tall.bounds.max.y < 3.0f, "grown corn stands ~2.6 m (m)", tall.bounds.max.y);

        // Pieces on a real field: on the ground, inside the field.
        if (corn.valid()) {
            const glm::vec2 c = (corn.cellMin + corn.cellMax) * 0.5f;
            size_t pieces = 0, outside = 0, floating = 0;
            double ms = 0.0;
            int tiles = 0;
            std::vector<CropField::Piece> out;
            for (int tz = -3; tz <= 3; ++tz)
                for (int tx = -3; tx <= 3; ++tx) {
                    const int ix = int(std::floor((c.x - world.origin().x) / CropField::kTile)) + tx;
                    const int iz = int(std::floor((c.y - world.origin().y) / CropField::kTile)) + tz;
                    const auto a = std::chrono::steady_clock::now();
                    CropField::tilePieces(world, ix, iz, 210.0f, out);
                    ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
                    ++tiles;
                    for (const CropField::Piece& p : out) {
                        ++pieces;
                        const glm::vec3 mid = p.origin + p.basis[0] * 1.0f + p.basis[2] * 0.2f;
                        outside += !farms.fieldAt({mid.x, mid.z}).valid() || world.roads().onCorridor({mid.x, mid.z}, 0.0f);
                        floating += std::abs(p.origin.y - groundAt(world, {p.origin.x, p.origin.z})) > 0.35f;
                    }
                }
            std::printf("  a corn field in July: %zu pieces in %d tiles, %.2f ms a tile\n", pieces, tiles, ms / double(tiles));
            check(pieces > 1000, "a field is full of rows (pieces in 112 m square)", double(pieces));
            check(outside == 0, "every piece inside its field, none on a road (outside)", double(outside));
            check(floating == 0, "the rows stand on the ground (floating or sunk)", double(floating));
            check(ms / double(tiles) < 4.0, "laying out a tile of field is quick (ms)", ms / double(tiles));
            const int bx = world.blockX(c.x), bz = world.blockZ(c.y);
            const auto a = std::chrono::steady_clock::now();
            const redline::MeshData sheet = buildCropSheet(world, bx, bz, 210.0f);
            const double sheetMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
            const redline::MeshData winter = buildCropSheet(world, bx, bz, 120.0f);
            std::printf("  its far canopy: %zu tris in July (%.1f ms), %zu tris in early May\n", sheet.indices.size() / 3, sheetMs, winter.indices.size() / 3);
            check(!farms.fieldBlock(bx, bz) || (sheet.indices.size() > 300 && sheet.indices.size() / 3 < 12000), "the far canopy of a corn block (tris)",
                  double(sheet.indices.size() / 3));
            check(sheetMs < 20.0, "and is quick to build (ms)", sheetMs);
        }
        // Nothing else grows in a field: no meadow grass, undergrowth or rocks.
        size_t grassy = 0, samples = 0;
        Random rng(77);
        for (const CellCount& c : cells) {
            if (samples > 2000)
                break;
            for (int k = 0; k < 20; ++k) {
                const glm::vec2 p = c.centre + glm::vec2(rng.range(-150.0f, 150.0f), rng.range(-150.0f, 150.0f));
                if (!farms.fieldAt(p).valid())
                    continue;
                float h = 0.0f;
                grassy += grassAmount(world, p, h) > 0.0f;
                ++samples;
            }
        }
        check(samples > 200 && grassy == 0, "no meadow grass in the fields (grassy samples)", double(grassy));
    }


    std::printf("\nSoft ground (prints in mud and sand)\n");
    {
        // Walk a coarse grid over the island: where would a foot sink in?
        size_t sand = 0, mudWet = 0, mudDry = 0, land = 0, fieldDry = 0, fieldWet = 0;
        glm::vec2 sandAt(0.0f), mudAt(0.0f);
        double ms = 0.0;
        for (float z = -9800.0f; z < 9800.0f; z += 61.0f)
            for (float x = -9800.0f; x < 9800.0f; x += 61.0f) {
                const glm::vec2 p(x, z);
                const float h = groundAt(world, p);
                if (h < kWaterLevel || world.roads().onCorridor(p, 2.0f) || world.isUrban(world.blockX(x), world.blockZ(z)))
                    continue;
                ++land;
                const auto t0 = std::chrono::steady_clock::now();
                const SoftGround dry = softGroundAt(world, p, 0.0f), wet = softGroundAt(world, p, 0.9f);
                ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                if (dry.sand > 0.35f && sand++ == 30)
                    sandAt = p;
                mudDry += dry.mud > 0.35f;
                if (wet.mud > 0.35f && mudWet++ == 200)
                    mudAt = p;
                if (trees::farmland(world).fieldAt(p).valid()) {
                    fieldDry += dry.mud > 0.35f;
                    fieldWet += wet.mud > 0.35f;
                }
            }
        std::printf("  %zu land samples: sand %zu (one at %.0f %.0f), mud when wet %zu (one at %.0f %.0f), mud when dry %zu; fields %zu dry / %zu wet; %.4f ms a look\n",
                    land, sand, sandAt.x, sandAt.y, mudWet, mudAt.x, mudAt.y, mudDry, fieldDry, fieldWet, ms / double(std::max<size_t>(land * 2, 1)));
        check(sand > 100, "the beaches and dunes take prints in the sand", double(sand));
        check(mudWet > mudDry * 3 && mudWet > 500, "rain makes far more ground soft (mud when wet vs dry)", double(mudWet));
        check(fieldDry == 0 && fieldWet > 100, "ploughed fields go to mud only after rain", double(fieldWet));
        check(ms / double(std::max<size_t>(land * 2, 1)) < 0.05, "a look at the ground is quick (ms)", ms / double(std::max<size_t>(land * 2, 1)));
        if (const char* at = std::getenv("SOFT_AT")) {
            float cx = 0.0f, cz = 0.0f;
            if (std::sscanf(at, "%f,%f", &cx, &cz) == 2)
                for (int j = -12; j <= 12; ++j) {
                    std::printf("  %6.0f ", cz + float(j) * 4.0f);
                    for (int i = -20; i <= 20; ++i) {
                        const glm::vec2 p(cx + float(i) * 4.0f, cz + float(j) * 4.0f);
                        const SoftGround g = softGroundAt(world, p, 0.9f);
                        std::printf("%c", groundAt(world, p) < kWaterLevel ? '~' : g.sand > 0.35f ? 's' : g.mud > 0.35f ? 'm' : '.');
                    }
                    std::printf("\n");
                }
        }
    }

    std::printf("\nPrairie and marsh\n");
    {
        // Walk the countryside: how much prairie and marsh is there, where, and what grows in it.
        size_t prairieBlocks = 0, marshBlocks = 0, blocks = 0;
        size_t counts[6] = {};
        size_t badRoad = 0, badField = 0, badDry = 0, badLily = 0;
        double ms = 0.0;
        glm::vec2 firstPrairie(0.0f), firstMarsh(0.0f), firstLily(0.0f);
        bool havePrairie = false, haveMarsh = false, haveLily = false;
        size_t bestWet = 0;
        glm::vec2 bestMarsh(0.0f);
        const Farmland& farms = farmland(world);
        std::vector<PlantSpot> spots;
        const int n = world.blocksPerSide();
        for (int bz = 1; bz < n - 1; bz += 2)
            for (int bx = 1; bx < n - 1; bx += 2) {
                if (world.blockKind(bx, bz) != BlockKind::Rural)
                    continue;
                const BlockPlan plan = world.planBlock(bx, bz);
                std::vector<TreeSpot> trees;
                wildTreeSpots(world, plan, trees);
                spots.clear();
                const auto a = std::chrono::steady_clock::now();
                meadowPlantSpots(world, plan, wildGroundMin(world, plan), trees, spots);
                ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
                ++blocks;
                size_t grass = 0, wet = 0;
                for (const PlantSpot& sp : spots) {
                    const int k = int(sp.plant) - int(Plant::Bluestem);
                    if (k < 0 || k >= 6)
                        continue;
                    ++counts[k];
                    const glm::vec2 q(sp.base.x, sp.base.z);
                    badRoad += world.roads().onCorridor(q, 1.5f);
                    badField += farms.fieldAt(q).valid();
                    if (sp.plant == Plant::Bluestem || sp.plant == Plant::Switchgrass) {
                        ++grass;
                        if (!havePrairie) firstPrairie = q, havePrairie = true;
                    } else if (sp.plant == Plant::Cattail || sp.plant == Plant::Bulrush) {
                        ++wet;
                        if (!haveMarsh) firstMarsh = q, haveMarsh = true;
                        badDry += wetAt(world, q, groundAt(world, q)).marsh <= 0.0f;
                    } else if (sp.plant == Plant::WaterLily) {
                        float level = 0.0f;
                        badLily += !world.island().inlandWater(q, &level) || std::abs(level + 0.05f - sp.base.y) > 0.05f;
                        if (!haveLily) firstLily = q, haveLily = true;
                    }
                }
                prairieBlocks += grass > 200;
                marshBlocks += wet > 20;
                if (wet > bestWet) {
                    bestWet = wet;
                    bestMarsh = {plan.x0 + 32.0f, plan.z0 + 32.0f};
                }
            }
        std::printf("  %zu of %zu sampled countryside blocks prairie, %zu marsh; bluestem %zu, switchgrass %zu, forbs %zu, cattails %zu, bulrush/sedge %zu, lilies %zu; %.2f ms a block\n",
                    prairieBlocks, blocks, marshBlocks, counts[0], counts[1], counts[2], counts[3], counts[4], counts[5], ms / double(std::max<size_t>(blocks, 1)));
        if (havePrairie) std::printf("  a prairie at %.0f %.0f (ground %.1f)\n", firstPrairie.x, firstPrairie.y, groundAt(world, firstPrairie));
        if (haveMarsh) std::printf("  a marsh at %.0f %.0f (ground %.1f)\n", firstMarsh.x, firstMarsh.y, groundAt(world, firstMarsh));
        if (haveLily) std::printf("  lilies at %.0f %.0f (water %.1f)\n", firstLily.x, firstLily.y, groundAt(world, firstLily) + wetAt(world, firstLily, groundAt(world, firstLily)).depth);
        std::printf("  the thickest marsh block: %zu plants round %.0f %.0f\n", bestWet, bestMarsh.x, bestMarsh.y);
        check(prairieBlocks > 40, "there is tallgrass prairie in the open country (blocks)", double(prairieBlocks));
        check(marshBlocks > 5, "there are cattail marshes by the fresh water (blocks)", double(marshBlocks));
        check(counts[2] > 500, "the prairie has its flowers (forbs)", double(counts[2]));
        check(badRoad == 0 && badField == 0, "no prairie or marsh plant on a road or in a field", double(badRoad + badField));
        check(badDry == 0, "marsh plants only in wet ground", double(badDry));
        check(badLily == 0, "lilies float on still water", double(badLily));
        check(ms / double(std::max<size_t>(blocks, 1)) < 3.0, "and a block's meadow is quick to work out (ms)", ms / double(std::max<size_t>(blocks, 1)));
        // Each plant in each season within budget (they're drawn by the thousand).
        size_t worst = 0;
        setMeadowAtlasLayer(1); // any layer: the cards are only built with one
        for (int k = 0; k < 6; ++k)
            for (int v = 0; v < 4; ++v)
                for (int se = 0; se < int(Season::Count); ++se)
                    worst = std::max(worst, buildPlant(Plant(int(Plant::Bluestem) + k), v, Season(se)).indices.size() / 3);
        check(worst > 0 && worst < 2600, "every meadow plant within budget (most tris)", double(worst));
        check(!buildPlant(Plant::Bluestem, 0, Season::Summer).indices.empty() && !buildPlant(Plant::Bulrush, 2, Season::Winter).indices.empty(),
              "the grass and sedge cards build", 0.0);
        setMeadowAtlasLayer(-1);
        check(buildPlant(Plant::WaterLily, 0, Season::Winter).indices.empty(), "lily pads gone in winter", 0.0);
    }

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll tree checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
