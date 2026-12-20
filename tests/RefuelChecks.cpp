// Headless refuelling checks (shops S1): cars really burn fuel, at believable
// rates, and the pumps really fill them.
//
// 1. Fuel economy on a flat test track: each kind of car cruising at 55 mph
//    and idling, with the game's burn sped-up turned off (burnScale 1). A
//    family sedan should land near its sticker (~30 mpg highway), a pickup
//    near 20, a sports car in between, idle near half a gallon an hour.
// 2. A full fill at a real forecourt in the generated city: pay by card,
//    pick a grade, lift the nozzle, pump until it clicks off, hang up. The
//    fill takes as long as a 9.2 gal/min nozzle would (sped up by the
//    pump's timeScale), the tank ends within a few tenths of brim full, the
//    wallet is charged the pump's sale, and the click comes before the brim.
// 3. A diesel nozzle won't fit a petrol car; petrol in a diesel truck chokes
//    it; a dry tank stalls the engine.
// 4. Prices: every brand and grade, each day, sits within cents of the city's
//    real average, premium over mid over regular, and ends in 9/10 of a cent.
//
// Run RedlineRefuelChecks; non-zero exit if anything failed.

#include "CarModels.h"
#include "Cars.h"
#include "Simulation.h"
#include "World.h"
#include "fuel/Forecourt.h"
#include "fuel/Refuel.h"
#include "fuel/Tanks.h"
#include "places/PlaceSystem.h"

#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/Vehicle.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::fuel;
using namespace redline::physics;

namespace {

int g_failures = 0;
constexpr float kStep = 1.0f / 60.0f;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

struct Economy {
    double mpg = 0.0, idleGph = 0.0;
};

// Cruise at `mph` on a flat floor and burn: miles per gallon, and gallons an hour at idle.
Economy measure(const CarDesign& d, const VehicleSettings& s)
{
    PhysicsWorld world;
    JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(6000, 1, 6000));
    world.addStatic(floor.GetPtr(), {0, -1, 0});
    Vehicle car(world, s, {0, 0.05f, -5000.0f}, glm::quat(1, 0, 0, 0));
    FuelTanks tanks;
    tanks.burnScale = 1.0f;
    tanks.tank(1, d).gallons = tanks.tank(1, d).capacity; // (full: no dry-tank stumbles)
    const float target = 55.0f * 0.44704f;               // m/s
    DriverInput in;
    // Up to speed, then hold it 90 s with a gentle throttle controller.
    float burnt = 0.0f, metres = 0.0f, integral = 0.0f;
    double sumThrottle = 0.0, sumRpm = 0.0, sumGear = 0.0;
    for (int i = 0; i < 60 * 150; ++i) {
        const float v = car.state().forwardSpeed;
        const float e = target - v;
        if (v > target - 3.0f)
            integral = std::clamp(integral + e * kStep * 0.08f, 0.0f, 1.0f);
        in.throttle = v < target - 3.0f ? 1.0f : std::clamp(0.15f * e + integral, 0.0f, 1.0f);
        in.brake = 0.0f;
        if (i >= 60 * 60) {
            sumThrottle += car.state().throttle;
            sumRpm += car.state().rpm;
            sumGear += car.state().gear;
        }
        car.drive(in, kStep);
        world.step(kStep);
        car.afterPhysics();
        if (i >= 60 * 60) { // last 90 s: steady
            burnt += tanks.burn(1, d, s, car.state(), kStep);
            metres += std::abs(car.state().forwardSpeed) * kStep;
        }
    }
    Economy e;
    std::printf("      (cruise: game throttle %.3f, %.0f rpm, gear %.1f, %.1f mph)\n", sumThrottle / (60 * 90), sumRpm / (60 * 90),
                sumGear / (60 * 90), double(metres / 90.0f / 0.44704f));
    e.mpg = burnt > 0.0f ? (metres / 1609.344) / burnt : 0.0;
    // Idle: stopped, in neutral (no throttle), 60 s.
    float idle = 0.0f;
    in = DriverInput{};
    in.brake = 1.0f;
    for (int i = 0; i < 60 * 20; ++i) {
        car.drive(in, kStep);
        world.step(kStep);
        car.afterPhysics();
    }
    in.brake = 0.0f;
    for (int i = 0; i < 60 * 60; ++i) {
        car.park();
        world.step(kStep);
        car.afterPhysics();
        idle += tanks.burn(1, d, s, car.state(), kStep);
    }
    e.idleGph = idle * 60.0;
    return e;
}

void steps(Simulation& sim, PlaceSystem& places, Refuel& refuel, int n, RefuelInput in = {})
{
    SimInput idle;
    for (int i = 0; i < n; ++i) {
        idle.drive.throttle *= refuel.throttleFactor(sim);
        sim.update(idle, Simulation::kStep);
        refuel.update(sim, places, in, Simulation::kStep);
        in.interact = false;
        in.back = false;
        in.browse = 0;
    }
}

void press(Simulation& sim, PlaceSystem& places, Refuel& refuel)
{
    RefuelInput in;
    in.interact = true;
    steps(sim, places, refuel, 1, in);
    steps(sim, places, refuel, 3);
}

int findModel(const std::function<bool(const CarDesign&, const TankSpec&)>& want)
{
    const auto& cat = carCatalogue();
    for (size_t i = 0; i < cat.size(); ++i)
        if (want(cat[i], tankSpecFor(cat[i])))
            return int(i);
    return -1;
}

} // namespace

int main()
{
    std::printf("Prices:\n");
    {
        const char* brands[] = {"Shill", "Speedweigh", "Big Profits", "Mara-thin", "Gas & Go"};
        const float city[] = {3.933f, 4.671f, 5.278f, 5.922f};
        bool ordered = true, near = true, nines = true;
        for (const char* b : brands)
            for (int day = 0; day < 30; ++day) {
                float last = 0.0f;
                for (int g = 0; g < 4; ++g) {
                    const float p = pricePerGallon(std::string(b) + " #12", Grade(g), day);
                    if (g < 3 && p <= last)
                        ordered = false;
                    last = p;
                    if (std::abs(p - city[g]) > 0.32f)
                        near = false;
                    const float tenth = std::fmod(p * 1000.0f + 0.5f, 10.0f);
                    if (std::abs(tenth - 9.5f) > 0.6f)
                        nines = false;
                }
            }
        check(ordered, "premium over midgrade over regular, every brand, every day", 1);
        check(near, "every price within 32 cents of the city's average", 1);
        check(nines, "every price ends in nine tenths of a cent", 1);
        std::printf("    Shill regular today: $%s\n", priceText(pricePerGallon("Shill #1", Grade::Regular, 0)).c_str());
    }

    std::printf("Fuel economy (55 mph cruise, idle):\n");
    {
        const auto& cat = carCatalogue();
        struct Pick {
            const char* what;
            int model;
            double lo, hi; // mpg
        };
        std::vector<Pick> picks = {
            {"a family sedan", findModel([](const CarDesign& d, const TankSpec& t) {
                 return d.style == BodyStyle::Sedan && t.wants == Grade::Regular && !t.electric && !t.diesel && d.length < 5.2f;
             }), 22.0, 42.0},
            {"a pickup", findModel([](const CarDesign& d, const TankSpec& t) {
                 return d.style == BodyStyle::Pickup && !t.diesel && !t.electric;
             }), 13.0, 28.0},
            {"a premium sports car", findModel([](const CarDesign& d, const TankSpec& t) {
                 return t.wants == Grade::Premium && !t.electric && (d.style == BodyStyle::Coupe || d.style == BodyStyle::Muscle);
             }), 14.0, 36.0},
            {"a diesel work truck", findModel([](const CarDesign&, const TankSpec& t) { return t.diesel && t.capacity >= 50.0f; }),
             4.0, 16.0},
        };
        for (const Pick& p : picks) {
            if (p.model < 0) {
                check(false, std::string("found ") + p.what + " in the catalogue", -1);
                continue;
            }
            const CarDesign& d = cat[size_t(p.model)];
            const CarModelData model = buildCarModel(d);
            const Economy e = measure(d, model.physics);
            const TankSpec spec = tankSpecFor(d);
            std::printf("    %-22s %s %s: %.1f mpg, idle %.2f gal/h, tank %.0f gal %s\n", p.what, d.make.c_str(), d.model.c_str(),
                        e.mpg, e.idleGph, double(spec.capacity), spec.diesel ? "diesel" : gradeName(spec.wants));
            check(e.mpg > p.lo && e.mpg < p.hi, std::string(p.what) + ": believable highway mpg", e.mpg);
            check(e.idleGph > 0.15 && e.idleGph < 1.6, std::string(p.what) + ": believable idle burn", e.idleGph);
            check(spec.fillerZ < 0.0f, std::string(p.what) + ": filler behind the middle", spec.fillerZ);
        }
    }

    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true;
    Simulation sim(world);
    PlaceSystem places(*world);
    places.addCash(500);
    check(!world->fuelSites().empty(), "the city has gas stations", double(world->fuelSites().size()));
    // A card-paying brand's site (not Gas & Go, which is cash after).
    int site = 0;
    for (size_t i = 0; i < world->fuelSites().size(); ++i)
        if (!brandInfo(world->fuelSites()[i].name).cashOnly) {
            site = int(i);
            break;
        }
    {
        Refuel settle;
        steps(sim, places, settle, 30); // (let the world settle)
    }

    std::printf("A full fill by card at %s:\n", world->fuelSites()[size_t(site)].name.c_str());
    {
        Refuel refuel;
        const int sedan = findModel([](const CarDesign& d, const TankSpec& t) {
            return d.style == BodyStyle::Sedan && !t.electric && !t.diesel && t.wants == Grade::Regular;
        });
        Car* car = Refuel::parkAtPump(sim, site, 0, 1, std::max(sedan, 0));
        check(car != nullptr, "parked a sedan at pump 1", sedan);
        if (car) {
            steps(sim, places, refuel, 60);
            refuel.setLastCarFuel(sim, 0.1f);
            const Tank* t0 = refuel.carTank(sim);
            const float start = t0 ? t0->gallons : 0.0f, cap = t0 ? t0->capacity : 0.0f;
            const int cash0 = places.cash();
            const TankSpec spec = tankSpecFor(carCatalogue()[size_t(car->model)]);
            const float filler = glm::length(Refuel::fillerOf(*car, spec) - sim.player().feet());
            check(filler < 1.4f, "the filler is in reach of the pump's stand", filler);
            check(refuel.keysTaken(), "at the pump: its keys work", 1);
            press(sim, places, refuel); // wake the screen
            check(refuel.session().stage == PumpStage::Payment, "the screen asks how to pay", int(refuel.session().stage));
            press(sim, places, refuel); // card
            check(refuel.session().stage == PumpStage::Grade, "card approved: pick a grade", int(refuel.session().stage));
            press(sim, places, refuel); // regular, lift the nozzle
            check(refuel.hoseOut(), "the nozzle is out", 1);
            press(sim, places, refuel); // into the filler
            check(refuel.session().stage == PumpStage::Pumping, "the nozzle went in", int(refuel.session().stage));
            // Hold the trigger until it clicks.
            RefuelInput hold;
            hold.interactHeld = true;
            float pumped = 0.0f;
            int clickedAt = -1;
            for (int i = 0; i < 60 * 120 && clickedAt < 0; ++i) {
                steps(sim, places, refuel, 1, hold);
                pumped += Simulation::kStep;
                if (refuel.session().full)
                    clickedAt = i;
            }
            const Tank* t = refuel.carTank(sim);
            const float went = t ? t->gallons - start : 0.0f;
            const float expect = went / (9.2f / 60.0f * refuel.timeScale) + 0.3f;
            std::printf("    %.2f gal in %.1f s (expected ~%.1f s at 9.2 gpm x%.0f), %.2f gal short of brim\n", double(went),
                        double(pumped), double(expect), double(refuel.timeScale), double(cap - (t ? t->gallons : 0.0f)));
            check(clickedAt >= 0, "the nozzle clicked off on its own", pumped);
            check(std::abs(pumped - expect) < 1.5f, "the fill took as long as a real nozzle (sped up)", pumped);
            check(t && cap - t->gallons > 0.2f && cap - t->gallons < 0.4f, "it clicked about 0.3 gal short of brim", t ? cap - t->gallons : -1);
            // Still holding: nothing until it's let go and squeezed again.
            const float clicked = t ? t->gallons : 0.0f;
            steps(sim, places, refuel, 60, hold);
            check(refuel.carTank(sim)->gallons - clicked < 1e-4f, "held after the click: no more flow", refuel.carTank(sim)->gallons - clicked);
            // Top off: let go, squeeze again, it clicks at the brim.
            steps(sim, places, refuel, 5);
            for (int i = 0; i < 60 * 30; ++i)
                steps(sim, places, refuel, 1, hold);
            check(cap - refuel.carTank(sim)->gallons < 0.01f, "topped off to the brim", cap - refuel.carTank(sim)->gallons);
            const float sale = refuel.session().sale;
            RefuelInput back;
            back.back = true;
            steps(sim, places, refuel, 1, back);
            steps(sim, places, refuel, 3);
            check(refuel.session().stage == PumpStage::Receipt || refuel.session().stage == PumpStage::None, "hung up", int(refuel.session().stage));
            const int paid = cash0 - places.cash();
            std::printf("    sale $%.2f, wallet -$%d\n", double(sale), paid);
            check(std::abs(float(paid) - sale) <= 1.0f, "the card was charged the sale", paid);
            check(sale > 0.0f && std::abs(sale - refuel.session().gallons * refuel.session().price) < 0.02f, "sale = gallons x price", sale);
        }
    }

    std::printf("Misfuels and running dry:\n");
    {
        Refuel refuel;
        const int sedan = findModel([](const CarDesign& d, const TankSpec& t) {
            return d.style == BodyStyle::Sedan && !t.electric && !t.diesel;
        });
        Car* car = Refuel::parkAtPump(sim, site, 0, -1, std::max(sedan, 0));
        if (car) {
            steps(sim, places, refuel, 60);
            press(sim, places, refuel);
            press(sim, places, refuel);
            RefuelInput down;
            down.browse = -1; // Regular -> Diesel (wraps)
            steps(sim, places, refuel, 1, down);
            press(sim, places, refuel);
            check(refuel.session().grade == Grade::Diesel, "picked diesel", int(refuel.session().grade));
            steps(sim, places, refuel, 10); // (at the filler: no "put it in" offered)
            check(refuel.session().stage == PumpStage::Carry, "the diesel nozzle won't go into a petrol car", int(refuel.session().stage));
            check(refuel.prompt().find("won't fit") != std::string::npos, "and the prompt says so", 1);
        }
        // Petrol into a diesel: it runs rough, then chokes.
        const int truck = findModel([](const CarDesign&, const TankSpec& t) { return t.diesel; });
        if (truck >= 0) {
            FuelTanks tanks;
            const CarDesign& d = carCatalogue()[size_t(truck)];
            tanks.tank(7, d).gallons = 2.0f;
            tanks.add(7, d, Grade::Regular, 6.0f);
            const Tank& t = *tanks.find(7);
            check(t.wrongFuel > 5.9f, "petrol in a diesel counts as the wrong fuel", t.wrongFuel);
            const CarModelData m = buildCarModel(d);
            VehicleState st{};
            for (int i = 0; i < 60 * 120; ++i)
                tanks.burn(7, d, m.physics, st, kStep);
            check(tanks.dead(7) || tanks.throttleFactor(7, 10.0f) < 0.8f, "a diesel on petrol runs rough or dies", tanks.throttleFactor(7, 10.0f));
        }
        // Run a sedan dry: it stumbles near empty, then dies.
        if (sedan >= 0) {
            FuelTanks tanks;
            const CarDesign& d = carCatalogue()[size_t(sedan)];
            tanks.tank(9, d).gallons = 0.02f;
            const CarModelData m = buildCarModel(d);
            VehicleState st{};
            float least = 1.0f;
            for (int i = 0; i < 60 * 600 && !tanks.dead(9); ++i) {
                tanks.burn(9, d, m.physics, st, kStep);
                least = std::min(least, tanks.throttleFactor(9, float(i) * kStep));
            }
            check(least < 0.9f, "nearly dry: the engine stumbles", least);
            check(tanks.dead(9) && tanks.throttleFactor(9, 0.0f) == 0.0f, "dry: the engine dies", tanks.find(9)->gallons);
        }
    }

    std::printf("%s\n", g_failures ? "SOME CHECKS FAILED" : "All refuel checks passed");
    return g_failures ? 1 : 0;
}
