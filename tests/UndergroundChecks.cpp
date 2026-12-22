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
#include <map>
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


    // --- Kelly's Tap: the sidewalk doors, the cellars, the speakeasy behind the shelf ---
    std::printf("Kelly's Tap:\n");
    {
        const Site* kt = citySite(w, SiteKind::Speakeasy);
        check(kt != nullptr, "Kelly's Tap's cellars are placed", kt ? 1 : 0);
        if (!kt) {
            std::printf("%d check(s) failed\n", g_failures);
            return 1;
        }
        // Local from the plan (a across the lot, d back from the front, y up from the sidewalk).
        auto at = [&](float a, float y, float d) { return kt->toWorld({a - 16.0f, y, -d - 0.9f}); };
        const float F = kt->floor;
        const glm::vec3 bar = at(8.0f, F, 22.0f);
        check(at(8.0f, F, 22.0f).y < kWaterLevel - 1.0f, "dug below the lake's level (m)", at(8.0f, F, 22.0f).y);
        check(w.dugBelowSea({bar.x, bar.z}), "the sea plane has a hole over the speakeasy", w.dugBelowSea({bar.x, bar.z}) ? 1 : 0);
        check(w.dugNear({bar.x, bar.z}, 2.0f), "and the water's grid is split round it", 1);
        check(!w.dugBelowSea({bar.x + 400.0f, bar.z}), "but nowhere else", 1);
        check(siteAround(w, at(8.0f, F + 1.0f, 22.0f)) == kt, "the speakeasy is found as underground", 1);
        // No pavement left over the stair.
        {
            const redline::Bounds b = kt->worldBox(kt->cuts.front());
            const glm::vec2 mid{(b.min.x + b.max.x) * 0.5f, (b.min.z + b.max.z) * 0.5f};
            const int cx = int(std::floor((mid.x - w.origin().x) / w.chunkSize()));
            const int cz = int(std::floor((mid.y - w.origin().y) / w.chunkSize()));
            const redline::MeshData data = buildChunk(w, cx, cz, LayerDetailed);
            int left = 0;
            for (size_t t = 0; t + 2 < data.indices.size(); t += 3) {
                const glm::vec3 m = (data.vertices[data.indices[t]].position + data.vertices[data.indices[t + 1]].position +
                                     data.vertices[data.indices[t + 2]].position) / 3.0f + data.origin;
                const int mat = int(data.vertices[data.indices[t]].material + 0.5f);
                if ((mat == int(redline::Material::Concrete) || mat == int(redline::Material::Terrain)) && m.x > b.min.x + 0.05f &&
                    m.x < b.max.x - 0.05f && m.z > b.min.z + 0.05f && m.z < b.max.z - 0.05f && std::abs(m.y - kt->origin.y) < 0.25f)
                    ++left;
            }
            check(left == 0, "no pavement left over the sidewalk stair (triangles)", left);
        }
        Simulation sim(world);
        UndergroundSystem ug(w);
        // Down the sidewalk stair into the vault.
        const glm::vec3 side = kt->toWorld({1.4f, 0.0f, 0.0f});
        sim.dropPlayerAt(side.x, side.z, 0.0f);
        run(sim, ug, 0.5f);
        ug.setDoor(*kt, 0, true);
        ug.setDoor(*kt, 1, true);
        ug.settle(*kt);
        run(sim, ug, 0.2f);
        walkTo(sim, ug, kt->toWorld({0.1f, 0.0f, 0.0f}), 3.0f);
        const glm::vec3 vault = at(11.4f, F, -0.9f);
        const float got = walkTo(sim, ug, vault, 8.0f);
        check(got < 0.6f, "he walks down the sidewalk stair into the vault (m short)", got);
        check(std::abs(sim.player().feet().y - vault.y) < 0.25f, "standing on the vault's floor (m off)", sim.player().feet().y - vault.y);
        check(!sim.player().swimming(), "below the lake's level and dry", sim.player().swimming() ? 1 : 0);
        run(sim, ug, 4.0f);
        check(std::abs(sim.player().feet().y - vault.y) < 0.25f, "the fell-through rescue leaves him there (m off)",
              sim.player().feet().y - vault.y);
        // Through the beer cellar to the storeroom.
        walkTo(sim, ug, at(11.6f, F, 2.0f), 4.0f);
        walkTo(sim, ug, at(14.4f, F, 8.0f), 5.0f);
        const float store = walkTo(sim, ug, at(14.6f, F, 13.0f), 5.0f);
        check(store < 0.6f, "on through the beer cellar into the storeroom (m short)", store);
        check(ug.playerRoom() == 4, "in the storeroom", ug.playerRoom());
        // The shelf: shut, it's a wall of jars; pulled, the passage is behind it.
        const glm::vec3 passage = at(14.6f, F, 18.4f);
        const float blocked = walkTo(sim, ug, passage, 4.0f);
        check(blocked > 1.5f, "the shelf unit stops him (m short of the passage)", blocked);
        ug.setDoor(*kt, kt->secretDoor, true);
        ug.settle(*kt);
        run(sim, ug, 0.3f);
        walkTo(sim, ug, at(14.95f, F, 15.4f), 3.0f);
        const float through = walkTo(sim, ug, passage, 6.0f);
        check(through < 0.6f, "pulled out, he walks into the passage behind it (m short)", through);
        // The speakeasy: hidden while the shelf is back in place.
        ug.setDoor(*kt, 3, true);
        ug.settle(*kt);
        sim.spawnPlayer(at(8.0f, F + 0.05f, 22.0f), 0.0f);
        run(sim, ug, 1.0f);
        check(ug.playerSite() == kt && kt->rooms[size_t(ug.playerRoom())].name == "the speakeasy", "in the speakeasy",
              ug.playerRoom());
        check(!ug.concealed(), "the shelf's open: the police could follow", ug.concealed() ? 1 : 0);
        ug.setDoor(*kt, kt->secretDoor, false);
        ug.settle(*kt);
        run(sim, ug, 0.3f);
        check(ug.concealed() && sim.playerConcealed(), "the shelf swung back: hidden from police", ug.concealed() ? 1 : 0);
        check(!ug.sheltered(), "but not shut in (the sidewalk doors are open)", ug.sheltered() ? 1 : 0);
        // Out the back: the coal tunnel and up through the coal hole on the next street.
        if (kt->ladders.size() == 1) {
            const glm::vec3 low = at(1.42f, F, 24.6f);
            ug.setDoor(*kt, 4, true);
            ug.settle(*kt);
            sim.spawnPlayer(low + glm::vec3(0, 0.05f, 0), 0.0f);
            run(sim, ug, 0.3f);
            const float tunnel = walkTo(sim, ug, kt->toWorld(kt->ladders[0].bottom), 30.0f);
            check(tunnel < 1.0f, "through the low door and down the coal tunnel (m short)", tunnel);
        }
        ug.shutdown(sim);
    }

    // --- The freight tunnels under The Ring ---
    std::printf("The freight tunnels:\n");
    {
        std::vector<const Site*> found;
        sitesInRect(w, {450.0f, -800.0f}, {800.0f, -450.0f}, found);
        std::vector<const Site*> nodes;
        for (const Site* s : found)
            if (s->kind == SiteKind::FreightTunnel)
                nodes.push_back(s);
        check(nodes.size() == 8, "eight junctions in the loop under The Ring", double(nodes.size()));
        auto nodeAt = [&](float x, float z) -> const Site* {
            for (const Site* s : nodes)
                if (std::abs(s->origin.x - 0.5f - x) < 2.0f && std::abs(s->origin.z - 0.5f - z) < 2.0f)
                    return s;
            return nullptr;
        };
        const Site* west = nodeAt(553.0f, -695.0f);
        const Site* east = nodeAt(631.0f, -695.0f);
        check(west && east, "junctions under Lake Shore Thrive and Fairbanks Account Court", west && east ? 1 : 0);
        if (west && east) {
            const glm::vec3 a = west->toWorld({-0.5f, west->floor, -0.5f});
            const glm::vec3 b = east->toWorld({-0.5f, east->floor, -0.5f});
            check(a.y < kWaterLevel - 5.0f, "well below the lake's level (m)", a.y);
            check(w.dugBelowSea({a.x, a.z}) && w.dugBelowSea({(a.x + b.x) * 0.5f, a.z}), "the sea plane is cut over them", 1);
            bool ladder = false, hatch = false;
            for (const Site* s : nodes) {
                for (const Ladder& l : s->ladders) {
                    ladder = true;
                    hatch = hatch || (l.hatch >= 0 && std::abs(s->toWorld(l.top).y - s->origin.y) < 0.5f);
                }
            }
            check(ladder && hatch, "a manhole and ladder come up to the street", hatch ? 1 : 0);

            Simulation sim(world);
            UndergroundSystem ug(w);
            sim.spawnPlayer(a + glm::vec3(0, 0.05f, 0), 0.0f);
            run(sim, ug, 0.5f);
            check(ug.playerSite() == west, "standing in the west junction", ug.playerSite() == west ? 1 : 0);
            check(std::abs(sim.player().feet().y - a.y) < 0.3f, "on its floor (m off)", sim.player().feet().y - a.y);
            const float along = walkTo(sim, ug, b, 70.0f);
            check(along < 1.0f, "he walks the bore all the way to the next junction (m short)", along);
            check(ug.playerSite() == east, "and the next junction is the one he's in", ug.playerSite() == east ? 1 : 0);
            // The bulkhead door into the dry-goods store's subbasement, north of the east junction.
            int bulk = -1;
            for (size_t i = 0; i < east->doors.size(); ++i)
                if (east->doors[i].look == 3)
                    bulk = int(i);
            check(bulk >= 0, "a bulkhead door at the junction", bulk);
            if (bulk >= 0) {
                const glm::vec3 inside = east->toWorld({-0.5f, east->floor, -0.5f + 13.0f});
                const float shut = walkTo(sim, ug, inside, 6.0f);
                check(shut > 2.0f, "shut, it stops him (m short)", shut);
                ug.setDoor(*east, bulk, true);
                ug.settle(*east);
                run(sim, ug, 0.3f);
                walkTo(sim, ug, b, 4.0f);
                const float open = walkTo(sim, ug, inside, 14.0f);
                check(open < 0.8f, "opened, he walks into the subbasement (m short)", open);
                const bool sub = ug.playerSite() == east && ug.playerRoom() >= 0 &&
                                 east->rooms[size_t(ug.playerRoom())].name == "the dry-goods store's subbasement";
                check(sub, "the dry-goods store's subbasement", sub ? 1 : 0);
            }
            ug.shutdown(sim);
        }
        // The manhole in Pershing-It Road: thrown open, the traffic drives round the hole.
        const Site* man = nodeAt(709.0f, -617.0f);
        int lid = -1;
        for (size_t i = 0; man && i < man->doors.size(); ++i)
            if (man->doors[i].kind == DoorKind::Hatch)
                lid = int(i);
        check(lid >= 0, "the manhole's lid", lid);
        if (lid >= 0) {
            const glm::vec3 h = man->toWorld(man->doors[size_t(lid)].handle);
            Simulation sim(world);
            UndergroundSystem ug(w);
            sim.spawnPlayer({h.x + 3.0f, 0.2f, h.z + 9.0f}, 0.0f); // on the sidewalk, watching
            if (!std::getenv("UG_TRAFFIC_SHUT")) {
                ug.setDoor(*man, lid, true);
                ug.settle(*man);
            }
            std::map<uint32_t, float> lastDx;
            int passed = 0;
            float closest = 1e9f;
            const int steps = int(150.0f / Simulation::kStep);
            for (int i = 0; i < steps; ++i) {
                // The road's quiet: send a car along it every 20 s, in the lane the hole is in (eastbound).
                if (i % int(20.0f / Simulation::kStep) == 0 && i < int(100.0f / Simulation::kStep))
                    sim.traffic().spawnService(w, 0, 0x8a8f96u, {h.x - 30.0f, h.z - 1.5f}, {h.x + 120.0f, h.z - 1.5f}, 0);
                sim.update({}, Simulation::kStep);
                ug.update(sim, {}, Simulation::kStep);
                for (const auto& a : sim.traffic().agents()) {
                    const float dx = a->position.x - h.x, dz = a->position.z - h.z;
                    if (std::abs(dz) > 6.0f)
                        continue; // another road
                    auto it = lastDx.find(a->id);
                    if (it != lastDx.end() && (it->second < 0.0f) != (dx < 0.0f) && std::abs(it->second - dx) < 3.0f) {
                        ++passed;
                        closest = std::min(closest, std::abs(dz));
                    }
                    lastDx[a->id] = dx;
                }
                if (std::getenv("UG_TRAFFIC_DUMP") && i % int(0.5f / Simulation::kStep) == 0) {
                    for (const auto& a : sim.traffic().agents())
                        if (std::abs(a->position.x - h.x) < 25.0f && std::abs(a->position.z - h.z) < 8.0f)
                            std::printf("      t %.1f car %u at %+.1f %+.1f speed %.1f mode %d overtake %.1f phys %d blocked %.1f\n", float(i) * Simulation::kStep, a->id,
                                        a->position.x - h.x, a->position.z - h.z, a->speed, int(a->mode), a->overtake, a->car ? 1 : 0, a->blockedTime);
                }
            }
            std::printf("    %d cars passed the open manhole, the nearest %.2f m to the side of it\n", passed, closest);
            check(passed >= 1, "cars still go by (passed)", passed);
            check(closest > 1.25f, "every one steers wide of the hole (m from its middle)", closest);
            ug.shutdown(sim);
        }
    }

    // --- The Kestrel Point battery: the abandoned missile magazine under the lakefront park ---
    std::printf("The battery:\n");
    {
        const Site* bat = citySite(w, SiteKind::Battery);
        check(bat != nullptr, "the old battery is placed in the lakefront park", bat ? 1 : 0);
        if (bat) {
            const float F = bat->floor;
            const glm::vec3 hall = bat->toWorld({0.0f, F, -18.0f});
            check(w.blockKind(w.blockX(bat->origin.x), w.blockZ(bat->origin.z)) == BlockKind::Shore, "in a lakefront park block", 1);
            check(hall.y < kWaterLevel - 3.0f, "the magazine lies below the lake's level (m)", hall.y);
            check(w.dugBelowSea({hall.x, hall.z}), "the sea plane is cut over it", w.dugBelowSea({hall.x, hall.z}) ? 1 : 0);
            check(siteAround(w, hall + glm::vec3(0, 1, 0)) == bat, "the magazine is found as underground", 1);
            int day = 0;
            for (const Lamp& l : bat->lamps)
                day += l.kind == LightKind::Daylight ? 1 : 0;
            check(day > 0, "the day falls down the jammed elevator", day);

            Simulation sim(world);
            UndergroundSystem ug(w);
            const glm::vec3 apron = bat->toWorld({0.0f, 0.0f, -3.0f});
            sim.dropPlayerAt(apron.x, apron.z, 0.0f);
            run(sim, ug, 0.5f);
            auto where = [&](const char* at) {
                if (std::getenv("UG_BATTERY_TRACE")) {
                    const glm::vec3 p = bat->toLocal(sim.player().feet());
                    std::printf("    (%s: local %.2f %.2f %.2f, room %d)\n", at, double(p.x), double(p.y), double(p.z), ug.playerRoom());
                }
            };
            where("apron");
            walkTo(sim, ug, bat->toWorld({0.0f, 0.0f, 0.7f}), 5.0f);
            walkTo(sim, ug, bat->toWorld({0.9f, 0.0f, 1.0f}), 3.0f);
            where("door");
            const float landing = walkTo(sim, ug, bat->toWorld({0.9f, -3.5f, 6.8f}), 9.0f);
            where("landing");
            check(landing < 0.6f, "in at the open door and down to the half landing (m short)", landing);
            walkTo(sim, ug, bat->toWorld({-0.9f, -3.5f, 6.9f}), 4.0f);
            where("landing west");
            const float foot = walkTo(sim, ug, bat->toWorld({-0.9f, F, 0.9f}), 9.0f);
            where("foot");
            check(foot < 0.6f, "down the lower flight to the foot (m short)", foot);
            walkTo(sim, ug, bat->toWorld({-0.95f, F, -2.0f}), 5.0f);
            where("passage");
            const float in = walkTo(sim, ug, bat->toWorld({-0.95f, F, -9.5f}), 8.0f);
            where("magazine");
            check(in < 0.6f, "along the passage, past the blast door, into the magazine (m short)", in);
            check(ug.playerSite() == bat && bat->rooms[size_t(std::max(ug.playerRoom(), 0))].name == "the magazine", "in the magazine",
                  ug.playerRoom());
            check(!sim.player().swimming(), "below the lake and dry", sim.player().swimming() ? 1 : 0);
            // Round the south end of the cradle on the storage line, then west to the door.
            walkTo(sim, ug, bat->toWorld({-2.6f, F, -11.3f}), 4.0f);
            walkTo(sim, ug, bat->toWorld({-6.5f, F, -11.3f}), 5.0f);
            const float crew = walkTo(sim, ug, bat->toWorld({-6.5f, F, -9.0f}), 4.0f);
            where("camp side");
            const float crew2 = walkTo(sim, ug, bat->toWorld({-10.5f, F, -9.0f}), 6.0f);
            where("ready room");
            check(crew < 0.8f && crew2 < 0.6f, "through the door into the ready room (m short)", crew2);
            ug.shutdown(sim);
        }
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
