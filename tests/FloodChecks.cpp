// Flash floods (storm damage SD4): the water grid on made-up ground (it keeps
// its water, runs downhill, climbs kerbs only when deep enough, a dam break runs
// at the speed the shallow-water equations give), the drains, pumps and
// surcharged sewers, and then in the game: a trench filling, cars floating and
// drowning their engines, wading.

#include "Cars.h"
#include "Player.h"
#include "Simulation.h"
#include "World.h"
#include "roads/RoadNetwork.h"
#include "weather/Floods.h"
#include "weather/LakeIce.h"
#include "Island.h"
#include "weather/StormDamage.h"
#include "weather/WeatherSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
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

void run(FloodField& f, const WeatherSystem& w, float seconds, glm::vec2 at = glm::vec2(0.0f))
{
    for (int i = 0; i < int(seconds * 60.0f); ++i)
        f.step(1.0f / 60.0f, w, at);
}

} // namespace

int main()
{
    WeatherSystem dry(3);
    dry.setRegime(Regime::Fair, true);

    std::printf("Water keeps, runs downhill and finds its level\n");
    {
        FloodField f;
        f.rainOverride = 0.0f;
        f.storageOverride = 40.0f; // keeps the grid awake
        f.spinUp = false;
        // A plaza sloping 2% toward a pit 1 m deep at (30, 0).
        f.ground = [](glm::vec2 p) {
            FloodGround g;
            g.kind = FloodBed::Paved;
            g.height = 0.5f + 0.02f * std::abs(p.x - 30.0f);
            if (glm::length(p - glm::vec2(30.0f, 0.0f)) < 8.0f)
                g.height = 0.0f;
            return g;
        };
        f.pour({0.0f, 0.0f}, 40.0f);
        const float v0 = f.volume();
        run(f, dry, 240.0f);
        check(std::abs(f.volume() - v0) < 0.01f * v0, "no water made or lost (paved, no drains)", f.volume() - v0);
        const float pit = f.depthAt({30.0f, 0.0f});
        const float uphill = f.depthAt({0.0f, 0.0f});
        check(pit > 0.15f && uphill < 0.01f, "it ran down the slope into the pit (m)", pit);
        check(std::abs(f.levelAt({27.0f, 0.0f}) - f.levelAt({33.0f, 3.0f})) < 0.01f, "the pond lies flat", f.levelAt({27.0f, 0.0f}) - f.levelAt({33.0f, 3.0f}));
    }

    std::printf("Kerbs\n");
    {
        // A street 14 m wide (|z| < 7) between sidewalks a kerb (18 cm) higher.
        const auto street = [](glm::vec2 p) {
            FloodGround g;
            const bool road = std::abs(p.y) < 7.0f;
            g.kind = road ? FloodBed::Street : FloodBed::Paved;
            g.height = road ? 0.0f : 0.18f;
            return g;
        };
        FloodField f;
        f.rainOverride = 0.0f;
        f.storageOverride = 54.0f; // the sewers full: drains take nothing, no fountains yet
        f.spinUp = false;
        f.ground = street;
        f.step(1.0f / 60.0f, dry, glm::vec2(0.0f));
        // Enough for ~10 cm across the street's width on the grid.
        const float len = FloodField::kN * FloodField::kCell;
        const auto along = [&](float metres) {
            for (float x = -len * 0.5f + 2.0f; x < len * 0.5f; x += 4.0f)
                f.pour({x, 0.0f}, 4.0f * 12.0f * metres);
        };
        along(0.10f);
        run(f, dry, 60.0f);
        const float inStreet = f.depthAt({60.0f, 2.0f});
        const float onWalk = f.depthAt({60.0f, 12.0f});
        check(inStreet > 0.05f && inStreet < 0.18f, "10 cm stays between the kerbs (m)", inStreet);
        check(onWalk < 0.002f, "the sidewalk stays dry", onWalk);
        along(0.22f);
        run(f, dry, 60.0f);
        check(f.depthAt({60.0f, 12.0f}) > 0.02f, "30 cm: over the kerb and across the sidewalks (m)", f.depthAt({60.0f, 12.0f}));
    }

    std::printf("A dam break\n");
    {
        // Ritter: the front of water let go from depth h0 over a dry flat runs at
        // up to 2 sqrt(g h0); friction slows a real front to well under that.
        FloodField f;
        f.rainOverride = 0.0f;
        f.storageOverride = 40.0f;
        f.spinUp = false;
        f.ground = [](glm::vec2 p) {
            FloodGround g;
            g.kind = FloodBed::Paved;
            g.height = 0.0f;
            return g;
        };
        f.step(1.0f / 60.0f, dry, glm::vec2(0.0f));
        // 1 m of water over x < -150 (the grid runs -192..192).
        for (float z = -190.0f; z < 190.0f; z += 2.0f)
            for (float x = -190.0f; x < -150.0f; x += 2.0f)
                f.pour({x + 1.0f, z + 1.0f}, 4.0f);
        run(f, dry, 10.0f);
        float front = -150.0f;
        for (float x = -150.0f; x < 190.0f; x += 2.0f)
            if (f.depthAt({x, 0.0f}) > 0.01f)
                front = x;
        const float speed = (front + 150.0f) / 10.0f;
        check(speed > 1.5f && speed < 2.0f * std::sqrt(9.81f * 1.0f) * 1.05f, "the front runs at a few m/s, under Ritter's 6.3 (m/s)", speed);
    }

    std::printf("Drains, pumps and sewers\n");
    {
        const auto street = [](glm::vec2 p) {
            FloodGround g;
            const bool road = std::abs(p.y) < 7.0f;
            g.kind = road ? FloodBed::Street : FloodBed::Paved;
            g.height = road ? 0.0f : 0.18f;
            return g;
        };
        FloodField a;
        a.ground = street;
        a.rainOverride = 40.0f;
        a.storageOverride = 0.0f;
        run(a, dry, 60.0f);
        check(a.depthAt({0.0f, 2.0f}) < 0.03f, "40 mm/h with the sewers empty: the drains keep up (m)", a.depthAt({0.0f, 2.0f}));
        FloodField b;
        b.ground = street;
        b.rainOverride = 40.0f;
        b.storageOverride = 60.0f;
        run(b, dry, 60.0f);
        check(b.depthAt({0.0f, 2.0f}) > 0.05f, "the same rain on full sewers: the street fills (m)", b.depthAt({0.0f, 2.0f}));
        FloodField c;
        c.ground = street;
        c.rainOverride = 5.0f;
        c.storageOverride = 78.0f;
        run(c, dry, 30.0f);
        check(!c.geysers().empty(), "surcharged sewers lift the manhole lids", double(c.geysers().size()));

        // A trench 7 m down with its own walls: the pumps hold it, a blackout doesn't.
        // (Embankments 20 m wide each side drain into it; past them a wall.)
        const auto trench = [](glm::vec2 p) {
            FloodGround g;
            const bool in = std::abs(p.y) < 12.0f;
            g.kind = in ? FloodBed::Trench : FloodBed::Paved;
            g.height = in ? -7.0f : std::abs(p.y) < 32.0f ? 0.18f : 5.0f;
            return g;
        };
        FloodField on, off;
        on.ground = off.ground = trench;
        on.rainOverride = off.rainOverride = 60.0f;
        on.storageOverride = off.storageOverride = 60.0f;
        off.pumpsPowered = [](glm::vec2) { return false; };
        on.spinUp = off.spinUp = false;
        run(on, dry, 300.0f);
        run(off, dry, 300.0f);
        std::printf("    trench with pumps %.3f m, without %.3f m\n", on.depthAt({0.0f, 0.0f}), off.depthAt({0.0f, 0.0f}));
        check(off.depthAt({0.0f, 0.0f}) > 2.5f * on.depthAt({0.0f, 0.0f}) + 0.03f, "with the power out the trench fills (m)", off.depthAt({0.0f, 0.0f}));
    }

    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);

    // A trench in Shy Town (the sunk expressway).
    glm::vec2 trench(0.0f);
    bool found = false;
    for (float r = 200.0f; r < 6000.0f && !found; r += 100.0f)
        for (float a = 0.0f; a < 6.283f && !found; a += 50.0f / r) {
            const glm::vec2 p = glm::vec2(700.0f, 600.0f) + r * glm::vec2(std::cos(a), std::sin(a));
            if (world->roads().dryBelowSea(p) && world->groundHeight(p) < -4.0f) {
                trench = p;
                found = true;
            }
        }
    check(found, "found the sunk expressway", double(trench.x));

    std::printf("A river backing up behind an ice jam (SD5)\n");
    {
        // A 20 m river at its usual level (0), banks rising gently from 0.5 m.
        // The jam raises the river 1.5 m: it runs out over the low banks, and
        // when the jam lets go the water drains back into the channel.
        float rise = 0.0f;
        FloodField f;
        f.rainOverride = 0.0f;
        f.storageOverride = 0.0f;
        f.spinUp = false;
        f.ground = [](glm::vec2 p) {
            FloodGround g;
            if (std::abs(p.x) < 10.0f) {
                g.kind = FloodBed::Lake;
                g.height = -2.0f;
                g.level = 0.0f;
            } else {
                g.kind = FloodBed::Ground;
                g.height = 0.5f + 0.02f * (std::abs(p.x) - 10.0f);
            }
            return g;
        };
        f.lakeRise = [&](glm::vec2) { return rise; };
        f.lakeRiseNear = [&](glm::vec2, float) { return rise; };
        run(f, dry, 5.0f);
        check(!f.active() || f.depthAt({20.0f, 0.0f}) < 0.01f, "the river in its banks: the fields dry", f.active() ? f.depthAt({20.0f, 0.0f}) : 0.0f);
        rise = 1.5f;
        run(f, dry, 240.0f);
        const float near = f.depthAt({20.0f, 0.0f}), far = f.depthAt({40.0f, 0.0f}), beyond = f.depthAt({60.0f, 0.0f});
        check(near > 0.6f && near < 0.85f, "jammed: the river over its banks, ~0.8 m deep 10 m out (m)", near);
        check(far > 0.25f && far < near, "shallower further out (m)", far);
        check(beyond < 0.01f, "and the water stops where the ground rises above it (m)", beyond);
        rise = 0.0f;
        run(f, dry, 600.0f);
        check(f.depthAt({20.0f, 0.0f}) < 0.1f, "the jam lets go: the water drains back into the river (m)", f.depthAt({20.0f, 0.0f}));
    }

    std::printf("In the game\n");
    if (found) {
        Simulation::deterministic = true;
        Simulation sim(world);
        sim.trafficEnabled = false;
        sim.pedestriansEnabled = false;
        sim.weather().setRegime(Regime::Fair, true);
        SimInput idle;
        sim.dropPlayerAt(trench.x + 40.0f, trench.y, 0.0f);
        for (int i = 0; i < 60; ++i)
            sim.update(idle, Simulation::kStep);
        FloodField& F = sim.floods();
        F.rainOverride = 110.0f;
        F.storageOverride = 110.0f; // a hundred-year storm: the sewers long since overwhelmed
        F.pumpsPowered = [](glm::vec2) { return false; };
        for (int i = 0; i < 60 * 120; ++i)
            sim.update(idle, Simulation::kStep);
        glm::vec2 at;
        const float deepest = F.deepest(&at);
        std::printf("    trench at %.0f %.0f; deepest %.2f m at %.0f %.0f; street by the player %.3f m\n", trench.x, trench.y, deepest, at.x, at.y,
                    F.depthAt({sim.player().feet().x, sim.player().feet().z}));
        check(F.active(), "the flood grid is up in a downpour on full sewers", 1.0);
        check(deepest > 0.5f, "a hundred-year storm with the pumps dead: water deep in the trench (m)", deepest);
        check(F.depthAt({sim.player().feet().x, sim.player().feet().z}) < 0.25f, "up on the street it's ankle deep at most (m)",
              F.depthAt({sim.player().feet().x, sim.player().feet().z}));

        // Deeper still (the storm goes on): a car in it floats, its engine drowns.
        for (int k = 0; k < 40 && F.depthAt(at) < 1.5f; ++k) {
            F.pour(at, 400.0f);
            for (int i = 0; i < 60; ++i)
                sim.update(idle, Simulation::kStep);
        }
        std::printf("    topped up to %.2f m\n", F.depthAt(at));
        if (std::getenv("FLOOD_DEBUG")) {
            int kinds[6] = {};
            for (int z = 0; z < FloodField::kN; ++z)
                for (int x = 0; x < FloodField::kN; ++x)
                    ++kinds[int(F.kind(x, z))];
            std::printf("    kinds street %d paved %d ground %d trench %d lake %d unknown %d\n", kinds[0], kinds[1], kinds[2], kinds[3], kinds[4], kinds[5]);
            for (int k = 0; k < 6; ++k) {
                std::printf("    t %d vol %.0f depth %.2f rain %.0f drain %.2f\n", k, F.volume(), F.depthAt(at), F.rainUsed(), F.drainFree());
                for (int i = 0; i < 60; ++i)
                    sim.update(idle, Simulation::kStep);
            }
        }
        if (F.depthAt(at) > 1.2f) {
            const glm::vec3 spot(at.x, F.levelAt(at) - F.depthAt(at) + 0.6f, at.y);
            Car* car = sim.cars().spawn(0, 0x808080u, spot, 0.0f);
            check(car != nullptr, "a car dropped in the flooded trench", 1.0);
            if (car) {
                sim.putPlayerInCar(*car);
                int afloat = 0, steps = 0;
                for (int i = 0; i < 60 * 20; ++i) {
                    if (i % 30 == 0 && F.depthAt(at) < 1.6f)
                        F.pour(at, 150.0f); // the storm goes on
                    sim.update(idle, Simulation::kStep);
                    if (i > 60 * 3) {
                        ++steps;
                        bool any = false;
                        for (const auto& w : car->wheels)
                            any = any || w.onGround;
                        afloat += any ? 0 : 1;
                    }
                }
                std::printf("    water %.2f m; wheels off the bed %.0f%% of the time\n", F.depthAt(at), 100.0 * afloat / std::max(steps, 1));
                check(afloat > steps / 2, "in 1.5 m of water it floats (wheels off the bed)", double(afloat) / std::max(steps, 1));
                check(sim.carFlooded(car->id) > 0.03f, "water coming into the cabin", sim.carFlooded(car->id));
                // As it fills it settles, until the water reaches the engine's air intake.
                int t = 0;
                for (; t < 60 * 240 && car->vehicle->enginePower() > 0.0f; ++t) {
                    if (t % 30 == 0 && F.depthAt(at) < 1.6f)
                        F.pour(at, 150.0f);
                    sim.update(idle, Simulation::kStep);
                    if (std::getenv("FLOOD_CAR") && t % 600 == 0) {
                        const glm::vec3 cp = car->current.position;
                        glm::vec3 lo(1e9f), hi(-1e9f);
                        for (const glm::vec3& h : car->vehicle->settings().hullPoints)
                            lo = glm::min(lo, h), hi = glm::max(hi, h);
                        std::printf("      hull y %.2f..%.2f z %.2f..%.2f cabin %.2f\n", lo.y, hi.y, lo.z, hi.z, sim.carFlooded(car->id));
                        std::printf("      car %.0f %.0f y %.2f water %.2f level %.2f driven %d\n", cp.x, cp.z, cp.y, F.depthAt({cp.x, cp.z}), F.levelAt({cp.x, cp.z}), int(car->driven));
                    }
                }
                std::printf("    engine drowned after %.0f s more, cabin %.0f%% full\n", t / 60.0, 100.0 * sim.carFlooded(car->id));
                check(car->vehicle->enginePower() == 0.0f, "settling as it fills, its running engine drowns", car->vehicle->enginePower());
            }
        }
    }

    std::printf("After the storm\n");
    if (found) {
        Simulation::deterministic = true;
        Simulation sim(world);
        sim.trafficEnabled = false;
        sim.pedestriansEnabled = false;
        sim.weather().setRegime(Regime::Fair, true);
        SimInput idle;
        sim.dropPlayerAt(trench.x + 40.0f, trench.y, 0.0f);
        for (int i = 0; i < 60; ++i)
            sim.update(idle, Simulation::kStep);
        FloodField& F = sim.floods();
        F.rainOverride = 60.0f;
        F.storageOverride = 110.0f; // surcharged: lids fly
        F.pumpsPowered = [](glm::vec2) { return false; };
        for (int i = 0; i < 60 * 20; ++i)
            sim.update(idle, Simulation::kStep);
        // The rain stops; the sewers slowly get their breath back.
        F.rainOverride = 0.0f;
        F.storageOverride = 45.0f;
        for (int i = 0; i < 60 * 6; ++i)
            sim.update(idle, Simulation::kStep);
        int lids = 0, water = 0;
        uint32_t pumpJob = 0, lidJob = 0;
        for (const auto& m : sim.stormDamage().messes())
            (m.kind == StormDamage::Mess::Kind::ManholeOpen ? lids : water)++;
        for (const StormJob& j : sim.stormDamage().jobs()) {
            if (j.kind == StormJob::Kind::PumpOut)
                pumpJob = j.id;
            if (j.kind == StormJob::Kind::Manhole)
                lidJob = j.id;
        }
        check(F.geysers().empty(), "the sewers stop surging", double(F.geysers().size()));
        check(lids > 0 && lidJob != 0, "lids lie off their manholes: a sewer crew is wanted", double(lids));
        check(water > 0 && pumpJob != 0, "water standing in the trench: a pump crew is wanted", double(water));
        if (pumpJob) {
            glm::vec3 at(0.0f);
            for (const StormJob& j : sim.stormDamage().jobs())
                if (j.id == pumpJob)
                    at = j.at;
            const float before = F.depthAt({at.x, at.z});
            sim.stormDamage().setCrewed(pumpJob, true);
            for (int i = 0; i < 60 * 60; ++i)
                sim.update(idle, Simulation::kStep);
            const float after = F.depthAt({at.x, at.z});
            std::printf("    pumped a minute: %.2f -> %.2f m\n", before, after);
            check(after < before - 0.05f, "the crew's pumps take the water down", before - after);
            check(sim.stormDamage().finishJob(pumpJob), "they finish", 1.0);
        }
        if (lidJob) {
            const size_t before = sim.stormDamage().messes().size();
            check(sim.stormDamage().finishJob(lidJob) && sim.stormDamage().messes().size() < before, "the sewer crew puts the lid back", 1.0);
        }
        std::ostringstream saved;
        sim.stormDamage().save(saved);
        StormDamage again(world);
        std::istringstream in(saved.str());
        for (std::string line; std::getline(in, line);)
            again.loadLine(line);
        check(again.messes().size() == sim.stormDamage().messes().size(), "what's left is saved and loaded", double(again.messes().size()));
    }

    std::printf("An ice jam backs a river up over its banks (SD5)\n");
    {
        Simulation::deterministic = true;
        Simulation sim(world);
        sim.trafficEnabled = false;
        sim.pedestriansEnabled = false;
        sim.weather().setRegime(Regime::Fair, true);
        SimInput idle;
        sim.lakeIce().force(0.3f); // the lake still frozen: the spring run jams against it
        const std::vector<glm::vec2> toes = sim.lakeIce().breakUp(0.6f);
        check(!toes.empty(), "the spring run jams at a river mouth", double(toes.size()));
        // For each jam (toes a few hundred metres apart), the most backed-up point of
        // the river itself above it.
        struct Reach {
            glm::vec2 at;
            float rise;
        };
        std::vector<Reach> reaches;
        for (const glm::vec2 t : toes) {
            bool seen = false;
            for (const Reach& r : reaches)
                seen = seen || glm::length(r.at - t) < 600.0f;
            if (seen)
                continue;
            Reach best{t, 0.0f};
            for (float dz = -300.0f; dz <= 300.0f; dz += 8.0f)
                for (float dx = -300.0f; dx <= 300.0f; dx += 8.0f) {
                    const glm::vec2 p = t + glm::vec2(dx, dz);
                    const float r = sim.lakeIce().jamRise(p);
                    const RiverInfo river = world->island().river(p);
                    if (r > best.rise && river.distance < river.halfWidth)
                        best = {p, r};
                }
            if (best.rise > 0.3f)
                reaches.push_back(best);
        }
        std::sort(reaches.begin(), reaches.end(), [](const Reach& a, const Reach& b) { return a.rise > b.rise; });
        std::printf("    %zu jams, %zu reaches backed up; the highest stands %.2f m up at %.0f %.0f\n", toes.size(), reaches.size(),
                    reaches.empty() ? 0.0f : reaches[0].rise, reaches.empty() ? 0.0f : reaches[0].at.x, reaches.empty() ? 0.0f : reaches[0].at.y);
        check(!reaches.empty(), "the river backs up behind the jam", double(reaches.size()));
        // Stand by each in turn: the flood grid wakes with the river up, and where the
        // banks are low the river runs out over them (high banks keep it in).
        int woke = 0, spilled = 0, flowed = 0;
        glm::vec2 wet(0.0f);
        for (size_t k = 0; k < reaches.size() && k < 6; ++k) {
            sim.dropPlayerAt(reaches[k].at.x, reaches[k].at.y, 0.0f);
            for (int i = 0; i < 60 * (k == 0 ? 90 : 20); ++i)
                sim.update(idle, Simulation::kStep);
            FloodField& F = sim.floods(); // (made on the first step)
            int flooded = 0;
            if (F.active())
                for (int z = 0; z < FloodField::kN; ++z)
                    for (int x = 0; x < FloodField::kN; ++x)
                        flooded += F.kind(x, z) != FloodBed::Lake && F.depth(x, z) > 0.05f;
            if (k == 0)
                flowed = flooded;
            const int laid = F.settleRise();
            std::printf("    at %.0f %.0f: grid %s, river up %.2f m, %d bank cells wet by the flow, %d more laid out at its level\n",
                        reaches[k].at.x, reaches[k].at.y, F.active() ? "up" : "down", F.maxRise(), flooded, laid);
            woke += F.active() && F.maxRise() > 0.3f;
            if (flooded + laid > 20 && spilled == 0) {
                spilled = flooded + laid;
                wet = reaches[k].at;
            }
        }
        check(woke > 0, "the flood grid wakes where the river is up", double(woke));
        std::printf("    (by the flow alone in a minute and a half at the first: %d cells)\n", flowed);
        check(spilled > 20, "and the river spills out over its low banks (cells under water)", double(spilled));
        if (spilled > 0)
            std::printf("    spilling at %.0f %.0f\n", wet.x, wet.y);
        // Downtown the river runs between walls: the same jam only lifts it a little.
        const FloodField& F = sim.floods();
        const float city = F.lakeRise ? F.lakeRise({1500.0f, -800.0f}) : -1.0f;
        std::printf("    the jam at the harbour mouth lifts the walled city river %.2f m (%.2f m unwalled)\n", city,
                    sim.lakeIce().jamRise({1500.0f, -800.0f}));
        check(city >= 0.0f && city < 0.4f, "the walled city river stays in its banks (m)", city);
        // The jam lets go: the river falls back and the grid drains.
        sim.lakeIce().holdFreshet = -1.0f;
    }

    std::printf("\n%s (%d failures)\n", g_failures == 0 ? "All flood checks passed" : "FLOOD CHECKS FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
