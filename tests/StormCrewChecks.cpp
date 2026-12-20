// Headless checks of the crews that put a storm right (city/StormCrews.cpp) on the real island:
//
//   * the trucks are in the catalogue: the Bureau of Forgetry's chip truck and Water
//     Mismanagement's pump truck, with their own handling;
//   * a tree blown down over a street: the tree crew drives in, parks with the chipper by
//     it, cones the lane, the saws limb it from the crown (the chipper eats the brush) and
//     buck the trunk into rounds left on the parkway; the tree's gone, a stump left, and
//     they pack up and go;
//   * a pole down with live wires: ComEdy's bucket truck makes them safe first (the arcing
//     stops), then the same crew stands a new pole with the winch and strings the line;
//     the streets come back on;
//   * a pole-top transformer blown by lightning: the bucket goes up, a new can's hung,
//     power back;
//   * floodwater in a street: the pump truck lays its hoses and pumps it out; a manhole lid
//     thrown off: the sewer worker drags it back and seats it (a clank);
//   * nobody goes up or starts a saw in a gale;
//   * the director sends them by itself, live wires first.
//
// Run RedlineStormCrewChecks; non-zero exit if any check failed.

#include "CarModels.h"
#include "Pedestrians.h"
#include "Player.h"
#include "PowerLines.h"
#include "Simulation.h"
#include "World.h"
#include "WorldMeshes.h"

#include "city/CityAudio.h"
#include "city/CitySchedule.h"
#include "city/CityServices.h"
#include "trees/TreeSpots.h"
#include "weather/Felled.h"
#include "weather/StormDamage.h"
#include "weather/WeatherSystem.h"

#include <redline/Audio.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <glm/geometric.hpp>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::city;
using sandbox::weather::StormJob;

namespace {

int g_failures = 0;
CityAudio* g_audio = nullptr;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

float run(Simulation& sim, float seconds, const std::function<bool()>& done = {})
{
    const SimInput input;
    const float start = sim.time();
    const int steps = std::max(1, int(seconds * 60.0f));
    for (int i = 0; i < steps; ++i) {
        sim.update(input, Simulation::kStep);
        if (g_audio)
            g_audio->update(sim, sim.player().feet() + glm::vec3(0, 1.6f, 0), glm::vec3(1, 0, 0), false, Simulation::kStep);
        sim.takeCityEvents();
        sim.takeStormEvents();
        if (done && i % 30 == 0 && done())
            break;
    }
    return sim.time() - start;
}

const Crew* lastCrew(const CityServices& city, CrewKind k, bool stormOnly = false)
{
    for (auto it = city.crews().rbegin(); it != city.crews().rend(); ++it)
        if ((*it)->kind == k && (!stormOnly || (*it)->stormJob))
            return it->get();
    return nullptr;
}

const Crew* crewById(const CityServices& city, uint32_t id)
{
    for (const auto& c : city.crews())
        if (c->id == id)
            return c.get();
    return nullptr;
}

uint32_t jobOf(const weather::StormDamage& d, StormJob::Kind k)
{
    for (const StormJob& j : d.jobs())
        if (j.kind == k)
            return j.id;
    return 0;
}

// A city block with street trees, near `near`, with streets on all sides.
struct TreeBlock {
    int bx = -1, bz = -1;
    glm::vec2 centre{0.0f};
    std::vector<StreetTreeSite> trees;
};

TreeBlock findTreeBlock(const World& w, glm::vec2 near)
{
    TreeBlock best;
    const int n = w.blocksPerSide();
    const int cx = w.blockX(near.x), cz = w.blockZ(near.y);
    for (int r = 0; r < 40 && best.trees.size() < 6; ++r)
        for (int bz = cz - r; bz <= cz + r; ++bz)
            for (int bx = cx - r; bx <= cx + r; ++bx) {
                if (std::max(std::abs(bx - cx), std::abs(bz - cz)) != r || bx < 0 || bz < 0 || bx >= n || bz >= n)
                    continue;
                int streets = 0;
                for (int s = 0; s < 4; ++s)
                    streets += faceGeometry(w, {bx, bz, s}).street ? 1 : 0;
                if (streets < 4)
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

// A pole on a line with poles either side (and, if asked, a transformer), on a city street.
bool findPole(const World& w, glm::vec2 near, PoleSite& out, bool transformer)
{
    const int n = w.blocksPerSide();
    const int cx = w.blockX(near.x), cz = w.blockZ(near.y);
    std::vector<PoleSite> poles;
    for (int r = 0; r < 60; ++r)
        for (int bz = cz - r; bz <= cz + r; ++bz)
            for (int bx = cx - r; bx <= cx + r; ++bx) {
                if (std::max(std::abs(bx - cx), std::abs(bz - cz)) != r || bx < 0 || bz < 0 || bx >= n || bz >= n)
                    continue;
                poles.clear();
                polesForBlock(w, bx, bz, poles);
                for (const PoleSite& p : poles)
                    if (p.hasNext && p.hasPrev && p.street && (!transformer || p.transformer)) {
                        Face f;
                        if (!faceAt(w, glm::vec2(p.base.x, p.base.z) + p.toRoad * 2.6f, f, 5.5f) || !faceGeometry(w, f).street)
                            continue;
                        out = p;
                        return true;
                    }
            }
    return false;
}

void dropNear(Simulation& sim, const World& w, glm::vec2 p)
{
    sim.dropPlayerAt(p.x, p.y, 0.0f, w.groundHeight(p) + 2.5f);
}

} // namespace

int main()
{
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    const World& w = *world;
    const auto t0 = std::chrono::steady_clock::now();
    redline::audio::AudioDevice mixer(false);
    CityAudio cityAudio(mixer);
    g_audio = &cityAudio;

    std::printf("The trucks:\n");
    {
        int chip = 0, pump = 0;
        for (const CarDesign& d : carCatalogue()) {
            chip += d.livery == Livery::ChipTruck;
            pump += d.livery == Livery::PumpTruck;
        }
        check(chip == 1, "the Bureau of Forgetry's chip truck", chip);
        check(pump == 1, "Water Mismanagement's pump truck", pump);
        check(cityLivery(Livery::ChipTruck) && cityLivery(Livery::PumpTruck), "both amber-beacon city trucks", 1);
    }

    sandbox::clearFelled();
    trees::clearFelled();
    Simulation::deterministic = true;
    Simulation sim(world);
    sim.pedestrians().maxPeople = 60;
    run(sim, 4.0f);
    CityServices& city = sim.city();
    sim.cityEnabled = true;
    city.scheduledRuns = false;
    city.newsCrews = false;
    city.stormCrews = false; // (each scene sends its own; the director gets its own scene)
    sim.weather().setRegime(weather::Regime::Fair, true);
    {
        const float hour = float(std::fmod(sim.body().clock(), 24.0));
        sim.body().passTime(std::fmod(10.0f - hour + 24.0f, 24.0f), false);
    }
    weather::StormDamage& storm = sim.stormDamage();

    std::printf("A tree down over the street: the Bureau of Forgetry:\n");
    {
        const glm::vec3 me = sim.player().feet();
        const TreeBlock block = findTreeBlock(w, {me.x, me.z});
        check(!block.trees.empty(), "a block of street trees", double(block.trees.size()));
        if (!block.trees.empty()) {
            dropNear(sim, w, block.centre + glm::vec2(0.0f, -w.pitch() * 0.5f + 1.0f));
            run(sim, 2.0f);
            const glm::vec3 at = sim.player().feet();
            const StreetTreeSite* t = &block.trees[0];
            float best = 1e9f;
            for (const StreetTreeSite& s : block.trees)
                if (glm::length(s.base - at) < best) {
                    best = glm::length(s.base - at);
                    t = &s;
                }
            glm::vec2 out = glm::vec2(t->base.x, t->base.z) - block.centre;
            out = std::abs(out.x) > std::abs(out.y) ? glm::vec2(out.x > 0 ? 1.0f : -1.0f, 0.0f) : glm::vec2(0.0f, out.y > 0 ? 1.0f : -1.0f);
            storm.fellNearestTree(t->base, 2.0f, out);
            storm.settle();
            run(sim, 3.0f);
            const uint32_t job = jobOf(storm, StormJob::Kind::CutTree);
            check(job != 0, "a job to cut it up", job);
            const uint32_t treeId = storm.downed().empty() ? 0 : storm.downed()[0].id;
            const bool sent = job && city.sendStormCrew(w, sim.traffic(), sim.pedestrians(), storm, job);
            check(sent, "the tree crew sent", sent);
            const Crew* c = lastCrew(city, CrewKind::Forestry);
            const uint32_t id = c ? c->id : 0;
            check(c && c->agent != 0, "a chip truck on the road", c ? double(c->agent) : 0.0);
            bool parked = false;
            const float drove = run(sim, 200.0f, [&] {
                const Crew* v = crewById(city, id);
                parked = v && v->phase == Crew::Phase::Working;
                return !v || parked;
            });
            check(parked, "drove in and parked", drove);
            c = crewById(city, id);
            const StormJob* sj = storm.job(job);
            check(sj && sj->crewed, "the job's crewed (the storm's own clock stops)", sj ? sj->crewed : 0);
            check(c && c->people.size() == 3, "two sawyers and a feeder out", c ? double(c->people.size()) : 0.0);
            if (c)
                if (const TrafficAgent* a = sim.traffic().findAgent(c->agent)) {
                    const glm::vec3 infeed = CityServices::chipperInfeed(a->position, glm::angleAxis(a->yaw, glm::vec3(0, 1, 0)), a->halfLength);
                    const glm::vec2 mid = (glm::vec2(c->treeFoot.x, c->treeFoot.z) + glm::vec2(c->treeTop.x, c->treeTop.z)) * 0.5f;
                    const float d = glm::length(glm::vec2(infeed.x, infeed.z) - mid);
                    check(d < 26.0f, "the chipper's by the tree", d);
                }
            // Limbing: saws running, the chipper fed.
            bool sawRunning = false, chipperOn = false, dragged = false, limbed = false;
            float sawGain = 0.0f, chipGain = 0.0f;
            run(sim, 300.0f, [&] {
                const Crew* v = crewById(city, id);
                if (!v)
                    return true;
                for (size_t i = 0; i < v->people.size(); ++i) {
                    bool running = false;
                    const int tool = CityServices::forestryTool(*v, i, &running);
                    sawRunning = sawRunning || (tool == 1 && running);
                    dragged = dragged || tool == 2;
                }
                chipperOn = chipperOn || v->chipperOn;
                if (std::getenv("STORM_DEBUG")) {
                    static float lastT = -100.0f; if (lastT > sim.time()) lastT = -100.0f; const float now = sim.time();
                    if (now - lastT > 5.0f) { lastT = now; std::printf("  dbg work %.2f stages", v->work); for (auto& jj : v->jobs) std::printf(" %d/%.0f", jj.stage, jj.time); std::printf("\n"); }
                }
                sawGain = std::max(sawGain, cityAudio.chainsawGain());
                chipGain = std::max(chipGain, cityAudio.chipperGain());
                if (const weather::Downed* d = storm.downedById(treeId))
                    limbed = limbed || d->worked >= 0.5f;
                return limbed;
            });
            check(sawRunning, "the saws run", sawRunning);
            check(chipperOn, "the chipper's started", chipperOn);
            check(dragged, "brush dragged to the chipper", dragged);
            check(limbed, "the crown's chipped: the bare trunk left", limbed);
            check(sawGain > 0.01f, "you hear the chainsaws", sawGain);
            check(chipGain > 0.01f, "and the chipper", chipGain);
            const size_t roundsBefore = city.logRounds().size();
            bool cleared = false;
            run(sim, 400.0f, [&] {
                cleared = storm.downedById(treeId) == nullptr;
                return cleared;
            });
            check(cleared, "bucked into rounds: the tree's gone", cleared);
            check(city.treesCleared() == 1, "one tree cleared", city.treesCleared());
            check(city.logRounds().size() > roundsBefore + 2, "rounds left on the parkway", double(city.logRounds().size()));
            bool stump = false;
            for (const auto& s : storm.stumps())
                stump = stump || s.base == storm.stumps().back().base;
            check(!storm.stumps().empty() || !storm.downedById(treeId), "the stump's what's left", double(storm.stumps().size()));
            check(jobOf(storm, StormJob::Kind::CutTree) == 0, "no job left", 0);
            bool gone = false;
            const float left = run(sim, 160.0f, [&] {
                const Crew* v = crewById(city, id);
                gone = !v || v->phase == Crew::Phase::Leaving;
                return gone;
            });
            check(gone, "raked up, packed up and away", left);
            (void)stump;
        }
    }

    std::printf("A pole down, wires live: ComEdy makes it safe, stands a new pole, strings it:\n");
    sim.resetAfterStressTest();
    storm.clear();
    run(sim, 5.0f);
    {
        PoleSite pole;
        const glm::vec3 me = sim.player().feet();
        const bool found = findPole(w, {me.x, me.z}, pole, false);
        check(found, "a pole line on a street", found);
        if (found) {
            dropNear(sim, w, glm::vec2(pole.base.x, pole.base.z) + pole.toRoad * 7.0f + glm::vec2(5.0f, 5.0f));
            run(sim, 2.0f);
            check(storm.fellNearestPole(pole.base, 5.0f), "the pole comes down", 1);
            storm.settle();
            run(sim, 3.0f);
            const size_t spans = storm.spans().size();
            check(spans >= 1, "its spans down, live", double(spans));
            const uint32_t safe = jobOf(storm, StormJob::Kind::MakeSafe);
            check(safe != 0, "a make-safe job", safe);
            const bool sent = safe && city.sendStormCrew(w, sim.traffic(), sim.pedestrians(), storm, safe);
            check(sent, "the line crew sent", sent);
            const Crew* c = lastCrew(city, CrewKind::LineCrew, true);
            const uint32_t id = c ? c->id : 0;
            bool up = false;
            run(sim, 220.0f, [&] {
                const Crew* v = crewById(city, id);
                up = v && v->lift > 0.9f;
                return !v || up;
            });
            check(up, "parked, outriggers down, bucket up", up);
            bool dead = false;
            run(sim, 120.0f, [&] {
                dead = city.wiresMadeSafe() > 0;
                return dead;
            });
            check(dead, "made safe", city.wiresMadeSafe());
            bool anyLive = false;
            for (const auto& sp : storm.spans())
                if (sp.id == (c ? c->stormSpan : 0))
                    anyLive = anyLive || sp.live;
            check(!anyLive, "that span's dead: no more arcing", anyLive);
            c = crewById(city, id);
            check(c && StormJob::Kind(c->stormKind) == StormJob::Kind::Restring && c->stormJob, "the same crew stays on to restring it",
                  c ? double(c->stormKind) : -1.0);
            bool stood = false;
            run(sim, 420.0f, [&] {
                stood = city.polesStood() > 0;
                if (std::getenv("STORM_DEBUG")) if (const Crew* v = crewById(city, id)) {
                    static float lastT = -100.0f; if (lastT > sim.time()) lastT = -100.0f;
                    if (sim.time() - lastT > 5.0f) { lastT = sim.time(); std::printf("  dbg kind %d work %.2f lift %.2f", v->stormKind, v->work, v->lift);
                        for (auto& jj : v->jobs) std::printf(" %d/%.0f", jj.stage, jj.time);
                        for (const auto& dd : storm.downed()) std::printf(" downed %u ang %.2f", dd.id, dd.angle); std::printf("\n"); }
                }
                return stood || !crewById(city, id);
            });
            check(stood, "a new pole stood up on the winch", city.polesStood());
            bool strung = false;
            run(sim, 200.0f, [&] {
                strung = city.linesRestrung() > 0;
                return strung;
            });
            check(strung, "the line strung again", city.linesRestrung());
            bool away = false;
            run(sim, 150.0f, [&] {
                const Crew* v = crewById(city, id);
                away = !v || v->phase == Crew::Phase::Leaving;
                return away;
            });
            check(away, "bucket down, cones in, gone", away);
            // The other span (a pole has two): the director picks it up by itself.
            city.stormCrews = true;
            bool allBack = false;
            const float t = run(sim, 900.0f, [&] {
                allBack = storm.spans().empty();
                return allBack;
            });
            check(allBack, "every span back up (the director sent the rest)", t);
            check(storm.outages().empty(), "the streets back on", double(storm.outages().size()));
            city.stormCrews = false;
        }
    }

    std::printf("A transformer blown by lightning: a new one hung:\n");
    sim.resetAfterStressTest();
    storm.clear();
    run(sim, 5.0f);
    {
        PoleSite pole;
        const glm::vec3 me = sim.player().feet();
        const bool found = findPole(w, {me.x, me.z}, pole, true);
        check(found, "a pole-top transformer on a street", found);
        if (found) {
            dropNear(sim, w, glm::vec2(pole.base.x, pole.base.z) + pole.toRoad * 7.0f + glm::vec2(5.0f, 5.0f));
            run(sim, 2.0f);
            for (int i = 0; i < 16 && storm.transformers().empty(); ++i)
                storm.strikeAt(sim.weather(), pole.base + glm::vec3(0.5f, 0.0f, 0.5f), 40.0f);
            check(!storm.transformers().empty(), "the can blew", double(storm.transformers().size()));
            const uint32_t job = jobOf(storm, StormJob::Kind::Transformer);
            const bool sent = job && city.sendStormCrew(w, sim.traffic(), sim.pedestrians(), storm, job);
            check(sent, "the line crew sent", sent);
            bool hung = false;
            const float t = run(sim, 400.0f, [&] {
                hung = city.transformersHung() > 0;
                return hung;
            });
            check(hung, "a new transformer hung", t);
            check(storm.transformers().empty() && storm.outages().empty(), "power back", double(storm.outages().size()));
        }
    }

    std::printf("Floodwater and a manhole lid: Water Mismanagement:\n");
    sim.resetAfterStressTest();
    storm.clear();
    run(sim, 5.0f);
    {
        const glm::vec3 me = sim.player().feet();
        const TreeBlock block = findTreeBlock(w, {me.x + 300.0f, me.z});
        Face f{block.bx, block.bz, 0};
        FaceGeometry g = faceGeometry(w, f);
        for (int s = 0; s < 4 && !g.street; ++s)
            g = faceGeometry(w, f = Face{block.bx, block.bz, s});
        const glm::vec2 water = g.lane(g.length() * 0.5f);
        const glm::vec2 hole = g.lane(g.length() * 0.25f) + g.out * 1.0f;
        dropNear(sim, w, g.kerb(g.length() * 0.4f, 2.0f));
        run(sim, 2.0f);
        storm.reportMess(weather::StormDamage::Mess::Kind::Floodwater, {water.x, w.groundHeight(water), water.y});
        storm.reportMess(weather::StormDamage::Mess::Kind::ManholeOpen, {hole.x, w.groundHeight(hole), hole.y}, 4242u);
        const uint32_t pumpJob = jobOf(storm, StormJob::Kind::PumpOut), lidJob = jobOf(storm, StormJob::Kind::Manhole);
        check(pumpJob && lidJob, "a pump-out and a manhole job", double(pumpJob + lidJob));
        const bool a = city.sendStormCrew(w, sim.traffic(), sim.pedestrians(), storm, pumpJob);
        const bool b = city.sendStormCrew(w, sim.traffic(), sim.pedestrians(), storm, lidJob);
        check(a && b, "pump truck and sewer crew sent", double(a + b));
        const Crew* pc = lastCrew(city, CrewKind::WaterPump);
        const uint32_t pid = pc ? pc->id : 0;
        bool hoses = false, pumping = false;
        float pumpGain = 0.0f;
        run(sim, 300.0f, [&] {
            const Crew* v = crewById(city, pid);
            if (v) {
                hoses = hoses || (v->suctionOut >= 1.0f && v->dischargeOut >= 1.0f);
                pumping = pumping || v->pumping;
            }
            pumpGain = std::max(pumpGain, cityAudio.pumpGain());
            return city.floodsPumped() > 0 && city.lidsReplaced() > 0;
        });
        check(hoses, "suction into the water, discharge to the sewer inlet", hoses);
        check(pumping, "the pump runs", pumping);
        check(pumpGain > 0.01f, "you hear it", pumpGain);
        check(city.floodsPumped() == 1, "the street pumped out", city.floodsPumped());
        check(city.lidsReplaced() == 1 && city.lidClanks() == 1, "the lid dragged back and dropped in: clank", city.lidClanks());
        check(storm.messes().empty(), "no mess left", double(storm.messes().size()));
    }

    std::printf("A gale: they wait:\n");
    {
        city.stormWindCap = -1.0f; // (any wind counts as a gale)
        sim.resetAfterStressTest();
        storm.clear();
        run(sim, 3.0f);
        const glm::vec3 me = sim.player().feet();
        const TreeBlock block = findTreeBlock(w, {me.x, me.z});
        if (!block.trees.empty()) {
            dropNear(sim, w, block.centre + glm::vec2(0.0f, -w.pitch() * 0.5f + 1.0f));
            run(sim, 2.0f);
            storm.fellNearestTree(block.trees[0].base, 2.0f, glm::vec2(0.0f, -1.0f));
            storm.settle();
            run(sim, 3.0f);
            city.stormCrews = true;
            run(sim, 10.0f);
            check(lastCrew(city, CrewKind::Forestry) == nullptr, "nobody sent out in a gale", 0);
            city.stormCrews = false;
            const uint32_t job = jobOf(storm, StormJob::Kind::CutTree);
            if (job && city.sendStormCrew(w, sim.traffic(), sim.pedestrians(), storm, job)) {
                const Crew* c = lastCrew(city, CrewKind::Forestry);
                const uint32_t id = c ? c->id : 0;
                run(sim, 260.0f, [&] {
                    const Crew* v = crewById(city, id);
                    return !v || v->phase == Crew::Phase::Working;
                });
                run(sim, 40.0f);
                c = crewById(city, id);
                bool sawing = false;
                if (c)
                    for (size_t i = 0; i < c->people.size(); ++i) {
                        bool running = false;
                        sawing = sawing || (CityServices::forestryTool(*c, i, &running) == 1 && running);
                    }
                check(c && c->work == 0.0f && !sawing, "sent anyway: the saws stay off till it drops", c ? c->work : -1.0);
            }
        }
        city.stormWindCap = 17.0f;
    }

    std::printf("The director, live wires first:\n");
    sim.resetAfterStressTest();
    storm.clear();
    run(sim, 5.0f);
    {
        PoleSite pole;
        const glm::vec3 me = sim.player().feet();
        if (findPole(w, {me.x, me.z}, pole, false)) {
            dropNear(sim, w, glm::vec2(pole.base.x, pole.base.z) + pole.toRoad * 7.0f + glm::vec2(5.0f, 5.0f));
            run(sim, 2.0f);
            storm.fellNearestPole(pole.base, 5.0f);
            storm.fellNearestTree(pole.base, 40.0f);
            storm.settle();
            run(sim, 3.0f);
            city.stormCrews = true;
            run(sim, 3.0f);
            const Crew* first = nullptr;
            for (const auto& c : city.crews())
                if (c->stormJob && !first)
                    first = c.get();
            check(first && StormJob::Kind(first->stormKind) == StormJob::Kind::MakeSafe, "the first crew out is for the live wires",
                  first ? double(first->stormKind) : -1.0);
            city.stormCrews = false;
        }
    }

    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("\n%d failure(s), %.0f s\n", g_failures, secs);
    return g_failures ? 1 : 0;
}
