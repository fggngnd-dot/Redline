// Redline Online, milestone N0: the city runs with no window as a server.
//
//   * a headless city builds and steps at 60 Hz with traffic and people;
//   * the player stands on the ground and stays there;
//   * two cities built with the same seed and fed the same inputs end up in
//     the same place (the player to the millimetre, the same traffic and
//     people counts): what netcode's prediction and replays rely on;
//   * it prints what one city step costs (the server CPU that sets hosting cost).
//
// Run RedlineServerChecks; it prints what happened and returns non-zero if
// any check failed.

#include "net/HeadlessCity.h"

#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <string>

using namespace sandbox;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

// A short walk: forward, a turn, a run, standing still.
SimInput walkInput(uint64_t step)
{
    SimInput in;
    if (step < 240) {
        in.move = {0.0f, 1.0f};
    } else if (step < 360) {
        in.move = {1.0f, 1.0f};
    } else if (step < 540) {
        in.move = {0.0f, 1.0f};
        in.sprint = true;
    }
    return in;
}

} // namespace

int main()
{
    // One city at a time: a whole city is several GB, and CI runs checks side by side.
    net::HeadlessCityOptions options;
    glm::vec3 start{0.0f};
    std::printf("A city with no window, 20 s of game time:\n");
    {
        net::HeadlessCity city(options);
        start = city.counts().playerFeet;
        city.run(60); // the first second builds collision around the player
        city.resetTimes();
        city.run(19 * 60);
        const net::CityCounts c = city.counts();
        std::printf("  %s\n", c.line().c_str());
        std::printf("  What one city step costs on this machine (one player, after the first second): %s\n",
                    city.times().line().c_str());
        check(city.steps() == 1200, "all 1,200 steps ran", double(city.steps()));
        check(c.trafficPhysics + c.trafficGhosts > 0, "traffic runs with no renderer", c.trafficPhysics + c.trafficGhosts);
        check(c.people > 0, "people walk with no renderer", c.people);
        check(std::isfinite(c.playerFeet.y) && std::fabs(c.playerFeet.y - start.y) < 0.5f, "the idle player stays on the ground",
              c.playerFeet.y - start.y);
    }

    std::printf("Same seed, same inputs, two runs (what prediction and replays need):\n");
    const auto walk = [&]() {
        net::HeadlessCity city(options);
        for (uint64_t s = 0; s < 720; ++s)
            city.step(walkInput(s));
        return city.counts();
    };
    const net::CityCounts ca = walk();
    const net::CityCounts cb = walk();
    std::printf("  A: %s\n  B: %s\n", ca.line().c_str(), cb.line().c_str());
    const float moved = glm::distance(glm::vec2(ca.playerFeet.x, ca.playerFeet.z), glm::vec2(start.x, start.z));
    check(moved > 5.0f, "the walk moved the player", moved);
    const float apart = glm::distance(ca.playerFeet, cb.playerFeet);
    check(apart < 0.001f, "both players end in the same place", apart);
    check(ca.trafficPhysics == cb.trafficPhysics && ca.trafficGhosts == cb.trafficGhosts, "both runs have the same traffic",
          std::abs((ca.trafficPhysics + ca.trafficGhosts) - (cb.trafficPhysics + cb.trafficGhosts)));
    check(ca.people == cb.people, "both runs have the same people", std::abs(ca.people - cb.people));

    if (g_failures)
        std::printf("%d check(s) FAILED\n", g_failures);
    else
        std::printf("All server checks passed.\n");
    return g_failures ? 1 : 0;
}
