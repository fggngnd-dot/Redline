// Headless checks of the test driver behind --cruise (game/src/RoadCruise.h): at speed through downtown traffic it
// keeps to the streets, turns at junctions, and doesn't wreck the car, so a fast-drive measurement on the PC drives
// the same streets every run.
//
// Run RedlineRoadCruiseChecks; non-zero exit if any check failed.
#include "RoadCruise.h"
#include "Simulation.h"
#include "Traffic.h"
#include "World.h"

#include <redline/Profiler.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

using namespace sandbox;

namespace {

int g_failed = 0;
int g_passed = 0;

void check(bool ok, const std::string& what)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    (ok ? g_passed : g_failed)++;
}

} // namespace

int main()
{
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    // Where --drive starts (by the shop at the game's start), downtown with its traffic.
    const float row = std::floor((-537.0f - world->origin().y) / world->pitch() + 0.5f);
    const float roadZ = world->origin().y + row * world->pitch() + world->roadWidth() * 0.5f;
    Simulation sim(world);
    sim.setHourOfDay(std::getenv("CRUISE_HOUR") ? float(std::atof(std::getenv("CRUISE_HOUR"))) : 12.5f);
    sim.spawnPlayerInCar(0, {900.0f, 0.4f, roadZ + settings.laneWidth * 0.5f}, 1.5707963f);
    RoadCruise cruise(80.0f);
    SimInput in;
    float fastest = 0.0f, offRoadFor = 0.0f, worstOffRoad = 0.0f;
    glm::vec3 start = sim.playerCar()->vehicle->state().position;
    float travelled = 0.0f, stoppedFor = 0.0f, longestStop = 0.0f;
    glm::vec3 last = start;
    const int steps = int(90.0f / Simulation::kStep); // 90 s
    for (int i = 0; i < steps; ++i) {
        redline::profile::beginFrame();
        const Car* car = sim.playerCar();
        if (!car || !car->vehicle)
            break;
        std::vector<glm::vec2> others;
        for (const auto& c : sim.cars().cars()) // (every other car, parked ones too: as --cruise does)
            if (c.get() != car)
                others.push_back({c->current.position.x, c->current.position.z});
        const redline::physics::VehicleState& st = car->vehicle->state();
        in.drive = cruise.step(*world, st, others);
        sim.update(in, Simulation::kStep);
        if (!sim.playerCar() || !sim.playerCar()->vehicle)
            break; // (thrown out in a crash: failed below, not a crash of the check itself)
        const glm::vec3 p = sim.playerCar()->vehicle->state().position;
        travelled += glm::length(glm::vec2(p.x - last.x, p.z - last.z));
        last = p;
        stoppedFor = std::abs(st.forwardSpeed) < 0.5f ? stoppedFor + Simulation::kStep : 0.0f;
        longestStop = std::max(longestStop, stoppedFor);
        fastest = std::max(fastest, st.forwardSpeed * 3.6f);
        // On a road: the block grid's road bands (a block's inside is off the road).
        const float pitch = world->pitch(), rw = world->roadWidth();
        auto inRoad = [&](float v, float o) {
            float f = std::fmod(v - o, pitch);
            if (f < 0.0f)
                f += pitch;
            return f < rw + 1.0f || f > pitch - 1.0f;
        };
        const bool onRoad = inRoad(p.x, world->origin().x) || inRoad(p.z, world->origin().y);
        offRoadFor = onRoad ? 0.0f : offRoadFor + Simulation::kStep;
        worstOffRoad = std::max(worstOffRoad, offRoadFor);
        if (std::getenv("CRUISE_TRACE") && i % 600 == 0)
            for (const auto& a : sim.traffic().agents()) {
                const glm::vec2 q(a->position.x - last.x, a->position.z - last.z);
                if (a->car != car && glm::length(q) < 30.0f)
                    std::printf("    near: %.1f %.1f mode %d speed %.1f  (%s)\n", double(q.x), double(q.y), int(a->mode),
                                double(a->speed), a->car ? "physics" : "ghost");
            }
        if (i % int(10.0f / Simulation::kStep) == 0 || (std::getenv("CRUISE_TRACE") && i % 15 == 0))
            std::printf("  t=%3.0f s  %5.1f km/h  at %7.1f %7.1f  junctions %d  damage %.2f  steer %.2f thr %.2f brk %.2f hd %d,%d\n", double(i) * Simulation::kStep,
                        double(st.forwardSpeed * 3.6f), double(p.x), double(p.z), cruise.junctions(), double(sim.playerCar() ? sim.playerCar()->damage : -1.0f), double(in.drive.steer), double(in.drive.throttle), double(in.drive.brake), cruise.heading().x, cruise.heading().y);
    }
    const Car* car = sim.playerCar();
    check(car != nullptr, "still at the wheel after 90 s");
    if (car) {
        check(fastest > 65.0f, "it gets up to speed (fastest " + std::to_string(int(fastest)) + " km/h, set 80)");
        // (Downtown at noon jams: a junction gridlocks now and then. It passes the jam, or turns round.)
        check(cruise.junctions() >= 5, "it goes on through junctions (" + std::to_string(cruise.junctions()) + " passed)");
        check(travelled > 500.0f, "it covers ground (" + std::to_string(int(travelled)) + " m)");
        check(longestStop < 30.0f, "a jam doesn't hold it for good (longest stop " + std::to_string(int(longestStop)) + " s)");
        check(worstOffRoad < 1.5f, "it keeps to the streets (longest off a road " + std::to_string(worstOffRoad) + " s)");
        check(car->damage < 0.15f, "it doesn't wreck the car (damage " + std::to_string(car->damage) + ")");
    }
    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
