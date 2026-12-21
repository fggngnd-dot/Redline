// Headless checks of storm damage (game/src/weather/StormDamage + its
// Simulation glue):
//
//   * the failure curve: a median tree goes half the time in ten minutes of
//     42 m/s wind (Virot et al. 2016), almost never in a 20 m/s gale, sooner
//     in soaked ground; poles hold to ~55 m/s;
//   * calm weather brings nothing down;
//   * a 45 m/s downburst brings down some trees but not every one, and the
//     city stops drawing the ones that fell;
//   * a tree pushed over towards the street lies across it: traffic gets an
//     obstacle there and the city a job to cut it up;
//   * a pole down takes its spans with it, the streets it fed go dark, live
//     wires arc and hurt, and the line comes back on its own out of sight;
//   * saving and loading brings the same damage back.
//
// Run RedlineStormDamageChecks; non-zero exit if any check failed.

#include "Player.h"
#include "PowerLines.h"
#include "Simulation.h"
#include "Island.h"
#include "World.h"
#include "WorldMeshes.h"
#include "power/PowerGrid.h"
#include "trees/TreeSpots.h"
#include "weather/Felled.h"
#include "weather/StormDamage.h"
#include "weather/WeatherSystem.h"

#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::weather;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.4f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

// A city block with plenty of street trees, near downtown.
struct TreeBlock {
    int bx = -1, bz = -1;
    glm::vec2 centre{0.0f};
    std::vector<StreetTreeSite> trees;
};

TreeBlock findTreeBlock(const World& w, glm::vec2 near)
{
    TreeBlock best;
    const int n = w.blocksPerSide();
    const int cx = int((near.x - w.origin().x) / w.pitch()), cz = int((near.y - w.origin().y) / w.pitch());
    for (int r = 0; r < 40 && best.trees.size() < 8; ++r)
        for (int bz = cz - r; bz <= cz + r; ++bz)
            for (int bx = cx - r; bx <= cx + r; ++bx) {
                if (std::max(std::abs(bx - cx), std::abs(bz - cz)) != r || bx < 0 || bz < 0 || bx >= n || bz >= n)
                    continue;
                std::vector<StreetTreeSite> t;
                streetTreesForBlock(w, bx, bz, t);
                if (t.size() > best.trees.size()) {
                    best.bx = bx;
                    best.bz = bz;
                    best.centre = w.origin() + (glm::vec2(float(bx), float(bz)) + 0.5f) * w.pitch();
                    best.trees = std::move(t);
                }
            }
    return best;
}

// The nearest block with a pole line along it (downtown's wires are buried).
glm::vec3 findPole(const World& w, glm::vec2 near)
{
    const int n = w.blocksPerSide();
    const int cx = int((near.x - w.origin().x) / w.pitch()), cz = int((near.y - w.origin().y) / w.pitch());
    std::vector<PoleSite> poles;
    for (int r = 0; r < 60; ++r)
        for (int bz = cz - r; bz <= cz + r; ++bz)
            for (int bx = cx - r; bx <= cx + r; ++bx) {
                if (std::max(std::abs(bx - cx), std::abs(bz - cz)) != r || bx < 0 || bz < 0 || bx >= n || bz >= n)
                    continue;
                poles.clear();
                polesForBlock(w, bx, bz, poles);
                for (const PoleSite& p : poles)
                    if (p.hasNext && p.hasPrev)
                        return p.base;
            }
    return glm::vec3(0.0f);
}

void stepFor(StormDamage& d, WeatherSystem& weather, float seconds, glm::vec3 focus, glm::vec3 viewer, float dt = 1.0f / 30.0f)
{
    for (float t = 0.0f; t < seconds; t += dt) {
        weather.step(dt, 14.0f, focus);
        d.step(dt, weather, focus, viewer);
    }
}

} // namespace

int main()
{
    std::printf("The failure curve\n");
    {
        const float med = StormDamage::treeFailChance(42.0f, 600.0f);
        check(med > 0.4f && med < 0.6f, "a median tree, 10 min at 42 m/s: about even odds", med);
        check(StormDamage::treeFailChance(20.0f, 600.0f) < 0.01f, "a 20 m/s gale for 10 min: almost never", StormDamage::treeFailChance(20.0f, 600.0f));
        check(StormDamage::treeFailChance(55.0f, 120.0f) > 0.7f, "55 m/s (an EF1) for 2 min: most go", StormDamage::treeFailChance(55.0f, 120.0f));
        check(StormDamage::treeFailChance(35.0f, 600.0f, 1.0f) > 2.0f * StormDamage::treeFailChance(35.0f, 600.0f, 0.0f),
              "soaked ground: trees go over far sooner", StormDamage::treeFailChance(35.0f, 600.0f, 1.0f));
        const float pole = StormDamage::poleFailChance(55.0f, 600.0f);
        check(pole > 0.35f && pole < 0.65f, "a pole, 10 min at 55 m/s: about even odds", pole);
        check(StormDamage::poleFailChance(40.0f, 600.0f) < 0.05f, "poles shrug off 40 m/s", StormDamage::poleFailChance(40.0f, 600.0f));
        bool rising = true;
        for (float v = 10.0f; v < 80.0f; v += 2.0f)
            rising = rising && StormDamage::treeFailChance(v + 2.0f, 60.0f) >= StormDamage::treeFailChance(v, 60.0f);
        check(rising, "the stronger the wind, the likelier", 1.0);
    }

    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    const World& w = *world;
    const TreeBlock block = findTreeBlock(w, {900.0f, -500.0f});
    std::printf("    tree block %d,%d at %.0f %.0f with %zu street trees\n", block.bx, block.bz, block.centre.x, block.centre.y, block.trees.size());
    check(block.trees.size() >= 6, "the city has blocks lined with street trees", double(block.trees.size()));
    const glm::vec3 here(block.centre.x, 0.0f, block.centre.y);

    std::printf("Calm weather\n");
    {
        clearFelled();
        sandbox::trees::clearFelled();
        WeatherSystem weather(5);
        weather.setRegime(Regime::Fair, true);
        StormDamage d(world);
        stepFor(d, weather, 900.0f, here, here);
        check(d.downed().empty() && d.spans().empty(), "a fair day: nothing comes down", double(d.downed().size()));
        check(!anyFelled(), "nothing is struck off the city", 1.0);
        check(d.stats().candidates > 0, "the trees and poles round you were looked at", double(d.stats().candidates));
    }

    std::printf("A downburst\n");
    {
        clearFelled();
        sandbox::trees::clearFelled();
        WeatherSystem weather(5);
        weather.setRegime(Regime::Fair, true);
        StormDamage d(world);
        stepFor(d, weather, 2.0f, here, here); // fill the cache
        const size_t candidates = d.stats().candidates;
        ForcedGust g;
        g.centre = block.centre;
        g.radius = 180.0f;
        g.speed = 50.0f;
        g.seconds = 120.0f;
        d.addGust(g);
        const glm::vec2 wind = d.windAt(weather, here);
        check(glm::length(wind) > 45.0f, "the gust blows 50 m/s at its centre", glm::length(wind));
        stepFor(d, weather, 130.0f, here, here);
        d.settle();
        size_t trees = 0, poles = 0, inside = 0;
        for (const Downed& x : d.downed()) {
            (x.kind == DownKind::Pole ? poles : trees) += 1;
            if (glm::length(glm::vec2(x.base.x, x.base.z) - block.centre) < 180.0f)
                ++inside;
        }
        std::printf("    %zu trees and %zu poles down of %zu candidates\n", trees, poles, candidates);
        check(trees >= 3, "trees come down", double(trees));
        check(trees < candidates * 9 / 10, "but not every one", double(trees) / double(std::max<size_t>(candidates, 1)));
        check(inside == d.downed().size(), "only inside the downburst", double(inside));
        bool hidden = true, landed = true;
        for (const Downed& x : d.downed()) {
            if (x.kind != DownKind::Pole)
                hidden = hidden && felled(FelledKind::Tree, x.key);
            landed = landed && x.landed;
        }
        check(hidden, "every fallen tree is struck off the standing city", 1.0);
        check(landed, "everything that fell has landed", 1.0);
        for (const Downed& x : d.downed())
            if (x.kind != DownKind::Pole) {
                const float lying = x.angle;
                check(lying > 1.2f && lying < 1.62f, "a tree lies (nearly) flat", lying);
                break;
            }
        bool along = true;
        for (const Downed& x : d.downed())
            along = along && glm::dot(x.dir, g.dir) > -0.2f;
        check(along, "they fall with the wind", 1.0);
        // Save and load.
        std::stringstream f;
        d.save(f);
        clearFelled();
        sandbox::trees::clearFelled();
        StormDamage e(world);
        std::string line;
        int read = 0;
        while (std::getline(f, line))
            read += e.loadLine(line) ? 1 : 0;
        check(e.downed().size() == d.downed().size() && e.spans().size() == d.spans().size(), "saved and loaded: the same damage",
              double(e.downed().size()));
        bool same = e.downed().size() == d.downed().size();
        for (size_t i = 0; same && i < e.downed().size(); ++i)
            same = e.downed()[i].key == d.downed()[i].key && glm::length(e.downed()[i].base - d.downed()[i].base) < 0.05f &&
                   e.downed()[i].landed && (e.downed()[i].kind == DownKind::Pole || felled(FelledKind::Tree, e.downed()[i].key));
        check(same, "the same trees, lying the same way, struck off again", double(read));
        check(e.jobs().size() == d.jobs().size(), "the same jobs for the crews", double(e.jobs().size()));
    }

    std::printf("Across the road\n");
    {
        clearFelled();
        sandbox::trees::clearFelled();
        WeatherSystem weather(5);
        weather.setRegime(Regime::Fair, true);
        StormDamage d(world);
        // The street tree nearest the block's edge, pushed out over the street.
        const StreetTreeSite* t = nullptr;
        float edge = 0.0f;
        for (const StreetTreeSite& s : block.trees) {
            const glm::vec2 off = glm::vec2(s.base.x, s.base.z) - block.centre;
            const float e = std::max(std::abs(off.x), std::abs(off.y));
            if (e > edge) {
                edge = e;
                t = &s;
            }
        }
        glm::vec2 out = glm::vec2(t->base.x, t->base.z) - block.centre;
        out = std::abs(out.x) > std::abs(out.y) ? glm::vec2(out.x > 0 ? 1.0f : -1.0f, 0.0f) : glm::vec2(0.0f, out.y > 0 ? 1.0f : -1.0f);
        std::printf("    edge tree at %.1f %.1f %.1f, falling %.0f %.0f\n", t->base.x, t->base.y, t->base.z, out.x, out.y);
        check(d.fellNearestTree(t->base, 2.0f, out), "the dev menu's fell: a tree goes", 1.0);
        d.settle();
        stepFor(d, weather, 1.0f, here, here);
        check(!d.downed().empty() && d.downed()[0].onRoad, "pushed over the kerb, it lies across the street", d.downed().empty() ? 0.0 : 1.0);
        bool job = false;
        for (const StormJob& j : d.jobs())
            job = job || (j.kind == StormJob::Kind::CutTree && j.road);
        check(job, "a crew is wanted to cut it up, road first", double(d.jobs().size()));
        // Out of sight long enough, it's cleared (only the stump left).
        d.roadClearAfter = 30.0f;
        const glm::vec3 away = here + glm::vec3(300.0f, 0.0f, 0.0f);
        stepFor(d, weather, 40.0f, here, away);
        check(d.downed().empty(), "out of sight, the road is cleared in time", double(d.downed().size()));
        check(!d.stumps().empty(), "a stump is left where it stood", double(d.stumps().size()));
    }

    std::printf("In the game\n");
    {
        clearFelled();
        sandbox::trees::clearFelled();
        Simulation::deterministic = true;
        Simulation sim(world);
        sim.trafficEnabled = false;
        sim.pedestriansEnabled = false;
        sim.weather().setRegime(Regime::Fair, true);
        SimInput idle;
        sim.dropPlayerAt(block.centre.x, block.centre.y - w.pitch() * 0.5f + 1.0f, 0.0f);
        for (int i = 0; i < 60; ++i)
            sim.update(idle, Simulation::kStep);
        const glm::vec3 me = sim.player().feet();

        // A tree over the street: traffic sees it.
        const StreetTreeSite* t = &block.trees[0];
        float best = 1e9f;
        for (const StreetTreeSite& s : block.trees)
            if (glm::length(s.base - me) < best) {
                best = glm::length(s.base - me);
                t = &s;
            }
        glm::vec2 out = glm::vec2(t->base.x, t->base.z) - block.centre;
        out = std::abs(out.x) > std::abs(out.y) ? glm::vec2(out.x > 0 ? 1.0f : -1.0f, 0.0f) : glm::vec2(0.0f, out.y > 0 ? 1.0f : -1.0f);
        sim.stormDamage().fellNearestTree(t->base, 2.0f, out);
        bool cracked = false, landedEvent = false;
        for (int i = 0; i < 60 * 8; ++i) {
            sim.update(idle, Simulation::kStep);
            for (const StormEvent& e : sim.takeStormEvents()) {
                cracked = cracked || e.kind == StormEvent::Kind::TreeCrack;
                landedEvent = landedEvent || e.kind == StormEvent::Kind::TreeLands;
            }
        }
        check(cracked && landedEvent, "you hear it crack and land", double(cracked + landedEvent));
        check(!sim.stormDamage().downed().empty() && sim.stormDamage().downed()[0].landed, "it falls on its own (no settle)", 1.0);
        std::vector<TrafficObstacle> obstacles;
        sim.stormObstacles(obstacles);
        if (!sim.stormDamage().downed().empty() && sim.stormDamage().downed()[0].onRoad)
            check(!obstacles.empty(), "traffic has it as an obstacle to go round", double(obstacles.size()));

        // A pole: its wires down, the streets dark.
        const glm::vec3 pole = findPole(w, block.centre);
        std::printf("    pole line at %.0f %.0f\n", pole.x, pole.z);
        sim.dropPlayerAt(pole.x + 6.0f, pole.z + 6.0f, 0.0f);
        for (int i = 0; i < 60; ++i)
            sim.update(idle, Simulation::kStep);
        check(sim.stormDamage().fellNearestPole(pole, 5.0f), "a utility pole comes down", 1.0);
        sim.stormDamage().settle();
        bool out1 = false, arc = false;
        for (int i = 0; i < 60 * 4; ++i) {
            sim.update(idle, Simulation::kStep);
            for (const StormEvent& e : sim.takeStormEvents()) {
                out1 = out1 || e.kind == StormEvent::Kind::PowerOut;
                arc = arc || e.kind == StormEvent::Kind::Arc;
            }
        }
        const auto& spans = sim.stormDamage().spans();
        check(!spans.empty(), "its wires come down with it", double(spans.size()));
        check(out1, "the streets it fed lose power", 1.0);
        check(arc, "the live wires arc", 1.0);
        if (!spans.empty()) {
            const glm::vec2 dark = (spans[0].outMin + spans[0].outMax) * 0.5f;
            check(sim.grid().power(dark) < 0.5f, "the grid has them dark", sim.grid().power(dark));
            check(!sim.grid().lineOutages().empty(), "as a line outage", double(sim.grid().lineOutages().size()));
            bool job = false;
            for (const StormJob& j : sim.stormDamage().jobs())
                job = job || j.kind == StormJob::Kind::MakeSafe;
            check(job, "the line crew is wanted to make them safe", 1.0);
            // Step onto the wires: they bite.
            const float before = sim.health();
            sim.dropPlayerAt(spans[0].ground.x, spans[0].ground.z, 0.0f);
            for (int i = 0; i < 60 * 2; ++i)
                sim.update(idle, Simulation::kStep);
            check(sim.health() < before - 20.0f, "walking onto live wires hurts", before - sim.health());
            // Go well away; the utility gets it back up in time.
            sim.stormDamage().makeSafeAfter = 5.0f;
            sim.stormDamage().roadClearAfter = 5.0f;
            sim.stormDamage().restringAfter = 15.0f;
            sim.stormDamage().yardClearAfter = 15.0f;
            sim.dropPlayerAt(block.centre.x + 600.0f, block.centre.y, 0.0f);
            bool back = false;
            for (int i = 0; i < 60 * 25; ++i) {
                sim.update(idle, Simulation::kStep);
                for (const StormEvent& e : sim.takeStormEvents())
                    back = back || e.kind == StormEvent::Kind::PowerBack;
            }
            check(back && sim.stormDamage().spans().empty(), "out of sight, the line is put back up", double(sim.stormDamage().spans().size()));
            check(sim.grid().power(dark) > 0.5f, "and the power comes back", sim.grid().power(dark));
            check(sim.stormDamage().downed().empty(), "trees cleared, poles back up", double(sim.stormDamage().downed().size()));
        }
    }

    std::printf("Downtown, the towers shape the wind (local weather W6a)\n");
    {
        Simulation::deterministic = true;
        Simulation sim(world);
        sim.trafficEnabled = false;
        sim.pedestriansEnabled = false;
        sim.weather().setRegime(Regime::Fair, true);
        SimInput idle;
        sim.dropPlayerAt(868.0f, -560.0f, 0.0f);
        for (int i = 0; i < 60 * 3; ++i)
            sim.update(idle, Simulation::kStep);
        const sandbox::weather::WindShelter& ws = sim.windShelter();
        const int all = sandbox::weather::WindShelter::kN * sandbox::weather::WindShelter::kN;
        int near = 0, nearKnown = 0;
        for (float z = -760.0f; z <= -360.0f; z += 6.0f)
            for (float x = 668.0f; x <= 1068.0f; x += 6.0f) {
                ++near;
                nearKnown += ws.known({x, z});
            }
        std::printf("    %d of %d cells known (%d%% of those within 200 m: the rest isn't streamed in yet)\n", ws.knownCells(), all,
                    100 * nearKnown / near);
        check(nearKnown > near * 9 / 10, "the wind grid has looked round the player in 3 s (share within 200 m)", double(nearKnown) / near);
        int tall = 0, calm = 0, brisk = 0, n = 0;
        const glm::vec2 open(8.0f, 0.0f);
        for (float z = -560.0f - 300.0f; z <= -560.0f + 300.0f; z += 12.0f)
            for (float x = 868.0f - 300.0f; x <= 868.0f + 300.0f; x += 12.0f) {
                const float h = ws.heightAt({x, z});
                tall += h > 40.0f;
                if (h > 1.0f)
                    continue; // street level only
                const float f = ws.speedFactor({x, 0.0f, z}, 1.5f, open);
                ++n;
                calm += f < 0.5f;
                brisk += f > 1.05f;
            }
        const float high = ws.speedFactor({868.0f, 0.0f, -560.0f}, 600.0f, open);
        std::printf("    %d of %d street points calm (<50%%), %d channelled (>105%%); %d cells over 40 m; 600 m up %.2f\n", calm, n, brisk, tall, high);
        check(tall > 50, "towers stand round downtown (cells over 40 m)", tall);
        check(calm > n / 10, "many streets lie in the lee, nearly calm", double(calm) / std::max(n, 1));
        check(brisk > n / 50, "and some streets lined up with the wind channel it", double(brisk) / std::max(n, 1));
        check(std::abs(high - 1.0f) < 0.01f, "above the towers it's the open wind", high);
        // And it's the wind the game uses: at() at street level in a calm spot.
        bool found = false;
        for (float z = -860.0f; z <= -260.0f && !found; z += 12.0f)
            for (float x = 568.0f; x <= 1168.0f && !found; x += 12.0f)
                if (ws.heightAt({x, z}) < 1.0f && ws.speedFactor({x, 0.0f, z}, 1.5f, open) < 0.35f) {
                    const float ground = world->island().heightAt({x, z});
                    const glm::vec3 a = sim.weather().at({x, ground + 1.5f, z}).wind;
                    const glm::vec3 b = sim.weather().at({x, ground + 400.0f, z}).wind;
                    std::printf("    at %.0f %.0f: %.1f m/s in the street, %.1f m/s up at 400 m\n", x, z, glm::length(a), glm::length(b));
                    check(glm::length(a) < 0.6f * glm::length(b) / 2.6f + 0.05f, "the weather's own wind is held down in the street",
                          glm::length(a) / std::max(glm::length(b), 0.01f));
                    found = true;
                }
    }

    std::printf("%s\n", g_failures ? "SOME CHECKS FAILED" : "all storm damage checks passed");
    return g_failures ? 1 : 0;
}
