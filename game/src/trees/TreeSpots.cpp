#include "trees/TreeSpots.h"

#include <atomic>
#include <mutex>
#include <unordered_set>

#include "GroundMeshes.h"
#include "Island.h"
#include "Random.h"
#include "coast/CoastFeatures.h"
#include "trees/CityGreen.h"
#include "trees/Coast.h"
#include "trees/Fields.h"
#include "roads/RoadNetwork.h"
#include "wild/WildCountry.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::trees {

namespace {
std::mutex g_felledLock;
std::unordered_set<uint64_t> g_felled;
std::atomic<size_t> g_felledCount{0};
uint64_t felledKey(int bx, int bz, int index)
{
    return (uint64_t(uint16_t(bx)) << 48) | (uint64_t(uint16_t(bz)) << 32) | uint32_t(index);
}
} // namespace

void markFelled(int bx, int bz, int index)
{
    std::lock_guard<std::mutex> lock(g_felledLock);
    g_felled.insert(felledKey(bx, bz, index));
    g_felledCount = g_felled.size();
}

bool isFelled(int bx, int bz, int index)
{
    if (g_felledCount.load(std::memory_order_relaxed) == 0)
        return false;
    std::lock_guard<std::mutex> lock(g_felledLock);
    return g_felled.count(felledKey(bx, bz, index)) != 0;
}

size_t felledCount() { return g_felledCount.load(); }

void clearFelled()
{
    std::lock_guard<std::mutex> lock(g_felledLock);
    g_felled.clear();
    g_felledCount = 0;
}

glm::vec2 wildGroundMin(const World& w, const BlockPlan& b)
{
    glm::vec2 lo{b.x0, b.z0};
    if (b.kind != BlockKind::Rural)
        return lo;
    const bool openX = !w.roadAlongZ(b.bx, b.bz) && b.bx > 0 && w.blockKind(b.bx - 1, b.bz) == BlockKind::Rural;
    const bool openZ = !w.roadAlongX(b.bx, b.bz) && b.bz > 0 && w.blockKind(b.bx, b.bz - 1) == BlockKind::Rural;
    if (openX)
        lo.x -= w.roadWidth();
    if (openZ)
        lo.y -= w.roadWidth();
    return lo;
}

void wildTreeSpots(const World& w, const BlockPlan& b, std::vector<TreeSpot>& out)
{
    out.clear();
    if (b.kind == BlockKind::Urban || b.kind == BlockKind::Park || b.kind == BlockKind::Shore) {
        cityTreeSpots(w, b, out); // street trees, yards, parks, the lakefront (trees/CityGreen.h)
        return;
    }
    if (b.kind != BlockKind::Rural)
        return;
    // The same draws, in the same order, as the countryside has always used
    // (WorldMeshes ruralBlock), so the woods stay where they were.
    Random rng(b.seed);
    const glm::vec2 lo{b.x0, b.z0}, hi{b.x1, b.z1};
    const glm::vec2 mid = (lo + hi) * 0.5f;
    const float mountain = w.island().mountainAmount(mid);
    const wild::WildCountry& wildPlaces = wild::wildCountry(w);
    const float cover = wild::forestCover(w, mid);
    const int count = cover > 0.05f ? int(cover * 175.0f) : rng.range(0, 3);
    out.reserve(size_t(std::max(count, 0)));
    // Salt country near the sea (trees/Coast.h): its own species, and none
    // on the beach, the foredunes or in the marsh.
    const bool coastal = nearSaltCoast(w, mid) && w.island().heightAt(mid) < 90.0f;
    // One tree at p if the ground takes it (rng: the draws that decide; i: its own seed).
    auto plant = [&](glm::vec2 p, Random& draws, int i) {
        const float h = groundAt(w, p);
        const float slope = glm::length(w.island().slopeAt(p));
        if (h < 0.6f || slope > 1.25f || (slope > 0.85f && draws.chance(0.6f)))
            return; // no trees on beaches, in water or on cliffs
        const CoastHere coast = coastal ? coastAt(w, p, h, false) : CoastHere{};
        if (coast.zone == CoastZone::Beach || coast.zone == CoastZone::Foredune || coast.zone == CoastZone::Marsh ||
            coast.zone == CoastZone::KeyFringe)
            return; // sand, dune grass, cordgrass, mangroves (the coast pass below)
        if (h > 470.0f && draws.chance(std::min(0.95f, (h - 470.0f) / 140.0f)))
            return; // thin out toward the tree line
        if (w.island().inlandWater(p) || wildPlaces.trailDistance(p) < 3.0f || wildPlaces.nearPoi(p, 3.0f) ||
            w.roads().onCorridor(p, 6.0f) || w.coast().clearing(p))
            return; // lakes, streams, trails, clearings, roads, lighthouses
        Random tr(hashOf(b.seed, 40, i));
        bool needles = mountain > 0.1f || h > 90.0f ? !tr.chance(0.12f) : tr.chance(0.25f);
        Random look(hashOf(b.seed, 43, i)); // which species and prepared tree, turned which way
        TreeSpot s;
        s.variant = uint8_t(look.next() % uint32_t(kVariants));
        s.yaw = look.range(0.0f, 6.2831853f);
        const float pick = look.unit();
        s.species = coast.zone != CoastZone::None ? coastSpecies(w, {p.x, h, p.y}, pick) : Species::Count;
        if (s.species == Species::Count)
            s.species = chooseSpecies(w, {p.x, h, p.y}, needles, cover <= 0.05f, pick);
        else
            needles = isConifer(s.species);
        if (isSaltPruned(s.species) && coast.zone != CoastZone::None)
            s.yaw = leeYaw(seawardAt(w, p)) + (s.yaw - 3.1415927f) * 0.12f; // away from the sea, give or take
        s.base = {p.x, h - (needles ? 0.2f : 0.1f), p.y};
        const SpeciesLook form = speciesLook(s.species, Season::Summer);
        // Conifers keep the heights they always had (relative to a 14 m tree),
        // stretched to their species; broadleaves vary round their species' height.
        float relative = needles ? tr.range(9.0f, 19.0f) * (h > 380.0f ? 0.75f : 1.0f) / 14.0f : look.range(0.7f, 1.15f);
        // At the edge of a runway approach's clearing the woods step down and thin out, unevenly.
        const float cleared = wild::approachClearing(w, p);
        if (cleared > 0.0f) {
            Random edge(hashOf(b.seed, 49, i));
            if (edge.chance(cleared * 0.8f))
                return;
            relative *= 1.0f - 0.55f * cleared * edge.range(0.6f, 1.0f);
        }
        s.height = form.height * relative;
        s.scale = relative;
        const float girth = form.trunkGirth;
        s.trunkRadius = (form.conifer ? 0.08f + form.height * 0.012f : 0.10f + 0.016f * form.height) * girth * relative;
        s.index = i;
        if (h + s.height > airportApproachSurface(p.x, p.y))
            return; // cleared under a runway's approach
        if (isFelled(b.bx, b.bz, i))
            return; // brought down: gone from the woods
        out.push_back(s);
    };
    // Farmland (trees/Fields.h): no trees in the fields; along the grass
    // headlands round them, here and there a fencerow of open-grown trees
    // (left standing when the prairie was broken, or grown up along an old fence).
    const Farmland& farms = farmland(w);
    const bool field = farms.fieldBlock(b.bx, b.bz);
    if (field || cover <= 0.05f) {
        const float rw = w.roadWidth();
        auto fencerow = [&](glm::vec2 a, glm::vec2 c, int first) {
            Random fr(hashOf(b.seed, 0xFE7C, first));
            if (!fr.chance(0.5f))
                return; // most field edges are open
            const float len = glm::length(c - a);
            const glm::vec2 dir = (c - a) / len, side{-dir.y, dir.x};
            const float gaps = fr.range(0.1f, 0.45f);
            int k = 0;
            for (float t = fr.range(0.0f, 9.0f); t < len; t += fr.range(6.0f, 15.0f), ++k)
                if (!fr.chance(gaps))
                    plant(a + dir * t + side * fr.range(-2.0f, 2.0f), fr, first + k);
        };
        if (farms.laneIsHeadland(b.bx, b.bz, 1))
            fencerow({b.x0 - rw * 0.5f, b.z0 + 1.0f}, {b.x0 - rw * 0.5f, b.z1 - 1.0f}, 5000);
        if (farms.laneIsHeadland(b.bx, b.bz, 0))
            fencerow({b.x0 + 1.0f, b.z0 - rw * 0.5f}, {b.x1 - 1.0f, b.z0 - rw * 0.5f}, 6000);
    }
    if (field)
        return; // nothing else on a ploughed field
    for (int i = 0; i < count; ++i) {
        const glm::vec2 p{rng.range(b.x0 + 2.0f, b.x1 - 2.0f), rng.range(b.z0 + 2.0f, b.z1 - 2.0f)};
        plant(p, rng, i);
    }
    // The open lanes beside the block (wildGroundMin): the same woods carry on
    // across them, with draws of their own so the block's trees stay put.
    const glm::vec2 wlo = wildGroundMin(w, b);
    if (count > 0 && cover > 0.05f && (wlo.x < b.x0 || wlo.y < b.z0)) {
        Random lane(hashOf(b.seed, 47));
        const float density = 0.8f * float(count) / ((b.x1 - b.x0 - 4.0f) * (b.z1 - b.z0 - 4.0f)); // a little thinner: lane edges
        auto strip = [&](glm::vec2 slo, glm::vec2 shi, int first) {
            const int n = int(density * (shi.x - slo.x) * (shi.y - slo.y) + lane.unit());
            for (int k = 0; k < n; ++k) {
                const glm::vec2 p{lane.range(slo.x, shi.x), lane.range(slo.y, shi.y)};
                plant(p, lane, first + k);
            }
        };
        if (wlo.x < b.x0)
            strip({wlo.x + 1.0f, wlo.y + 1.0f}, {b.x0 + 1.0f, b.z1 - 2.0f}, 10000);
        if (wlo.y < b.z0)
            strip({b.x0 + 1.0f, wlo.y + 1.0f}, {b.x1 - 2.0f, b.z0 + 1.0f}, 20000);
    }
    if (coastal)
        coastTrees(w, b, wlo, out);
}

void coastTrees(const World& w, const BlockPlan& b, glm::vec2 lo, std::vector<TreeSpot>& out)
{
    // The coast's own trees, on top of whatever the woods put here: a dense
    // mangrove fringe round the keys (in the shallows too), buttonwood above
    // it, and the maritime wood behind the dunes, thicker away from the sea.
    // Draws of their own, so the inland trees stay put.
    Random rng(hashOf(b.seed, 53));
    const float area = (b.x1 - lo.x) * (b.z1 - lo.y);
    const int tries = int(area / 22.0f);
    const size_t inland = out.size();
    for (int k = 0; k < tries; ++k) {
        const glm::vec2 p{rng.range(lo.x + 1.0f, b.x1 - 1.0f), rng.range(lo.y + 1.0f, b.z1 - 1.0f)};
        const float keep = rng.unit();
        const float h = groundAt(w, p);
        const CoastHere c = coastAt(w, p, h, false);
        float chance = 0.0f, gap = 3.0f;
        switch (c.zone) {
        case CoastZone::KeyFringe: chance = 0.85f; gap = 2.6f; break;
        case CoastZone::KeyUpland: chance = 0.16f; gap = 4.0f; break;
        case CoastZone::Bluff: chance = 0.22f; gap = 3.5f; break;
        case CoastZone::BackDune: chance = 0.08f + 0.32f * std::clamp((c.shore - 170.0f) / 260.0f, 0.0f, 1.0f); gap = 4.0f; break;
        default: break;
        }
        if (keep >= chance)
            continue;
        if (c.zone != CoastZone::KeyFringe && h < 0.6f)
            continue;
        if (glm::length(w.island().slopeAt(p)) > 0.9f || w.island().inlandWater(p) || w.roads().onCorridor(p, 6.0f) ||
            w.coast().clearing(p) || wild::wildCountry(w).trailDistance(p) < 3.0f)
            continue;
        bool crowded = false;
        for (size_t i = 0; i < out.size() && !crowded; ++i)
            crowded = glm::length(glm::vec2(out[i].base.x, out[i].base.z) - p) < gap * (i < inland ? 1.0f : 0.8f);
        if (crowded)
            continue;
        Random look(hashOf(b.seed, 57, k));
        TreeSpot s;
        s.species = coastSpecies(w, {p.x, h, p.y}, look.unit());
        if (s.species == Species::Count)
            continue;
        s.variant = uint8_t(look.next() % uint32_t(kVariants));
        s.yaw = isSaltPruned(s.species) ? leeYaw(seawardAt(w, p)) + look.range(-0.35f, 0.35f) : look.range(0.0f, 6.2831853f);
        const SpeciesLook form = speciesLook(s.species, Season::Summer);
        // Stunted toward the sea front.
        const float front = c.zone == CoastZone::BackDune ? std::clamp((c.shore - 170.0f) / 300.0f, 0.0f, 1.0f) : 0.7f;
        const float relative = look.range(0.65f, 1.1f) * (0.55f + 0.45f * front);
        s.height = form.height * relative;
        s.scale = relative;
        // Mangroves stand on their roots at the waterline, sunk into the mud a little.
        s.base = {p.x, std::max(h, -0.6f) - (form.conifer ? 0.2f : 0.1f), p.y};
        s.trunkRadius = (form.conifer ? 0.08f + form.height * 0.012f : 0.10f + 0.016f * form.height) * form.trunkGirth * relative;
        s.index = 30000 + k;
        if (s.base.y + s.height > airportApproachSurface(p.x, p.y))
            continue; // cleared under a runway's approach
        if (isFelled(b.bx, b.bz, s.index))
            continue;
        out.push_back(s);
    }
}

} // namespace sandbox::trees
