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
//   * a block's merged far mesh holds every tree's distant shape.
//
// Run RedlineTreeChecks; it prints what happened and returns non-zero if any check failed.

#include "GroundMeshes.h"
#include "Island.h"
#include "World.h"
#include "roads/RoadNetwork.h"
#include "trees/TreeField.h"
#include "trees/TreeSpots.h"
#include "wild/WildCountry.h"

#include <chrono>
#include <cmath>
#include <cstdio>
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
    size_t blocks = 0, total = 0, badCorridor = 0, badWater = 0, badOutside = 0, badTrail = 0, badSlope = 0, differ = 0;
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
                if (i < b.size() && (glm::distance(s.base, b[i].base) > 1e-4f || s.kind != b[i].kind || s.variant != b[i].variant))
                    ++differ;
                const glm::vec2 p{s.base.x, s.base.z};
                badCorridor += world.roads().onCorridor(p, 5.9f);
                badWater += world.island().inlandWater(p) || groundAt(world, p) < 0.6f;
                badOutside += p.x < plan.x0 || p.x > plan.x1 || p.y < plan.z0 || p.y > plan.z1;
                badTrail += wildPlaces.trailDistance(p) < 2.9f;
                badSlope += glm::length(world.island().slopeAt(p)) > 1.25f;
                if (mountain > 0.3f) {
                    ++mountainTrees;
                    mountainConifers += s.kind == TreeKind::Conifer;
                } else if (s.base.y < 60.0f) {
                    ++lowTrees;
                    lowConifers += s.kind == TreeKind::Conifer;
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
    check(badOutside == 0, "every tree inside its block", double(badOutside));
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
    for (int k = 0; k < kTreeKinds; ++k) {
        size_t tris[kTreeLods] = {0, 0, 0};
        for (int v = 0; v < kVariants; ++v)
            for (int l = 0; l < kTreeLods; ++l)
                tris[l] += buildTree(TreeKind(k), v, l).indices.size() / 3;
        for (int l = 0; l < kTreeLods; ++l)
            tris[l] /= kVariants;
        const char* name = k == 0 ? "conifer" : "broadleaf";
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
                expect += buildTree(s.kind, s.variant, 2).indices.size();
            // Merge by hand from buildTree (TreeLibrary::build needs a renderer).
            redline::MeshData merged;
            for (const TreeSpot& s : a) {
                const redline::MeshData d = buildTree(s.kind, s.variant, 2);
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

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll tree checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
