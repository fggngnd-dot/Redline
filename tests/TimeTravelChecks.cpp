// Headless checks for the time travel game (no window):
//
//   * dates: leap years, month ends, what the keypad takes and refuses;
//   * fuel: trash before 1960, cores from then on, and what runs out when;
//   * the coils: they need priming and 100 mph held, a date and fuel, and go once;
//   * the city of a year only has what was built by then, no tower is over its
//     era's height, and today's city is the crime game's own;
//   * a car always comes out on open ground, on the street when a building
//     stands where it left from;
//   * hover: it rises, folds clear of the road, flies, turns, stops and lands;
//   * the simulation moves to 1955 and back with the car driving on.
//
// Run RedlineTimeTravelChecks; it returns non-zero if any check failed.

#include "ShyTown.h"
#include "Simulation.h"
#include "Pedestrians.h"
#include "services/Services.h"
#include "city/CityServices.h"
#include "PeriodHarbour.h"
#include "PeriodStreets.h"
#include "PeriodTraffic.h"
#include "Signs.h"
#include "StreetProps.h"
#include "Streets.h"
#include "World.h"
#include "roads/RoadNetwork.h"
#include "springfield/Square.h"
#include "springfield/StreetDressing.h"
#include "springfield/Springfield.h"
#include "story/StoryState.h"
#include "timetravel/TimeCarEgg.h"
#include "timetravel/TimeTravelGame.h"

#include <redline/Textures.h>

#include <vector>
#include <array>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <thread>

using namespace sandbox;
using namespace sandbox::timetravel;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

Entry type(TimeCircuits& c, const char* digits)
{
    for (const char* d = digits; *d; ++d)
        c.digit(*d - '0');
    return c.enter();
}

std::shared_ptr<const World> city(int year)
{
    return std::make_shared<const World>(WorldSettings::springfield(1987, year));
}

std::shared_ptr<const World> shyTown(int year)
{
    WorldSettings s;
    s.year = year;
    return std::make_shared<const World>(s);
}

bool has(const World& w, LandmarkId id)
{
    return std::any_of(w.landmarks().begin(), w.landmarks().end(), [&](const LandmarkPlacement& l) { return l.id == id; });
}

void dates()
{
    std::printf("Dates\n");
    check(daysInMonth(2000, 2) == 29 && daysInMonth(1900, 2) == 28 && daysInMonth(1956, 2) == 29, "leap years");
    Date d{1955, 12, 31, 23, 0};
    d.addDays(1);
    check(d.year == 1956 && d.month == 1 && d.day == 1, "New Year's Eve runs into the next year", d.year);
    TimeCircuits c;
    c.present = {2026, 12, 21, 10, 30};
    check(type(c, "11051955") == Entry::Set && c.destination == Date{1955, 11, 5, 10, 30}, "a date alone keeps the time of day");
    check(type(c, "110519550615") == Entry::Set && c.destination == Date{1955, 11, 5, 6, 15}, "a date and a time");
    check(type(c, "02291955") == Entry::Bad, "no 29 February 1955");
    check(type(c, "13011955") == Entry::Bad && type(c, "1105195") == Entry::Bad && type(c, "110519552560") == Entry::Bad, "bad entries refused");
    check(c.destination.year == 1955, "a bad entry leaves the last date set", c.destination.year);
    check(type(c, "") == Entry::Set && !c.primed && type(c, "") == Entry::Set && c.primed, "Enter with nothing typed takes the priming off and on");
    check(TimeCircuits().enter() == Entry::None, "and does nothing with no date set");
    c.followClock(23.9);
    c.followClock(24.1);
    check(c.present.day == 22 && c.present.hour == 0, "midnight turns the date", c.present.day);
}

void panel()
{
    std::printf("The dash panel\n");
    TimeCircuits c;
    c.present = {1985, 10, 26, 1, 21};
    auto digits = [&](const char* text) {
        for (; *text; ++text)
            c.digit(*text - '0');
    };
    digits("1");
    check(destinationRow(c).month == "1  ", "one figure of the month waits for the other");
    digits("105195506");
    check(destinationRow(c).month == "NOV" && destinationRow(c).year == "1955" && destinationRow(c).hour == "06" && destinationRow(c).minute == "  ",
          "it spells the month as it is typed, the rest dark");
    digits("15");
    c.toggleHalf();
    check(destinationRow(c).half == 1 && c.enter() == Entry::Set && c.destination == Date{1955, 11, 5, 18, 15}, "06:15 and PM is a quarter past six at night");
    digits("110519551200");
    c.toggleHalf();
    c.toggleHalf();
    check(c.enter() == Entry::Set && c.destination.hour == 0, "12:00 AM is midnight", c.destination.hour);
    check(type(c, "110519551200") == Entry::Set && c.destination.hour == 12, "12:00 left alone is noon", c.destination.hour);
    check(dateText({1955, 11, 5, 0, 5}) == "NOV 05 1955 12:05 AM" && dateText({2015, 10, 21, 16, 29}) == "OCT 21 2015 04:29 PM", "twelve-hour clock");

    // Where it has been.
    c.scrollLog(1);
    check(c.pickedRow() == -1 && !c.been(0), "an empty log has nothing to pick");
    const int years[] = {1955, 2015, 1885 + 30, 1972};
    for (int y : years) {
        c.fuel.set(FuelBay::kHopperKg, FuelBay::kMaxCoreJumps);
        c.setDestination({y, 7, 4, 9, 30});
        check(c.arrive(), "away to", y);
    }
    check(c.history.size() == 4 && c.been(0)->year == 1915 && c.been(3)->year == 1985 && *c.been(0) == c.departed, "every departure is in the log, the newest on top");
    for (int i = 0; i < 9; ++i)
        c.scrollLog(1);
    check(c.pickedRow() == 3 && c.logTop(3) == 1 && destinationRow(c).year == "1985", "it scrolls to the first trip and stops", c.pickedRow());
    check(c.enter() == Entry::Set && c.destination == Date{1985, 10, 26, 1, 21} && c.primed && c.pickedRow() == -1, "Enter goes back to the moment it left");
    c.scrollLog(1);
    c.digit(1);
    check(c.pickedRow() == -1 && c.typed() == "1", "typing lets go of the log");
    TimeTravelGame game(nullptr), back(nullptr);
    game.circuits = c;
    story::StoryState flags;
    game.save(flags);
    back.restore(flags);
    check(back.circuits.history == c.history, "a saved game keeps the log", float(back.circuits.history.size()));
    for (int i = 0; i < 100; ++i) {
        c.fuel.set(FuelBay::kHopperKg, FuelBay::kMaxCoreJumps);
        c.setDestination({1950 + i % 2 * 50, 1 + i % 12, 3, 9, 30});
        c.arrive();
    }
    check(c.history.size() == TimeCircuits::kLogKept, "it keeps the newest and lets the oldest go", float(c.history.size()));

    // Every window of the row laid out over a plain display stays on it.
    const TimePanelSpec::Row row = TimePanelSpec::laidOut({0, 0, 0}, {1, 0, 0}, {0, 1, 0}, 0.192f, 0.024f);
    float end = -0.096f - 1e-5f;
    bool fits = true;
    for (const TimePanelSpec::Field* f : {&row.month, &row.day, &row.year, &row.hour, &row.minute}) {
        fits = fits && f->centre.x - f->width * 0.5f >= end && f->height <= 0.024f;
        end = f->centre.x + f->width * 0.5f;
    }
    check(fits && end <= 0.0961f, "the fields sit side by side inside the display", end);

    // Keys under the mouse.
    TimePanelSpec spec;
    spec.keys = {{"key_1", {0, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, 0, -1}, 0.01f, 0.01f, 0.002f}, {"key_2", {0.015f, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, 0, -1}, 0.01f, 0.01f, 0.002f}};
    TimePanel p;
    p.lay(spec);
    const TimePanelSpec::Key* hit = p.keyAt({0, 0, -0.3f}, glm::normalize(glm::vec3(0.015f, 0, 0.3f)));
    check(hit && hit->name == "key_2" && !p.keyAt({0, 0, -0.3f}, {0, 1, 0}) && !p.keyAt({0, 0, 0.3f}, {0, 0, -1}), "a click finds the key it is over, from the front only");
    p.press("key_2");
    p.update(0.05f);
    const float down = p.pressed("key_2");
    p.update(0.5f);
    check(down > 0.9f && p.pressed("key_2") < 0.01f && p.pressed("key_1") < 0.01f, "it goes down and comes back up", down);
}

void coils()
{
    std::printf("Speed and fuel\n");
    const float fast = 101.0f * kMetresPerSecondPerMph, slow = 99.0f * kMetresPerSecondPerMph, dt = 1.0f / 60.0f;
    TimeCircuits c;
    c.present = {2026, 12, 21, 10, 30};
    auto run = [&](float mps, float seconds) {
        for (float t = 0.0f; t < seconds; t += dt)
            if (c.update(dt, mps, true))
                return t;
        return -1.0f;
    };
    check(run(fast, 5.0f) < 0.0f, "no date: it doesn't go");
    c.setDestination({1955, 11, 5, 6, 0});
    check(run(slow, 5.0f) < 0.0f, "99 mph: it doesn't go");
    check(run(-fast, 5.0f) < 0.0f, "backwards: it doesn't go");
    const float t = run(fast, 5.0f);
    check(std::abs(t - kChargeSeconds) < 0.1f, "100 mph held: it goes", t);
    check(c.arrive() && c.present.year == 1955 && c.departed.year == 2026 && c.destination.year == 2026, "the dates swap round");
    check(c.fuel.coreJumps() == FuelBay::kJumpsPerCore - 1, "a third of the core is gone", c.fuel.coreJumps());
    check(!c.primed && run(fast, 5.0f) < 0.0f && c.phase() == Phase::Safe, "the way back is set, but it never goes until it is primed");
    check(c.enter() == Entry::Set && c.primed, "Enter with nothing typed primes it");
    check(run(fast, 5.0f) < 0.0f && c.phase() == Phase::NoFuel, "1955 with an empty hopper: stranded, core or no core");
    c.fuel.loadTrash(FuelBay::kJumpKg);
    check(run(fast, 5.0f) < 0.0f, "still at speed from the last jump: it waits for you to slow down");
    run(slow * 0.5f, 0.5f);
    check(run(fast, 5.0f) > 0.0f && c.arrive() && c.present.year == 2026, "a load of trash gets you home");
    check(c.fuel.trashKg() < 0.01f && c.fuel.coreJumps() == 2, "and burnt the trash, not the core", c.fuel.trashKg());
    check(fuelFor(1959) == Fuel::Trash && fuelFor(1960) == Fuel::Core && fuelFor(2050) == Fuel::Core, "trash to 1959, cores from 1960");
    FuelBay f;
    check(f.loadCore() && !f.loadCore() && std::abs(f.loadTrash(500.0f) - FuelBay::kHopperKg) < 0.01f, "it only holds so much");

    TimeTravelGame game(nullptr), back(nullptr);
    game.home = back.home = {2026, 12, 21, 8, 0};
    game.circuits = c;
    story::StoryState flags;
    game.save(flags);
    back.restore(flags);
    check(back.circuits.present == c.present && back.circuits.destination == c.destination && back.circuits.departed == c.departed &&
              back.circuits.fuel.coreJumps() == c.fuel.coreJumps(),
          "a saved game brings the dash back");
    back.restore({});
    check(back.circuits.present == back.home && !back.circuits.hasDestination, "a save with no dates in it starts at home");
}

struct Tallest {
    int floors = 0;
    long lots = 0;
    uint64_t sum = 0;
};
Tallest survey(const World& w)
{
    Tallest t;
    for (int z = 0; z < w.blocksPerSide(); ++z)
        for (int x = 0; x < w.blocksPerSide(); ++x)
            for (const Lot& l : w.planBlock(x, z).lots) {
                ++t.lots;
                t.floors = std::max(t.floors, l.maxFloors);
                t.sum = t.sum * 1099511628211ull ^ l.seed ^ uint64_t(l.x0 * 100.0f);
            }
    return t;
}

void cities()
{
    std::printf("The city of a year\n");
    check(worldEpoch(2026) == 0 && worldEpoch(2050) == 0, "today's city today and later (a stand-in for the future)");
    check(worldEpoch(1955) == 1955 && worldEpoch(1954) == 1953 && worldEpoch(1945) == 1941 && worldEpoch(1957) == worldEpoch(1955), "1955's town has its own new cars, 1957 shares it", worldEpoch(1955));
    const auto now = shyTown(0), then = shyTown(1955);
    using L = LandmarkId;
    check(has(*now, L::WheeliesTower) && has(*now, L::KaskawPoint) && has(*now, L::TheLegume), "today has them all", double(now->landmarks().size()));
    check(!has(*then, L::WheeliesTower) && !has(*then, L::HandcuffTower) && !has(*then, L::KaskawPoint) && !has(*then, L::TheLegume) &&
              !has(*then, L::MarinaPity) && !has(*then, L::WashingtomeLibrary),
          "1955 has none of what came later");
    check(has(*then, L::WrigglyBuilding) && has(*then, L::NavelPier) && has(*then, L::WrigglyField) && has(*then, L::FieldMuseum),
          "and all of what was there", double(then->landmarks().size()));
    const Tallest a = survey(*now), b = survey(*then);
    check(a.floors == 0, "today's buildings have no era's limit on them (the crime game's city)", a.floors);
    check(b.floors > 0 && b.floors <= 45, "nothing in 1955 is over 45 floors", b.floors);
    check(b.lots >= a.lots, "where a landmark isn't up yet there are ordinary lots", double(b.lots - a.lots));

    // From every landmark's middle, and a spread of the city: open ground every time.
    int bad = 0, moved = 0, tried = 0;
    float furthest = 0.0f;
    auto arrive = [&](const World& w, const glm::vec3& from) {
        float yaw = 1.0f;
        const glm::vec3 at = arrivalSpot(w, from, yaw);
        ++tried;
        moved += at != from;
        furthest = std::max(furthest, glm::distance(at, from));
        const BlockPlan p = w.planBlock(w.blockX(at.x), w.blockZ(at.z));
        for (const Lot& l : p.lots)
            if (at.x > l.x0 && at.x < l.x1 && at.z > l.z0 && at.z < l.z1)
                ++bad;
    };
    for (const LandmarkPlacement& l : now->landmarks()) {
        const glm::vec2 c = (l.min + l.max) * 0.5f;
        arrive(*then, {c.x, 0.2f, c.y});
    }
    glm::vec3 eye, look;
    now->findSpawn(eye, look);
    for (int i = 0; i < 1500; ++i)
        arrive(*then, eye + glm::vec3(float(i % 40) * 23.0f - 450.0f, 0.0f, float(i / 40) * 27.0f - 500.0f));
    check(bad == 0, "every arrival is outside the buildings (" + std::to_string(tried) + " tried, " + std::to_string(moved) + " moved)", bad);
    check(furthest < 450.0f, "and never far from where it left (the stadium and the plant take whole blocks), m", furthest);

    // Fuel is there to find: bins on the streets round the start.
    float kg = 0.0f;
    std::vector<StreetProp> props;
    for (int z = -2; z <= 2; ++z)
        for (int x = -2; x <= 2; ++x)
            streetPropsForBlock(*then, then->blockX(eye.x) + x, then->blockZ(eye.z) + z, props);
    for (const StreetProp& p : props)
        kg += trashIn(p.kind);
    check(kg > FuelBay::kJumpKg, "enough trash within two blocks for the way home, kg", kg);
}

void there()
{
    std::printf("There and back\n");
    const auto now = city(0), then = city(worldEpoch(1955));
    Simulation sim(now);
    sim.trafficEnabled = sim.pedestriansEnabled = false;
    TimeTravelGame game(nullptr);
    game.circuits.present = {2026, 12, 21, 10, 0};
    game.placeCar(sim, sim.player().feet());
    const Car* car = sim.cars().byId(game.carId);
    check(car != nullptr, "the time car is at the kerb");
    if (!car)
        return;
    const float away = glm::distance(car->current.position, sim.player().feet());
    check(away < 40.0f, "near the player, m", away);
    for (const auto& w : {then, now}) {
        car = sim.cars().byId(game.carId);
        const glm::vec3 from = car->current.position;
        const glm::vec3 nose = car->current.rotation * glm::vec3(0, 0, 1);
        float yaw = std::atan2(nose.x, nose.z);
        const int model = car->model;
        sim.setWorld(w);
        const glm::vec3 at = arrivalSpot(*w, from, yaw);
        Car* out = sim.spawnCar(model, 0, at, yaw);
        check(out != nullptr, "it comes out in the other year");
        if (!out)
            return;
        game.carId = out->id;
        const float v = 104.0f * kMetresPerSecondPerMph;
        sim.physics().bodies().SetLinearVelocity(out->vehicle->body(), redline::physics::toJolt(glm::vec3(std::sin(yaw), 0, std::cos(yaw)) * v));
        out->vehicle->rollWheelsAt(v);
        out->vehicle->gearFor(v);
        out->vehicle->afterPhysics(); // moving already as he gets in: not a crash
        sim.putPlayerInCar(*out);
        SimInput in;
        in.drive.throttle = 1.0f;
        for (int i = 0; i < 30; ++i)
            sim.update(in, Simulation::kStep);
        const Car* c = sim.playerCar();
        check(c && c->vehicle->state().forwardSpeed > 0.97f * v, "still going at speed half a second on, m/s", c ? c->vehicle->state().forwardSpeed : 0.0);
        check(c && c->damage < 0.05f, "without hitting anything", c ? c->damage : 1.0);
        const float drop = c ? std::abs(c->current.position.y - at.y) : 99.0f;
        check(drop < 1.0f, "on the road, m up or down", drop);
    }
}

// Only the game holds the world it leaves, so the old one is freed at the jump: nothing (weather, water,
// lake ice, the census) may still read it afterwards.
void letGo()
{
    std::printf("The old world is let go\n");
    Simulation sim(shyTown(0));
    sim.setWorld(city(1955)); // the only pointer to today's Shy Town goes here
    const glm::vec3 feet = sim.player().feet();
    SimInput in;
    for (int i = 0; i < 240; ++i)
        sim.update(in, Simulation::kStep);
    const weather::WeatherHere here = sim.weather().at(feet);
    check(std::isfinite(here.rainRate) && std::isfinite(here.wind.x), "the weather reads the new town", here.rainRate);
    sim.setWorld(shyTown(0));
    for (int i = 0; i < 240; ++i)
        sim.update(in, Simulation::kStep);
    check(std::isfinite(sim.weather().at(sim.player().feet()).rainRate), "and again on the way home");
}

// Shy Town in 1926 and in 1871 (the crime game's hidden time car): the heights, roads and L of their day.
void oldShyTown()
{
    std::printf("Shy Town in 1926 and 1871\n");
    {
        // 1871: the business core in brick and stone, the outer wards in wood.
        int coreWood = 0, edgeWood = 0;
        for (uint64_t seed = 1; seed <= 2000; ++seed) {
            coreWood += shytown::woodenLot(1871, seed, 0.9f);
            edgeWood += shytown::woodenLot(1871, seed, 0.3f);
        }
        check(coreWood < 200 && edgeWood > 1600, "1871: wood in the core under 10%, on the edges over 80% (core x10000 + edge)",
              coreWood * 10000.0 + edgeWood);
        check(shytown::businessCore(1871, 0.9f) && !shytown::businessCore(1926, 0.9f), "the business core is 1871's alone");
    }
    using roads::RouteKind;
    auto count = [](const World& w, RouteKind k) {
        return std::count_if(w.roads().routes().begin(), w.roads().routes().end(), [&](const roads::Route& r) { return r.spec.kind == k; });
    };
    auto elBlocks = [](const World& w) {
        int n = 0;
        for (int z = 0; z < w.blocksPerSide(); ++z)
            for (int x = 0; x < w.blocksPerSide(); ++x)
                n += w.elX(x, z) || w.elZ(x, z);
        return n;
    };
    const auto now = shyTown(0), twenties = shyTown(1926), fire = shyTown(1871);
    const Tallest a = survey(*twenties), b = survey(*fire);
    long towers = 0, capped = 0;
    for (int z = 0; z < twenties->blocksPerSide(); ++z)
        for (int x = 0; x < twenties->blocksPerSide(); ++x)
            for (const Lot& l : twenties->planBlock(x, z).lots) {
                towers += l.maxFloors >= 30;
                capped += l.maxFloors > 0 && l.maxFloors <= 23;
                if (l.year != 1926)
                    return check(false, "every 1926 lot knows its year", l.year);
            }
    check(a.floors >= 30 && a.floors <= 40, "1926: the odd tower over the cornice, floors", a.floors);
    check(towers > 0 && towers * 8 < capped, "and only on a few lots", double(towers));
    check(b.floors > 0 && b.floors <= 7, "1871: nothing over seven storeys", b.floors);
    check(count(*now, RouteKind::Expressway) > 0, "today has its expressways", double(count(*now, RouteKind::Expressway)));
    check(count(*twenties, RouteKind::Expressway) == 0 && count(*twenties, RouteKind::Tollway) == 0, "1926 has none (the first opened in 1951)");
    check(count(*twenties, RouteKind::Parkway) == count(*now, RouteKind::Parkway), "but has the lakefront drive", double(count(*twenties, RouteKind::Parkway)));
    check(fire->roads().routes().empty(), "1871: no state roads either", double(fire->roads().routes().size()));
    check(elBlocks(*twenties) == elBlocks(*now) && elBlocks(*now) > 0, "the L in 1926 (from 1892)", double(elBlocks(*twenties)));
    check(elBlocks(*fire) == 0, "none in 1871");

    // The street: what each year had (the same rules as Springfield's past, springfield/StreetDressing.cpp).
    auto street = [](const World& w, int& signals, int& modern, int& props) {
        signals = modern = props = 0;
        const int c = w.blocksPerSide() / 2;
        for (int z = c - 12; z < c + 12; ++z)
            for (int x = c - 12; x < c + 12; ++x) {
                signals += streets::hasSignals(w, x, z);
                std::vector<StreetProp> list;
                streetPropsForBlock(w, x, z, list);
                for (const StreetProp& p : list) {
                    ++props;
                    using K = StreetPropKind;
                    modern += p.kind == K::ParkingMeter || p.kind == K::Payphone || p.kind == K::Dumpster || p.kind == K::Newsboxes ||
                              p.kind == K::UtilityBox || p.kind == K::BikeRack || p.kind == K::StopSign;
                }
            }
    };
    int sNow, mNow, pNow, s26, m26, p26, s71, m71, p71;
    street(*now, sNow, mNow, pNow);
    street(*twenties, s26, m26, p26);
    street(*fire, s71, m71, p71);
    check(mNow > 0, "today's downtown has meters, payphones, newspaper boxes", mNow);
    check(m26 == 0 && p26 > 0, "1926 has none of them", m26);
    check(s26 > 0 && s71 == 0, "signals in 1926 (from 1924), none in 1871", s26);
    const glm::vec3 lamp(10.0f, kStreetLampLightHeight, 10.0f);
    using redline::photometry::Fixture;
    check(streetLampFixture(*fire, lamp).fixture == Fixture::GasFlatFlame, "1871's street lamps burn gas");
    check(streetLampFixture(*twenties, lamp).fixture == Fixture::IncandescentPostTop, "1926's are electric globes");
    redline::MeshData lantern;
    long wooden = 0, lots71 = 0, woodenNow = 0;
    for (int z = 0; z < fire->blocksPerSide(); z += 3)
        for (int x = 0; x < fire->blocksPerSide(); x += 3) {
            for (const Lot& l : fire->planBlock(x, z).lots) {
                ++lots71;
                wooden += shytown::woodenLot(l.year, l.seed, fire->density(glm::vec2((l.x0 + l.x1) * 0.5f, (l.z0 + l.z1) * 0.5f)));
            }
            for (const Lot& l : now->planBlock(x, z).lots)
                woodenNow += shytown::woodenLot(l.year, l.seed, 0.5f);
        }
    check(wooden * 2 > lots71 && wooden < lots71, "1871: most of the city is wood, not all of it", double(wooden) / double(std::max(1L, lots71)));
    check(woodenNow == 0 && !shytown::woodenCity(1926), "and none after the fire limits");
    check(streetPropMeshFor(*fire, StreetPropKind::Lamp, true, lantern) && !lantern.indices.empty(), "a lantern on its post", double(lantern.indices.size() / 3));
    redline::MeshData plug;
    check(streetPropMeshFor(*fire, StreetPropKind::Hydrant, true, plug) && !plug.indices.empty(), "and a post hydrant at the kerb",
          double(plug.indices.size() / 3));

    // Streetcars: rails from the horse cars (1859) to the last car (1958), wire from the 1890s.
    auto lines = [](const World& w) {
        int n = 0;
        for (int i = 0; i < w.blocksPerSide(); ++i)
            n += streetcarLine(w, true, i) + streetcarLine(w, false, i);
        return n;
    };
    const int lines26 = lines(*twenties), lines71 = lines(*fire);
    check(lines26 > 20, "1926: streetcar lines down the streets", lines26);
    check(lines71 > 0 && lines71 < lines26, "1871: fewer, horse-car rails", lines71);
    check(lines(*now) == 0, "none today", lines(*now));
    check(trolleyWireIn(1926) && !trolleyWireIn(1871) && !trolleyWireIn(0), "trolley wire in 1926 only", 0);
    // The wooden city: shoulder-to-shoulder 25-30 ft fronts, plank walks raised over the mud.
    std::vector<float> fronts;
    for (int z = 0; z < fire->blocksPerSide(); z += 7)
        for (int x = 0; x < fire->blocksPerSide(); x += 7)
            for (const Lot& l : fire->planBlock(x, z).lots)
                fronts.push_back(std::min(l.x1 - l.x0, l.z1 - l.z0));
    std::sort(fronts.begin(), fronts.end());
    const float median = fronts.empty() ? 0.0f : fronts[fronts.size() / 2];
    check(median > 6.5f && median < 10.5f, "1871: lots about 25-30 ft wide, m", median);
    check(fire->settings().kerbHeight > now->settings().kerbHeight, "1871: the walks stand higher, m", fire->settings().kerbHeight);
    // Period shop names: none of today's chains on a 1926 or 1871 shop.
    const char *old = periodShopName(SignKind::Store, 7, 1926), *older = periodShopName(SignKind::Store, 7, 1871);
    check(old && older && std::string(old) != older && !periodShopName(SignKind::Store, 7, 0), "each year letters its own shops", 0);
}

// Old Shy Town's own traffic: streetcars on the rails, period cars and horses, nothing overlapping, all on the road.
// The gaslight city's police: patrolmen running in on foot, no cars, no dogs, no helicopter; in 1926 the
// squad car, with no helicopter or spike strips yet.
void beatPolice()
{
    std::printf("Old Shy Town's police\n");
    Simulation::deterministic = true;
    for (const int year : {1871, 1926}) {
        Simulation sim(shyTown(year));
        sim.city().newsCrews = false;
        for (float t = 0.0f; t < 8.0f; t += Simulation::kStep)
            sim.update({}, Simulation::kStep);
        const glm::vec3 feet = sim.player().feet();
        sim.reportPlayer(2);
        int onFoot = 0, withCars = 0;
        float closest = 1e9f;
        for (float t = 0.0f; t < 90.0f; t += Simulation::kStep) {
            sim.update({}, Simulation::kStep);
            for (const auto& u : sim.services().units()) {
                if (u->kind != UnitKind::Police)
                    continue;
                onFoot = std::max(onFoot, u->onFoot ? int(u->crew.size()) : 0);
                withCars += u->agent != 0 ? 1 : 0;
                if (u->onFoot)
                    for (uint32_t id : u->crew)
                        if (const Pedestrian* p = sim.pedestrians().find(id))
                            closest = std::min(closest, glm::length(glm::vec2(p->position.x - feet.x, p->position.z - feet.z)));
            }
        }
        if (year == 1871) {
            check(onFoot > 0 && withCars == 0, "1871: patrolmen on foot, no police cars (on foot x1000 + car-steps)", onFoot * 1000.0 + withCars);
            check(closest < 12.0f, "1871: they run all the way in to the scene, m", closest);
            check(!sim.services().hasAirInYear() && sim.services().policeOnFoot(), "1871: no helicopter, police on foot");
        } else {
            check(onFoot == 0 && withCars > 0, "1926: squad cars, nobody on foot (on foot x1000 + car-steps)", onFoot * 1000.0 + withCars);
            check(!sim.services().hasAirInYear() && !sim.services().hasSpikesInYear(), "1926: no helicopter or spike strips yet");
        }
    }
    Simulation::deterministic = false;
}

void harbour()
{
    std::printf("The lakefront before the fire\n");
    const auto now = shyTown(0), twenties = shyTown(1926), fire = shyTown(1871);
    check(!planHarbour(*now).valid() && !planHarbour(*twenties).valid(), "no timber harbour today or in 1926");
    const Harbour h = planHarbour(*fire);
    check(h.valid(), "1871 has its piers", double(h.piers.size()));
    check(!has(*fire, LandmarkId::NavelPier), "and no Navel Pier yet (so no marina of today's boats)");
    const Island& isle = fire->island();
    auto wet = [&](glm::vec2 p) { return isle.heightAt(p) < kWaterLevel - 0.8f; };
    int lights = 0, dryEnds = 0, wetStarts = 0, inLots = 0;
    for (const HarbourPier& p : h.piers) {
        lights += p.light;
        dryEnds += !wet(p.to - glm::normalize(p.to - p.from) * 2.0f);
        wetStarts += wet(p.from);
        // Its shore end comes off the land, not out of a building.
        for (float t = 0.0f; t < 1.0f; t += 0.02f) {
            const glm::vec2 q = glm::mix(p.from, p.to, t);
            const int bx = fire->blockX(q.x), bz = fire->blockZ(q.y);
            for (const Lot& l : fire->planBlock(bx, bz).lots)
                inLots += q.x > l.x0 && q.x < l.x1 && q.y > l.z0 && q.y < l.z1 && !wet(q);
        }
    }
    check(h.piers.size() >= 4, "the river piers and wharves along the shore", double(h.piers.size()));
    check(lights == 1, "a lighthouse on the end of the north pier", lights);
    check(dryEnds == 0 && wetStarts == 0, "each runs from the shore out into open water", dryEnds + wetStarts);
    check(inLots == 0, "none starts inside a building lot", inLots);
    int moored = 0, sailing = 0, aground = 0, foul = 0;
    for (size_t i = 0; i < h.ships.size(); ++i) {
        const HarbourShip& a = h.ships[i];
        (a.underSail ? sailing : moored)++;
        for (double t : {0.0, 300.0, 900.0, 1700.0, 2500.0}) {
            const glm::vec2 p = shipAt(a, t, nullptr);
            aground += !wet(p) || !wet(p + glm::vec2(std::sin(a.yaw), std::cos(a.yaw)) * 18.0f) ||
                       !wet(p - glm::vec2(std::sin(a.yaw), std::cos(a.yaw)) * 18.0f);
        }
        if (a.underSail)
            continue;
        for (size_t j = i + 1; j < h.ships.size(); ++j)
            foul += !h.ships[j].underSail && glm::length(h.ships[j].position - a.position) < 40.0f &&
                    std::abs(glm::dot(h.ships[j].position - a.position, glm::vec2(std::sin(a.yaw), std::cos(a.yaw)))) < 38.0f &&
                    std::abs(glm::dot(h.ships[j].position - a.position, glm::vec2(std::cos(a.yaw), -std::sin(a.yaw)))) < 8.0f;
        for (const HarbourPier& p : h.piers) { // the hull clear of the pier's planking
            const glm::vec2 d = glm::normalize(p.to - p.from), n(-d.y, d.x);
            const float along = glm::dot(a.position - p.from, d), across = std::abs(glm::dot(a.position - p.from, n));
            foul += along > -18.0f && along < glm::length(p.to - p.from) + 18.0f && across < p.halfWidth + 4.0f &&
                    std::abs(glm::dot(glm::vec2(std::sin(a.yaw), std::cos(a.yaw)), n)) < 0.3f; // alongside, too close
        }
    }
    check(moored >= 8 && sailing >= 2, "schooners moored and at anchor, a few under sail", moored);
    check(aground == 0, "every one afloat, the sailing ones the whole way", aground);
    check(foul == 0, "none foul of another or of a pier", foul);
    int yardWet = 0, yardInLot = 0, yardOnRoad = 0;
    for (const HarbourYardThing& y : h.yards) {
        const glm::vec2 z(std::sin(y.yaw), std::cos(y.yaw)), x(z.y, -z.x);
        for (const float u : {-1.0f, 1.0f})
            for (const float v : {-1.0f, 1.0f}) {
                const glm::vec2 c = y.position + x * (u * y.halfSize.x) + z * (v * y.halfSize.z);
                yardWet += isle.heightAt(c) < -0.4f;
                const BlockPlan bp = fire->planBlock(fire->blockX(c.x), fire->blockZ(c.y));
                yardOnRoad += c.x < bp.x0 || c.x > bp.x1 || c.y < bp.z0 || c.y > bp.z1;
                for (const Lot& l : bp.lots)
                    yardInLot += c.x > l.x0 && c.x < l.x1 && c.y > l.z0 && c.y < l.z1;
            }
    }
    int elevators = 0, warehouses = 0, cars = 0;
    for (const HarbourBuilding& b : h.buildings) {
        elevators += b.kind == HarbourBuildingKind::Elevator;
        warehouses += b.kind == HarbourBuildingKind::Warehouse;
        cars += b.kind == HarbourBuildingKind::FreightCar;
        const glm::vec2 z(std::sin(b.yaw), std::cos(b.yaw)), x(z.y, -z.x);
        for (const float u : {-1.0f, 0.0f, 1.0f})
            for (const float v : {-1.0f, 0.0f, 1.0f}) {
                const glm::vec2 c = b.position + x * (u * b.halfSize.x) + z * (v * b.halfSize.z);
                yardWet += isle.heightAt(c) < -0.4f;
                const BlockPlan bp = fire->planBlock(fire->blockX(c.x), fire->blockZ(c.y));
                yardOnRoad += c.x < bp.x0 || c.x > bp.x1 || c.y < bp.z0 || c.y > bp.z1;
                for (const Lot& l : bp.lots)
                    yardInLot += c.x > l.x0 && c.x < l.x1 && c.y > l.z0 && c.y < l.z1;
            }
    }
    check(warehouses >= 6 && elevators >= 2 && cars >= 4 && !h.sidings.empty(), "warehouses, grain elevators and freight cars on sidings", warehouses);
    check(h.yards.size() > 40, "lumber yards along the river banks", double(h.yards.size()));
    check(yardWet == 0 && yardInLot == 0 && yardOnRoad == 0, "on dry bank, off the streets and out of the lots", yardWet + yardInLot + yardOnRoad);
    float y0 = 0.0f, y1 = 0.0f;
    for (const HarbourShip& a : h.ships)
        if (a.underSail) {
            const glm::vec2 p0 = shipAt(a, 10.0, &y0), p1 = shipAt(a, 70.0, &y1);
            check(std::abs(glm::length(p1 - p0) - 156.0f) < 1.0f, "under sail at about five knots", glm::length(p1 - p0));
            break;
        }
    std::printf("    mouth %.0f %.0f, %zu piers, %zu ships\n", double(h.mouth.x), double(h.mouth.y), h.piers.size(), h.ships.size());
}

void streetLife()
{
    std::printf("Streetcars, motor cars and horses\n");
    const auto now = shyTown(0), twenties = shyTown(1926), fire = shyTown(1871);
    check(!periodStreetLife(*now) && periodStreetLife(*twenties) && periodStreetLife(*fire) && !periodStreetLife(*city(worldEpoch(1955))),
          "only old Shy Town has it");
    glm::vec3 spawn, look;
    twenties->findSpawn(spawn, look);
    const glm::vec2 c(spawn.x, spawn.z);
    std::vector<PeriodMover> m;
    periodMovers(*now, c, 400.0f, 100.0, m);
    check(m.empty(), "none today", double(m.size()));
    {
        const auto posts = trafficPosts(*twenties, c, 2000.0f);
        int inCar = 0;
        for (double t : {3.0, 19.5, 40.0}) {
            periodMovers(*twenties, c, 2000.0f, t, m);
            for (const PeriodMover& a : m)
                for (const glm::vec2 p : posts) { // the stand (0.4 m) clear of every body going by
                    float fwd = 0.0f;
                    const glm::vec3 h = periodHalfExtents(a.kind, &fwd);
                    const glm::vec2 d = p - glm::vec2(a.position.x, a.position.z), ax(std::sin(a.yaw), std::cos(a.yaw)), side(ax.y, -ax.x);
                    inCar += std::abs(glm::dot(d, ax) - fwd) < h.z + 0.4f && std::abs(glm::dot(d, side)) < h.x + 0.4f;
                }
        }
        std::printf("    first post %.0f %.0f\n", posts.empty() ? 0.0 : double(posts[0].x), posts.empty() ? 0.0 : double(posts[0].y));
        check(posts.size() >= 3 && trafficPosts(*fire, c, 2000.0f).empty() && trafficPosts(*now, c, 2000.0f).empty(),
              "1926: officers directing traffic at the busy crossings (none in 1871 or today)", double(posts.size()));
        check(inCar == 0, "and nothing drives through one", inCar);
    }
    for (const auto& w : {twenties, fire}) {
        const int year = w->settings().year;
        std::array<int, size_t(PeriodKind::Count)> kinds{};
        int moving = 0, parked = 0, clash = 0, offRoad = 0, offRail = 0;
        double worst = 1e9;
        for (double t : {3.0, 11.0, 19.5, 26.0, 40.0, 77.7}) {
            periodMovers(*w, c, 400.0f, t, m);
            for (size_t i = 0; i < m.size(); ++i) {
                const PeriodMover& a = m[i];
                ++kinds[size_t(a.kind)];
                (a.parked ? parked : moving)++;
                // On a road: not inside any lot of the block it's over.
                const int bx = w->blockX(a.position.x), bz = w->blockZ(a.position.z);
                for (const Lot& l : w->planBlock(bx, bz).lots)
                    offRoad += a.position.x > l.x0 && a.position.x < l.x1 && a.position.z > l.z0 && a.position.z < l.z1;
                const bool rail = a.kind == PeriodKind::Streetcar || a.kind == PeriodKind::HorseCar;
                if (rail) {
                    const bool alongX = std::abs(std::sin(a.yaw)) > 0.7f;
                    offRail += !streetcarLine(*w, alongX, alongX ? w->blockZ(a.position.z + 1.7f) : w->blockX(a.position.x + 1.7f));
                }
                // Nothing in another's box (horse included).
                float fa = 0.0f, fb = 0.0f;
                const glm::vec3 ha = periodHalfExtents(a.kind, &fa);
                const glm::vec3 pa = a.position + glm::vec3(std::sin(a.yaw), 0, std::cos(a.yaw)) * fa;
                for (size_t j = i + 1; j < m.size(); ++j) {
                    const PeriodMover& b = m[j];
                    const glm::vec3 hb = periodHalfExtents(b.kind, &fb);
                    const glm::vec3 pb = b.position + glm::vec3(std::sin(b.yaw), 0, std::cos(b.yaw)) * fb;
                    const float d = glm::length(glm::vec2(pa.x - pb.x, pa.z - pb.z));
                    worst = std::min(worst, double(d));
                    // Their footprints overlap (separating axes of two turned rectangles)?
                    const glm::vec2 axes[4] = {{std::sin(a.yaw), std::cos(a.yaw)}, {std::cos(a.yaw), -std::sin(a.yaw)},
                                               {std::sin(b.yaw), std::cos(b.yaw)}, {std::cos(b.yaw), -std::sin(b.yaw)}};
                    auto reach = [&](const glm::vec3& h, float yaw, glm::vec2 n) {
                        return h.z * std::abs(glm::dot(n, glm::vec2(std::sin(yaw), std::cos(yaw)))) +
                               h.x * std::abs(glm::dot(n, glm::vec2(std::cos(yaw), -std::sin(yaw))));
                    };
                    bool apart = false;
                    for (const glm::vec2& n : axes)
                        apart = apart || std::abs(glm::dot(n, glm::vec2(pa.x - pb.x, pa.z - pb.z))) > reach(ha, a.yaw, n) + reach(hb, b.yaw, n);
                    clash += !apart;
                }
            }
        }
        const std::string y = std::to_string(year) + ": ";
        check(moving > 60, y + "traffic on the streets", moving);
        check(clash == 0, y + "nobody in anybody else's place (closest, m)", worst);
        check(offRoad == 0, y + "all on the road, none in a building", offRoad);
        check(offRail == 0, y + "the cars on the rails only on car lines", offRail);
        if (year == 1926) {
            check(kinds[size_t(PeriodKind::Streetcar)] > 5 && kinds[size_t(PeriodKind::HorseCar)] == 0, "1926: electric streetcars", kinds[size_t(PeriodKind::Streetcar)]);
            check(kinds[size_t(PeriodKind::Tourer)] + kinds[size_t(PeriodKind::Sedan)] > kinds[size_t(PeriodKind::Wagon)] * 2 && kinds[size_t(PeriodKind::Wagon)] > 0,
                  "motor cars, and still a few wagons", kinds[size_t(PeriodKind::Wagon)]);
            check(parked > 40, "1926: period cars parked at the kerbs", parked);
            check(kinds[size_t(PeriodKind::Mounted)] > 0, "1926: mounted police among the traffic", kinds[size_t(PeriodKind::Mounted)]);
            std::vector<ParkedSlot> today;
            for (int z = w->blockZ(c.y) - 3; z <= w->blockZ(c.y) + 3; ++z)
                for (int x = w->blockX(c.x) - 3; x <= w->blockX(c.x) + 3; ++x)
                    parkedCarsForBlock(*w, x, z, today);
            check(today.empty(), "and none of today's", double(today.size()));
        } else {
            check(kinds[size_t(PeriodKind::HorseCar)] > 2 && kinds[size_t(PeriodKind::Streetcar)] == 0, "1871: horse cars on the rails", kinds[size_t(PeriodKind::HorseCar)]);
            const int motors = kinds[size_t(PeriodKind::Tourer)] + kinds[size_t(PeriodKind::Sedan)] + kinds[size_t(PeriodKind::Truck)];
            check(motors == 0 && parked == 0, "no motor car anywhere", motors + parked);
            check(kinds[size_t(PeriodKind::Mounted)] == 0, "1871: no mounted squad yet (it rode from 1906)", kinds[size_t(PeriodKind::Mounted)]);
            check(kinds[size_t(PeriodKind::Wagon)] > 10 && kinds[size_t(PeriodKind::Carriage)] > 5, "wagons and buggies", kinds[size_t(PeriodKind::Carriage)]);
        }
    }
    // They move: the same street a few seconds on is somewhere else, and back at rest by the cycle's end.
    periodMovers(*twenties, c, 300.0f, 5.0, m);
    std::vector<PeriodMover> later;
    periodMovers(*twenties, c, 300.0f, 9.0, later);
    int moved = 0;
    for (const PeriodMover& a : m)
        for (const PeriodMover& b : later)
            moved += a.id == b.id && !a.parked && glm::distance(a.position, b.position) > 5.0f;
    check(moved > 10, "they go along their streets", moved);
}

// The crime game's easter egg: the time car asleep in a river alley, and the old Shy Towns it goes to.
void egg()
{
    std::printf("The hidden time car\n");
    check(shyTownEpoch(1871) == 1871 && shyTownEpoch(1865) == 1871, "the 1860s get the wooden city", shyTownEpoch(1865));
    check(shyTownEpoch(1872) == 1926 && shyTownEpoch(1926) == 1926 && shyTownEpoch(1955) == 1926, "after the fire, the 1926 city", shyTownEpoch(1955));
    check(shyTownEpoch(1960) == 0 && shyTownEpoch(2026) == 0, "and today's from 1960", shyTownEpoch(1960));
    check(epochFor(Town::Springfield, 1955) == worldEpoch(1955), "Springfield keeps its own years");
    check(!Date{1871, 10, 8, 21, 0}.valid(), "the keypad stops at 1900 in Springfield");
    setFirstYear(kShyTownFirstYear);
    check(Date{1871, 10, 8, 21, 0}.valid() && !Date{1859, 12, 31, 12, 0}.valid(), "and at 1860 with the egg");
    setFirstYear(kFirstYear);
    glm::vec3 none;
    float noYaw = 0.0f;
    check(!hidingPlace(*city(0), none, noYaw), "no hiding place in Springfield");

    const auto now = shyTown(0);
    glm::vec3 at;
    float yaw = 0.0f;
    check(hidingPlace(*now, at, yaw), "a hiding place in Shy Town");
    const int bx = now->blockX(at.x), bz = now->blockZ(at.z);
    check(now->roadX(bx, bz) == RoadKind::Street, "at the kerb of a street");
    // Fuel for the way home: something to look through on the 1871 streets round it.
    const auto fire = shyTown(1871);
    int bins = 0;
    std::vector<StreetProp> props;
    for (int z = bz - 3; z <= bz + 3; ++z)
        for (int x = bx - 3; x <= bx + 3; ++x) {
            props.clear();
            streetPropsForBlock(*fire, x, z, props);
            for (const StreetProp& p : props)
                bins += trashIn(p.kind) > 0.0f;
        }
    check(bins > 0, "1871: bins to fill the hopper near it", bins);

    Simulation sim(now);
    sim.trafficEnabled = sim.pedestriansEnabled = false;
    TimeCarEgg egg;
    const glm::vec3 start = sim.player().feet();
    const bool near = glm::distance(glm::vec2(start.x, start.z), glm::vec2(at.x, at.z)) < TimeCarEgg::kParkWithin;
    check(!egg.update(sim) && (egg.carId != 0) == near, "parked only once Teo is near", glm::distance(start, at));
    sim.spawnPlayer(at + glm::vec3(4.0f, 0.5f, 4.0f), 0.0f);
    egg.update(sim);
    Car* car = sim.cars().byId(egg.carId);
    check(car && car->model == TimeTravelGame::carModel(), "the time car waits there");
    if (!car)
        return;
    const float off = glm::distance(glm::vec2(car->current.position.x, car->current.position.z), glm::vec2(at.x, at.z));
    check(off < 0.5f, "at the spot, m", off);
    std::vector<ParkedSlot> slots;
    for (int z = bz - 1; z <= bz + 1; ++z)
        for (int x = bx - 1; x <= bx + 1; ++x)
            parkedCarsForBlock(*now, x, z, slots);
    float nearest = 1e9f;
    for (const ParkedSlot& p : slots)
        nearest = std::min(nearest, glm::distance(glm::vec2(p.position.x, p.position.z), glm::vec2(at.x, at.z)));
    check(nearest > 4.0f, "no parked car in its place, m", nearest);
    for (int i = 0; i < 60; ++i)
        sim.update(SimInput{}, Simulation::kStep);
    check(car->damage < 0.02f && std::abs(car->current.position.y - at.y) < 0.6f, "standing at the kerb, m", car->current.position.y - at.y);
    check(!egg.update(sim), "asleep until he's at the wheel");
    sim.putPlayerInCar(*car);
    check(egg.update(sim), "and it wakes when he is");
}

// Up on the thrusters, out over the city and back down on its wheels.
void flight()
{
    std::printf("Hover and flight\n");
    const auto w = city(0);
    Simulation sim(w);
    sim.trafficEnabled = sim.pedestriansEnabled = false;
    TimeTravelGame game(nullptr);
    game.placeCar(sim, sim.player().feet());
    Car* car = sim.cars().byId(game.carId);
    if (!car)
        return check(false, "a car to fly");
    sim.putPlayerInCar(*car);
    sim.beforePhysicsStep = [&](float s) { game.step(sim, s); };
    const HoverDrive& h = game.hover;
    float lowestAtSwing = 1e9f, tilt = 0.0f;
    auto run = [&](float seconds) {
        for (float t = 0.0f; t < seconds; t += Simulation::kStep) {
            sim.update({}, Simulation::kStep);
            if (foldPose(h.fold()).swing > 0.0f)
                lowestAtSwing = std::min(lowestAtSwing, h.height());
            tilt = std::max(tilt, std::acos(std::clamp((car->current.rotation * glm::vec3(0, 1, 0)).y, -1.0f, 1.0f)));
        }
    };
    run(1.0f);
    check(h.mode() == HoverDrive::Mode::Wheels && car->vehicle->state().wheelsOnGround == 4, "on its wheels to start with");
    game.toggleHover();
    run(4.0f);
    check(h.mode() == HoverDrive::Mode::Hover, "four seconds later it hovers");
    check(std::abs(h.height() - HoverDrive::kHoverHeight) < 0.12f, "steady, m up", h.height());
    check(lowestAtSwing > 0.35f, "the wheels only swing once they clear the road, m", lowestAtSwing);
    check(tilt < glm::radians(4.0f), "level all the way up, degrees", glm::degrees(tilt));
    const auto flat = h.foldWheels(car->wheels, car->current.rotation);
    float worst = 1.0f;
    for (size_t i = 0; i < 4; ++i)
        worst = std::min(worst, (flat[i].steering * glm::vec3(i % 2 ? 1.0f : -1.0f, 0, 0)).y);
    check(worst > 0.98f, "wheels flat, outer faces down", worst);

    game.hoverInput.climb = 1.0f;
    run(8.0f);
    game.hoverInput.climb = 0.0f;
    run(3.0f);
    const float high = car->current.position.y;
    check(high > 80.0f, "eight seconds of climb, m", high);
    run(5.0f);
    check(std::abs(car->current.position.y - high) < 1.0f, "hands off, it keeps its altitude, m", car->current.position.y - high);
    game.hoverInput.throttle = 1.0f;
    float to100 = -1.0f;
    for (int i = 0; i < 20 && to100 < 0.0f; ++i) {
        run(0.5f);
        if (car->vehicle->state().forwardSpeed > 100.0f * kMetresPerSecondPerMph)
            to100 = 0.5f * float(i + 1);
    }
    check(to100 > 2.0f && to100 < 6.0f, "0 to 100 mph, s", to100);
    run(25.0f);
    const float top = car->vehicle->state().forwardSpeed;
    check(top > 70.0f && top < HoverDrive::kTopSpeed, "flat out, m/s", top);
    check(std::abs(car->current.position.y - high) < 3.0f, "still level, m", car->current.position.y - high);
    const glm::vec3 before = car->current.rotation * glm::vec3(0, 0, 1);
    tilt = 0.0f;
    game.hoverInput.steer = 1.0f;
    run(1.5f);
    const glm::vec3 after = car->current.rotation * glm::vec3(0, 0, 1);
    check(glm::cross(before, after).y < -0.3f, "steering right turns it right", glm::cross(before, after).y);
    check(tilt > glm::radians(12.0f) && tilt < glm::radians(50.0f), "leaning into it, degrees", glm::degrees(tilt));
    game.hoverInput = {};
    game.hoverInput.brake = 1.0f;
    run(9.0f);
    check(std::abs(car->vehicle->state().forwardSpeed) < 9.0f, "the brakes stop it, m/s", car->vehicle->state().forwardSpeed);
    game.hoverInput = {};
    run(6.0f);

    // Back over the start's street, then down.
    glm::vec3 eye, look;
    w->findSpawn(eye, look);
    float yaw = 1.57f;
    const glm::vec3 street = arrivalSpot(*w, eye + glm::vec3(0, 0, -8.0f), yaw);
    car->vehicle->teleport(street + glm::vec3(0, 30.0f, 0), glm::angleAxis(yaw, glm::vec3(0, 1, 0)));
    car->vehicle->afterPhysics();
    game.hover.setFlying(street.y + 30.0f);
    run(1.0f);
    const float damage = car->damage;
    game.toggleHover();
    for (int i = 0; i < 60 && h.flying(); ++i) { // (the street streams in on its own thread)
        run(0.5f);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    run(1.0f);
    check(h.mode() == HoverDrive::Mode::Wheels && h.fold() == 0.0f, "X from 30 m up lands it");
    check(car->vehicle->state().wheelsOnGround == 4, "on all four", car->vehicle->state().wheelsOnGround);
    check(car->damage <= damage + 0.001f, "without a scratch", car->damage);
}

// The car's own model: its measurements agree with its place in the catalogue, every part is in the
// pack, and folding the wheels never puts one through the road.
void model()
{
    std::printf("The time car's model\n");
    const TimeCarSpec& s = timeCarSpec();
    check(s.length > 4.0f, "its measurements are in assets", s.length);
    // (Not last any more: vvslov's supercars and the new line come after it. Found by its slug, as the game does.)
    const auto& cat = carCatalogue();
    size_t at = cat.size() - 1;
    for (size_t i = 0; i < cat.size(); ++i)
        if (cat[i].slug == "aeon")
            at = i;
    const CarDesign& d = cat[at];
    check(d.slug == "aeon", "it's in the catalogue");
    check(std::abs(d.length - s.length) < 0.01f && std::abs(d.width - s.width) < 0.01f && std::abs(d.roofHeight - s.height) < 0.01f, "the same size there");
    check(std::abs(d.wheelbase - (s.frontAxleZ - s.rearAxleZ)) < 0.01f, "the same wheelbase", d.wheelbase);
    const CarModelData m = buildCarModel(d);
    // (vvslov's rebuilt Hourglass opens its hood; the first AEON, drawn where the Hourglass's pack isn't here, has none.)
    check((s.hood.degrees > 30.0f || !redline::fileExists(redline::assetPath("vehicles/aeon/aeon.json"))) && s.hatch.degrees > 30.0f && s.doorLeft.degrees > 30.0f,
          "its doors, hood and reactor lid open", s.hood.degrees);
    check(m.body.indices.size() > 300000, "its own body", double(m.body.indices.size() / 3));
    float lowest = 1e9f, flattest = 1.0f, out = 0.0f;
    const float height = HoverDrive::kHoverHeight;
    for (int i = 0; i <= 100; ++i) {
        const FoldPose pose = foldPose(float(i) / 100.0f);
        for (const bool front : {true, false}) {
            const PartPose hub = foldedHub(s, front, pose);
            const float r = front ? s.frontRadius : s.rearRadius, track = front ? s.frontTrack : s.rearTrack;
            const glm::vec3 centre = hub.rotation * glm::vec3(0.5f * track, r, front ? s.frontAxleZ : s.rearAxleZ) + hub.offset;
            const float tilt = std::abs((hub.rotation * glm::vec3(1, 0, 0)).y); // 1: lying flat
            const float under = r * std::sqrt(std::max(1.0f - tilt * tilt, 0.0f)) + 0.5f * (front ? s.frontTyre : s.rearTyre) * tilt;
            lowest = std::min(lowest, centre.y - under + height);
            if (i == 100) {
                flattest = std::min(flattest, tilt);
                out = std::max(out, centre.x);
            }
        }
    }
    check(lowest > 0.05f, "the folding wheels clear the road from hover height", lowest);
    check(flattest > 0.99f, "and end up lying flat", flattest);
    check(out < 0.5f * s.width + 0.45f, "still beside the car", out);
}

// Springfield, Missouri: its streets where they really are, dry land everywhere, the town level and
// smaller in 1955 than today, and every arrival there in the open too.
void springfieldMap()
{
    std::printf("Springfield\n");
    const auto now = city(0), then = city(worldEpoch(1955));
    const int c = springfield::kSquareLine;
    check(now->springfield() && now->springfield()->ok(), "its map is in assets");
    check(now->streetNameX(c, c).find("Park Central") != std::string::npos, "the square: " + now->streetNameX(c, c));
    check(now->streetNameZ(c, c - 3).find("Boonville") != std::string::npos, "north of it: " + now->streetNameZ(c, c - 3));
    check(now->streetNameZ(c, c + 3).find("South") != std::string::npos, "south of it: " + now->streetNameZ(c, c + 3));
    check(now->streetNameZ(c + 26, c + 20).find("Glenstone") != std::string::npos, "26 blocks east: " + now->streetNameZ(c + 26, c + 20));
    check(now->streetNameX(c - 35, c - 5).find("Kearney") != std::string::npos, "35 north: " + now->streetNameX(c - 35, c - 5));
    int blocks[2] = {}, streets[2] = {}, uneven = 0, wet = 0;
    float highest = 0.0f;
    for (int e = 0; e < 2; ++e) {
        const World& w = e == 0 ? *now : *then;
        for (int z = 0; z < w.blocksPerSide(); ++z)
            for (int x = 0; x < w.blocksPerSide(); ++x) {
                const glm::vec2 m = w.blockMin(x, z) + glm::vec2(w.settings().blockSize * 0.5f);
                const float h = w.groundHeight(m);
                highest = std::max(highest, h);
                wet += h < kWaterLevel + 0.5f && w.blockKind(x, z) != BlockKind::Corridor;
                blocks[e] += w.isUrban(x, z);
                if (w.isUrban(x, z))
                    uneven += std::abs(h) > 0.3f;
                streets[e] += w.roadX(x, z) == RoadKind::Street;
                streets[e] += w.roadZ(x, z) == RoadKind::Street;
            }
    }
    check(blocks[0] > 4000 && blocks[0] < 22000, "town blocks today", blocks[0]);
    check(blocks[1] > 1200 && blocks[1] < blocks[0] / 2, "and in 1955", blocks[1]);
    check(streets[0] > streets[1], "streets, more than then", double(streets[0] - streets[1]));
    check(uneven == 0, "the town is level", uneven);
    check(wet == 0, "no land under the water table", wet);
    check(highest > 25.0f && highest < 90.0f, "hills round it, m", highest);
    std::printf("  freeways:");
    for (const roads::Route& r : now->roads().routes())
        if (r.parent < 0)
            std::printf(" %s %.1f km;", r.spec.shortName.c_str(), double(r.length) * 0.001);
    std::printf("\n");
    glm::vec3 eye, look;
    now->findSpawn(eye, look);
    check(glm::length(glm::vec2(eye.x, eye.z)) < 400.0f, "you start downtown, m from the square", glm::length(glm::vec2(eye.x, eye.z)));
    int places = 0, yards = 0;
    for (const PlaceSite& p : now->placeSites())
        places += p.valid();
    for (const UtilitySite& u : now->utilitySites())
        yards += u.urban;
    check(places == kPlaceCount, "every place found a plot, of " + std::to_string(kPlaceCount), places);
    check(yards > 6, "substations (cores) in town", yards);
    // 1955's houses: the stone cottages, the plain ones from round the war and the first ranches among them, none from later.
    int kinds[8] = {}, late = 0;
    for (int z = c - 60; z < c + 60; ++z)
        for (int x = c - 60; x < c + 60; ++x)
            if (then->isUrban(x, z))
                for (const Lot& l : then->planBlock(x, z).lots)
                    if (l.house && l.home != Home::None) {
                        ++kinds[size_t(l.home)];
                        late += l.built > 1955;
                    }
    check(kinds[size_t(Home::SlabRock)] > 300, "sandstone cottages in 1955", kinds[size_t(Home::SlabRock)]);
    check(kinds[size_t(Home::Minimal)] > 300, "the plain cottages of the 1940s", kinds[size_t(Home::Minimal)]);
    check(kinds[size_t(Home::Ranch)] > 30, "the first ranch houses", kinds[size_t(Home::Ranch)]);
    check(late == 0 && kinds[size_t(Home::Suburban)] == 0, "and none built later", late);
    // The square: in every version of the town its buildings stand apart, inside their blocks and off the square itself.
    int crossed = 0, outside = 0, onIt = 0, cities_ = 0;
    std::vector<int> years = springfield::changeYears();
    years.insert(years.begin(), 1900);
    std::vector<std::array<int, 32>> named;
    for (int year : years) {
        const World w(WorldSettings::springfield(1987, worldEpoch(year)));
        const glm::vec2 mid = w.blockMin(c, c) - glm::vec2(w.roadWidth() * 0.5f);
        std::array<int, 32> has{};
        ++cities_;
        for (int z = c - 1; z <= c; ++z)
            for (int x = c - 1; x <= c; ++x) {
                const BlockPlan b = w.planBlock(x, z);
                has[31] += b.plaza.z > b.plaza.x;
                for (size_t i = 0; i < b.lots.size(); ++i) {
                    const Lot& l = b.lots[i];
                    ++has[size_t(l.front)];
                    outside += l.x0 < b.x0 + 3.9f || l.z0 < b.z0 + 3.9f || l.x1 > b.x1 - 3.9f || l.z1 > b.z1 - 3.9f || l.x1 - l.x0 < 4.0f || l.z1 - l.z0 < 4.0f;
                    onIt += l.x0 < mid.x + springfield::kSquareHalfX - 0.1f && l.x1 > mid.x - springfield::kSquareHalfX + 0.1f &&
                            l.z0 < mid.y + springfield::kSquareHalfZ - 0.1f && l.z1 > mid.y - springfield::kSquareHalfZ + 0.1f;
                    for (size_t j = 0; j < i; ++j)
                        crossed += l.x0 < b.lots[j].x1 && l.x1 > b.lots[j].x0 && l.z0 < b.lots[j].z1 && l.z1 > b.lots[j].z0;
                }
            }
        named.push_back(has);
    }
    check(crossed == 0 && outside == 0 && onIt == 0, "the square's buildings stand clear of each other and of it, in every version of the town", cities_);
    auto stood = [&](int year, Front f) {
        int n = 0;
        for (size_t i = 0; i < years.size(); ++i)
            if (years[i] <= year)
                n = named[i][size_t(f)];
        return n;
    };
    check(stood(1905, Front::Heers) == 0 && stood(1905, Front::BakerBlock) == 1, "before the fire of 1913, the Baker Block and no Heer's");
    check(stood(1945, Front::Heers) == 1 && stood(1945, Front::BakerBlock) == 1 && stood(1945, Front::Woolworth) == 0, "1945: both, and no Woolworth's yet");
    check(stood(1955, Front::HeersAnnex) == 1 && stood(1955, Front::BakerBlock) == 0 && stood(1955, Front::Woolworth) == 1 && stood(1955, Front::Electric) == 1,
          "1955: the store's addition, Woolworth's and the Electric");
    check(named[size_t(std::find(years.begin(), years.end(), 1953) - years.begin())][31] == 0 && named.back()[31] == 4, "cars on its corners in 1955, the plaza since 1970");
}

// The street furniture, the stop signs, the signals of each version of the town.
void streetChecks()
{
    using K = StreetPropKind;
    const int c = 100;
    auto count = [&](int year) {
        const World w(WorldSettings::springfield(1987, worldEpoch(year)));
        std::array<int, size_t(K::Count)> n{};
        for (int z = c - 8; z < c + 8; ++z)
            for (int x = c - 8; x < c + 8; ++x) {
                std::vector<StreetProp> props;
                streetPropsForBlock(w, x, z, props);
                for (const StreetProp& p : props)
                    ++n[size_t(p.kind)];
            }
        return n;
    };
    const auto fifties = count(1955), teens = count(1915), thirties = count(1935), now = count(2026);
    auto of = [](const auto& n, K k) { return n[size_t(k)]; };
    check(of(fifties, K::ParkingMeter) > 20 && of(fifties, K::Payphone) > 5 && of(fifties, K::Mailbox) > 5, "1955 has meters, phone booths and mailboxes",
          of(fifties, K::ParkingMeter));
    check(of(fifties, K::BikeRack) + of(fifties, K::Newsboxes) + of(fifties, K::Dumpster) + of(fifties, K::UtilityBox) == 0,
          "and nothing from later on its sidewalks");
    check(of(teens, K::ParkingMeter) + of(teens, K::Payphone) + of(teens, K::StopSign) + of(teens, K::StopSignYellow) == 0,
          "1915 has none of them, nor stop signs");
    check(of(now, K::StopSignYellow) == 0 && of(now, K::BikeRack) > 0 && of(now, K::Newsboxes) > 0, "today has today's street furniture");
    check(of(now, K::Lamp) == of(fifties, K::Lamp), "the lamps stand where they always have", of(now, K::Lamp));

    // Every stop sign stands on the right of a driver coming up to a junction without signals.
    int red[2] = {}, yellow[2] = {}, wrong = 0;
    for (int k = 0; k < 2; ++k) {
        const World w(WorldSettings::springfield(1987, worldEpoch(k == 0 ? 1935 : 1955)));
        for (int z = c - 20; z < c + 20; ++z)
            for (int x = c - 20; x < c + 20; ++x) {
                std::vector<StreetProp> props;
                streetPropsForBlock(w, x, z, props);
                for (const StreetProp& p : props) {
                    if (p.kind != K::StopSign && p.kind != K::StopSignYellow)
                        continue;
                    ++(p.kind == K::StopSign ? red : yellow)[k];
                    const glm::vec2 at(p.position.x, p.position.z), travel(-std::sin(p.yaw), -std::cos(p.yaw)), onRight(-travel.y, travel.x);
                    int lx = x, lz = z;
                    float best = 1e9f;
                    for (int j = 0; j < 4; ++j) {
                        const float d = glm::length(streets::junctionCentre(w, x + j % 2, z + j / 2) - at);
                        if (d < best) {
                            best = d;
                            lx = x + j % 2;
                            lz = z + j / 2;
                        }
                    }
                    const glm::vec2 to = streets::junctionCentre(w, lx, lz) - at;
                    wrong += streets::hasSignals(w, lx, lz) || glm::dot(to, travel) < 5.0f || glm::dot(to, onRight) > -5.0f || best > 20.0f;
                }
            }
    }
    check(red[0] == 0 && yellow[0] > 100, "1935's stop signs are yellow", yellow[0]);
    check(yellow[1] > 0 && red[1] > yellow[1], "1955's are mostly red, with some yellow ones left", red[1]);
    check(wrong == 0, "each stop sign is on the driver's right, before a junction without signals", wrong);
    int signals[2] = {};
    for (int k = 0; k < 2; ++k) {
        const World w(WorldSettings::springfield(1987, worldEpoch(k == 0 ? 1915 : 1955)));
        for (int z = c - 8; z <= c + 8; ++z)
            for (int x = c - 8; x <= c + 8; ++x)
                signals[k] += streets::hasSignals(w, x, z);
    }
    check(signals[0] == 0 && signals[1] > 5, "traffic signals in 1955, none in 1915", signals[1]);

    // Every period model builds, stands on the ground and is a sensible size; the crime game asks for none.
    int models = 0, bad = 0, borrowed = 0;
    for (int year : springfield::changeYears())
        for (int k = 0; k < int(K::Count); ++k)
            for (bool detail : {true, false}) {
                redline::MeshData mesh;
                if (!springfield::periodStreetProp(K(k), worldEpoch(year), detail, mesh))
                    continue;
                ++models;
                const glm::vec3 lo = mesh.bounds.min, hi = mesh.bounds.max;
                bad += mesh.indices.empty() || std::abs(lo.y) > 0.05f || hi.y < 0.4f || hi.y > 4.0f || hi.x - lo.x > 2.5f || hi.z - lo.z > 1.2f;
                for (const redline::Vertex& v : mesh.vertices)
                    bad += !(std::abs(glm::length(v.normal) - 1.0f) < 0.01f);
            }
    const World island{WorldSettings{}};
    for (int k = 0; k < int(K::Count); ++k) {
        redline::MeshData mesh;
        borrowed += streetPropMeshFor(island, K(k), true, mesh);
    }
    check(models > 60 && bad == 0, "the period models are whole", models);
    check(borrowed == 0, "the crime game keeps its own");
}

// Its cars: the right ones for the year, each a whole model that fits its own collision shape, and
// nothing modern at the kerb in 1955.
void carChecks()
{
    std::printf("The cars of a year\n");
    const auto& list = carCatalogue();
    int period = 0, whole = 0, seated = 0;
    float worst = 0.0f;
    for (const CarDesign& d : list) {
        if (d.madeFrom == 0)
            continue;
        ++period;
        const CarModelData m = buildCarModel(d);
        whole += m.modelled && m.body.indices.size() > 200000 && m.bodyMid.indices.size() < 150000 && m.bodyFar.indices.size() < 30000 && !m.glass.indices.empty();
        // Up to 12 cm of bumper guards and trim outside the measured size; the aerial isn't counted.
        const glm::vec3 lo = m.bodyFar.bounds.min, hi = m.bodyFar.bounds.max;
        worst = std::max({worst, std::abs(hi.z - 0.5f * d.length), std::abs(lo.z + 0.5f * d.length), std::abs(hi.x - 0.5f * d.width), std::abs(hi.y - (m.beacon ? m.lightBar.y + 0.184f : d.roofHeight))});
        std::printf("    %d %s: length %.2f..%.2f of %.2f, half width %.2f of %.2f, height %.2f of %.2f\n", int(&d - list.data()), d.model.c_str(), lo.z, hi.z, d.length, hi.x, 0.5f * d.width, hi.y, d.roofHeight);
        const bool truck = d.bed;
        // (A bench seat in the back sits three: vvslov's handed-over 1950s cars have five seats.)
        bool inside = truck ? m.seats.size() == 2u : m.seats.size() == 4u || (d.piecePack && m.seats.size() == 5u);
        for (const glm::vec3& s : m.seats)
            inside &= std::abs(s.x) < 0.5f * d.width - 0.25f && s.y > 0.5f && s.y < d.roofHeight - 0.8f && std::abs(s.z) < 0.35f * d.length;
        seated += inside;
    }
    check(period == 11, "eleven period cars", period);

    // The police and the ambulance drive the year's cars too.
    auto fleet = [&](Livery service, int year) { return list[size_t(serviceCarModel(service, year))].slug; };
    check(fleet(Livery::Police, 1949) == "garland-fleetway-patrol" && fleet(Livery::Police, 1955) == "garland-crestway-patrol" &&
              fleet(Livery::Ambulance, 1955) == "garland-crestway-ambulance",
          "a black and white patrol car of the year, and an ambulance");
    check(fleet(Livery::Police, 1926) == "halden-eight-police", "old Shy Town's squad car in 1926");
    check(serviceCarModel(Livery::Police, 0) == carModelWithLivery(Livery::Police) && serviceCarModel(Livery::Police, 1995) == carModelWithLivery(Livery::Police) &&
              serviceCarModel(Livery::FireEngine, 1955) == carModelWithLivery(Livery::FireEngine),
          "today's in today's town, and today's where there is no old one yet");
    int beacons = 0, onDuty = 0, sirens = 0;
    for (const CarDesign& d : list) {
        if (d.duty == Livery::None || d.madeFrom == 0) // (today's handed-over police SUV is on duty too, with its own lamps)
            continue;
        ++onDuty;
        const CarModelData m = buildCarModel(d);
        beacons += d.madeFrom < 1930 ? !m.beacon : m.hasLightBar && m.beacon && std::abs(m.lightBar.y - d.roofHeight) < 0.05f;
        sirens += carControls(d).has(vehicles::kSiren);
    }
    check(onDuty == 4 && beacons == 4 && sirens == 4, "each with a red beacon on its roof (none yet in 1926) and a siren", beacons);
    check(whole == period, "each with its own Blender-built body, glass and light copies", whole);
    check(worst < 0.12f, "as long, wide and tall as the drawing says", worst);
    check(seated == period, "with room for heads on every seat", seated);

    auto mix = [&](int year) {
        std::vector<int> n(list.size() + 1, 0);
        for (int k = 0; k < 1000; ++k)
            ++n[size_t(periodCarModel(year, (float(k) + 0.5f) / 1000.0f) + 1)];
        return n;
    };
    auto from = [&](const std::vector<int>& n, int lo, int hi) {
        int sum = 0;
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i].madeFrom >= lo && list[i].madeFrom <= hi)
                sum += n[i + 1];
        return sum;
    };
    int stray = 0;
    for (int year : {0, 1949, 1955, 1958}) {
        const auto n = mix(year);
        for (size_t i = 0; i < list.size(); ++i)
            stray += list[i].duty != Livery::None ? n[i + 1] : 0;
    }
    check(stray == 0, "nobody else drives a police car", stray);
    check(mix(1930)[0] == 1000, "none before 1941 yet");
    check(from(mix(1945), 1941, 1941) == 1000, "in 1945 only what was built before the war stopped it");
    check(from(mix(1953), 1954, 2100) == 0 && from(mix(1953), 1949, 1951) > 200, "1953 has nothing from 1955");
    const auto then = mix(1955);
    check(from(then, 1954, 1955) > 150 && from(then, 1941, 1951) > 500 && from(then, 0, 0) == 0, "1955: some new, most older, none modern", from(then, 1954, 1955));
    check(from(mix(1959), 1954, 1955) > from(then, 1954, 1955), "more of the new ones by 1959", from(mix(1959), 1954, 1955));
    const int kept = from(mix(0), 1, 2100);
    check(kept > 0 && kept < 25, "and now and then one still going today, of a thousand", kept);

    const World town(WorldSettings::springfield(1987, worldEpoch(1955)));
    std::vector<ParkedSlot> slots;
    for (int z = 92; z < 108; ++z)
        for (int x = 92; x < 108; ++x)
            parkedCarsForBlock(town, x, z, slots);
    int wrong = 0;
    for (const ParkedSlot& s : slots)
        wrong += list[size_t(s.model)].madeFrom == 0 || list[size_t(s.model)].madeFrom > 1955;
    check(slots.size() > 100 && wrong == 0, "every car at the kerb downtown in 1955 is one of them", double(slots.size()));
}

} // namespace

int main()
{
    addTimeCarToCatalogue();
    dates();
    model();
    panel();
    coils();
    cities();
    springfieldMap();
    streetChecks();
    carChecks();
    there();
    letGo();
    oldShyTown();
    streetLife();
    harbour();
    beatPolice();
    egg();
    flight();
    std::printf(g_failures ? "%d checks failed\n" : "All time travel checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
