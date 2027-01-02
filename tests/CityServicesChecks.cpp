// Headless checks of Shy Town's city services on the real island (no window).
//
//   * the calendar: day 1 is a Monday, garbage day is a weekday for every block,
//     pickups between 5:30 AM and 2 PM, sweeping only on weekdays, about one
//     parked car in seven left by a scofflaw;
//   * block faces: the kerb lane sits beside the block, the driver keeps it on
//     the right, faces round a block chain corner to corner;
//   * a garbage truck comes to a block of houses, its laborers empty every
//     cart and it drives off;
//   * a street sweeper brushes a face, which then counts as swept today;
//   * a parking aide tickets a parked car, and a tow truck hauls one away;
//   * your own car gets towed to the auto pound; paying at the gate gets it back.
//
// Run RedlineCityServicesChecks; non-zero exit if any check failed.

#include "Pedestrians.h"
#include "Simulation.h"
#include "World.h"

#include <redline/Audio.h>
#include "city/CityAudio.h"
#include "city/CitySchedule.h"
#include "city/CityServices.h"
#include "construction/Construction.h"
#include "weather/RoadGrip.h"
#include "weather/SnowTracks.h"
#include "weather/WeatherSystem.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <cstring>
#include <cstdlib>
#include <functional>
#include <glm/geometric.hpp>
#include <memory>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::city;

namespace {

int g_failures = 0;
float g_rake = 0.0f;
float g_hydraulic = 0.0f;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

std::vector<CityEvent> g_events;

// The crews' sounds, heard from where Teo stands (a mixer with no device: nothing plays).
CityAudio* g_audio = nullptr;
float g_packer = 0.0f, g_brooms = 0.0f, g_winch = 0.0f, g_beeper = 0.0f, g_mixer = 0.0f;

bool heardEvent(CityEvent::Kind k)
{
    for (const auto& e : g_events)
        if (e.kind == k)
            return true;
    return false;
}

// Runs up to `seconds` of game time, until `done` says so. Returns the seconds it took.
// A short checksum of the game at the start of a scene (who's where, how fast, the clock), so a CI run that
// goes differently shows the first scene where it parts from a local one (PR 319: Linux runs on GitHub
// sometimes drift from the garbage truck on, never locally).
void stateSum(const Simulation& sim, const char* scene)
{
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](int64_t v) {
        for (int i = 0; i < 8; ++i) {
            h ^= uint64_t(v >> (8 * i)) & 0xffu;
            h *= 1099511628211ull;
        }
    };
    auto q = [](float v) { return int64_t(std::llround(double(v) * 100.0)); }; // centimetres
    size_t peds = 0, agents = 0, cars = 0;
    for (const auto& p : sim.pedestrians().people()) {
        mix(p->id);
        mix(q(p->position.x));
        mix(q(p->position.z));
        mix(int64_t(p->state));
        ++peds;
    }
    for (const auto& a : sim.traffic().agents()) {
        mix(a->id);
        mix(a->model);
        mix(q(a->position.x));
        mix(q(a->position.z));
        mix(q(a->speed));
        ++agents;
    }
    for (const auto& c : sim.cars().cars()) {
        mix(q(c->current.position.x));
        mix(q(c->current.position.z));
        ++cars;
    }
    mix(q(float(std::fmod(sim.body().clock(), 1000.0))));
    std::printf("[sum] %s: %zu people, %zu traffic, %zu cars, clock %.3f h, state %016llx\n", scene, peds, agents, cars,
                sim.body().clock(), (unsigned long long)h);
}

// The same, bit for bit and system by system (people, traffic, physics cars), so the first step and the first
// system where two machines part shows (PR 340: GitHub's AMD runner and an Intel one part 2-3 s into the first scene).
void bitSums(const Simulation& sim, const char* label)
{
    auto fnv = [](uint64_t& h, const void* p, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            h ^= static_cast<const uint8_t*>(p)[i];
            h *= 1099511628211ull;
        }
    };
    uint64_t hp = 1469598103934665603ull, ht = hp, hc = hp;
    for (const auto& p : sim.pedestrians().people()) {
        fnv(hp, &p->id, sizeof p->id);
        fnv(hp, &p->position, sizeof p->position);
        fnv(hp, &p->yaw, sizeof p->yaw);
    }
    for (const auto& a : sim.traffic().agents()) {
        fnv(ht, &a->id, sizeof a->id);
        fnv(ht, &a->position, sizeof a->position);
        fnv(ht, &a->speed, sizeof a->speed);
        fnv(ht, &a->s, sizeof a->s);
    }
    for (const auto& c : sim.cars().cars()) {
        fnv(hc, &c->current.position, sizeof c->current.position);
        fnv(hc, &c->current.rotation, sizeof c->current.rotation);
    }
    std::printf("[bits] %s: people %016llx traffic %016llx cars %016llx\n", label, (unsigned long long)hp, (unsigned long long)ht,
                (unsigned long long)hc);
}

// While set, run() prints a checksum every game second (the first scene, where CI runs part from local ones).
const char* g_sumEach = nullptr;
int g_sumSteps = 0;

float run(Simulation& sim, float seconds, const std::function<bool()>& done = {}, const SimInput& input = {})
{
    const float start = sim.time();
    const int steps = int(seconds * 60.0f);
    for (int i = 0; i < steps; ++i) {
        sim.update(input, Simulation::kStep);
        if (g_sumEach && g_sumSteps < 180) { // (every step of the first three seconds)
            char label[64];
            std::snprintf(label, sizeof label, "step %d", g_sumSteps + 1);
            bitSums(sim, label);
        }
        if (g_sumEach && ++g_sumSteps % 60 == 0) {
            char label[96];
            std::snprintf(label, sizeof label, "%s, %d s in", g_sumEach, g_sumSteps / 60);
            stateSum(sim, label);
        }
        if (g_audio) {
            g_audio->update(sim, sim.player().feet() + glm::vec3(0, 1.6f, 0), glm::vec3(1, 0, 0), false, Simulation::kStep);
            g_packer = std::max(g_packer, g_audio->packerGain());
            g_brooms = std::max(g_brooms, g_audio->broomGain());
            g_winch = std::max(g_winch, g_audio->winchGain());
            g_beeper = std::max(g_beeper, g_audio->beeperGain());
            g_rake = std::max(g_rake, g_audio->rakeGain());
            g_hydraulic = std::max(g_hydraulic, g_audio->hydraulicGain());
            g_mixer = std::max(g_mixer, g_audio->mixerGain());
        }
        for (auto& e : sim.takeCityEvents()) {
            std::printf("    city event %d: %s ($%d)\n", int(e.kind), e.text.c_str(), e.amount);
            g_events.push_back(std::move(e));
        }
        if (done && i % 30 == 0 && done())
            break;
    }
    return sim.time() - start;
}

// The nearest block of houses (garbage carts at the kerb) to `near`, searching outward.
bool findHouses(const World& w, const CityServices& city, glm::vec2 near, int minCarts, int& bx, int& bz)
{
    const int cx = w.blockX(near.x), cz = w.blockZ(near.y);
    for (int r = 0; r < 60; ++r)
        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != r)
                    continue;
                if (int(city.carts(w, cx + dx, cz + dz).size()) >= minCarts) {
                    bx = cx + dx;
                    bz = cz + dz;
                    return true;
                }
            }
    return false;
}

// The newest crew of this kind (the one just sent).
// Each scene starts on a clean slate: no wrecks, fires, crews or crowds left from the last one
// (they made later scenes fail on some machines), then a few seconds for the streets to fill.
void freshScene(Simulation& sim)
{
    sim.resetAfterStressTest();
    run(sim, 10.0f);
}

const Crew* crewOf(const CityServices& city, CrewKind k)
{
    for (auto it = city.crews().rbegin(); it != city.crews().rend(); ++it)
        if ((*it)->kind == k)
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

    std::printf("The calendar:\n");
    check(weekday(8.0) == 0, "day 1 is a Monday", weekday(8.0));
    check(weekday(8.0 + 24.0 * 5) == 5 && weekday(8.0 + 24.0 * 6) == 6, "days 6 and 7 are the weekend", weekday(8.0 + 24.0 * 5));
    {
        int blocks = 0, weekdayOnly = 0, inHours = 0, withCarts = 0;
        int daysSeen[7] = {};
        const glm::vec2 c = w.blockMin(w.blockX(0.0f), w.blockZ(0.0f));
        for (int bz = w.blockZ(c.y) - 40; bz < w.blockZ(c.y) + 40; bz += 3)
            for (int bx = w.blockX(c.x) - 40; bx < w.blockX(c.x) + 40; bx += 3) {
                if (!cityPickup(w, bx, bz))
                    continue;
                ++blocks;
                const int d = pickupWeekday(w, bx, bz);
                weekdayOnly += d >= 0 && d <= 4;
                if (d >= 0 && d < 7)
                    ++daysSeen[d];
                const float h = pickupHour(w, bx, bz);
                inHours += h >= 5.5f && h <= 14.0f;
                std::vector<CartSpot> carts;
                cartsForBlock(w, bx, bz, carts);
                withCarts += !carts.empty();
            }
        check(blocks > 50, "plenty of blocks get city garbage pickup", blocks);
        check(weekdayOnly == blocks, "every pickup day is Monday to Friday", weekdayOnly);
        check(daysSeen[0] > 0 && daysSeen[1] > 0 && daysSeen[2] > 0 && daysSeen[3] > 0 && daysSeen[4] > 0,
              "the city spreads pickups over all five weekdays", daysSeen[2]);
        check(inHours == blocks, "every pickup is between 5:30 AM and 2 PM", inHours);
        // A few served blocks are all corner shops and flats on their street edges: no carts out front.
        check(withCarts >= blocks * 9 / 10, "nearly every served block has carts", withCarts);
    }
    {
        int faces = 0, weekend = 0, inHours = 0, signsDayBefore = 0, today = 0;
        for (int bz = -30; bz < 30; bz += 2)
            for (int bx = -30; bx < 30; bx += 2)
                for (int side = 0; side < 4; ++side) {
                    const Face f{w.blockX(0.0f) + bx, w.blockZ(0.0f) + bz, side};
                    if (!faceGeometry(w, f).street)
                        continue;
                    ++faces;
                    const int day = sweepDay(w, f);
                    const double clock = double(day + 14) * 24.0 + 10.0; // the second fortnight (day 0's eve is day 13)
                    weekend += weekday(clock) >= 5;
                    today += sweepToday(w, f, clock);
                    signsDayBefore += sweepTomorrow(w, f, clock - 24.0);
                    const float h = sweepHour(w, f);
                    inHours += h >= 9.0f && h <= 15.0f;
                }
        check(faces > 100, "plenty of street faces", faces);
        check(weekend == 0, "nobody sweeps at the weekend", weekend);
        check(today == faces, "a face is swept on its sweeping day", today);
        check(signsDayBefore == faces, "the no-parking signs are up the day before", signsDayBefore);
        check(inHours == faces, "sweepers work 9 AM to 3 PM", inHours);
    }
    {
        int scoff = 0;
        for (uint64_t i = 1; i <= 7000; ++i)
            scoff += scofflaw(i * 2654435761ull);
        check(scoff > 700 && scoff < 1300, "about one car in seven stays put on sweeping day", scoff);
    }

    std::printf("Block faces:\n");
    {
        int faces = 0, laneOk = 0, rightOk = 0, chainOk = 0;
        for (int bz = -10; bz < 10; ++bz)
            for (int bx = -10; bx < 10; ++bx)
                for (int side = 0; side < 4; ++side) {
                    const Face f{w.blockX(0.0f) + bx, w.blockZ(0.0f) + bz, side};
                    const FaceGeometry g = faceGeometry(w, f);
                    if (!g.street)
                        continue;
                    ++faces;
                    // The kerb lane is just outside the block, on the street side.
                    const glm::vec2 mid = g.lane(g.length() * 0.5f);
                    const glm::vec2 centre = w.blockMin(f.bx, f.bz) + glm::vec2(w.settings().blockSize * 0.5f);
                    const float out = glm::dot(mid - centre, g.out);
                    laneOk += out > w.settings().blockSize * 0.5f && out < w.settings().blockSize * 0.5f + w.roadWidth() * 0.5f;
                    // The block is on the driver's right (x east, z south: right of (x, z) is (-z, x)).
                    const glm::vec2 right(-g.drive.y, g.drive.x);
                    rightOk += std::abs(glm::dot(g.drive, g.out)) < 1e-3f && glm::dot(right, -g.out) > 0.99f;
                    // A car in the parking lane finds this face again.
                    const glm::vec2 parked = g.from + g.drive * (g.length() * 0.5f) + g.out * 1.2f;
                    Face back;
                    chainOk += faceAt(w, parked, back) && back == f;
                }
        check(faces > 300, "faces found around the start", faces);
        check(laneOk == faces, "each face's lane runs just outside its block", laneOk);
        check(rightOk == faces, "drivers keep the block on their right", rightOk);
        check(chainOk == faces, "a car in the parking lane finds its face again", chainOk);
    }

#if defined(__linux__)
    if (FILE* f = std::fopen("/proc/cpuinfo", "r")) { // (which machine a CI run had: runs have parted on GitHub's runners)
        char line[256];
        while (std::fgets(line, sizeof line, f))
            if (std::strncmp(line, "model name", 10) == 0) {
                std::printf("[sum] CPU %s", line);
                break;
            }
        std::fclose(f);
    }
#endif
    Simulation::deterministic = true; // same game every run
    Simulation sim(world);
    // A quiet residential morning: fewer people about (a crowded corner jams the crosswalks for
    // ordinary traffic too, which isn't what these checks are about).
    sim.pedestrians().maxPeople = 45;
    run(sim, 4.0f);
    CityServices& city = sim.city();
    // No crew of its own between tests: only what each test sends.
    sim.cityEnabled = true;
    // No school buses or landscapers turning up on their own in the other scenes: since they
    // came in (PR 110) a bus or a trailer rig driving into a scene wrecked the tow truck and
    // set off crashes on Windows (sweeper, tow, medical examiner checks failing there).
    // Their own scenes send one.
    city.scheduledRuns = false;

    std::printf("A firefighter walks round a parked car:\n");
    stateSum(sim, "A firefighter walks round a parked car");
    g_sumEach = "firefighter";
    bitSums(sim, "firefighter scene start");
    {
        // A car parked across the way to where she's sent: she goes round it by a corner, never through it.
        const glm::vec3 me = sim.player().feet();
        const glm::vec3 at = me + glm::vec3(8.0f, 0.5f, 0.0f);
        Car* parked = sim.cars().spawn(0, 0x808080u, at, 0.0f);
        run(sim, 1.0f);
        Pedestrian* m = sim.pedestrians().spawnResponder(w, Pedestrian::Role::Firefighter, 0, me + glm::vec3(4.0f, 0.0f, 0.0f), 0.0f, 0);
        check(parked && m, "a parked car and someone to walk round it", parked && m);
        if (parked && m) {
            const uint32_t id = m->id;
            const glm::vec2 goal{me.x + 12.0f, me.z};
            const float hw = 0.5f * carCatalogue()[0].width - 0.1f, hl = 0.5f * carCatalogue()[0].length - 0.1f;
            float inside = 0.0f;
            bool there = false;
            const float took = run(sim, 30.0f, [&] {
                Pedestrian* q = sim.pedestrians().find(id);
                if (!q)
                    return true;
                q->orders.hasGoal = true;
                q->orders.goal = goal;
                q->orders.speed = 1.6f;
                q->orders.arriveWithin = 0.5f;
                const glm::vec3 c = parked->current.position;
                const float dx = std::abs(q->position.x - c.x), dz = std::abs(q->position.z - c.z);
                if (dx < hw && dz < hl)
                    inside = std::max(inside, std::min(hw - dx, hl - dz));
                there = glm::length(glm::vec2(q->position.x, q->position.z) - goal) < 0.8f;
                return there;
            });
            if (const Pedestrian* q = sim.pedestrians().find(id))
                std::printf("    (she ended %.1f m from it at %.1f %.1f; the car at %.1f %.1f, %.1f m from where it was parked)\n",
                            double(glm::length(glm::vec2(q->position.x, q->position.z) - goal)), double(q->position.x), double(q->position.z),
                            double(parked->current.position.x), double(parked->current.position.z), double(glm::length(parked->current.position - at)));
            check(there, "she gets there", took);
            check(inside == 0.0f, "never inside the car's body (m)", inside);
            sim.pedestrians().remove(id);
        }
        // The end she'd go round is shut: another car parked across it, nose to the first one's
        // door (on Windows the street's own parked cars once did this: she stood pinned
        // between the two for the whole half minute). She goes round the open end instead.
        // (Its own street clear first: the kerb's parked cars would crowd the scene.)
        {
            std::vector<Car*> near;
            for (const auto& c : sim.cars().cars())
                if (c.get() != parked && glm::length(glm::vec2(c->current.position.x - at.x, c->current.position.z - at.z)) < 14.0f)
                    near.push_back(c.get());
            for (Car* c : near)
                sim.cars().remove(c);
        }
        Car* across = parked ? sim.cars().spawn(0, 0x3060a0u, at + glm::vec3(-1.7f, 0.0f, -3.3f), 1.5707963f) : nullptr;
        run(sim, 1.0f);
        Pedestrian* m2 = sim.pedestrians().spawnResponder(w, Pedestrian::Role::Firefighter, 0, me + glm::vec3(4.0f, 0.0f, 0.0f), 0.0f, 0);
        if (parked && across && m2) {
            const uint32_t id = m2->id;
            const glm::vec2 goal{me.x + 12.0f, me.z};
            bool there = false;
            const float took = run(sim, 30.0f, [&] {
                Pedestrian* q = sim.pedestrians().find(id);
                if (!q)
                    return true;
                q->orders.hasGoal = true;
                q->orders.goal = goal;
                q->orders.speed = 1.6f;
                q->orders.arriveWithin = 0.5f;
                there = glm::length(glm::vec2(q->position.x, q->position.z) - goal) < 0.8f;
                return there;
            });
            if (const Pedestrian* q = sim.pedestrians().find(id))
                std::printf("    (she ended %.1f m from it at %.1f %.1f; the cars at %.1f %.1f and %.1f %.1f)\n",
                            double(glm::length(glm::vec2(q->position.x, q->position.z) - goal)), double(q->position.x), double(q->position.z),
                            double(parked->current.position.x), double(parked->current.position.z), double(across->current.position.x),
                            double(across->current.position.z));
            check(there, "another car across one end: she goes round the other", took);
            sim.pedestrians().remove(id);
        } else
            check(false, "a second car across one end", 0.0);
        if (across)
            sim.cars().remove(across);
        // A goal right up against the car's end (an ambulance's back doors, someone lying by a
        // bumper), coming at it from the corner: she walks straight to it. (Crossing the end
        // toward a goal that close turned paramedics to and fro on the spot on Windows: the
        // patient never got treated.)
        Pedestrian* m3 = parked ? sim.pedestrians().spawnResponder(w, Pedestrian::Role::Paramedic, 0,
                                                                   at + glm::vec3(0.5f * carCatalogue()[0].width + 1.0f, 0.0f,
                                                                                  0.5f * carCatalogue()[0].length + 0.9f),
                                                                   0.0f, 0)
                                : nullptr;
        if (parked && m3) {
            const uint32_t id = m3->id;
            const glm::vec2 goal{parked->current.position.x - 0.35f, parked->current.position.z + 0.5f * carCatalogue()[0].length + 0.3f};
            bool there = false;
            const float took = run(sim, 20.0f, [&] {
                Pedestrian* q = sim.pedestrians().find(id);
                if (!q)
                    return true;
                q->orders.hasGoal = true;
                q->orders.goal = goal;
                q->orders.speed = 1.6f;
                q->orders.arriveWithin = 0.4f;
                there = glm::length(glm::vec2(q->position.x, q->position.z) - goal) < q->orders.arriveWithin + 0.05f; // as he counts it
                return there;
            });
            if (const Pedestrian* q = sim.pedestrians().find(id))
                std::printf("    (he ended %.1f m from it at %.1f %.1f)\n", double(glm::length(glm::vec2(q->position.x, q->position.z) - goal)),
                            double(q->position.x), double(q->position.z));
            check(there, "a goal by the car's bumper: he walks straight to it", took);
            sim.pedestrians().remove(id);
        }
    }

    g_sumEach = nullptr;
    std::printf("A garbage truck works a block:\n");
    stateSum(sim, "A garbage truck works a block");
    {
        int bx = 0, bz = 0;
        const glm::vec3 me = sim.player().feet();
        const bool found = findHouses(w, city, {me.x, me.z}, 6, bx, bz);
        check(found, "a block of houses near the start", found);
        const glm::vec2 corner = w.blockMin(bx, bz) + glm::vec2(1.5f); // on the corner sidewalk, out of the trucks way
        sim.dropPlayerAt(corner.x, corner.y, 0.0f);
        run(sim, 3.0f);
        const int before = city.cartsEmptied();
        const bool sent = sim.sendCityCrew(CrewKind::Garbage);
        check(sent, "a truck was sent", sent);
        const Crew* crew = crewOf(city, CrewKind::Garbage);
        const int tbx = crew ? crew->bx : bx, tbz = crew ? crew->bz : bz;
        const size_t carts = city.carts(w, tbx, tbz).size();
        const bool hasCrew = crew && crew->people.size() == 2;
        check(hasCrew, "two laborers ride the back step", crew ? double(crew->people.size()) : 0.0);
        bool cartMoved = false;
        const uint32_t crewId = crew ? crew->id : 0;
        auto allEmptied = [&] {
            for (const CartSpot& s : city.carts(w, tbx, tbz))
                if (!city.cartEmptied(w, s))
                    return false;
            return true;
        };
        // (A big block can take a few minutes: round the far side of a superblock between stops.)
        float took = run(sim, 900.0f, [&] {
            for (const CartSpot& s : city.carts(w, tbx, tbz))
                cartMoved = cartMoved || city.cartLive(s.id) != nullptr;
            return allEmptied();
        });
        int emptied = 0;
        for (const CartSpot& s : city.carts(w, tbx, tbz))
            emptied += city.cartEmptied(w, s);
        check(cartMoved, "the laborers wheeled carts to the truck", took);
        check(emptied == int(carts), "every cart on the block was emptied (" + std::to_string(carts) + ")", emptied);
        check(city.cartsEmptied() - before >= int(carts) / 2, "most were emptied by hand, not on the clock", city.cartsEmptied() - before);
        check(g_audio->tips() >= 2, "carts bang into the hopper (recorded)", g_audio->tips());
        check(g_audio->brakes() >= 1, "air brakes hiss at the stops", g_audio->brakes());
        check(g_packer > 0.2f, "the packer blade grinds the load in", g_packer);
        took = run(sim, 60.0f, [&] {
            const Crew* c = crewById(city, crewId);
            return !c || c->phase == Crew::Phase::Leaving || c->bx != tbx || c->bz != tbz;
        });
        const Crew* after = crewById(city, crewId);
        const bool movedOn = !after || after->phase == Crew::Phase::Leaving || after->bx != tbx || after->bz != tbz;
        if (!movedOn) {
            // What's holding it, for the log: where it is on its round, and each laborer.
            std::printf("    still on block %d,%d: phase %d, stop %zu of %zu, at a stop %d, %.1f s there, waited %.1f s\n", after->bx,
                        after->bz, int(after->phase), after->stop, after->stops.size(), int(after->atStop), double(after->phaseTime),
                        double(after->waitTime));
            for (size_t i = 0; i < after->people.size() && i < after->jobs.size(); ++i)
                if (const Pedestrian* p = sim.pedestrians().find(after->people[i]))
                    std::printf("    laborer %zu: step %d for %.1f s, state %d, scared %.1f s ago, at %.1f %.1f\n", i, int(after->jobs[i].step),
                                double(after->jobs[i].time), int(p->state), double(p->sinceScare), double(p->position.x), double(p->position.z));
        }
        check(movedOn, "then the truck moved on (the next block due, or back to the yard)", took);
        run(sim, 30.0f);
    }

    std::printf("A street sweeper:\n");
    stateSum(sim, "A street sweeper");
    {
        // Mid-block, a couple of blocks over (street corners are busy with people crossing).
        {
            const glm::vec3 me = sim.player().feet();
            const int bx = w.blockX(me.x) - 2, bz = w.blockZ(me.z) + 2;
            const glm::vec2 mid = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f, 1.5f);
            sim.dropPlayerAt(mid.x, mid.y, 0.0f);
            run(sim, 3.0f);
        }
        const bool sent = sim.sendCityCrew(CrewKind::Sweeper);
        std::printf("    (player at %.0f %.0f)\n", double(sim.player().feet().x), double(sim.player().feet().z));
        check(sent, "a sweeper was sent", sent);
        const Crew* crew = crewOf(city, CrewKind::Sweeper);
        const Face face = crew ? crew->face : Face{};
        float speed = 0.0f;
        const float took = run(sim, 300.0f, [&] {
            const Crew* c = crewOf(city, CrewKind::Sweeper);
            if (c && c->phase == Crew::Phase::Working && c->phaseTime > 5.0f) // (once it has slowed to work)
                for (const auto& a : sim.traffic().agents())
                    if (a->id == c->agent)
                        speed = std::max(speed, a->speed);
            return city.swept(w, face);
        });
        if (std::getenv("CITY_DUMP"))
            for (const auto& q : sim.pedestrians().people())
                if (glm::length(glm::vec2(q->position.x - 248.0f, q->position.z + 1004.0f)) < 6.0f)
                    std::printf("    ped %u state %d role %d keep %d stationed %d inFight %d pos (%.1f %.1f) v (%.2f %.2f) goal %d (%.1f %.1f)\n", q->id, int(q->state),
                                int(q->role), int(q->keep), int(q->stationed), int(q->inFight), double(q->position.x), double(q->position.z),
                                double(q->velocity.x), double(q->velocity.y), int(q->orders.hasGoal), double(q->orders.goal.x), double(q->orders.goal.y));
        if (std::getenv("CITY_DUMP"))
            for (const auto& c : sim.cars().cars())
                if (glm::length(glm::vec2(c->current.position.x - 250.0f, c->current.position.z + 1005.0f)) < 10.0f)
                    std::printf("    car %u traffic %d slot %llu driven %d pos (%.1f %.1f)\n", c->id, int(c->traffic), (unsigned long long)c->slot, int(c->driven),
                                double(c->current.position.x), double(c->current.position.z));
        check(city.swept(w, face), "its first street face counts as swept today", took);
        check(speed > 0.5f && speed < 3.2f, "it brushed along at a walking pace", speed);
        check(g_brooms > 0.2f, "its brooms are heard scrubbing", g_brooms);
        run(sim, 10.0f);
    }

    std::printf("Parking aide and the tow truck:\n");
    stateSum(sim, "Parking aide and the tow truck");
    {
        // Stand by a parked car: the aide works the face it's parked on.
        const glm::vec3 me = sim.player().feet();
        const Car* parked = nullptr;
        float best = 1e30f;
        for (const auto& c : sim.cars().cars()) {
            Face f;
            if (c->traffic || c->driven || !c->slot || !faceAt(w, {c->current.position.x, c->current.position.z}, f))
                continue;
            const float d = glm::length(c->current.position - me);
            if (d < best)
                best = d, parked = c.get();
        }
        check(parked != nullptr, "a parked car near the player", best);
        if (parked) {
            sim.dropPlayerAt(parked->current.position.x + 3.0f, parked->current.position.z + 3.0f, 0.0f);
            run(sim, 2.0f);
            const int tickets = city.ticketsWritten();
            const bool sent = sim.sendCityCrew(CrewKind::ParkingAide);
            check(sent, "a parking aide was sent", sent);
            const float took = run(sim, 180.0f, [&] { return city.ticketsWritten() > tickets; });
            check(city.ticketsWritten() > tickets, "the aide wrote a ticket", took);
            int ticketed = 0;
            for (const auto& c : sim.cars().cars())
                ticketed += city.ticketed(c->id);
            check(ticketed > 0, "the ticket's under a wiper", ticketed);
        }
        const int towed = city.carsTowed();
        const bool sent = sim.towNearestCar();
        check(sent, "a tow truck was sent for the nearest parked car", sent);
        bool hooked = false;
        const float took = run(sim, 300.0f, [&] {
            for (const auto& c : city.crews())
                hooked = hooked || (c->kind == CrewKind::Tow && c->loaded);
            return city.carsTowed() > towed;
        });
        check(hooked, "the car went up on the flatbed", took);
        check(city.carsTowed() > towed, "the car was towed away", took);
        check(g_beeper > 0.1f, "the tow truck beeps backing up", g_beeper);
        check(g_audio->bedMoves() >= 2, "the bed tilts down and back up", g_audio->bedMoves());
        check(g_winch > 0.2f, "the winch hauls the car up", g_winch);
    }

    std::printf("Your car, towed to the auto pound:\n");
    stateSum(sim, "Your car, towed to the auto pound");
    {
        g_events.clear();
        const auto& lots = impoundLots(w);
        check(lots.size() >= 3, "the city has auto pounds", double(lots.size()));
        const glm::vec3 me = sim.player().feet();
        // Parked properly: in the parking lane of the nearest street, facing the traffic's way
        // (dropped anywhere, it can sit half on the sidewalk where passing cars clip it).
        glm::vec3 at = me + glm::vec3(4.0f, 0.04f, 0.0f);
        float yaw = 0.0f;
        Face face;
        if (faceAt(w, glm::vec2(me.x, me.z), face, 40.0f)) {
            const FaceGeometry g = faceGeometry(w, face);
            const float along = std::clamp(glm::dot(glm::vec2(me.x, me.z) - g.from, g.drive), 12.0f, g.length() - 12.0f);
            const glm::vec2 p = g.from + g.drive * along + g.out * 1.2f;
            at = glm::vec3(p.x, 0.04f, p.y);
            yaw = std::atan2(g.drive.x, g.drive.y);
        }
        Car* mine = sim.cars().spawn(0, 7u, at, yaw);
        check(mine != nullptr, "your car is parked", 1.0);
        if (mine && !lots.empty()) {
            sim.cars().lastCarId = mine->id;
            const bool sent = city.sendTowTruck(w, sim.traffic(), sim.pedestrians(), *mine, true);
            check(sent, "a tow truck came for it", sent);
            const float took = run(sim, 300.0f, [] { return heardEvent(CityEvent::Kind::Towed); });
            if (!heardEvent(CityEvent::Kind::Towed))
                for (const auto& cp : city.crews())
                    if (const Crew& c = *cp; c.kind == CrewKind::Tow) {
                        const TrafficAgent* a = sim.traffic().findAgent(c.agent);
                        std::printf("    (tow truck: phase %d for %.0f s, loaded %d, hook %.1f, at %.1f %.1f, %.1f km/h, dest %.0f %.0f, arrived %d)\n",
                                    int(c.phase), double(c.phaseTime), int(c.loaded), double(c.hook), a ? double(a->position.x) : 0.0,
                                    a ? double(a->position.z) : 0.0, a ? double(a->speed * 3.6f) : 0.0, a ? double(a->orders.destination.x) : 0.0,
                                    a ? double(a->orders.destination.y) : 0.0, a ? int(a->arrived) : -1);
                    }
            check(heardEvent(CityEvent::Kind::Towed), "you heard where it was towed", took);
            check(city.impounded().size() == 1, "it's in the impound", double(city.impounded().size()));
            if (!city.impounded().empty()) {
                const ImpoundLot& lot = lots[size_t(city.impounded().front().lot)];
                sim.dropPlayerAt(lot.gate.x, lot.gate.y, 0.0f);
                run(sim, 2.0f);
                check(city.keysTaken() && city.prompt().find('$') != std::string::npos, "the gate asks you to pay", 0.0);
                std::printf("    \"%s\"\n", city.prompt().c_str());
                SimInput pay;
                pay.cityAct = true;
                pay.cash = 5000;
                run(sim, 0.5f, {}, pay);
                run(sim, 1.0f);
                int paid = 0;
                for (const auto& e : g_events)
                    if (e.kind == CityEvent::Kind::Paid)
                        paid = e.amount;
                check(paid >= kTowFee, "you paid the tow and storage", paid);
                check(heardEvent(CityEvent::Kind::Released) && city.impounded().empty(), "your car is waiting outside the gate", 0.0);
                const Car* back = nullptr;
                for (const auto& c : sim.cars().cars())
                    if (c->id == sim.cars().lastCarId)
                        back = c.get();
                check(back && glm::length(glm::vec2(back->current.position.x - lot.gate.x, back->current.position.z - lot.gate.y)) < 30.0f,
                      "and it's there, by the gate", back ? 1.0 : 0.0);
            }
        }
    }

    std::printf("Potholes and a Dept. of Transportation crew:\n");
    stateSum(sim, "Potholes and a Dept. of Transportation crew");
    {
        // The crew's own scene: no street fights starting round them (on the runners a fight
        // nearby scattered the crew, or kept a worker from ever getting back to the job).
        sim.fightEnabled = false;
        sim.revengeEnabled = false;
        // Where they are and when they get fixed.
        const glm::vec3 me = sim.player().feet();
        int holes = 0, inLane = 0, sized = 0, timely = 0;
        for (int bz = w.blockZ(me.z) - 8; bz <= w.blockZ(me.z) + 8; ++bz)
            for (int bx = w.blockX(me.x) - 8; bx <= w.blockX(me.x) + 8; ++bx)
                for (const Pothole& h : city.potholes(w, bx, bz)) {
                    ++holes;
                    Face f;
                    inLane += faceAt(w, h.at, f, 6.0f) && f == h.face;
                    sized += h.radius >= 0.25f && h.radius <= 0.56f && h.depth > 0.03f && h.depth < 0.11f;
                    for (int day = 0; day < 60; day += 7) {
                        const PotholeTimes t = potholeTimes(h.id, double(day) * 24.0 + 8.0);
                        timely += t.fixDay - t.openDay >= 3 && t.fixDay - t.openDay <= 6 && t.fixHour >= kRoadShiftStart &&
                                  t.fixHour <= kRoadShiftEnd;
                    }
                }
        check(holes > 30, "potholes on the side streets around", holes);
        check(inLane == holes, "each one is in a driving lane", inLane);
        check(sized == holes, "a foot or two across, a few centimetres deep", sized);
        check(timely == holes * 9, "filled 3 to 6 days after they open, on the day shift", timely);
        // Spring S9: pothole season. The same streets in March's bloom and in summer.
        {
            const bool held = city.holdPotholeSeason;
            const float was = city.potholeSeason();
            city.holdPotholeSeason = true;
            int summer = 0, march = 0;
            for (const float season : {0.0f, 1.0f}) {
                city.setPotholeSeason(season);
                int open = 0;
                for (int bz = w.blockZ(me.z) - 8; bz <= w.blockZ(me.z) + 8; ++bz)
                    for (int bx = w.blockX(me.x) - 8; bx <= w.blockX(me.x) + 8; ++bx)
                        for (const Pothole& h : city.potholes(w, bx, bz))
                            open += city.potholeOpen(w, h) ? 1 : 0;
                (season > 0.5f ? march : summer) = open;
            }
            check(march >= 2 * std::max(summer, 1), "pothole season: the March freeze-thaw opens far more of them", double(march) / std::max(summer, 1));
            city.setPotholeSeason(was);
            city.holdPotholeSeason = held;
        }

        // A crew to the nearest one, mid-block a couple of blocks over.
        const int bx = w.blockX(me.x) + 2, bz = w.blockZ(me.z) - 2;
        const glm::vec2 mid = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f, 1.5f);
        sim.dropPlayerAt(mid.x, mid.y, 0.0f);
        run(sim, 3.0f);
        const int filled = city.potholesFilled();
        const bool sent = sim.sendCityCrew(CrewKind::Pothole);
        check(sent, "a pothole crew was sent", sent);
        const Crew* crew = crewOf(city, CrewKind::Pothole);
        const uint64_t holeId = crew ? crew->pothole : 0;
        const glm::vec2 holeAt = crew ? crew->holeAt : glm::vec2(0.0f);
        float depthBefore = 0.0f;
        const bool openBefore = city.potholeUnder(w, holeAt, depthBefore);
        check(openBefore, "the hole is open (a wheel would drop in)", depthBefore);
        int maxCones = 0, zones = 0;
        bool flagging = false, raking = false;
        const float took = run(sim, 420.0f, [&] {
            const Crew* c = crewOf(city, CrewKind::Pothole);
            if (c) {
                maxCones = std::max(maxCones, c->conesOut);
                zones += !city.workZones().empty();
                for (uint32_t id : c->people)
                    if (const Pedestrian* p = sim.pedestrians().find(id)) {
                        flagging |= p->activity == motion::Activity::DirectTraffic && p->orders.action == Pedestrian::Action::Work;
                        raking |= p->activity == motion::Activity::Rake && p->orders.action == Pedestrian::Action::Work;
                    }
            }
            return city.potholesFilled() > filled && (!c || c->phase == Crew::Phase::Leaving);
        });
        if (const Crew* c = crewOf(city, CrewKind::Pothole); c && c->phase != Crew::Phase::Leaving) {
            // (Still at it when the time ran out: where each of them had got to.)
            std::printf("    still working after %.0f s: patch %.2f, %d cones out\n", double(took), double(c->patch), c->conesOut);
            for (size_t i = 0; i < c->people.size() && i < c->jobs.size(); ++i)
                if (const Pedestrian* p = sim.pedestrians().find(c->people[i]))
                    std::printf("      worker %zu: stage %d (%.0f s), state %d, scare %.0f s, hidden %d, %.1f m from the hole\n", i, c->jobs[i].stage,
                                double(c->jobs[i].time), int(p->state), double(p->sinceScare), int(p->hidden),
                                double(glm::length(glm::vec2(p->position.x, p->position.z) - holeAt)));
        }
        check(maxCones >= 5, "cones went out round the work", maxCones);
        check(zones > 0, "the lane was closed to traffic while they worked", zones);
        check(flagging, "one worker flagged traffic past", flagging);
        check(raking, "the other raked hot patch into the hole", raking);
        check(g_audio->shovels() >= 3, "a shovel scrapes hot patch out of the hot box (recorded)", g_audio->shovels());
        check(g_rake > 0.2f, "the rake is heard working it in", g_rake);
        check(city.potholesFilled() > filled, "the pothole was filled", took);
        float depthAfter = 0.0f;
        check(!city.potholeUnder(w, holeAt, depthAfter), "and it's level now", depthAfter);
        bool stillOpen = false;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                for (const Pothole& h : city.potholes(w, w.blockX(holeAt.x) + dx, w.blockZ(holeAt.y) + dz))
                    if (h.id == holeId)
                        stillOpen = city.potholeOpen(w, h);
        check(!stillOpen, "a patch where the hole was", stillOpen);
        const Crew* after = crewOf(city, CrewKind::Pothole);
        check(!after || after->conesOut == 0, "the cones were picked up again", after ? after->conesOut : 0);
        sim.fightEnabled = true;
        sim.revengeEnabled = true;
    }

    std::printf("Driving into a pothole:\n");
    stateSum(sim, "Driving into a pothole");
    {
        // An open one in a straight lane: line a car up behind it and drive through.
        const glm::vec3 me = sim.player().feet();
        const Pothole* hole = nullptr;
        for (int r = 1; r < 8 && !hole; ++r)
            for (int bz = w.blockZ(me.z) - r; bz <= w.blockZ(me.z) + r && !hole; ++bz)
                for (int bx = w.blockX(me.x) - r; bx <= w.blockX(me.x) + r && !hole; ++bx)
                    for (const Pothole& h : city.potholes(w, bx, bz))
                        if (city.potholeOpen(w, h) && h.along > 35.0f && !hole)
                            hole = &h;
        check(hole != nullptr, "an open pothole nearby", hole ? 1.0 : 0.0);
        if (hole) {
            const Pothole h = *hole;
            const FaceGeometry g = faceGeometry(w, h.face);
            // The car's wheels on that side run over its middle.
            const float lateral = glm::dot(h.at - g.from, g.out) - g.kerbToLane;
            const glm::vec2 start = g.from + g.drive * (h.along - 30.0f) + g.out * (g.kerbToLane + lateral - (lateral > 0 ? 0.78f : -0.78f));
            sim.spawnPlayerInCar(0, glm::vec3(start.x, 0.3f, start.y), std::atan2(g.drive.x, g.drive.y));
            run(sim, 1.0f);
            const int hits = sim.potholeHits();
            const int thumps = g_audio->potholeThumps();
            SimInput in;
            in.drive.throttle = 0.45f;
            // Watched every step: the jolt is over in a few tenths of a second, and run() only
            // asks its done() twice a second.
            float worst = 0.0f;
            const float from = sim.time();
            for (int i = 0; i < 12 * 60; ++i) {
                run(sim, 1.5f / 60.0f, {}, in); // one step
                const Car* car = sim.playerCar();
                if (!car)
                    break;
                worst = std::max(worst, std::abs(car->vehicle->state().velocity.y));
                if (glm::dot(glm::vec2(car->current.position.x, car->current.position.z) - h.at, g.drive) > 8.0f)
                    break;
            }
            const float took = sim.time() - from;
            check(sim.potholeHits() > hits, "a wheel dropped into it", took);
            check(g_audio->potholeThumps() > thumps, "with a thump through the car (recorded)", g_audio->potholeThumps() - thumps);
            // (A jolt, not a leap: one corner drops into the hole and the springs and the anti-roll
            // bar carry only part of that to the rest of the body.)
            check(worst > 0.1f, "the car jolted", worst);
            sim.dropPlayerAt(me.x, me.z, 0.0f);
            run(sim, 2.0f);
        }
    }

    std::printf("Animal Care & Control picks up a dog left on its own:\n");
    stateSum(sim, "Animal Care & Control picks up a dog left on its own");
    freshScene(sim); // (earlier scenes' wrecks, fires and crowds would bleed into this one)
    {
        g_events.clear();
        // Someone walking a dog collapses near the player.
        const glm::vec3 me = sim.player().feet();
        Pedestrian* owner = nullptr;
        float best = 120.0f;
        // Not someone hemmed in by parked cars: the officer can't squeeze
        // through a one-metre gap between bumpers (a crowd-steering gap, not
        // what this checks), and whether that happens depends on where the
        // world happened to park its cars.
        auto besideParkedCars = [&](glm::vec3 at) {
            for (const auto& car : sim.cars().cars())
                if (glm::length(glm::vec2(car->current.position.x - at.x, car->current.position.z - at.z)) < 9.0f)
                    return true;
            return false;
        };
        for (const auto& p : sim.pedestrians().people())
            if ((p->state == Pedestrian::State::Walking || p->state == Pedestrian::State::Idle) &&
                p->role == Pedestrian::Role::Civilian && !p->keep && !p->stationed &&
                glm::length(p->position - me) < best && !besideParkedCars(p->position)) {
                best = glm::length(p->position - me);
                owner = p.get();
            }
        check(owner != nullptr, "someone out walking near the player", best);
        if (owner) {
            if (!owner->dog) {
                owner->dog = true;
                owner->dogPos = owner->position + glm::vec3(0.8f, 0.0f, 0.0f);
            }
            const uint32_t ownerId = owner->id;
            // Strangers squaring up nearby would scare the crew off the job: not what this checks.
            const bool fightsWere = sim.fight().ambient;
            sim.fight().ambient = false;
            // The owner stays put for this one: an ambulance taking them away before
            // the kennel van gets there would take the dog's spot with them (a race
            // that depends on traffic, so on the platform's floating point).
            const bool servicesWere = sim.servicesEnabled;
            sim.servicesEnabled = false;
            sim.pedestrians().injure(*owner, glm::vec3(0.0f, 0.0f, 1.0f), 1.0f);
            const int taken = city.dogsTaken();
            bool vanCame = false, onPole = false;
            const float took = run(sim, 300.0f, [&] {
                vanCame |= crewOf(city, CrewKind::AnimalControl) != nullptr;
                if (const Pedestrian* o = sim.pedestrians().find(ownerId))
                    onPole |= o->dogHandler != 0;
                return city.dogsTaken() > taken;
            });
            check(vanCame, "a kennel van came for the dog", vanCame);
            check(onPole, "the officer led it on the catch pole", onPole);
            if (city.dogsTaken() <= taken)
                if (const Crew* c = crewOf(city, CrewKind::AnimalControl)) {
                    std::printf("    crew: %zu people, stage %d phase %d lost %.1f, %.1f s in this phase\n", c->people.size(), c->jobs.empty() ? -1 : c->jobs[0].stage, int(c->phase), c->lostCrew, c->phaseTime);
                    if (const TrafficAgent* a = sim.traffic().findAgent(c->agent))
                        std::printf("    van at %.1f %.1f %.1f\n", a->position.x, a->position.y, a->position.z);
                    const glm::vec3 pf = sim.player().feet();
                    for (int dz = -3; dz <= 3; ++dz) {
                        for (int dx = -3; dx <= 3; ++dx)
                            std::printf("%d", int(w.blockKind(w.blockX(pf.x) + dx, w.blockZ(pf.z) + dz)));
                        std::printf("\n");
                    }
                    for (uint32_t id : c->people)
                        if (const Pedestrian* q = sim.pedestrians().find(id))
                            std::printf("    person at %.1f %.1f %.1f state %d goal %d %.1f %.1f\n", q->position.x, q->position.y, q->position.z, int(q->state),
                                        int(q->orders.hasGoal), q->orders.goal.x, q->orders.goal.y);
                    for (const auto& car : sim.cars().cars())
                        if (glm::length(glm::vec2(car->current.position.x + 207.0f, car->current.position.z + 920.0f)) < 14.0f)
                            std::printf("    car at %.1f %.1f %.1f\n", car->current.position.x, car->current.position.y, car->current.position.z);
                    for (const auto& q : sim.pedestrians().people())
                        if (glm::length(glm::vec2(q->position.x + 207.0f, q->position.z + 920.0f)) < 10.0f)
                            std::printf("    ped %u at %.1f %.1f state %d role %d\n", q->id, q->position.x, q->position.z, int(q->state), int(q->role));
                    if (const Pedestrian* o = sim.pedestrians().find(ownerId))
                        std::printf("    owner at %.1f %.1f %.1f dog %.1f %.1f %.1f\n", o->position.x, o->position.y, o->position.z, o->dogPos.x, o->dogPos.y, o->dogPos.z);
                }
            check(city.dogsTaken() > taken, "the dog went to the shelter", took);
            sim.fight().ambient = fightsWere;
            sim.servicesEnabled = servicesWere;
            check(heardEvent(CityEvent::Kind::Message), "you're told where it went", 0.0);
        }
    }

    std::printf("ComEdy line crew works a pole:\n");
    stateSum(sim, "ComEdy line crew works a pole");
    freshScene(sim); // (earlier scenes' wrecks, fires and crowds would bleed into this one)
    {
        // Poles stand along the streets of the industrial and bungalow districts.
        const glm::vec3 me = sim.player().feet();
        int poles = 0, drums = 0;
        const PoleSite* nearest = nullptr;
        float best = 1e30f;
        for (int bz = w.blockZ(me.z - 1500.0f); bz <= w.blockZ(me.z + 1500.0f); ++bz)
            for (int bx = w.blockX(me.x - 1500.0f); bx <= w.blockX(me.x + 1500.0f); ++bx)
                for (const PoleSite& p : city.poles(w, bx, bz)) {
                    ++poles;
                    drums += p.transformer;
                    const float d = glm::length(glm::vec2(p.base.x - me.x, p.base.z - me.z));
                    if (d < best) {
                        best = d;
                        nearest = &p;
                    }
                }
        check(poles > 20, "street poles in the districts round about", poles);
        check(drums > poles / 8 && drums < poles / 2, "some carry a transformer drum", poles ? double(drums) / poles : 0.0);
        if (nearest) {
            // Stand on the sidewalk a little way along from it.
            const glm::vec3 at = nearest->base + nearest->along * 12.0f;
            sim.dropPlayerAt(at.x, at.z, 0.0f);
            run(sim, 3.0f);
        }
        const int done = city.lineJobsDone();
        const bool sent = sim.sendCityCrew(CrewKind::LineCrew);
        check(sent, "a line crew was sent", sent);
        const Crew* crew = crewOf(city, CrewKind::LineCrew);
        bool bucketTruck = false;
        if (crew)
            if (const TrafficAgent* a = sim.traffic().findAgent(crew->agent))
                bucketTruck = carCatalogue()[size_t(a->model)].livery == Livery::Utility;
        check(bucketTruck, "in the Halt-Tek bucket truck", bucketTruck);
        const uint32_t crewId = crew ? crew->id : 0;
        float legs = 0.0f, lift = 0.0f, raised = 0.0f, reach = 1e30f;
        int cones = 0, zones = 0;
        bool hammering = false, groundWatch = false;
        const float took = run(sim, 420.0f, [&] {
            const Crew* c = crewById(city, crewId);
            if (!c)
                return true;
            legs = std::max(legs, c->outriggers);
            lift = std::max(lift, c->lift);
            cones = std::max(cones, c->conesOut);
            zones += !city.workZones().empty() && c->phase == Crew::Phase::Working;
            for (size_t i = 0; i < c->people.size(); ++i)
                if (const Pedestrian* p = sim.pedestrians().find(c->people[i])) {
                    raised = std::max(raised, p->raised);
                    hammering |= p->activity == motion::Activity::Hammer && p->orders.action == Pedestrian::Action::Work;
                    if (p->raised > 5.0f)
                        reach = std::min(reach, glm::length(p->position - c->bucketAt));
                    groundWatch |= p->raised < 0.1f && p->orders.hasFace && p->orders.face.y > p->position.y + 5.0f;
                }
            return city.lineJobsDone() > done && c->phase == Crew::Phase::Leaving;
        });
        const Crew* after = crewById(city, crewId);
        check(legs >= 1.0f, "outriggers down on the road", legs);
        check(cones >= 4, "the truck was coned off", cones);
        check(zones > 0, "the lane was closed while they worked", zones);
        check(lift >= 1.0f, "the boom went all the way up", lift);
        check(raised > 6.0f, "the lineman rode the bucket up the pole (m)", raised);
        check(reach < 1.0f, "the bucket put him at the crossarm (m off)", reach);
        check(hammering, "he worked on the line up there", hammering);
        check(groundWatch, "the groundman watched from the foot of the pole", groundWatch);
        check(city.lineJobsDone() > done, "the line work was done", took);
        check(!after || (after->lift <= 0.0f && after->conesOut == 0 && after->outriggers <= 0.0f), "boom stowed, cones and legs in again",
              after ? after->lift + float(after->conesOut) + after->outriggers : 0.0);
        check(g_hydraulic > 0.2f, "the hydraulic pump is heard (recorded)", g_hydraulic);
    }

    std::printf("Rats, and the Bureau of Rodent Control:\n");
    stateSum(sim, "Rats, and the Bureau of Rodent Control");
    freshScene(sim); // (earlier scenes' wrecks, fires and crowds would bleed into this one)
    {
        // Night: the rats come out.
        const float hour = float(std::fmod(sim.body().clock(), 24.0));
        sim.body().passTime(std::fmod(22.0f - hour + 24.0f, 24.0f), false);
        const glm::vec3 me = sim.player().feet();
        int bx = 0, bz = 0;
        float bestScore = -1.0f;
        for (int z = w.blockZ(me.z - 700.0f); z <= w.blockZ(me.z + 700.0f); ++z)
            for (int x = w.blockX(me.x - 700.0f); x <= w.blockX(me.x + 700.0f); ++x) {
                const auto& holes = city.ratBurrows(w, x, z);
                if (holes.size() < 2)
                    continue;
                const float score = city.rattiness(w, x, z);
                if (score > bestScore) {
                    bestScore = score;
                    bx = x;
                    bz = z;
                }
            }
        check(bestScore > 0.5f, "a ratty block of houses near here", bestScore);
        const auto holes = city.ratBurrows(w, bx, bz);
        check(!holes.empty(), "burrows beside its garbage carts", double(holes.size()));
        // Watch from the corner of the block, out of their way.
        const glm::vec2 corner = w.blockMin(bx, bz) + glm::vec2(1.5f);
        sim.dropPlayerAt(corner.x, corner.y, 0.0f);
        auto ratsOn = [&] {
            int n = 0;
            for (const Rat& r : city.rats())
                if (r.bx == bx && r.bz == bz && r.state != Rat::State::Hidden)
                    ++n;
            return n;
        };
        int out = 0;
        run(sim, 25.0f, [&] {
            out = std::max(out, ratsOn());
            return false;
        });
        check(out > 0, "at night they come out round the carts", out);
        // Walk up on one: it bolts for its hole. (If they're all already running from something
        // else, wait for one to settle; a few tries.)
        uint32_t ratId = 0;
        bool ran = false, hid = false;
        for (int attempt = 0; attempt < 4 && !ran; ++attempt) {
            ratId = 0;
            run(sim, 20.0f, [&] {
                for (const Rat& r : city.rats())
                    if (r.bx == bx && r.bz == bz && r.state != Rat::State::Hidden && r.state != Rat::State::Run) {
                        ratId = r.id;
                        sim.dropPlayerAt(r.position.x + 1.5f, r.position.y, 0.0f);
                        return true;
                    }
                return false;
            });
            if (!ratId)
                continue;
            run(sim, 8.0f, [&] {
                for (const Rat& r : city.rats())
                    if (r.id == ratId) {
                        ran |= r.state == Rat::State::Run;
                        hid |= r.state == Rat::State::Hidden;
                    }
                return hid;
            });
            if (!ran)
                sim.dropPlayerAt(corner.x, corner.y, 0.0f); // (back off and try another)
        }
        check(ran || hid, "a rat bolts when you come near", ran ? 1 : hid ? 2 : 0);
        check(hid, "and dives down its burrow", hid);
        check(city.ratSqueaks() > 0, "squeaking as they go", city.ratSqueaks());
        if (g_audio->ratSqueaks() == 0) {
            const glm::vec3 f = sim.player().feet();
            const glm::vec2 q = city.lastSqueak();
            std::printf("    (no squeak heard: nearest %.1f m flat; player %.1f %.1f %.1f, ground %.1f; last squeak %.1f %.1f, in car %d)\n",
                        g_audio->nearestSqueak(), f.x, f.y, f.z, sim.world().groundHeight({f.x, f.z}), q.x, q.y,
                        sim.playerCar() ? 1 : 0);
        }
        check(g_audio->ratSqueaks() > 0, "squeaks heard (recorded)", g_audio->ratSqueaks());

        // The baiter.
        sim.dropPlayerAt(corner.x, corner.y, 0.0f);
        run(sim, 2.0f);
        const int baitedBefore = city.burrowsBaitedTotal();
        const bool sent = sim.sendCityCrew(CrewKind::Rodent);
        check(sent, "the Bureau of Rodent Control sent a baiter", sent);
        const Crew* crew = crewOf(city, CrewKind::Rodent);
        const int cbx = crew ? crew->bx : bx, cbz = crew ? crew->bz : bz;
        const uint32_t crewId = crew ? crew->id : 0;
        bool kneeled = false;
        run(sim, 400.0f, [&] {
            const Crew* c = crewById(city, crewId);
            if (!c)
                return true;
            for (uint32_t id : c->people)
                if (const Pedestrian* p = sim.pedestrians().find(id))
                    kneeled |= p->orders.action == Pedestrian::Action::Kneel;
            return c->phase == Crew::Phase::Leaving;
        });
        const auto& baitHoles = city.ratBurrows(w, cbx, cbz);
        int stamped = 0;
        for (const glm::vec2& b : baitHoles)
            stamped += city.burrowBaited(b);
        check(kneeled, "he knelt at each hole to pour the bait", kneeled);
        check(stamped == int(baitHoles.size()) && stamped > 0, "every burrow baited and stamped shut", stamped);
        check(city.burrowsBaitedTotal() - baitedBefore == int(baitHoles.size()), "one visit per burrow", city.burrowsBaitedTotal() - baitedBefore);
        check(city.blockBaited(cbx, cbz), "the block's down as baited", city.blockBaited(cbx, cbz));
        check(heardEvent(CityEvent::Kind::Message), "you're told the block was baited", 0.0);
        // Days later, at night again: hardly a rat.
        if (cbx == bx && cbz == bz) {
            city.ageBaiting(6);
            sim.dropPlayerAt(corner.x, corner.y, 0.0f);
            // (The ones already out run home first: count once they've had time to get there.)
            int later = 0;
            const float from = sim.time() + 15.0f;
            run(sim, 25.0f, [&] {
                if (sim.time() >= from)
                    later = std::max(later, ratsOn());
                return false;
            });
            check(later < out, "a week on, the rats have died off", later);
        }
    }

    std::printf("Building site crews rebuild a wrecked house:\n");
    stateSum(sim, "Building site crews rebuild a wrecked house");
    freshScene(sim); // (earlier scenes' wrecks, fires and crowds would bleed into this one)
    {
        using construction::Site;
        using construction::Stage;
        construction::ConstructionSystem& sites = sim.construction();
        sites.cityWork = false; // (just the one site: the city's own renovations wait)
        // Earlier scenes leave wrecks burning round here: a car going up must not send the
        // watcher to hospital (out of sight, the crews tidy up and the lift never happens).
        sim.godMode = true;
        // The next morning, just after seven.
        const float hour = float(std::fmod(sim.body().clock(), 24.0));
        sim.body().passTime(std::fmod(7.05f - hour + 24.0f, 24.0f), false);
        auto watchSpot = [](const Site& s) {
            const glm::vec2 out = s.gate - s.centre;
            const glm::vec2 dir = glm::length(out) > 1e-3f ? glm::normalize(out) : glm::vec2(0.0f, 1.0f);
            const glm::vec2 lim = glm::max(s.halfSize - glm::vec2(1.0f), glm::vec2(0.5f));
            return glm::clamp(s.centre + dir * 1000.0f, s.centre - lim, s.centre + lim);
        };
        auto siteOf = [&](uint32_t id) -> const Site* {
            for (const Site& s : sites.sites())
                if (s.id == id)
                    return &s;
            return nullptr;
        };
        const uint32_t id = sim.startRebuildNear(150.0f, int(Stage::Debris));
        check(id != 0, "a wrecked house near here to rebuild", id);
        const Site* site = siteOf(id);
        if (site) {
            // Watch from just inside the fence on the street side (out of the trucks' way).
            const glm::vec2 at = watchSpot(*site);
            sim.dropPlayerAt(at.x, at.y, 0.0f);
        }
        // The city hands out crews once a second: at this speed a site nobody has taken on yet would see to itself first.
        run(sim, 5.0f, [&] {
            const Site* s = siteOf(id);
            return !s || s->crewed;
        });
        sites.speed = 150.0f; // (the stages' own working hours go by fast; the crews don't)
        int maxStage = site ? int(site->stage) : 0;
        bool crewedSeen = false, hammering = false, atSpot = false, kneeling = false, dumpTruck = false, fillTipped = false;
        float heapSeen = 0.0f, heapSolid = 0.0f;
        bool mixerCame = false, chuteOut = false, excavatorDug = false;
        int maxLoads = 0, stagesSeen = 0, lastStage = -1;
        const int needsBefore = city.siteNeedsMet(), forcedBefore = city.siteNeedsForced(), poursBefore = city.sitePours();
        const int bucketsBefore = city.bucketsDumped(), dumpsHeardBefore = g_audio->rubbleDumps();
        const float took = run(sim, 1150.0f, [&] {
            const Site* s = siteOf(id);
            if (!s || s->stage == Stage::Done)
                return true;
            if (int(s->stage) != lastStage) {
                std::printf("    stage %s at %.0f s (%.2f h)\n", construction::stageName(s->stage), double(sim.time()),
                            std::fmod(sim.body().clock(), 24.0));
                lastStage = int(s->stage);
                ++stagesSeen;
            }
            maxStage = std::max(maxStage, int(s->stage));
            crewedSeen |= s->crewed;
            for (const Excavator& e : city.excavators())
                if (e.site == id && e.cycles >= 2)
                    excavatorDug = true;
            for (const auto& c : city.crews()) {
                if (c->kind != CrewKind::Construction || c->site != id)
                    continue;
                const TrafficAgent* a = sim.traffic().findAgent(c->agent);
                const Livery livery = a && a->model >= 0 ? carCatalogue()[size_t(a->model)].livery : Livery::None;
                if (c->bring == construction::Haul && std::getenv("CITY_HAUL")) {
                    static int lastPhase = -1;
                    if (int(c->phase) != lastPhase) {
                        lastPhase = int(c->phase);
                        std::printf("    haul crew %u phase %d loaded %d loads %d livery %d at %.0f s\n", c->id, lastPhase, int(c->loaded), c->loads, int(livery), double(sim.time()));
                    }
                }
                if (c->bring == construction::Haul && livery == Livery::DumpTruck) {
                    dumpTruck |= c->phase == Crew::Phase::Working;
                    if (!c->loaded)
                        maxLoads = std::max(maxLoads, c->loads);
                    fillTipped |= c->loaded && c->tip >= 0.9f;
                }
                for (const LoadHeap& h : sim.cars().heaps())
                    if (h.kind == 1) {
                        heapSeen = std::max(heapSeen, h.volume);
                        if (!h.body.IsInvalid())
                            heapSolid = std::max(heapSolid, h.volume);
                    }
                if (c->bring == construction::Pour && livery == Livery::Mixer && c->phase == Crew::Phase::Working) {
                    mixerCame = true;
                    chuteOut |= c->chute >= 1.0f;
                }
                if (c->bring == construction::Crew)
                    for (uint32_t pid : c->people)
                        if (const Pedestrian* p = sim.pedestrians().find(pid)) {
                            hammering |= p->activity == motion::Activity::Hammer && p->orders.action == Pedestrian::Action::Work;
                            kneeling |= p->orders.action == Pedestrian::Action::Kneel;
                            for (const glm::vec3& spot : s->workSpots)
                                atSpot |= glm::length(glm::vec2(p->position.x - spot.x, p->position.z - spot.z)) < 3.0f;
                        }
            }
            return false;
        });
        const Site* after = siteOf(id);
        check(crewedSeen, "the site was crewed (no self-serve while the trucks are there)", crewedSeen);
        check(excavatorDug, "an excavator dug out the ruin", excavatorDug);
        check(dumpTruck, "a Ironhead dump truck came for the debris", dumpTruck);
        check(maxLoads >= CityServices::kTruckLoads, "the excavator filled its body, bucket by bucket", maxLoads);
        check(city.bucketsDumped() > bucketsBefore, "buckets of debris swung into the truck", city.bucketsDumped() - bucketsBefore);
        check(g_audio->rubbleDumps() > dumpsHeardBefore, "the debris heard crashing into the body (recorded)", g_audio->rubbleDumps() - dumpsHeardBefore);
        check(atSpot, "builders went to the site's work spots", atSpot);
        check(hammering, "and hammered away", hammering);
        check(kneeling, "one down on a knee at the footings", kneeling);
        check(mixerCame && chuteOut, "a ready-mix truck swung its chute out over the forms", chuteOut);
        check(city.sitePours() > poursBefore, "the footings poured", city.sitePours() - poursBefore);
        check(g_mixer > 0.2f, "the drum heard turning (recorded)", g_mixer);
        check(fillTipped, "a dump truck tipped fill for the yard", fillTipped);
        // (vvslov's dump truck pours it out over the tail: a heap on the ground, solid once the truck's clear of it.)
        if (heapSeen > 0.0f || std::getenv("CITY_HEAP")) {
            check(heapSeen > 3.0f, "the fill lies in a heap where it was tipped (m3)", heapSeen);
            check(heapSolid > 3.0f, "and the heap is solid once the truck has pulled off it (m3)", heapSolid);
        }
        check(stagesSeen >= 6, "stage after stage", stagesSeen);
        check(!after || after->stage == Stage::Done, "the house was built again (stages)", maxStage);
        check(city.siteNeedsMet() - needsBefore >= 8, "every need met by a real crew", city.siteNeedsMet() - needsBefore);
        check(city.siteNeedsForced() - forcedBefore <= 1, "hardly any done without them (logged why)", city.siteNeedsForced() - forcedBefore);
        std::printf("    (%.0f s of game time)\n", double(took));

        // A boom truck for a lift: outriggers, the boom up and round, loads swung off its deck.
        // (On a clean slate: the last scene's trucks and wrecks can leave fires and exploding cars
        // round the corner, which on some machines took the rigger out.)
        sim.resetAfterStressTest();
        run(sim, 2.0f);
        const uint32_t liftSite = sim.startRebuildNear(150.0f, int(Stage::Debris));
        const Site* ls = siteOf(liftSite);
        if (ls) {
            const glm::vec2 at = watchSpot(*ls);
            sim.dropPlayerAt(at.x, at.y, 0.0f);
        }
        sites.speed = 0.0f; // (hold the stage: just the lift)
        const int liftsBefore = city.siteLifts();
        const bool sent = ls && city.sendSiteCrew(w, sim.traffic(), sim.pedestrians(), sites, liftSite, construction::Lift);
        check(sent, "a boom truck was sent", sent);
        float legs = 0.0f, rise = 0.0f;
        bool hooked = false, signalled = false, boomTruck = false;
        size_t crewMost = 0, crewLeast = 99;
        run(sim, 720.0f, [&] {
            const Crew* c = nullptr;
            for (const auto& cp : city.crews())
                if (cp->kind == CrewKind::Construction && cp->site == liftSite && cp->bring == construction::Lift)
                    c = cp.get();
            if (!c)
                return city.siteLifts() > liftsBefore;
            if (const TrafficAgent* a = sim.traffic().findAgent(c->agent))
                boomTruck |= a->model >= 0 && carCatalogue()[size_t(a->model)].livery == Livery::BoomTruck;
            legs = std::max(legs, c->outriggers);
            rise = std::max(rise, c->rise);
            hooked |= c->hookLoaded;
            if (c->phase == Crew::Phase::Working) {
                crewMost = std::max(crewMost, c->people.size());
                crewLeast = std::min(crewLeast, c->people.size());
            }
            for (uint32_t pid : c->people)
                if (const Pedestrian* p = sim.pedestrians().find(pid))
                    signalled |= p->activity == motion::Activity::DirectTraffic;
            return c->phase == Crew::Phase::Leaving;
        });
        check(boomTruck, "the Liftway boom truck", boomTruck);
        check(legs >= 1.0f, "outriggers down", legs);
        check(rise >= 1.0f, "the boom raised and run out", rise);
        check(hooked, "loads hooked on off the deck", hooked);
        // (If the rigger was hurt and lost, the operator works blind after two minutes: logged.)
        const bool riggerLost = crewMost > 0 && crewLeast < crewMost;
        check(signalled || riggerLost, "a rigger signalling the operator", signalled ? 1 : riggerLost ? 2 : 0);
        check(city.siteLifts() > liftsBefore, "the lifts set down on the lot", city.siteLifts() - liftsBefore);

        // Out of sight, a site goes on by itself (no trucks are sent there). (In working hours.)
        sites.speed = 0.0f;
        const float nowHour = float(std::fmod(sim.body().clock(), 24.0));
        if (nowHour > 15.0f || nowHour < 7.0f)
            sim.body().passTime(std::fmod(8.0f - nowHour + 24.0f, 24.0f), false);
        const glm::vec3 me = sim.player().feet();
        sim.dropPlayerAt(me.x + 700.0f, me.z, 0.0f);
        run(sim, 5.0f);
        const Site* far = siteOf(liftSite);
        const int farStage = far ? int(far->stage) : 0;
        sites.speed = 40.0f;
        bool crewsThere = false;
        run(sim, 120.0f, [&] {
            for (const auto& c : city.crews())
                crewsThere |= c->kind == CrewKind::Construction && c->site == liftSite && c->phase != Crew::Phase::Leaving;
            const Site* s = siteOf(liftSite);
            return !s || s->stage == Stage::Done || int(s->stage) >= farStage + 2;
        });
        const Site* farAfter = siteOf(liftSite);
        check(!farAfter || !farAfter->crewed, "out of sight it's no longer crewed", farAfter ? farAfter->crewed : 0);
        check(!farAfter || farAfter->stage == Stage::Done || int(farAfter->stage) >= farStage + 2, "and it carries on serving itself",
              farAfter ? int(farAfter->stage) - farStage : 9);
        check(!crewsThere, "with no trucks sent to it", crewsThere);
        sites.speed = 1.0f;
        sites.cityWork = true;
        sim.godMode = false;
    }

    std::printf("The medical examiner takes a body away:\n");
    stateSum(sim, "The medical examiner takes a body away");
    freshScene(sim); // (earlier scenes' wrecks, fires and crowds would bleed into this one)
    {
        g_events.clear();
        sim.godMode = true; // (the player only watches)
        // Someone shot dead on the sidewalk near the player. (Not out in the road crossing it: on
        // Windows a body left in a traffic lane was never reached, and no van came.)
        const glm::vec3 me = sim.player().feet();
        auto onSidewalk = [&](const glm::vec3& p) {
            const glm::vec2 lo = w.blockMin(w.blockX(p.x), w.blockZ(p.z)), hi = lo + glm::vec2(w.settings().blockSize);
            return p.x > lo.x + 0.3f && p.z > lo.y + 0.3f && p.x < hi.x - 0.3f && p.z < hi.y - 0.3f;
        };
        Pedestrian* victim = nullptr;
        float best = 60.0f;
        for (const auto& p : sim.pedestrians().people())
            if ((p->state == Pedestrian::State::Walking || p->state == Pedestrian::State::Idle) && p->role == Pedestrian::Role::Civilian &&
                !p->keep && !p->stationed && !p->dog && onSidewalk(p->position) && glm::length(p->position - me) > 6.0f &&
                glm::length(p->position - me) < best) {
                best = glm::length(p->position - me);
                victim = p.get();
            }
        check(victim != nullptr, "someone near the player", best);
        if (victim)
            std::printf("    (victim at %.1f %.1f, player at %.1f %.1f)\n", double(victim->position.x), double(victim->position.z), double(me.x), double(me.z));
        if (victim && best > 25.0f) {
            // Near enough to hear the shutter and the zip (heard out to 35-40 m).
            const glm::vec2 to = glm::normalize(glm::vec2(me.x - victim->position.x, me.z - victim->position.z));
            const glm::vec3 at = victim->position + glm::vec3(to.x, 0.0f, to.y) * 15.0f;
            sim.dropPlayerAt(at.x, at.z, 0.0f, victim->position.y + 2.0f);
            std::printf("    (Teo moved up to 15 m from the victim)\n");
        }
        if (victim) {
            const uint32_t id = victim->id;
            sim.pedestrians().wound(*victim, redline::physics::Head, sandbox::damage::Cause::Bullet, 3.0f, glm::vec3(0.0f),
                                    victim->bones[redline::physics::Head].position, sandbox::damage::Organ::Brain, -1);
            const Pedestrian* v = sim.pedestrians().find(id);
            check(v && v->wounds.dead, "killed outright", v ? v->wounds.dead : 0);
            const int removed = city.bodiesRemoved(), photos = city.photosTaken(), zips = city.bagsZipped();
            const int shutters = g_audio->shutters(), zipsHeard = g_audio->zips();
            bool van = false, photographed = false, kneeling = false, cot = false, bagOnCot = false, wheeled = false, coronerModel = false;
            glm::vec3 cotFrom{0.0f};
            const float shotAt = sim.time();
            int handTries = 0; // (sent by hand at 2 and 4 minutes)
            float zipFrom = -1.0f; // (the nearest examiner from Teo when the bag zipped)
            const float took = run(sim, 900.0f, [&] {
                const Crew* c = nullptr;
                for (const auto& cp : city.crews())
                    if (cp->kind == CrewKind::Coroner && cp->body == id)
                        c = cp.get();
                // The paramedics normally call the van in, but their ambulance can be held up in
                // the traffic and wrecks around (on Windows one never got there in 10 minutes):
                // after two minutes, call it in from here as the dev menu would.
                // (Sent for this body by name: the dev menu's "nearest body" can pick another one, or none.)
                if (!c && handTries < 2 && sim.time() - shotAt > 120.0f * float(handTries + 1) && sim.pedestrians().find(id)) {
                    const Pedestrian* b = sim.pedestrians().find(id);
                    std::printf("    (no van called yet at %.0f s: sending the medical examiner; body dead %d hidden %d keep %d)\n",
                                double(sim.time() - shotAt), int(b->wounds.dead), int(b->hidden), int(b->keep));
                    if (!city.sendCoroner(w, sim.traffic(), sim.pedestrians(), id))
                        std::printf("    (the van couldn't be sent)\n");
                    ++handTries;
                }
                if (c) {
                    van = true;
                    // Teo stays in earshot of the work (35 m for the zip): something in the long
                    // wait (a fight, a panic, a car) can carry him off, and the van can stop well
                    // short of where he stood.
                    if (!c->bagged && !c->people.empty())
                        if (const Pedestrian* b = sim.pedestrians().find(id)) {
                            const glm::vec3 feet = sim.player().feet();
                            const glm::vec2 off(feet.x - b->position.x, feet.z - b->position.z);
                            if (glm::length(off) > 18.0f) {
                                const glm::vec2 to = glm::normalize(off);
                                sim.dropPlayerAt(b->position.x + to.x * 12.0f, b->position.z + to.y * 12.0f, 0.0f, b->position.y + 2.5f);
                                std::printf("    (Teo was %.0f m from the body: moved back to 12 m)\n", double(glm::length(off)));
                            }
                        }
                    if (city.bagsZipped() > zips && zipFrom < 0.0f) {
                        zipFrom = 1e9f;
                        for (uint32_t pid : c->people)
                            if (const Pedestrian* p = sim.pedestrians().find(pid); p && !p->hidden)
                                zipFrom = std::min(zipFrom, glm::length(p->position - sim.player().feet()));
                    }
                    if (const TrafficAgent* a = sim.traffic().findAgent(c->agent))
                        coronerModel |= a->model >= 0 && carCatalogue()[size_t(a->model)].livery == Livery::Coroner;
                    for (uint32_t pid : c->people)
                        if (const Pedestrian* p = sim.pedestrians().find(pid)) {
                            photographed |= p->activity == motion::Activity::PhoneText;
                            kneeling |= p->orders.action == Pedestrian::Action::Kneel;
                        }
                    if (c->cotOut && !cot) {
                        cot = true;
                        cotFrom = c->cot;
                    }
                    if (c->cotOut && c->bagged) {
                        bagOnCot = true;
                        wheeled |= glm::length(c->cot - cotFrom) > 1.5f;
                    }
                }
                return city.bodiesRemoved() > removed && !sim.pedestrians().find(id);
            });
            check(van, "a medical examiner's van came", took);
            check(coronerModel, "the Garrity removal van", coronerModel);
            check(city.photosTaken() - photos >= 4, "the body photographed from round about", city.photosTaken() - photos);
            check(photographed, "camera up to the eye", photographed);
            check(kneeling, "an investigator down beside the body", kneeling);
            check(g_audio->shutters() > shutters, "the shutter heard (recorded)", g_audio->shutters() - shutters);
            check(cot, "the cot came out of the back", cot);
            check(city.bagsZipped() > zips && bagOnCot, "the body bagged on the cot", city.bagsZipped() - zips);
            check(g_audio->zips() > zipsHeard, "the zip heard (recorded)", g_audio->zips() - zipsHeard);
            if (g_audio->zips() <= zipsHeard)
                std::printf("    (the nearest examiner was %.1f m from Teo when the bag zipped)\n", double(zipFrom));
            check(wheeled, "wheeled to the van", wheeled);
            check(city.bodiesRemoved() > removed && !sim.pedestrians().find(id), "and driven to the morgue", took);
            check(heardEvent(CityEvent::Kind::Message), "you're told", 0.0);
        }
        sim.godMode = false;
    }

    std::printf("A mail carrier walks a block of houses:\n");
    stateSum(sim, "A mail carrier walks a block of houses");
    freshScene(sim); // (earlier scenes' wrecks, fires and crowds would bleed into this one)
    {
        // Monday to Saturday, from 10 AM: the next mail morning, a little after ten.
        const float hour = float(std::fmod(sim.body().clock(), 24.0));
        sim.body().passTime(std::fmod(10.5f - hour + 24.0f, 24.0f), false);
        if (sandbox::city::weekday(sim.body().clock()) == 6)
            sim.body().passTime(24.0f, false);
        int bx = 0, bz = 0;
        const glm::vec3 me = sim.player().feet();
        const bool houses = findHouses(w, city, glm::vec2(me.x, me.z), 4, bx, bz);
        check(houses, "a block of houses", houses);
        if (houses) {
            const glm::vec2 mid = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
            // Stand on the corner, out of the truck's way.
            const glm::vec2 corner = w.blockMin(bx, bz) - glm::vec2(1.5f);
            sim.dropPlayerAt(corner.x, corner.y, 0.0f);
            run(sim, 2.0f);
            const int delivered = city.mailDelivered(), lids = g_audio->mailboxLids();
            const bool sent = city.sendMailCarrier(w, sim.traffic(), sim.pedestrians(), mid);
            check(sent, "a carrier sent", sent);
            bool mailTruck = false, posting = false, satchelOut = false, leftOff = false, nearFirst = false;
            uint32_t crewId = 0;
            size_t houseCount = 0;
            const float took = run(sim, 600.0f, [&] {
                const Crew* c = crewId ? crewById(city, crewId) : crewOf(city, CrewKind::Mail);
                if (!c)
                    return crewId != 0;
                crewId = c->id;
                if (const TrafficAgent* a = sim.traffic().findAgent(c->agent)) {
                    mailTruck |= a->model >= 0 && carCatalogue()[size_t(a->model)].livery == Livery::Mail;
                    houseCount = std::max(houseCount, c->mailStops.size());
                }
                // Walk over to the first house on the round, to be in earshot of its mailbox
                // (from the corner, the far side of a big block is out of earshot).
                if (!nearFirst && !c->mailStops.empty() && !c->mailDoors.empty()) {
                    const glm::vec2 stand = c->mailStops.front(), out = stand - c->mailDoors.front();
                    const glm::vec2 at = stand + (glm::length(out) > 0.01f ? glm::normalize(out) : glm::vec2(1.0f, 0.0f)) * 3.0f;
                    sim.dropPlayerAt(at.x, at.y, 0.0f);
                    nearFirst = true;
                }
                for (uint32_t pid : c->people)
                    if (const Pedestrian* p = sim.pedestrians().find(pid)) {
                        satchelOut |= !p->hidden;
                        posting |= p->activity == motion::Activity::WashWindow;
                    }
                leftOff |= c->phase == Crew::Phase::Leaving;
                return leftOff;
            });
            check(mailTruck, "the Postline delivery truck", mailTruck);
            check(satchelOut, "the carrier out with the satchel", satchelOut);
            check(posting, "mail into the boxes", posting);
            check(houseCount >= 2 && city.mailDelivered() - delivered >= int(houseCount), "every house round the block",
                  city.mailDelivered() - delivered);
            check(g_audio->mailboxLids() > lids, "mailbox lids heard (recorded)", g_audio->mailboxLids() - lids);
            check(leftOff, "back in the truck and on to the next block", took);
        }
    }

    std::printf("No school buses (the schools are shut):\n");
    stateSum(sim, "No school buses (the schools are shut)");
    freshScene(sim);
    {
        // A school day's afternoon, when the buses used to run (Monday to Friday, 2:15-4:15 PM):
        // with the city's own runs on, no school bus comes out.
        const float hour = float(std::fmod(sim.body().clock(), 24.0));
        sim.body().passTime(std::fmod(14.6f - hour + 24.0f, 24.0f), false);
        while (sandbox::city::weekday(sim.body().clock()) >= 5)
            sim.body().passTime(24.0f, false);
        city.scheduledRuns = true;
        bool seen = false;
        run(sim, 120.0f, [&] {
            seen |= crewOf(city, CrewKind::SchoolBus) != nullptr;
            return false;
        });
        city.scheduledRuns = false;
        check(!city.schoolBusHours(), "no school bus hours on a school day", float(std::fmod(sim.body().clock(), 24.0)));
        check(!seen, "no school bus sent out", seen);
    }

    std::printf("A city bus works its stops:\n");
    stateSum(sim, "A city bus works its stops");
    freshScene(sim);
    {
        // Mid-morning, on the transit buses' hours.
        const float hour = float(std::fmod(sim.body().clock(), 24.0));
        sim.body().passTime(std::fmod(10.5f - hour + 24.0f, 24.0f), false);
        run(sim, 1.5f);
        check(city.transitHours(), "transit hours", float(std::fmod(sim.body().clock(), 24.0)));
        const int stops = city.transitStopsMade();
        const bool sent = crewOf(city, CrewKind::Transit) != nullptr ||
                          city.sendTransitBus(w, sim.traffic(), glm::vec2(sim.player().feet().x, sim.player().feet().z));
        bool haveBus = false; // (a clone without vvslov's bus pack has none, and the city sends none)
        for (const CarDesign& d : carCatalogue())
            haveBus |= d.transitBus;
        check(sent || !haveBus, "a bus on its route", sent);
        bool newBus = false, kneeled = false, doorsOpen = false, leaving = false, pushed = false;
        glm::vec3 pushedAt{0.0f};
        size_t pushedStop = 0;
        float rolled = 0.0f;
        uint32_t crewId = 0;
        const float took = run(sim, 900.0f, [&] {
            const Crew* c = crewId ? crewById(city, crewId) : crewOf(city, CrewKind::Transit);
            if (!c)
                return crewId != 0;
            crewId = c->id;
            const TrafficAgent* bus = sim.traffic().findAgent(c->agent);
            if (!bus)
                return false;
            newBus |= bus->model >= 0 && carCatalogue()[size_t(bus->model)].transitBus;
            // At its first stop, someone backs into it: knocked rolling backwards, the held bus stands on what
            // stops it (rolling back, its brake pedal would be reverse) and stays at the stop.
            if (c->phase == Crew::Phase::Working && bus->car && bus->car->vehicle && !pushed) {
                pushed = true;
                pushedAt = bus->car->current.position;
                const glm::vec3 back{-std::sin(bus->yaw) * 2.5f, 0.0f, -std::cos(bus->yaw) * 2.5f};
                sim.physics().bodies().SetLinearVelocity(bus->car->vehicle->body(), JPH::Vec3(back.x, back.y, back.z));
            }
            if (pushed && c->phase == Crew::Phase::Working && bus->car && c->busAt == pushedStop)
                rolled = std::max(rolled, glm::length(bus->car->current.position - pushedAt));
            if (!pushed)
                pushedStop = c->busAt;
            kneeled |= c->kneel > 0.95f;
            doorsOpen |= c->kneel > 0.95f && c->doors > 0.95f;
            leaving |= c->phase == Crew::Phase::Leaving;
            return leaving;
        });
        if (sent) {
            check(newBus, "the Metroline 40 transit bus", newBus);
            check(kneeled && doorsOpen, "stopped: kneeled, doors open", kneeled && doorsOpen);
            check(city.transitStopsMade() > stops, "stops made", city.transitStopsMade() - stops);
            check(leaving, "doors shut, up and away", took);
            // (A bus far from the player is driven without a physics body and can't be pushed: nothing to check.)
            check(!pushed || rolled < 3.0f, "knocked backwards at a stop, it stays put (m)", rolled);
        }
    }

    std::printf("A bus held up behind a car that won't move, Teo beside it:\n");
    stateSum(sim, "A bus held up behind a car that won't move");
    freshScene(sim);
    {
        // (Bus 40 on Windows CI: 16 minutes behind a stopped car, Teo 4 m away. Every way out of a jam
        // used to wait for the player to look away; in plain sight it has to drive its way out.)
        int busModel = -1;
        for (size_t i = 0; i < carCatalogue().size() && busModel < 0; ++i)
            if (carCatalogue()[i].transitBus)
                busModel = int(i);
        const glm::vec3 me = sim.player().feet();
        TrafficSystem& traffic = sim.traffic();
        // The bus first, then a car stopped in its lane ahead (same road: the bus starts near its beginning).
        TrafficAgent* bus = busModel >= 0 ? traffic.spawnService(w, busModel, 0, glm::vec2(me.x, me.z), glm::vec2(me.x + 400.0f, me.z), 0x7E0040u) : nullptr;
        const uint32_t busId = bus ? bus->id : 0;
        TrafficAgent* stopped = nullptr;
        glm::vec2 f{0.0f, 1.0f}, at{0.0f};
        if (bus) {
            bus->orders.speedCap = 12.5f;
            bus->hold = true; // (until its model has loaded and it's a real car beside Teo)
            f = glm::vec2(std::sin(bus->yaw), std::cos(bus->yaw));
            const glm::vec2 b{bus->position.x, bus->position.z};
            const glm::vec2 right{-f.y, f.x};
            sim.dropPlayerAt(b.x + right.x * 6.5f, b.y + right.y * 6.5f, 0.0f); // (on the pavement beside it)
            run(sim, 30.0f, [&] {
                const TrafficAgent* bb = traffic.findAgent(busId);
                return !bb || bb->car != nullptr;
            });
            if (TrafficAgent* bb = traffic.findAgent(busId)) {
                // 20 m on along the bus's own lane (not along its heading: a road that bends or meets a junction
                // within 20 m would put the car on another street, and the bus would turn off before reaching it).
                glm::vec2 spot = b + f * 20.0f, ahead = f;
                for (size_t k = 1; k < bb->path.size() && k < bb->pathS.size(); ++k)
                    if (bb->pathS[k] >= bb->s + 20.0f) {
                        const float t = std::clamp((bb->s + 20.0f - bb->pathS[k - 1]) / std::max(bb->pathS[k] - bb->pathS[k - 1], 1e-3f), 0.0f, 1.0f);
                        spot = glm::mix(bb->path[k - 1], bb->path[k], t);
                        ahead = glm::normalize(bb->path[k] - bb->path[k - 1]);
                        break;
                    }
                // (Headed for a spot just past it: a far destination makes spawnService start it at the junction nearest
                // that, on the next road over.)
                stopped = traffic.spawnService(w, 0, 0, spot, spot + ahead * 2.0f, 0);
                if (stopped && glm::length(glm::vec2(stopped->position.x, stopped->position.z) - spot) > 3.0f)
                    std::printf("    the car started at %.1f %.1f, not at %.1f %.1f on the bus's lane\n", double(stopped->position.x),
                                double(stopped->position.z), double(spot.x), double(spot.y));
                if (stopped)
                    f = glm::vec2(std::sin(stopped->yaw), std::cos(stopped->yaw)); // (measured along the stopped car's lane)
                bb->hold = false;
            }
        }
        if (stopped) {
            stopped->orders.active = false;
            stopped->hold = true; // (engine running, going nowhere)
            const uint32_t stoppedId = stopped->id;
            at = glm::vec2(stopped->position.x, stopped->position.z);
            bool sameLane = false, alwaysCar = true, jumped = false, carStays = true, sawCar = false;
            float past = -1e9f;
            glm::vec2 last{0.0f};
            const Car* lastCar = nullptr;
            run(sim, 150.0f, [&] {
                const TrafficAgent* bb = traffic.findAgent(busId);
                const TrafficAgent* ss = traffic.findAgent(stoppedId);
                carStays &= ss != nullptr;
                if (!bb || !ss)
                    return true;
                // (Where the body really is: the agent's own copy is read once a traffic step.)
                const glm::vec3 b3 = bb->car ? bb->car->current.position : bb->position;
                const glm::vec2 b{b3.x, b3.z}, sp{ss->position.x, ss->position.z};
                if (bb->car)
                    sawCar = true;
                else if (sawCar)
                    alwaysCar = false;
                if (last != glm::vec2(0.0f) && glm::length(b - last) > 8.0f) { // (looked at every half second: a bus at its 12.5 m/s cap covers 6 m)
                    if (!jumped)
                        std::printf("    the bus jumped from %.1f %.1f to %.1f %.1f (%s, %s, %.1f m/s, its body at %.1f %.1f)\n", double(last.x),
                                    double(last.y), double(b.x), double(b.y), bb->car ? "a car" : "a ghost",
                                    bb->car == lastCar ? "the same body" : "a new body", double(bb->speed),
                                    bb->car ? double(bb->car->current.position.x) : 0.0, bb->car ? double(bb->car->current.position.z) : 0.0);
                    jumped = true;
                }
                last = b;
                lastCar = bb->car;
                const float along = glm::dot(b - sp, f), across = std::abs(glm::dot(b - sp, glm::vec2(f.y, -f.x)));
                sameLane |= along < -8.0f && across < 1.0f;
                past = std::max(past, along);
                return along > bb->halfLength + ss->halfLength + 2.0f;
            });
            if (!(sameLane && sawCar))
                if (const TrafficAgent* bb = traffic.findAgent(busId))
                    std::printf("    bus %s at %.1f %.1f yaw %.2f, the car at %.1f %.1f yaw %.2f\n", bb->car ? "a car" : "a ghost",
                                double(bb->position.x), double(bb->position.z), double(bb->yaw), double(at.x), double(at.y),
                                double(std::atan2(f.x, f.y)));
            check(sameLane && sawCar, "the bus comes up behind it in its lane, a real car", sameLane);
            check(past > 8.0f, "it backs off and drives round it (m past the car)", past);
            if (!(alwaysCar && !jumped && carStays))
                std::printf("    the bus %s, %s, the car %s\n", alwaysCar ? "stayed a car" : "turned ghost", jumped ? "jumped" : "didn't jump",
                            carStays ? "stayed" : "vanished");
            check(alwaysCar && !jumped && carStays, "in plain sight: nothing vanishes or jumps", alwaysCar && !jumped && carStays);
            traffic.removeAgent(busId);
            traffic.removeAgent(stoppedId);
        } else if (busId) {
            traffic.removeAgent(busId);
        }
    }

    std::printf("A car stuck between a stopped car and a crew's pickup parked in the lane:\n");
    stateSum(sim, "A car stuck between a stopped car and a crew's pickup");
    freshScene(sim);
    {
        // (PR 389's CI: a car held up in front of a landscaping crew's parked pickup backed off to go round with
        // nothing checking its speed, hit the pickup at 27 km/h from 15 m and wrecked it, and the crew packed up.)
        int pickupModel = -1;
        for (size_t i = 0; i < carCatalogue().size() && pickupModel < 0; ++i)
            if (carCatalogue()[i].model == "G-1500" && carCatalogue()[i].livery == Livery::None)
                pickupModel = int(i);
        const glm::vec3 me = sim.player().feet();
        TrafficSystem& traffic = sim.traffic();
        // The pickup first (parked at its job), then the car in its lane ahead of it, then a car stopped for good
        // in front of that. (Each placed along the same road: it starts near its beginning.)
        uint32_t carId = 0, stoppedId = 0, truckId = 0;
        glm::vec2 f{0.0f, 1.0f};
        auto realCar = [&](uint32_t id) {
            run(sim, 30.0f, [&] {
                const TrafficAgent* t = traffic.findAgent(id);
                return !t || t->car != nullptr;
            });
            const TrafficAgent* t = traffic.findAgent(id);
            return t && t->car;
        };
        // (Up the block, clear of the corner: a crew parks along the kerb, not in the junction's mouth.)
        TrafficAgent* tr = nullptr;
        if (pickupModel >= 0)
            if (const TrafficAgent* probe = traffic.spawnService(w, pickupModel, 0, glm::vec2(me.x, me.z), glm::vec2(me.x + 400.0f, me.z), 0)) {
                const glm::vec2 at = glm::vec2(probe->position.x, probe->position.z) + glm::vec2(std::sin(probe->yaw), std::cos(probe->yaw)) * 24.0f;
                traffic.removeAgent(probe->id);
                tr = traffic.spawnService(w, pickupModel, 0, at, at + (glm::vec2(me.x + 400.0f, me.z) - glm::vec2(me.x, me.z)), 0x7E0050u);
            }
        if (tr) {
            tr->orders.active = false;
            tr->hold = true; // (at its job: the crew's out on the lawn)
            truckId = tr->id;
            f = glm::vec2(std::sin(tr->yaw), std::cos(tr->yaw));
            const glm::vec2 t{tr->position.x, tr->position.z}, right{-f.y, f.x};
            sim.dropPlayerAt(t.x + right.x * 6.5f + f.x * 8.0f, t.y + right.y * 6.5f + f.y * 8.0f, 0.0f);
            if (realCar(truckId))
                if (TrafficAgent* cc = traffic.spawnService(w, 0, 0, t + f * 11.0f, t + f * 400.0f, 0)) {
                    cc->hold = true;
                    carId = cc->id;
                    if (realCar(carId))
                        if (TrafficAgent* st = traffic.spawnService(w, 0, 0, t + f * 20.0f, t + f * 400.0f, 0)) {
                            st->orders.active = false;
                            st->hold = true;
                            stoppedId = st->id;
                            if (TrafficAgent* c2 = traffic.findAgent(carId))
                                c2->hold = false;
                        }
                }
        }
        check(carId && stoppedId && truckId, "a stopped car ahead, the crew's pickup parked behind", carId && stoppedId && truckId);
        if (carId && stoppedId && truckId) {
            glm::vec2 truckAt{0.0f};
            float gap = 1e9f, truckMoved = 0.0f;
            bool backedOff = false;
            run(sim, 150.0f, [&] {
                const TrafficAgent* cc = traffic.findAgent(carId);
                const TrafficAgent* tr = traffic.findAgent(truckId);
                if (!cc || !tr || !cc->car || !tr->car)
                    return false;
                const glm::vec3 c3 = cc->car->current.position, t3 = tr->car->current.position;
                const glm::vec2 cp{c3.x, c3.z}, tp{t3.x, t3.z};
                if (truckAt == glm::vec2(0.0f)) {
                    truckAt = tp;
                    std::printf("    at the start: the car at %.1f %.1f, the pickup at %.1f %.1f (%.1f m apart, along %.1f)\n", double(cp.x),
                                double(cp.y), double(tp.x), double(tp.y), double(glm::length(cp - tp)), double(glm::dot(cp - tp, f)));
                }
                truckMoved = std::max(truckMoved, glm::length(tp - truckAt));
                const float along = glm::dot(cp - tp, f), across = std::abs(glm::dot(cp - tp, glm::vec2(f.y, -f.x)));
                if (across < cc->halfWidth + tr->halfWidth + 0.3f)
                    gap = std::min(gap, along - cc->halfLength - tr->halfLength);
                backedOff |= cc->workingFree;
                return false;
            });
            const TrafficAgent* tr = traffic.findAgent(truckId);
            std::printf("    %s; closest it came to the pickup %.2f m; the pickup moved %.2f m\n",
                        backedOff ? "it backed off" : "it never backed off", double(gap), double(truckMoved));
            check(tr && tr->car && truckMoved < 0.2f, "the parked pickup is never touched (m it moved)", truckMoved);
            check(gap > 2.0f, "the car keeps well clear of it, backing off or waiting (closest m)", gap);
            traffic.removeAgent(carId);
            traffic.removeAgent(stoppedId);
            traffic.removeAgent(truckId);
        } else {
            for (uint32_t id : {carId, stoppedId, truckId})
                if (id)
                    traffic.removeAgent(id);
        }
    }

    std::printf("A landscaping crew does a yard:\n");
    stateSum(sim, "A landscaping crew does a yard");
    freshScene(sim); // (earlier scenes' wrecks, fires and crowds would bleed into this one)
    {
        sim.weather().settleLeaves(0.0f); // (a mow, not a fall cleanup)
        // A weekday mid-morning (8 AM - 5 PM).
        const float hour = float(std::fmod(sim.body().clock(), 24.0));
        sim.body().passTime(std::fmod(10.0f - hour + 24.0f, 24.0f), false);
        while (sandbox::city::weekday(sim.body().clock()) >= 5)
            sim.body().passTime(24.0f, false);
        int bx = 0, bz = 0;
        const glm::vec3 me = sim.player().feet();
        const bool houses = findHouses(w, city, glm::vec2(me.x, me.z), 2, bx, bz);
        if (houses) {
            const glm::vec2 corner = w.blockMin(bx, bz) - glm::vec2(1.5f);
            sim.dropPlayerAt(corner.x, corner.y, 0.0f);
            run(sim, 2.0f);
        }
        const int yards = city.yardsDone();
        const bool sent = crewOf(city, CrewKind::Landscaper) != nullptr ||
                          city.sendLandscapers(w, sim.traffic(), sim.pedestrians(), glm::vec2(sim.player().feet().x, sim.player().feet().z));
        check(sent, "a crew sent", sent);
        bool pickup = false, rampDown = false, mowerOff = false, mowing = false, trimming = false, blowing = false, mowerBack = false;
        float mowerTravel = 0.0f, mowerHeard = 0.0f, trimmerHeard = 0.0f, blowerHeard = 0.0f;
        glm::vec2 lastMower{0.0f};
        uint32_t crewId = 0;
        const float took = run(sim, 900.0f, [&] {
            const Crew* c = crewId ? crewById(city, crewId) : crewOf(city, CrewKind::Landscaper);
            if (!c)
                return crewId != 0;
            crewId = c->id;
            if (const TrafficAgent* a = sim.traffic().findAgent(c->agent))
                pickup |= a->model >= 0;
            rampDown |= c->ramp > 0.95f;
            if (c->mowerOff) {
                mowerOff = true;
                if (c->mowing && lastMower != glm::vec2(0.0f))
                    mowerTravel += glm::length(c->mowerAt - lastMower);
                lastMower = c->mowerAt;
            } else if (mowerOff) {
                mowerBack = true;
            }
            mowing |= c->mowing;
            for (size_t i = 0; i < c->people.size(); ++i) {
                bool on = false;
                const int tool = CityServices::landscaperTool(*c, i, &on);
                trimming |= tool == 1 && on;
                blowing |= tool == 2 && on;
            }
            mowerHeard = std::max(mowerHeard, g_audio->mowerGain());
            trimmerHeard = std::max(trimmerHeard, g_audio->trimmerGain());
            blowerHeard = std::max(blowerHeard, g_audio->blowerGain());
            return c->phase == Crew::Phase::Leaving;
        });
        check(pickup, "the crew's pickup and trailer", pickup);
        check(rampDown && mowerOff, "the ramp down, the mower rolled off", rampDown && mowerOff);
        check(mowing && mowerTravel > 20.0f, "the mower round the yard", mowerTravel);
        check(trimming, "edging with the string trimmer", trimming);
        check(blowing, "blowing the clippings off the walk", blowing);
        check(mowerBack, "the mower back on the trailer", mowerBack);
        check(city.yardsDone() > yards, "the yard done", city.yardsDone() - yards);
        check(mowerHeard > 0.05f && trimmerHeard > 0.05f && blowerHeard > 0.05f, "mower, trimmer and blower heard (recorded)",
              std::min({mowerHeard, trimmerHeard, blowerHeard}));
        check(took < 900.0f, "packed up and driving on", took);
    }

    std::printf("A fall cleanup: raking, blowing and bagging leaves (autumn S11):\n");
    stateSum(sim, "A fall cleanup: raking, blowing and bagging leaves (autumn S11)");
    freshScene(sim);
    {
        // The crew's own scene: no street fights starting round them (on the runners a fight
        // nearby scattered the crew, or kept a worker from ever getting back to the job).
        sim.fightEnabled = false;
        sim.revengeEnabled = false;
        weather::WeatherSystem& wx = sim.weather();
        const float dayWas = wx.dayOfYear();
        wx.setDayOfYear(306.0f); // early November
        wx.settleLeaves(0.6f);
        const float hour = float(std::fmod(sim.body().clock(), 24.0));
        sim.body().passTime(std::fmod(10.0f - hour + 24.0f, 24.0f), false);
        while (sandbox::city::weekday(sim.body().clock()) >= 5)
            sim.body().passTime(24.0f, false);
        int bx = 0, bz = 0;
        const glm::vec3 me = sim.player().feet();
        if (findHouses(w, city, glm::vec2(me.x, me.z), 2, bx, bz)) {
            const glm::vec2 corner = w.blockMin(bx, bz) - glm::vec2(1.5f);
            sim.dropPlayerAt(corner.x, corner.y, 0.0f);
            run(sim, 2.0f);
        }
        wx.settleLeaves(0.6f); // (where the player is now)
        run(sim, 2.0f);
        check(city.fallCleanups(), "leaves down in November: fall cleanups", city.fallCleanups());
        const bool sent = crewOf(city, CrewKind::Landscaper) != nullptr ||
                          city.sendLandscapers(w, sim.traffic(), sim.pedestrians(), glm::vec2(sim.player().feet().x, sim.player().feet().z));
        check(sent, "a crew sent", sent);
        bool raking = false, lawnBlowing = false, mowerOff = false;
        float pile = 0.0f, blowerHeard = 0.0f, rakeHeard = 0.0f;
        int bags = 0;
        uint32_t crewId = 0;
        const float took = run(sim, 1600.0f, [&] {
            const Crew* c = crewId ? crewById(city, crewId) : crewOf(city, CrewKind::Landscaper);
            if (!c)
                return crewId != 0;
            crewId = c->id;
            mowerOff |= c->mowerOff;
            pile = std::max(pile, c->raked);
            bags = std::max(bags, c->bags);
            for (size_t i = 0; i < c->people.size(); ++i) {
                bool on = false;
                const int tool = CityServices::landscaperTool(*c, i, &on);
                raking |= tool == 3 && on;
                lawnBlowing |= tool == 2 && on && c->raked < 1.0f;
            }
            blowerHeard = std::max(blowerHeard, g_audio->blowerGain());
            rakeHeard = std::max(rakeHeard, g_audio->leafRakeGain());
            return c->phase == Crew::Phase::Leaving;
        });
        std::printf("    pile %.2f, %d bags, %.0f s\n", double(pile), bags, double(took));
        check(raking && rakeHeard > 0.02f, "raking the lawn (recorded rake)", rakeHeard);
        check(lawnBlowing && blowerHeard > 0.05f, "blowing the leaves across the lawn (recorded blower)", blowerHeard);
        check(!mowerOff, "no mowing in November", !mowerOff);
        check(pile >= 1.0f, "the leaves raked into a pile", pile);
        check(bags >= 2 && !city.leafBags().empty() && city.leafBags().back().count == bags, "paper lawn bags out at the kerb", bags);
        check(took < 1600.0f, "packed up and driving on", took);
        // The yard-waste pickup takes them the morning after next.
        sim.body().passTime(48.0f, false);
        run(sim, 2.0f);
        check(city.leafBags().empty(), "the bags picked up in a couple of days", double(city.leafBags().size()));
        wx.setDayOfYear(dayWas);
        wx.settleLeaves(0.0f);
        sim.fightEnabled = true;
        sim.revengeEnabled = true;
    }

    std::printf("Snow Command plows and salts a street:\n");
    stateSum(sim, "Snow Command plows and salts a street");
    {
        freshScene(sim);
        weather::WeatherSystem& wx = sim.weather();
        // A January morning after a storm: 15 cm down, ~2.5 inches packed on the streets, nobody round yet.
        wx.setDayOfYear(20.0f);
        wx.pushAnomaly(-4.0f);
        wx.frozen = true;
        wx.settleSnow(0.15f);
        wx.setRoadSnow(6.0f);
        {
            const glm::vec3 me = sim.player().feet();
            const int bx = w.blockX(me.x) + 2, bz = w.blockZ(me.z) - 2;
            const glm::vec2 mid = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f, 1.5f);
            sim.dropPlayerAt(mid.x, mid.y, 0.0f);
            run(sim, 3.0f);
        }
        const int passes = city.plowPasses(), salts = city.saltPasses();
        const bool sent = sim.sendCityCrew(CrewKind::SnowPlow);
        check(sent, "a plow-spreader was sent", sent);
        const Crew* crew = crewOf(city, CrewKind::SnowPlow);
        const uint32_t crewId = crew ? crew->id : 0;
        const Face face = crew ? crew->face : Face{};
        float bladeDown = 0.0f, spread = 0.0f, speed = 0.0f, traceAt = 0.0f, simTime = 0.0f;
        std::string trace; // what held it back, printed if it never got up to plowing speed
        const float took = run(sim, 300.0f, [&] {
            simTime += 1.0f / 60.0f;
            const Crew* c = crewById(city, crewId);
            if (c && c->phase == Crew::Phase::Working) {
                bladeDown = std::max(bladeDown, c->blade);
                spread = std::max(spread, c->spread);
                if (const TrafficAgent* a = sim.traffic().findAgent(c->agent)) {
                    if (c->phaseTime > 6.0f)
                        speed = std::max(speed, a->speed);
                    if (simTime >= traceAt) {
                        traceAt = simTime + 2.0f;
                        const glm::vec2 p{a->position.x, a->position.z}, f{std::sin(a->yaw), std::cos(a->yaw)};
                        char line[320];
                        std::snprintf(line, sizeof line, "    %.0f s working %.1f s: %.2f m/s, cap %.1f, squeeze %.1f, %s, blocked %.1f s",
                                      double(simTime), double(c->phaseTime), double(a->speed), double(a->orders.speedCap),
                                      double(a->squeeze), a->car ? "physics" : "ghost", double(a->blockedTime));
                        trace += line;
                        float nearest = 1e9f;
                        int nearestModel = -1;
                        for (const auto& o : sim.traffic().agents()) {
                            const glm::vec2 r = glm::vec2(o->position.x, o->position.z) - p;
                            if (o.get() != a && glm::dot(r, f) > 0.0f && glm::dot(r, f) < nearest &&
                                std::abs(r.x * f.y - r.y * f.x) < 2.5f) {
                                nearest = glm::dot(r, f);
                                nearestModel = o->model;
                            }
                        }
                        if (nearestModel >= 0)
                            std::snprintf(line, sizeof line, "; car ahead %.1f m (%s)", double(nearest),
                                          carCatalogue()[size_t(nearestModel)].model.c_str());
                        else
                            std::snprintf(line, sizeof line, "; nothing ahead");
                        trace += line;
                        trace += "\n";
                    }
                }
            }
            // Done with its first face (a second truck may finish one of its own first).
            const FaceWinter* fw = city.faceWinter(face);
            return city.plowPasses() > passes && fw && fw->plowedAt > -1e8;
        });
        check(city.plowPasses() > passes, "its first face plowed", took);
        check(city.saltPasses() > salts, "... and salted", city.saltPasses() - salts);
        check(bladeDown > 0.9f, "the blade came down on the snow", bladeDown);
        check(spread > 0.9f, "the spinner threw salt", spread);
        check(speed > 4.0f && speed < 9.5f, "it worked the lane at plowing speed (10-20 mph)", speed);
        if (!(speed > 4.0f && speed < 9.5f))
            std::printf("%s", trace.c_str());
        int plowed = 0, salt = 0;
        for (const weather::TrackMark& m : sim.snowTracks().marks()) {
            plowed += m.kind == weather::TrackKind::Plowed;
            salt += m.kind == weather::TrackKind::Salt;
        }
        check(plowed >= 10, "a scraped lane left on the road", plowed);
        check(salt >= 10, "salt fanned out behind", salt);
        // The lane it did, against the tile's packed streets.
        const FaceGeometry g = faceGeometry(w, face);
        const glm::vec2 lane = g.lane(g.length() * 0.5f);
        const weather::GroundWater tile = wx.groundAt({lane.x, 0.0f, lane.y});
        weather::GroundWater after = tile;
        city.winterRoad(w, lane, after);
        check(tile.roadSnow > 5.0f && after.roadSnow < 1.0f, "the plowed lane is down to a film (mm water)", after.roadSnow);
        check(after.salt > 0.8f, "salt on it", after.salt);
        const FaceWinter* fw = city.faceWinter(face);
        check(fw && fw->berm > 1.0f, "the snow is piled along the kerb", fw ? fw->berm : 0.0f);
        weather::RoadGripInput before;
        before.ground = tile;
        before.kind = weather::Ground::Road;
        before.position = lane;
        before.speed = 10.0f;
        weather::RoadGripInput plowedIn = before;
        plowedIn.ground = after;
        const float gripBefore = weather::roadGrip(before).surface.grip, gripAfter = weather::roadGrip(plowedIn).surface.grip;
        check(gripAfter > gripBefore + 0.2f, "tyres grip far better on the plowed lane", gripAfter - gripBefore);
        // Beside it (the parking lane by the kerb) it's still packed.
        weather::GroundWater kerbSide = tile;
        city.winterRoad(w, g.kerb(g.length() * 0.5f, -0.6f), kerbSide);
        check(kerbSide.roadSnow > 4.0f, "the parked-car lane by the kerb is left packed", kerbSide.roadSnow);
        // Done with snow: the rest of the checks (and any after) run on dry summer streets.
        wx.settleSnow(0.0f);
        wx.setDayOfYear(196.0f);
        wx.frozen = false;
        run(sim, 2.0f);
    }

    std::printf("Snow bans and dibs:\n");
    stateSum(sim, "Snow bans and dibs");
    {
        check(overnightBanSeason(340.0f) && overnightBanSeason(20.0f) && !overnightBanSeason(100.0f) && !overnightBanSeason(200.0f),
              "the overnight ban runs December 1 to April 1", 1.0);
        int mile = 0, routes = 0, faces = 0, dibs = 0, slots = 0;
        const glm::vec3 me0 = sim.player().feet();
        for (int bz = w.blockZ(me0.z) - 25; bz <= w.blockZ(me0.z) + 25; ++bz)
            for (int bx = w.blockX(me0.x) - 25; bx <= w.blockX(me0.x) + 25; ++bx)
                for (int side = 0; side < 4; ++side) {
                    const Face f{bx, bz, side};
                    if (!faceGeometry(w, f).street)
                        continue;
                    ++faces;
                    mile += overnightBanStreet(w, f);
                    routes += snowRoute(w, f);
                }
        for (uint64_t id = 1; id < 20000; ++id) {
            ++slots;
            dibs += dibsItem(id * 7919u, 30) != 0;
        }
        std::printf("    (%d street faces: %d on mile streets, %d snow routes)\n", faces, mile, routes);
        check(mile > 0 && mile < routes && routes < faces / 2, "the bans cover the arterials, not the side streets", double(routes) / faces);
        check(dibs > slots / 8 && dibs < slots / 4, "about one side-street spot in six held with dibs", double(dibs) / slots);

        freshScene(sim);
        // A parked car on a snow route near the player, and the 2-inch ban declared.
        const glm::vec3 me = sim.player().feet();
        const Car* parked = nullptr;
        float best = 1e30f;
        for (const auto& c : sim.cars().cars()) {
            Face f;
            if (c->traffic || c->driven || !c->slot || !faceAt(w, {c->current.position.x, c->current.position.z}, f) || !snowRoute(w, f))
                continue;
            const float d = glm::length(c->current.position - me);
            if (d < best)
                best = d, parked = c.get();
        }
        if (!parked) {
            // None in view: walk to the nearest snow route and wait for the street to fill in.
            float bestF = 1e30f;
            glm::vec2 to{me.x, me.z};
            for (int bz = w.blockZ(me.z) - 6; bz <= w.blockZ(me.z) + 6; ++bz)
                for (int bx = w.blockX(me.x) - 6; bx <= w.blockX(me.x) + 6; ++bx)
                    for (int side = 0; side < 4; ++side) {
                        const Face f{bx, bz, side};
                        if (!snowRoute(w, f))
                            continue;
                        const FaceGeometry g = faceGeometry(w, f);
                        const glm::vec2 mid = g.kerb(g.length() * 0.5f, 1.5f);
                        const float d = glm::length(mid - glm::vec2(me.x, me.z));
                        if (d < bestF)
                            bestF = d, to = mid;
                    }
            sim.dropPlayerAt(to.x, to.y, 0.0f);
            run(sim, 6.0f);
            const glm::vec3 me2 = sim.player().feet();
            for (const auto& c : sim.cars().cars()) {
                Face f;
                if (c->traffic || c->driven || !c->slot || !faceAt(w, {c->current.position.x, c->current.position.z}, f) || !snowRoute(w, f))
                    continue;
                const float d = glm::length(c->current.position - me2);
                if (d < best)
                    best = d, parked = c.get();
            }
        }
        check(parked != nullptr, "a car parked on a snow route nearby", best);
        if (parked) {
            const uint32_t id = parked->id;
            const int tows = city.banTows(), towed = city.carsTowed();
            city.holdSnowRules = true;
            city.setSnowRules(true, true, 20.0f);
            Face f;
            faceAt(w, {parked->current.position.x, parked->current.position.z}, f);
            check(city.banNow(w, f) == SnowBan::TwoInch, "its street is under the 2-inch ban", int(city.banNow(w, f)));
            const float took = run(sim, 420.0f, [&] {
                for (const auto& c : sim.cars().cars())
                    if (c->id == id)
                        return false;
                return true;
            });
            check(city.banTows() > tows, "ticketed for the snow ban", city.banTows() - tows);
            check(city.carsTowed() > towed, "and towed away", took);
            city.setSnowRules(false, false, 196.0f);
            city.holdSnowRules = false;
        }
    }

    // (Last, so the days it passes don't move the clock under the checks above.)
    std::printf("A parking aide scared off her round:\n");
    stateSum(sim, "A parking aide scared off her round");
    {
        // New Year playtest: an aide writing up a car on a sweeping street ran from the trouble there (a five-star
        // fight, cars burning), and the moment she was off the job the next aide was sent to the same car, and ran,
        // and the next: eight of her in one lime jacket on one corner, standing, running, lying dead. Scared off,
        // that street is left for the day and no aide comes out for a few minutes.
        freshScene(sim);
        const Car* parked = nullptr;
        for (int day = 0; day < 7 && !parked; ++day) {
            const float hour = float(std::fmod(sim.body().clock(), 24.0));
            sim.body().passTime(std::fmod(9.5f - hour + 24.0f, 24.0f) + (day ? 24.0f : 0.0f), false);
            if (weekday(sim.body().clock()) >= 5)
                continue;
            for (const auto& c : sim.cars().cars()) {
                Face f;
                if (c->traffic || c->driven || !c->slot || !faceAt(w, {c->current.position.x, c->current.position.z}, f))
                    continue;
                if (sweepToday(w, f, sim.body().clock()) && faceGeometry(w, f).street) {
                    parked = c.get();
                    break;
                }
            }
        }
        check(parked != nullptr, "a car parked on a street swept today", parked != nullptr);
        if (parked) {
            const uint32_t car = parked->id;
            sim.dropPlayerAt(parked->current.position.x + 3.0f, parked->current.position.z + 3.0f, 0.0f);
            std::set<uint32_t> aides;
            int scared = 0;
            // Each aide that comes is scared off as soon as she's out.
            run(sim, 150.0f, [&] {
                for (const auto& c : city.crews())
                    if (c->kind == CrewKind::ParkingAide && aides.insert(c->id).second)
                        for (uint32_t id : c->people)
                            if (Pedestrian* p = sim.pedestrians().find(id)) {
                                p->state = Pedestrian::State::Fleeing;
                                ++scared;
                            }
                return false;
            });
            std::printf("    (%zu aides came, %d scared off, car %u ticketed %d)\n", aides.size(), scared, car, int(city.ticketed(car)));
            check(!aides.empty(), "an aide came for the car", double(aides.size()));
            check(aides.size() <= 1, "scared off, no other aide is sent after her (150 s)", double(aides.size()));
        }
        run(sim, 10.0f);
    }

    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("\n%s (%d failed, %.1f s)\n", g_failures ? "FAILED" : "All city services checks passed", g_failures, secs);
    return g_failures ? 1 : 0;
}
