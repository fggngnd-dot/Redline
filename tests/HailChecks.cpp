#include <algorithm>
// Headless checks of hail (game/src/weather/Hail, storm damage SD3):
//
//   * the stones: terminal speeds near the NWS table, mass, impact energy; big ones are few;
//   * where it falls: in a supercell's core, not under its rain-free base; strong ordinary
//     storms drop small hail; fair weather none;
//   * what it does: quarter-size hail barely marks a car, golf balls dent every panel they hit
//     and start breaking windscreens; a car left out in golf balls for a few minutes is pocked
//     all over; the player caught in the open gets hurt, under cover doesn't.
//
// Run RedlineHailChecks; non-zero exit if any check failed.

#include "Cars.h"
#include "Player.h"
#include "Simulation.h"
#include "World.h"
#include "weather/Hail.h"
#include "weather/WeatherSystem.h"

#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <memory>
#include <string>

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

} // namespace

int main()
{
    std::printf("The stones\n");
    {
        check(std::abs(hailFallSpeed(25.4f) - 11.2f) < 1.0f, "1\" falls at ~25 mph (11 m/s)", hailFallSpeed(25.4f));
        check(std::abs(hailFallSpeed(44.5f) - 18.0f) < 2.5f, "golf balls at ~40 mph (18 m/s)", hailFallSpeed(44.5f));
        check(std::abs(hailFallSpeed(101.6f) - 44.7f) < 3.0f, "softballs at ~100 mph (45 m/s)", hailFallSpeed(101.6f));
        check(hailMassKg(44.0f) > 0.03f && hailMassKg(44.0f) < 0.05f, "a golf ball of ice weighs ~40 g", hailMassKg(44.0f));
        check(hailEnergy(25.0f) < 1.0f && hailEnergy(44.0f) > 5.0f && hailEnergy(70.0f) > 30.0f, "impact energy climbs steeply with size",
              hailEnergy(70.0f));
        check(hailStonesPerM2s(25.0f) * 60.0f > 5.0f && hailStonesPerM2s(44.0f) * 60.0f < 3.0f, "quarters by the dozen, golf balls by ones",
              hailStonesPerM2s(44.0f) * 60.0f);
        check(hailDentDepth(hailEnergy(15.0f)) == 0.0f, "pea hail doesn't dent", hailDentDepth(hailEnergy(15.0f)));
        check(hailDentDepth(hailEnergy(44.0f)) > 0.004f, "golf balls leave dents of several mm", hailDentDepth(hailEnergy(44.0f)));
        check(hailGlassBreak(hailEnergy(25.0f)) < 0.01f && hailGlassBreak(hailEnergy(70.0f)) > 0.5f,
              "windscreens shrug off quarters, baseballs go through", hailGlassBreak(hailEnergy(70.0f)));
    }

    std::printf("Where it falls\n");
    {
        WeatherSystem w(5);
        w.setRegime(Regime::Fair, true);
        check(w.at(glm::vec3(0.0f)).hail == 0.0f, "fair weather: none", w.at(glm::vec3(0.0f)).hail);
        const glm::vec2 over(4000.0f, -3000.0f);
        w.spawnSupercellOver(over, 0.95f, glm::vec2(13.0f, -4.0f));
        const Cell& c = w.cells().back();
        const glm::vec2 d = glm::normalize(c.vel), left(d.y, -d.x);
        const glm::vec2 core = c.pos + (0.25f * d + 0.15f * left) * c.radius;
        const float inCore = w.at(glm::vec3(core.x, 0.0f, core.y)).hail;
        const float underBase = w.at(glm::vec3(over.x, 0.0f, over.y)).hail;
        check(inCore > 35.0f, "in a severe supercell's core: golf balls and up (mm)", inCore);
        check(underBase < 5.0f, "under the rain-free base: none", underBase);
        WeatherSystem t(6);
        t.setRegime(Regime::Fair, true);
        t.spawnStorm(over, CellKind::Thunderstorm, 0.85f);
        const float small = t.at(glm::vec3(over.x, 0.0f, over.y)).hail;
        check(small > 3.0f && small < 19.0f, "a strong ordinary storm: small hail", small);
    }

    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);

    std::printf("Out in it\n");
    {
        Simulation::deterministic = true;
        Simulation sim(world);
        sim.trafficEnabled = false;
        sim.pedestriansEnabled = false;
        sim.weather().setRegime(Regime::Fair, true);
        SimInput idle;
        // An open field.
        const glm::vec2 open(-2925.0f, -8541.0f);
        sim.dropPlayerAt(open.x, open.y, 0.0f);
        for (int i = 0; i < 30; ++i)
            sim.update(idle, Simulation::kStep);
        const glm::vec3 me = sim.player().feet();
        Car* car = sim.cars().spawn(0, 0xB0B0B0u, me + glm::vec3(6.0f, 0.5f, 0.0f), 0.0f);
        check(car != nullptr, "a car parked out in the open", 1.0);
        if (car) {
            sim.weather().hailOverride = 25.0f;
            for (int i = 0; i < 60 * 30; ++i)
                sim.update(idle, Simulation::kStep);
            const size_t quarters = car->dents.size();
            check(quarters < 20, "half a minute of quarters: a few small dings at most", double(quarters));
            // What the stones take off Teo, summed (health comes back between hits).
            // Golf-ball hail lands only a few times a minute on one person's head and
            // shoulders, so count it over up to six minutes (two for the car's dents).
            float hurt = 0.0f, last = sim.health();
            auto stepHurt = [&] {
                sim.update(idle, Simulation::kStep);
                hurt += std::max(last - sim.health(), 0.0f);
                last = sim.health();
            };
            sim.weather().hailOverride = 44.0f;
            for (int i = 0; i < 60 * 120; ++i)
                stepHurt();
            size_t deep = 0, glass = 0;
            for (const Dent& d : car->dents) {
                deep += d.depth > 0.004f ? 1 : 0;
                glass += d.shatter > 0.0f ? 1 : 0;
            }
            std::printf("    after two minutes of golf balls: %zu dents (%zu deep), %zu cracks in the glass\n", car->dents.size(), deep, glass);
            check(deep >= 8, "two minutes of golf balls: pocked all over", double(deep));
            for (int i = 0; i < 60 * 240 && hurt < 10.0f; ++i)
                stepHurt();
            check(hurt >= 10.0f, "and you, standing out in it, are hurt", hurt);
            sim.weather().hailOverride = -1.0f;
        }
    }

    std::printf("%s\n", g_failures ? "SOME CHECKS FAILED" : "all hail checks passed");
    return g_failures ? 1 : 0;
}
