// Headless checks for the one school bus Teo can have (vehicles/SchoolBus.h):
//
//   * it waits on school days only, 8:00 to 8:15 and 15:45 to 16:00;
//   * the main school (Steinhaus High) has the spot, in its bus lane;
//   * at 8:05 on a Monday with Teo near, a parked, empty school bus stands there; none before the
//     minutes start or with Teo far away;
//   * it stays while Teo is near (also after its minutes), and is gone once he has walked away;
//   * not again at 9:00 (outside its minutes), back the next school day;
//   * in it, Teo is told where to take it;
//   * kept (the story flag): it never turns up at the school again, and stands in its own bay in
//     Marina Towers' big-vehicle garage when Teo is there.
//
// Prints what happened and returns non-zero if any check failed.

#include "CarModels.h"
#include "Cars.h"
#include "Simulation.h"
#include "World.h"
#include "buildings/MarinaGarage.h"
#include "buildings/MarinaPity.h"
#include "story/StoryState.h"
#include "vehicles/SchoolBus.h"

#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

using namespace sandbox;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

// Game clock: day (0 = day 1, a Monday) and hour.
double at(int day, float hour) { return double(day) * 24.0 + double(hour); }

const Car* busNear(const Simulation& sim, const glm::vec3& p, float r)
{
    const int model = carModelWithLivery(Livery::SchoolBus);
    for (const auto& c : sim.cars().cars())
        if (c->model == model && glm::length(glm::vec2(c->current.position.x - p.x, c->current.position.z - p.z)) < r)
            return c.get();
    return nullptr;
}

int busCount(const Simulation& sim)
{
    const int model = carModelWithLivery(Livery::SchoolBus);
    int n = 0;
    for (const auto& c : sim.cars().cars())
        n += c->model == model ? 1 : 0;
    return n;
}

} // namespace

int main()
{
    WorldSettings settings;
    const auto shared = std::make_shared<const World>(settings);
    const World& world = *shared;

    std::printf("When it waits:\n");
    using vehicles::schoolBusWaits;
    check(schoolBusWaits(at(0, 8.05f)) && schoolBusWaits(at(4, 15.9f)), "Monday 8:03, Friday 15:54", 1);
    check(!schoolBusWaits(at(0, 7.95f)) && !schoolBusWaits(at(0, 8.3f)) && !schoolBusWaits(at(0, 12.0f)) && !schoolBusWaits(at(0, 16.05f)),
          "not at 7:57, 8:18, noon or 16:03", 0);
    check(!schoolBusWaits(at(5, 8.05f)) && !schoolBusWaits(at(6, 15.8f)) && schoolBusWaits(at(7, 8.1f)), "not at the weekend, again the next Monday", 0);

    std::printf("Where:\n");
    glm::vec3 spot{0.0f};
    float yaw = 0.0f;
    const bool has = vehicles::schoolBusSpot(world, spot, yaw);
    check(has, "the main school's bus lane has the spot", has ? 1 : 0);
    std::printf("    at (%.2f, %.2f, %.2f), yaw %.3f\n", double(spot.x), double(spot.y), double(spot.z), double(yaw));
    if (!has) {
        std::printf("SCHOOL BUS CHECKS FAILED (%d failed)\n", g_failures + 1);
        return 1;
    }

    Simulation::deterministic = true;
    Simulation sim(shared);
    story::StoryState story;
    vehicles::SchoolBusUnique bus(world);
    std::vector<std::string> said;
    const glm::vec3 side = spot + glm::vec3(std::cos(yaw) * 9.0f, 0.2f, -std::sin(yaw) * 9.0f); // beside the lane
    const glm::vec3 far = spot + glm::vec3(600.0f, 0.2f, 0.0f);
    auto run = [&](double clock, int steps) {
        for (int i = 0; i < steps; ++i) {
            sim.update(SimInput{}, Simulation::kStep);
            bus.update(sim, story, clock, said);
        }
    };

    std::printf("At the school:\n");
    sim.spawnPlayer(side, 0.0f);
    run(at(0, 7.9f), 30);
    check(busCount(sim) == 0, "no bus at 7:54", busCount(sim));
    sim.spawnPlayer(far, 0.0f);
    run(at(0, 8.05f), 10);
    check(busCount(sim) == 0, "none with Teo 600 m away at 8:03", busCount(sim));
    sim.spawnPlayer(side, 0.0f);
    run(at(0, 8.05f), 60);
    const Car* b = busNear(sim, spot, 3.0f);
    check(b != nullptr, "at 8:03 a school bus stands in the lane", b ? 1 : 0);
    if (b) {
        const glm::vec3 fwd = b->current.rotation * glm::vec3(0, 0, 1);
        check(std::abs(std::remainder(std::atan2(fwd.x, fwd.z) - yaw, 6.2831853f)) < 0.1f, "nose out to the street", std::atan2(fwd.x, fwd.z));
        check(!b->driven && !b->traffic, "parked and empty", b->driven ? 1 : 0);
    }
    run(at(0, 8.6f), 60);
    check(busNear(sim, spot, 3.0f) != nullptr, "still there at 8:36 with Teo beside it", 1);
    sim.spawnPlayer(far, 0.0f);
    run(at(0, 8.6f), 10);
    check(busCount(sim) == 0, "gone once Teo has walked away", busCount(sim));
    sim.spawnPlayer(side, 0.0f);
    run(at(0, 9.0f), 30);
    check(busCount(sim) == 0, "not there at 9:00", busCount(sim));
    run(at(0, 15.8f), 30);
    check(busNear(sim, spot, 3.0f) != nullptr, "back at 15:48", 1);

    std::printf("In it:\n");
    if (Car* c = sim.cars().byId(bus.atSchool())) {
        sim.putPlayerInCar(*c);
        said.clear();
        run(at(0, 15.8f), 5);
        check(!said.empty() && said[0].find("Marina Towers") != std::string::npos, "Teo is told where to keep it", double(said.size()));
        check(story.get(vehicles::kSchoolBusKeptFlag) == 0, "not kept yet (not in the garage)", 0);
    } else {
        check(false, "the bus to get into", 0);
    }

    std::printf("Kept:\n");
    // (Delivered: the flag the garage's ramp sets. The drive across town isn't run here.)
    Simulation sim2(shared);
    vehicles::SchoolBusUnique kept(world);
    story.set(vehicles::kSchoolBusKeptFlag, 1);
    sim2.spawnPlayer(side, 0.0f);
    for (int i = 0; i < 60; ++i) {
        sim2.update(SimInput{}, Simulation::kStep);
        kept.update(sim2, story, at(1, 8.05f), said);
    }
    check(busCount(sim2) == 0, "never at the school again (Tuesday 8:03)", busCount(sim2));
    if (buildings::marinaPlacement(world)) {
        const int bayIndex = buildings::marinaGarageReserved(world, "school-bus");
        check(bayIndex >= 0, "its bay in the big-vehicle garage", bayIndex);
        if (bayIndex >= 0) {
            const buildings::GarageBay& bay = buildings::marinaGarageBays(world)[size_t(bayIndex)];
            sim2.spawnPlayer(bay.at + glm::vec3(3.5f, 0.1f, 0.0f), 0.0f);
            for (int i = 0; i < 60; ++i) {
                sim2.update(SimInput{}, Simulation::kStep);
                kept.update(sim2, story, at(1, 12.0f), said);
            }
            const Car* inBay = busNear(sim2, bay.at, 2.0f);
            check(inBay != nullptr && busCount(sim2) == 1, "standing in its own bay when Teo is in the garage", double(busCount(sim2)));
            if (inBay)
                check(std::abs(inBay->current.position.y - bay.at.y) < 0.5f, "on the garage floor", inBay->current.position.y - bay.at.y);
        }
    }

    std::printf("%s (%d failed)\n", g_failures == 0 ? "All school bus checks passed" : "SCHOOL BUS CHECKS FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
