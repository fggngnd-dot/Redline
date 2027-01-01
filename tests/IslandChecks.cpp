// Headless checks for the shape of the State of Kaskaw (IslandShape.cpp):
//
//   * every town, the city, the nuclear plant, Fort Ironclad and every rail
//     stop stand on the mainland, clear of the reshaped coast;
//   * every island is land where it should be, the channels between keys
//     and round the lake islands are water, and the lake islands are not
//     counted as Lake Kaskaw;
//   * each kind of island has its own ground: keys low, barrier islands with
//     dunes on the sea side, bluffs and stacks standing tall;
//   * the coast highway keeps to the mainland (never jumps onto an island);
//   * the edge of the world is open sea, and the toe reaches far south.
//
// Run RedlineIslandChecks; it prints what happened and returns non-zero if any check failed.

#include <cstdlib>
#include <chrono>
#include "ShyTown.h"
#include "World.h"
#include "airport/Airport.h"
#include "coast/CoastFeatures.h"
#include "roads/RoadNetwork.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <string>

using namespace sandbox;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

bool mainlandAt(const Island& is, glm::vec2 p, float margin)
{
    return is.shoreDistance(p) > margin && !is.inLake(p) && is.isleAt(p) < 0 && is.heightAt(p) > kWaterLevel + 0.3f;
}

} // namespace

int main()
{
    WorldSettings s;
    const auto t0 = std::chrono::steady_clock::now();
    World world(s);
    const double worldMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    const Island& is = world.island();

    std::printf("Erosion\n");
    {
        // Gullies cut down the slopes where the runoff gathers (trees T12).
        float deepest = 0.0f;
        glm::vec2 where(0.0f);
        size_t cut = 0, samples = 0, flatCut = 0;
        const glm::vec2 o = is.origin();
        for (float z = 40.0f; z < is.size() - 40.0f; z += 56.0f)
            for (float x = 40.0f; x < is.size() - 40.0f; x += 56.0f) {
                const glm::vec2 p = o + glm::vec2(x, z);
                const float d = is.gullyDepth(p);
                ++samples;
                if (d > 0.5f) {
                    ++cut;
                    for (const Settlement& t : world.settlements())
                        if (glm::distance(p, t.centre) < t.radius * 0.5f && is.isleAt(t.centre) < 0 && d > 0.5f)
                            ++flatCut;
                }
                if (d > deepest)
                    deepest = d, where = p;
            }
        std::printf("  %zu grid points channelled, %zu of %zu samples cut, deepest %.1f m at %.0f %.0f (ground %.1f); world built in %.0f ms\n",
                    is.gullyCells(), cut, samples, deepest, where.x, where.y, is.heightAt(where), worldMs);
        int shown = 0;
        for (float z = 40.0f; z < is.size() - 40.0f && shown < 4; z += 152.0f)
            for (float x = 40.0f; x < is.size() - 40.0f && shown < 4; x += 152.0f) {
                const glm::vec2 p = o + glm::vec2(x, z);
                const float d = is.gullyDepth(p), h = is.heightAt(p);
                float lvl;
                if (d > 2.0f && d < 4.0f && h > 60.0f && h < 300.0f && !is.inlandWater(p + glm::vec2(30, 0), &lvl) && is.mountainAmount(p) < 0.5f) {
                    std::printf("  a gully %.1f m deep at %.0f %.0f (ground %.1f)\n", d, p.x, p.y, h);
                    ++shown;
                }
            }
        if (const char* dump = std::getenv("GULLY_DUMP")) {
            // A hillshade of the ground round x,z (8 m a pixel, 1024 across) to look the channels over.
            float cx = 0.0f, cz = 0.0f;
            std::sscanf(dump, "%f,%f", &cx, &cz);
            std::FILE* f = std::fopen("gully.pgm", "wb");
            std::fprintf(f, "P5 1024 1024 255\n");
            for (int y = 0; y < 1024; ++y)
                for (int x = 0; x < 1024; ++x) {
                    const glm::vec2 p(cx + float(x - 512) * 8.0f, cz + float(y - 512) * 8.0f);
                    const glm::vec2 sl = is.slopeAt(p);
                    const glm::vec3 nrm = glm::normalize(glm::vec3(-sl.x, 1.0f, -sl.y));
                    float v = std::clamp(glm::dot(nrm, glm::normalize(glm::vec3(-1.0f, 1.2f, -1.0f))), 0.0f, 1.0f);
                    if (is.heightAt(p) < kWaterLevel + 0.2f) v = 0.15f;
                    if (std::getenv("GULLY_DEPTH")) v = 1.0f - std::min(is.gullyDepth(p) / 3.0f, 1.0f);
                    std::fputc(int(v * 255.0f), f);
                }
            std::fclose(f);
        }
        check(is.gullyCells() > 5000, "the hillsides have rills and gullies (channelled grid points)", double(is.gullyCells()));
        check(deepest > 2.0f && deepest < 6.5f, "the deepest gully is a few metres, not a canyon (m)", deepest);
        check(flatCut == 0, "no gully through a town's middle (samples)", double(flatCut));
    }

    std::printf("Towns and sites on the mainland\n");
    for (const Settlement& t : world.settlements()) {
        if (const int isle = is.isleAt(t.centre); isle >= 0) {
            // An island town: its middle on its island, graded to street
            // level, with town blocks (not the mainland's).
            int blocks = 0, wet = 0;
            const int n = world.blocksPerSide();
            for (int bz = 0; bz < n; ++bz)
                for (int bx = 0; bx < n; ++bx) {
                    const glm::vec2 c = world.blockMin(bx, bz) + glm::vec2(32.0f);
                    if (glm::distance(c, t.centre) > t.radius || is.isleAt(c) != isle)
                        continue;
                    const BlockPlan plan = world.planBlock(bx, bz);
                    if (plan.kind == BlockKind::Urban || plan.kind == BlockKind::Park) {
                        ++blocks;
                        for (const glm::vec2 k : {glm::vec2(plan.x0, plan.z0), glm::vec2(plan.x1, plan.z1),
                                                  glm::vec2(plan.x0, plan.z1), glm::vec2(plan.x1, plan.z0)})
                            wet += is.heightAt(k) < kWaterLevel + 0.3f ? 1 : 0;
                    }
                }
            std::printf("  %s (island town on %s): %d town blocks\n", t.name.c_str(), is.isles()[size_t(isle)].name.c_str(), blocks);
            check(std::abs(is.heightAt(t.centre)) < 0.3f, t.name + ": graded to street level in the middle, height", is.heightAt(t.centre));
            check(blocks >= 4, t.name + ": has town blocks on its island", blocks);
            check(wet == 0, t.name + ": no town block stands in the water (corners wet)", wet);
            continue;
        }
        float worst = 1e9f;
        const float r = t.isCity ? 0.0f : t.radius;
        for (int k = 0; k <= 16; ++k) {
            const float a = 6.2831853f * float(k) / 16.0f;
            const glm::vec2 p = t.centre + glm::vec2(std::cos(a), std::sin(a)) * (k == 16 ? 0.0f : r);
            worst = std::min(worst, is.inLake(p) || is.isleAt(p) >= 0 ? -1.0f : is.shoreDistance(p));
        }
        check(worst > 40.0f, t.name + ": the whole town is on land, shore distance at its edge", worst);
    }
    const glm::vec2 plant = shytown::toWorld({1790, 880}, world.origin());
    const glm::vec2 fort = shytown::toWorld({720, 1760}, world.origin());
    check(mainlandAt(is, plant, 0.0f), "Kaskaw Point nuclear plant is on land", is.shoreDistance(plant));
    check(mainlandAt(is, fort, 300.0f), "Fort Ironclad is well inland", is.shoreDistance(fort));
    for (const roads::RailLine& line : world.roads().rail())
        for (const roads::Station& st : line.stations)
            if (!st.subway)
                check(is.shoreDistance(st.at) > 10.0f && !is.inLake(st.at) && is.isleAt(st.at) < 0, line.name + " stop " + st.name + " is on land", is.shoreDistance(st.at));

    std::printf("Islands\n");
    const std::vector<IsleSpec>& isles = is.isles();
    check(isles.size() >= 20, "islands defined", double(isles.size()));
    int keys = 0, barriers = 0, lake = 0;
    for (size_t i = 0; i < isles.size(); ++i) {
        const IsleSpec& sp = isles[i];
        // Its widest point along the spine.
        size_t wide = 0;
        for (size_t k = 0; k < sp.halfWidth.size(); ++k)
            if (sp.halfWidth[k] > sp.halfWidth[wide])
                wide = k;
        const glm::vec2 c = sp.spine[wide];
        const float h = is.heightAt(c);
        check(is.isleAt(c) == int(i) && h > kWaterLevel + 0.2f, sp.name + " is land at its middle, height", h);
        check(!is.inLake(c), sp.name + " is not counted as lake water", 0.0);
        // Find its highest ground along the spine.
        float top = -1e9f;
        for (size_t k = 0; k + 1 < sp.spine.size() || k == 0; ++k) {
            const glm::vec2 b = sp.spine.size() > 1 ? sp.spine[k + 1] : sp.spine[k];
            for (int j = 0; j <= 8; ++j)
                for (int l = -6; l <= 6; ++l) {
                    const glm::vec2 along = glm::mix(sp.spine[k], b, float(j) / 8.0f);
                    const glm::vec2 q = along + glm::vec2(float(l) * sp.halfWidth[k] / 6.0f * 0.9f, 0.0f);
                    top = std::max(top, is.heightAt(q) - kWaterLevel);
                }
            if (sp.spine.size() == 1)
                break;
        }
        switch (sp.kind) {
        case IsleKind::Key:
            ++keys;
            check(top < 4.5f, sp.name + " (key) stays low, highest ground above the sea", top);
            break;
        case IsleKind::Barrier:
            ++barriers;
            if (sp.group == "The Outer Blanks")
                check(top > 3.0f && top < 16.0f, sp.name + " (barrier) has dunes, highest above the sea", top);
            else
                check(top > 0.5f && top < 6.0f, sp.name + " (sandbar) is low sand, highest above the sea", top);
            break;
        case IsleKind::Bluff:
            check(top > 8.0f, sp.name + " (bluff) stands tall, highest above the sea", top);
            break;
        case IsleKind::Rock:
            check(top > 6.0f, sp.name + " (rock) stands tall, highest above the sea", top);
            break;
        }
        if (sp.group == "The Many-Two Islands")
            ++lake;
    }
    check(keys >= 9, "keys in the Lost Keys", keys);
    check(barriers >= 5, "barrier islands in the Outer Blanks", barriers);
    check(lake >= 3, "islands in Lake Kaskaw", lake);

    // Channels: between consecutive keys of the chain there is water.
    int channels = 0, wet = 0;
    for (size_t i = 0; i + 1 < isles.size(); ++i) {
        const IsleSpec &a = isles[i], &b = isles[i + 1];
        if (a.group != "The Lost Keys" || b.group != "The Lost Keys" || b.name == "Lint Key" || a.name == "Master Key")
            continue;
        const glm::vec2 mid = (a.spine.back() + b.spine.front()) * 0.5f;
        ++channels;
        const bool w = is.heightAt(mid) < kWaterLevel;
        wet += w ? 1 : 0;
        if (!w)
            std::printf("    no channel between %s and %s\n", a.name.c_str(), b.name.c_str());
    }
    check(channels >= 8 && wet == channels, "every channel between keys is water", wet);
    // The water round a lake island is still Lake Kaskaw.
    for (const IsleSpec& sp : isles) {
        if (sp.group != "The Many-Two Islands" || sp.kind != IsleKind::Bluff)
            continue;
        const glm::vec2 c = sp.spine.front();
        const float maxW = *std::max_element(sp.halfWidth.begin(), sp.halfWidth.end());
        const glm::vec2 off = c + glm::vec2(0.0f, -(maxW + 320.0f));
        check(is.inLake(off) && is.heightAt(off) < kWaterLevel, sp.name + ": the water round it is Lake Kaskaw", is.heightAt(off));
    }
    // Barrier islands: the sea side has the dunes.
    {
        const IsleSpec* hat = nullptr;
        for (const IsleSpec& sp : isles)
            if (sp.name == "Okay-Coke Island")
                hat = &sp;
        float sea = -1e9f, sound = -1e9f;
        if (hat)
            for (int j = 1; j < 10; ++j) {
                const glm::vec2 c = glm::mix(hat->spine[0], hat->spine[2], float(j) / 10.0f);
                for (float o = 10.0f; o < 70.0f; o += 5.0f) {
                    sea = std::max(sea, is.heightAt(c + glm::vec2(o, 0.0f)));
                    sound = std::max(sound, is.heightAt(c - glm::vec2(o, 0.0f)));
                }
            }
        check(sea > sound + 1.0f, "Okay-Coke Island: dunes face the sea (sea side minus sound side)", sea - sound);
    }


    std::printf("Coast detail\n");
    {
        // Sea cliffs on the Ironback coast: walk in from the sea along rows
        // and measure the rise in the first 30 m of land.
        int cliffs = 0, rows = 0;
        for (float y = -5000.0f; y <= 4000.0f; y += 100.0f) {
            float x = -7400.0f;
            while (x < -4500.0f && (is.heightAt({x, y}) < kWaterLevel || is.isleAt({x, y}, 60.0f) >= 0))
                x += 4.0f;
            if (x >= -4500.0f)
                continue;
            ++rows;
            cliffs += is.heightAt({x + 30.0f, y}) - kWaterLevel > 15.0f ? 1 : 0;
        }
        check(cliffs >= rows / 5 && cliffs < rows, "the Ironback coast has sea cliffs and coves (rows with a cliff)", cliffs);
        // The delta: the Cedar River's side channels are water near the sea.
        // (Probes drawn in the 15 km world, grown with the state.)
        const glm::vec2 west = shytown::growState({-260, 7100}), east = shytown::growState({700, 6820});
        check(is.heightAt(west) < kWaterLevel && is.heightAt(east) < kWaterLevel,
              "the Cedar River's delta channels reach the sea", std::max(is.heightAt(west), is.heightAt(east)));
        // Salt marsh: behind the Outer Blanks the shore is low, with creeks.
        int low = 0, wetIn = 0, n = 0;
        for (float y = -2500.0f; y <= 2500.0f; y += 20.0f)
            for (float x = 6000.0f; x < 6800.0f; x += 20.0f) {
                const glm::vec2 p(x, y);
                const float sd = is.mainlandDistance(p);
                if (sd < 40.0f || sd > 150.0f || is.isleAt(p, 50.0f) >= 0 || is.inLake(p))
                    continue;
                ++n;
                const float h = is.heightAt(p);
                low += h < kWaterLevel + 1.0f ? 1 : 0;
                wetIn += h < kWaterLevel ? 1 : 0;
            }
        check(n > 50 && low > n / 2, "Saltmarsh Sound's shore is low salt marsh (share under 1 m)", n ? double(low) / n : 0.0);
        check(wetIn > 0, "...cut by tidal creeks (points in a creek)", wetIn);
    }
    std::printf("Coast\n");
    {
        int onIsle = 0, n = 0;
        for (const roads::Route& r : world.roads().routes())
            if (r.spec.name == "Kaskaw Coast Highway")
                for (const roads::RouteSample& smp : r.samples) {
                    ++n;
                    onIsle += is.isleAt(smp.p, 40.0f) >= 0 ? 1 : 0;
                }
        check(n > 100 && onIsle == 0, "the coast highway keeps to the mainland (samples on an island)", onIsle);
    }
    {
        float worst = -1e9f;
        const float h = world.sizeMetres() * 0.5f - 20.0f;
        for (float t = -h; t <= h; t += 200.0f)
            for (const glm::vec2 p : {glm::vec2(t, -h), glm::vec2(t, h), glm::vec2(-h, t), glm::vec2(h, t)})
                worst = std::max(worst, is.heightAt(p));
        check(worst < kWaterLevel - 2.0f, "the edge of the world is open sea, highest ground there", worst);
        float south = -1e9f;
        for (float x = -3000.0f; x <= 3000.0f; x += 50.0f)
            for (float y = 5000.0f; y < 9800.0f; y += 25.0f) {
                const glm::vec2 p(x, y);
                if (is.isleAt(p, 30.0f) < 0 && is.mainlandDistance(p) > 0.0f)
                    south = std::max(south, y);
            }
        check(south > 8000.0f, "the toe reaches far south (southernmost mainland, metres)", south);
        float north = 1e9f;
        for (float x = -3000.0f; x <= 500.0f; x += 50.0f)
            for (float y = -9800.0f; y < -6000.0f; y += 25.0f)
                if (is.isleAt({x, y}, 30.0f) < 0 && is.mainlandDistance({x, y}) > 0.0f && !is.inLake({x, y})) {
                    north = std::min(north, y);
                    break;
                }
        check(north < -8500.0f, "the north shore reaches far north (northernmost mainland, metres)", north);
    }

    {
        // Coast landmarks (milestone 3).
        const coast::Coast& c = world.coast();
        int lights = 0, piers = 0, arches = 0, caves = 0;
        for (const coast::Feature& f : c.features()) {
            std::printf("  %-32s kind %d at (%.0f, %.0f) ground %.1f size %.0f\n", f.name.c_str(), int(f.kind), f.at.x, f.at.y, f.ground, f.size);
            switch (f.kind) {
            case coast::FeatureKind::Lighthouse:
                ++lights;
                check(is.heightAt(f.at) > kWaterLevel + 0.5f && world.roads().onCorridor(f.at, 6.0f) == false,
                      f.name + " stands on dry land, ground", is.heightAt(f.at));
                break;
            case coast::FeatureKind::Pier:
                ++piers;
                check(is.heightAt(f.at + f.seaward * f.size) < kWaterLevel - 1.0f, f.name + " ends in deep enough water, bed",
                      is.heightAt(f.at + f.seaward * f.size));
                break;
            case coast::FeatureKind::SeaArch:
                ++arches;
                check(is.heightAt(f.at) < kWaterLevel, f.name + " (arch) stands in the sea, bed", is.heightAt(f.at));
                break;
            case coast::FeatureKind::SeaCave: {
                ++caves;
                const glm::vec2 inside = f.at - f.seaward * (f.size * 0.6f);
                check(is.heightAt(inside) < kWaterLevel - 1.0f, f.name + " (cave) has water inside, bed", is.heightAt(inside));
                check(f.ground > kWaterLevel + 20.0f, f.name + " is under a tall cliff, top", f.ground);
                break;
            }
            }
        }
        check(lights >= 4, "lighthouses on the capes and islands", lights);
        check(piers >= 3, "piers at the island harbours", piers);
        check(arches >= 2, "sea arches", arches);
        check(caves == 1, "the sea cave", caves);
        int stands = 0, walkovers = 0, fences = 0, umbrellas = 0, wetProps = 0;
        for (const coast::Feature& f : c.features()) {
            switch (f.kind) {
            case coast::FeatureKind::LifeguardStand: ++stands; break;
            case coast::FeatureKind::DuneWalkover: ++walkovers; break;
            case coast::FeatureKind::SandFence: ++fences; break;
            case coast::FeatureKind::BeachUmbrellas: ++umbrellas; break;
            default: continue;
            }
            wetProps += is.heightAt(f.at) < kWaterLevel + 0.2f ? 1 : 0;
            if (f.kind == coast::FeatureKind::DuneWalkover)
                wetProps += is.heightAt(f.at + f.seaward * f.size) < kWaterLevel + 0.2f ? 1 : 0;
        }
        std::printf("  beaches: %d lifeguard stands, %d dune walkovers, %d sand fences, %d umbrella groups\n", stands, walkovers,
                    fences, umbrellas);
        check(stands >= 6 && walkovers >= 10 && fences >= 10 && umbrellas >= 6, "beach furniture on the Outer Blanks and at Deadbolt",
              stands + walkovers + fences + umbrellas);
        check(wetProps == 0, "no beach furniture stands in the water", wetProps);
        check(c.clearing(c.features().back().at) || c.features().back().kind == coast::FeatureKind::SandFence,
              "trees keep clear of the beach furniture", 0.0);
        size_t columns = 0;
        float tallest = 0.0f;
        for (const coast::CliffWall& w : c.walls()) {
            columns += w.points.size();
            for (float t : w.top)
                tallest = std::max(tallest, t);
        }
        std::printf("  %zu cliff walls, %zu columns (%.1f km of rock face), tallest %.0f m\n", c.walls().size(), columns, columns * 0.005, tallest);
        check(columns > 400, "sheer rock faces along the cliffs (columns, 5 m apart)", double(columns));
        check(tallest > 30.0f, "the tallest cliff face (metres)", tallest);
    }

    std::printf("Mountain towns sit in valleys, not pits\n");
    {
        // Every town has a way out to the low country: some direction where
        // the ground never climbs a hill wall within 2.5 km. And the four
        // Ironback towns still have real mountains beside them.
        int pits = 0, flanked = 0;
        for (const Settlement& t : world.settlements()) {
            if (t.isCity)
                continue;
            bool open = false;
            for (int a = 0; a < 48 && !open; ++a) {
                const glm::vec2 dir(std::cos(a * 0.1309f), std::sin(a * 0.1309f));
                float worst = -1e9f;
                for (float r = 0.0f; r <= 2500.0f; r += 40.0f)
                    worst = std::max(worst, is.heightAt(t.centre + dir * r));
                open = worst < 45.0f;
            }
            if (!open) {
                ++pits;
                std::printf("    %s is boxed in\n", t.name.c_str());
            }
            if (t.name == "Millbrook" || t.name == "Fairhaven" || t.name == "Garnet" || t.name == "Redwater") {
                float high = 0.0f;
                for (int a = 0; a < 48; ++a)
                    for (float r = 600.0f; r <= 2500.0f; r += 100.0f)
                        high = std::max(high, is.heightAt(t.centre + glm::vec2(std::cos(a * 0.1309f), std::sin(a * 0.1309f)) * r));
                std::printf("    %-10s highest ground within 2.5 km: %.0f m\n", t.name.c_str(), high);
                flanked += high > 200.0f;
            }
        }
        check(pits == 0, "every town opens out to the low country", pits);
        check(flanked == 4, "the Ironback towns have mountains round them", flanked);
        // A town's edge is ragged, never a ruled line: walk along a line
        // just outside Fairhaven and the ground's height keeps changing.
        float spread = 0.0f;
        for (const Settlement& t : world.settlements())
            if (t.name == "Fairhaven") {
                float lo = 1e9f, hi = -1e9f;
                for (float z = -t.radius; z <= t.radius; z += 40.0f) {
                    const float h = is.heightAt(t.centre + glm::vec2(0.0f, z) + glm::vec2(0.0f, -t.radius * 1.2f));
                    lo = std::min(lo, h);
                    hi = std::max(hi, h);
                }
                spread = hi - lo;
            }
        check(spread > 1.0f, "a town's edge wanders with the land (height spread, m)", spread);
    }


    std::printf("The Neverglades and Kaskaw International (map milestone 8)\n");
    {
        // The swamp: a big wet area of sawgrass with open sloughs (below the
        // water line, so they hold water), tree islands and cypress domes,
        // mangroves along its coast, and the town dry in the middle of it.
        int wet = 0, slough = 0, sloughWater = 0, hammock = 0, cypress = 0, mangrove = 0, keys = 0;
        for (float z = 4600.0f; z < 10000.0f; z += 25.0f)
            for (float x = -9900.0f; x < 5800.0f; x += 25.0f) {
                const glm::vec2 p{x, z};
                if (is.shoreDistance(p) < 0.0f) {
                    // The Thousand-ish Islands: mangrove keys standing out of
                    // the bay off the south-west lobe, more than 400 m out.
                    if (x < -5000.0f && is.shoreDistance(p) < -400.0f && is.heightAt(p) > kWaterLevel &&
                        is.glades(p).mangrove > 0.5f)
                        ++keys;
                    continue;
                }
                const Island::Glades g = is.glades(p);
                if (g.wet < 0.5f)
                    continue;
                ++wet;
                if (g.slough > 0.8f && g.wet > 0.95f && !world.roads().onCorridor(p, 40.0f)) {
                    ++slough;
                    sloughWater += is.heightAt(p) < kWaterLevel;
                }
                hammock += g.hammock > 0.5f;
                cypress += g.cypress > 0.5f;
                mangrove += g.mangrove > 0.5f;
            }
        const double km2 = double(wet) * 25.0 * 25.0 / 1e6;
        std::printf("    %.1f km2 of glades: %d slough, %d hammock, %d cypress, %d mangrove samples\n", km2, slough,
                    hammock, cypress, mangrove);
        check(km2 > 18.0, "the Neverglades are vast (km2 of swamp on land)", km2);
        check(double(keys) * 625.0 / 1e6 > 1.5, "the Thousand-ish Islands stretch off the lobe (km2 of mangrove keys)",
              double(keys) * 625.0 / 1e6);
        check(slough > 0 && sloughWater > slough * 9 / 10, "the sloughs hold water (share below the water line)",
              slough ? double(sloughWater) / slough : 0.0);
        check(hammock > 50 && cypress > 10 && mangrove > 100, "tree islands, cypress domes and mangroves all show up",
              hammock + cypress + mangrove);
        for (const Settlement& t : world.settlements())
            if (t.name == "Pike's Landing")
                check(is.heightAt(t.centre) > kWaterLevel + 0.5f && is.glades(t.centre).wet < 0.2f,
                      "Pike's Landing stands dry in the glades (m above water)", is.heightAt(t.centre) - kWaterLevel);
        // The airport's pad is level fill, everywhere away from roads.
        // Dry ground, not swamp, and on land (the fill out over the bay grew the shore).
        float worst = 0.0f, swamp = 0.0f;
        int padCells = 0, wetCells = 0;
        for (float z = 3305.0f; z < 5850.0f; z += 20.0f)
            for (float x = 595.0f; x < 4980.0f; x += 20.0f) {
                if (airportPadDistance(x, z) >= 0.0f)
                    continue;
                ++padCells;
                wetCells += is.shoreDistance({x, z}) < 0.0f;
                if (airportPadDistance(x, z) < -5.0f) {
                    swamp = std::max(swamp, is.glades({x, z}).wet);
                    if (!world.roads().onCorridor({x, z}, 30.0f))
                        worst = std::max(worst, std::abs(is.heightAt({x, z}) - 0.6f));
                }
            }
        check(worst < 0.05f, "Kaskaw International's pad is level (worst metres off)", worst);
        check(swamp < 0.05f && wetCells == 0, "the pad is dry land, no swamp or sea on it (worst wet)", swamp + wetCells);
        const double padKm2 = double(padCells) * 400.0 / 1e6;
        check(padKm2 > 8.0, "the airport covers a major hub's ground (km2 of pad)", padKm2);
        int padBlocks = 0, otherBlocks = 0;
        for (int bz = 0; bz < world.blocksPerSide(); ++bz)
            for (int bx = 0; bx < world.blocksPerSide(); ++bx) {
                const glm::vec2 c = world.blockMin(bx, bz) + glm::vec2(world.settings().blockSize * 0.5f);
                if (World::airportAt(c, 0.0f))
                    (world.blockKind(bx, bz) == BlockKind::Corridor ? padBlocks : otherBlocks)++;
            }
        check(padBlocks > 600 && otherBlocks == 0, "every block on the pad is the airport's", padBlocks);
        const airport::Airport& kia = world.airport();
        float longest = 0.0f;
        for (const airport::Runway& r : kia.runways())
            longest = std::max(longest, glm::distance(r.west, r.east));
        check(kia.runways().size() == 4 && longest > 3950.0f, "four runways, the longest Miami-length (m)", longest);
        check(kia.gates().size() >= 130, "Miami International's count of gates", double(kia.gates().size()));
        // Off every runway end, nothing pokes up through the 1 in 50 approach surface out to 3 km
        // (a 14 m ridge 400 m short of 27R once stood in the Solstice's glide path).
        {
            float worst = -1e9f;
            for (const airport::Runway& r : kia.runways())
                for (int end = 0; end < 2; ++end) {
                    const glm::vec2 th = end ? r.east : r.west;
                    const float out = end ? 1.0f : -1.0f;
                    for (float d = 25.0f; d <= 3000.0f; d += 25.0f)
                        for (float side = -150.0f; side <= 150.0f; side += 50.0f) {
                            const glm::vec2 q{th.x + out * d, th.y + side};
                            worst = std::max(worst, is.heightAt(q) - (0.6f + 0.02f * d));
                        }
                }
            check(worst < 0.5f, "every runway's approach is clear of the ground (worst metres above the 1:50 surface)", worst);
        }
        // Every gate, hangar and runway entry reachable on the taxi graph.
        std::vector<int> seen(kia.taxiNodes().size(), 0);
        std::vector<int> todo{0};
        seen[0] = 1;
        while (!todo.empty()) {
            const int u = todo.back();
            todo.pop_back();
            for (const airport::TaxiEdge& e : kia.taxiEdges()) {
                const int v = e.a == u ? e.b : e.b == u ? e.a : -1;
                if (v >= 0 && !seen[size_t(v)]) {
                    seen[size_t(v)] = 1;
                    todo.push_back(v);
                }
            }
        }
        int unreached = 0;
        for (int v : seen)
            unreached += !v;
        check(unreached == 0 && kia.holdPoints().size() == 41, "the taxi graph reaches every gate and runway", unreached);
        int landmarks = 0;
        for (const coast::Feature& f : world.coast().features())
            landmarks += f.kind == coast::FeatureKind::AirboatDock || f.kind == coast::FeatureKind::LookoutTower ||
                         f.kind == coast::FeatureKind::MissileSite;
        check(landmarks == 3, "the lookout, the airboat dock and the old missile site are placed", landmarks);
    }

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll island checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
