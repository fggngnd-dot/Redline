// Headless checks of the cellars and bunkers (underground/), no window:
//
//   * the sites: farm storm cellars across the country, one Halloway Hill bunker,
//     none on a road;
//   * the hole: the chunk's ground has no triangles left over a cut, and the
//     site's own floor and mound are there instead;
//   * walking: Teo walks down the cellar's steps onto its floor, and the
//     fell-through rescue leaves him there; in the bunker's hall he stands on
//     its floor 9 m down;
//   * doors: shut cellar doors and a shut blast door stop him; open, he walks through;
//   * shelter: shut in, he is sheltered from storms and hidden from police;
//   * saving: doors, generator and lantern come back from a saved line.
//
// Run RedlineUndergroundChecks; non-zero exit if any check failed.

#include "Simulation.h"
#include "World.h"
#include "WorldMeshes.h"
#include "roads/RoadNetwork.h"
#include "underground/Underground.h"
#include "underground/UndergroundSystem.h"

#include <redline/Mesh.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <glm/geometric.hpp>
#include <memory>
#include <sstream>
#include <string>

using namespace sandbox;
using namespace sandbox::underground;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

void run(Simulation& sim, UndergroundSystem& ug, float seconds)
{
    const int steps = int(seconds / Simulation::kStep + 0.5f);
    for (int i = 0; i < steps; ++i) {
        sim.update({}, Simulation::kStep);
        ug.update(sim, {}, Simulation::kStep);
        sim.setPlayerConcealed(ug.concealed());
    }
}

// Walks toward a point (x/z) for some seconds; returns the closest it got.
float walkTo(Simulation& sim, UndergroundSystem& ug, glm::vec3 to, float seconds)
{
    float closest = 1e9f;
    const int steps = int(seconds / Simulation::kStep);
    for (int i = 0; i < steps; ++i) {
        const glm::vec3 d = to - sim.player().feet();
        SimInput walk;
        walk.cameraYaw = std::atan2(d.x, -d.z);
        walk.move = {0.0f, glm::length(glm::vec2(d.x, d.z)) > 0.15f ? 1.0f : 0.0f};
        sim.update(walk, Simulation::kStep);
        ug.update(sim, {}, Simulation::kStep);
        sim.setPlayerConcealed(ug.concealed());
        closest = std::min(closest, glm::length(glm::vec2(to.x - sim.player().feet().x, to.z - sim.player().feet().z)));
        if (std::getenv("UG_TRACE") && i % 30 == 0)
            std::printf("    t %.1f feet %.2f %.2f %.2f\n", float(i) * Simulation::kStep, sim.player().feet().x, sim.player().feet().y,
                        sim.player().feet().z);
    }
    return closest;
}

// Terrain triangles of the chunk under `p` whose middle lies inside the site's cut `c`, near ground height.
int groundLeftInCut(const World& w, const Site& s, const Box& c)
{
    const redline::Bounds b = s.worldBox(c);
    const glm::vec2 mid{(b.min.x + b.max.x) * 0.5f, (b.min.z + b.max.z) * 0.5f};
    const int cx = int(std::floor((mid.x - w.origin().x) / w.chunkSize()));
    const int cz = int(std::floor((mid.y - w.origin().y) / w.chunkSize()));
    const redline::MeshData data = buildChunk(w, cx, cz, LayerDetailed);
    // The site's own mound is made of ground too: only count what sits at the heightfield's own height.
    int left = 0;
    for (size_t t = 0; t + 2 < data.indices.size(); t += 3) {
        const redline::Vertex& a = data.vertices[data.indices[t]];
        if (int(a.material + 0.5f) != int(redline::Material::Terrain))
            continue;
        const glm::vec3 m = (a.position + data.vertices[data.indices[t + 1]].position + data.vertices[data.indices[t + 2]].position) / 3.0f +
                            data.origin;
        if (m.x > b.min.x + 0.05f && m.x < b.max.x - 0.05f && m.z > b.min.z + 0.05f && m.z < b.max.z - 0.05f &&
            std::abs(m.y - w.groundHeight({m.x, m.z})) < 0.08f && std::abs(m.y - s.origin.y) < 6.0f) {
            // Over the stair well (cellar) or inside the headhouse (bunker): no ground at all may stay.
            const glm::vec3 local = s.toLocal(m);
            if (s.kind == SiteKind::Bunker ? s.roomAt(m + glm::vec3(0, 0.3f, 0)) >= 0 : (std::abs(local.x) < 0.6f && local.z > 0.1f && local.z < 2.1f))
                ++left;
        }
    }
    return left;
}

} // namespace

int main()
{
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    const World& w = *world;

    // --- The sites ---
    std::printf("The sites:\n");
    int cellars = 0, onRoads = 0;
    const Site* cellar = nullptr;
    const int blocks = settings.chunksPerSide * settings.blocksPerChunk;
    for (int bz = 0; bz < blocks; ++bz)
        for (int bx = 0; bx < blocks; ++bx) {
            if (w.blockKind(bx, bz) != BlockKind::Rural)
                continue;
            for (const Site& s : sitesInBlock(w, bx, bz)) {
                if (s.kind != SiteKind::StormCellar)
                    continue;
                ++cellars;
                if (!cellar)
                    cellar = &s;
                if (w.roads().onCorridor({s.origin.x, s.origin.z}, 2.0f))
                    ++onRoads;
            }
        }
    check(cellars > 100, "farm storm cellars across the country", cellars);
    check(onRoads == 0, "none on a road", onRoads);
    const Site* bunkerSite = bunker(w);
    check(bunkerSite != nullptr, "the Halloway Hill bunker is placed", bunkerSite ? 1 : 0);
    if (!cellar || !bunkerSite) {
        std::printf("%d check(s) failed\n", g_failures + 1);
        return 1;
    }
    check(bunkerSite->origin.y - 9.0f > kWaterLevel + 0.5f, "its floor stays above the water table (m)", bunkerSite->origin.y - 9.0f);
    check(siteAround(w, bunkerSite->toWorld({-22.0f, -8.0f, 0.0f})) == bunkerSite, "the hall is found as underground", 1);
    check(dugDepth(w, {cellar->origin.x, cellar->origin.z}) > 2.0f, "the cellar's dug depth is known (m)",
          dugDepth(w, {cellar->origin.x, cellar->origin.z}));
    check(keepClear(w, {cellar->origin.x, cellar->origin.z + 3.0f}, 0.0f), "trees and bushes keep off the mound", 1);

    // --- The holes ---
    std::printf("The holes in the ground:\n");
    check(groundLeftInCut(w, *cellar, cellar->cuts.front()) == 0, "no ground over the cellar's steps (triangles)",
          groundLeftInCut(w, *cellar, cellar->cuts.front()));
    {
        // The props come from the Blender kit, and every lamp has something to glow.
        const redline::MeshData tubes = glowMesh(*bunkerSite, LightKind::Tube), lantern = glowMesh(*cellar, LightKind::Lantern);
        check(tubes.indices.size() > 1000, "the bunker's tubes glow (triangles)", double(tubes.indices.size() / 3));
        check(lantern.indices.size() > 100, "the lantern's globe and flame glow (triangles)", double(lantern.indices.size() / 3));
        const redline::MeshData door = doorMesh(bunkerSite->doors.front());
        check(door.indices.size() > 3000, "the headhouse door is the kit's steel leaf (triangles)", double(door.indices.size() / 3));
    }
    check(groundLeftInCut(w, *bunkerSite, bunkerSite->cuts.front()) == 0, "no ground inside the headhouse (triangles)",
          groundLeftInCut(w, *bunkerSite, bunkerSite->cuts.front()));

    // --- Walking down the cellar ---
    std::printf("The storm cellar:\n");
    Simulation::deterministic = true;
    {
        Simulation sim(world);
        UndergroundSystem ug(w);
        const glm::vec3 front = cellar->toWorld({0.0f, 0.0f, -2.0f});
        sim.dropPlayerAt(front.x, front.z, 0.0f);
        run(sim, ug, 0.5f);
        ug.setDoor(*cellar, 0, true);
        ug.setDoor(*cellar, 1, true);
        ug.settle(*cellar);
        run(sim, ug, 0.2f);
        const glm::vec3 floor = cellar->toWorld({0.0f, cellar->floor, 4.6f});
        walkTo(sim, ug, cellar->toWorld({0.0f, 0.0f, 0.2f}), 3.0f);
        const float got = walkTo(sim, ug, floor, 8.0f);
        check(got < 0.6f, "he walks down the steps into the vault (m short)", got);
        check(std::abs(sim.player().feet().y - floor.y) < 0.25f, "standing on the vault's floor (m off)", sim.player().feet().y - floor.y);
        check(ug.playerSite() == cellar, "he is in the cellar", ug.playerSite() == cellar ? 1 : 0);
        run(sim, ug, 4.0f);
        check(std::abs(sim.player().feet().y - floor.y) < 0.25f, "the fell-through rescue leaves him there (m off)",
              sim.player().feet().y - floor.y);
        // Shut in: sheltered, and the doors stop him going back up.
        ug.setDoor(*cellar, 0, false);
        ug.setDoor(*cellar, 1, false);
        ug.settle(*cellar);
        run(sim, ug, 0.3f);
        check(ug.sheltered(), "doors shut: sheltered from the storm", ug.sheltered() ? 1 : 0);
        check(sim.playerConcealed(), "doors shut: hidden from police", sim.playerConcealed() ? 1 : 0);
        const glm::vec3 out = cellar->toWorld({0.0f, 0.0f, -1.5f});
        const float stopped = walkTo(sim, ug, out, 5.0f);
        check(stopped > 1.2f, "the shut doors stop him (m short of outside)", stopped);
        check(sim.player().feet().y < cellar->origin.y - 0.3f, "still below ground (m)", sim.player().feet().y - cellar->origin.y);
        ug.setDoor(*cellar, 0, true);
        ug.setDoor(*cellar, 1, true);
        ug.settle(*cellar);
        run(sim, ug, 0.3f);
        check(!ug.sheltered(), "doors open: not sheltered", ug.sheltered() ? 1 : 0);
        const float outGot = walkTo(sim, ug, out, 8.0f);
        check(outGot < 0.6f, "doors open: he climbs back out (m short)", outGot);
        ug.shutdown(sim);
    }

    // --- The bunker ---
    std::printf("The Halloway Hill bunker:\n");
    {
        Simulation sim(world);
        UndergroundSystem ug(w);
        const Site& b = *bunkerSite;
        const glm::vec3 hall = b.toWorld({-18.4f, b.floor + 0.05f, 0.0f}); // by the door in from the tunnel
        sim.spawnPlayer(hall, 0.0f);
        run(sim, ug, 3.0f);
        check(std::abs(sim.player().feet().y - (hall.y - 0.05f)) < 0.25f, "standing on the hall's floor, 9 m down (m off)",
              sim.player().feet().y - (hall.y - 0.05f));
        check(ug.playerRoom() == 4, "in the hall", ug.playerRoom());
        check(ug.concealed() && sim.playerConcealed(), "deep in the bunker: hidden from police", ug.concealed() ? 1 : 0);
        // The blast door: shut, it stops him from the decontamination room; open, he walks to the stairs.
        int blast = -1;
        for (size_t i = 0; i < b.doors.size(); ++i)
            if (b.doors[i].kind == DoorKind::Blast)
                blast = int(i);
        check(blast >= 0, "it has a blast door", blast);
        ug.setDoor(b, blast, false);
        ug.settle(b);
        sim.spawnPlayer(b.toWorld({-3.3f, b.floor + 0.05f, 0.0f}), 0.0f);
        run(sim, ug, 0.5f);
        const glm::vec3 stairs = b.toWorld({0.0f, b.floor, -0.6f});
        const float blocked = walkTo(sim, ug, stairs, 5.0f);
        check(blocked > 1.2f, "the shut blast door stops him (m short)", blocked);
        ug.setDoor(b, blast, true);
        ug.settle(b);
        run(sim, ug, 0.3f);
        const float through = walkTo(sim, ug, stairs, 6.0f);
        check(through < 0.6f, "opened, he walks through to the stairs (m short)", through);
        // The generator: power comes up over a couple of seconds.
        ug.setGenerator(b, true);
        run(sim, ug, 3.0f);
        glm::vec3 genAt(0.0f);
        check(ug.nearestGenerator(sim.player().feet(), genAt) > 0.99f, "the generator runs the lights up", 1);
        ug.shutdown(sim);
    }

    // --- Saving ---
    std::printf("Saving:\n");
    {
        UndergroundSystem a(w);
        a.setDoor(*bunkerSite, 0, true);
        a.setGenerator(*bunkerSite, true);
        a.setLantern(*cellar, true);
        std::ostringstream out;
        a.save(out);
        UndergroundSystem b(w);
        std::istringstream in(out.str());
        std::string line;
        int lines = 0;
        while (std::getline(in, line))
            lines += b.loadLine(line) ? 1 : 0;
        check(lines == 2, "two sites saved", lines);
        std::ostringstream again;
        b.save(again);
        auto lineSet = [](const std::string& text) {
            std::set<std::string> lines;
            std::istringstream is(text);
            for (std::string l; std::getline(is, l);)
                lines.insert(l);
            return lines;
        };
        const bool same = lineSet(again.str()) == lineSet(out.str());
        check(same, "the same state comes back", same ? 1 : 0);
        b.clear();
        std::ostringstream cleared;
        b.save(cleared);
        check(cleared.str().empty(), "a new game forgets it", double(cleared.str().size()));
    }

    if (g_failures)
        std::printf("%d check(s) failed\n", g_failures);
    else
        std::printf("all underground checks passed\n");
    return g_failures ? 1 : 0;
}
