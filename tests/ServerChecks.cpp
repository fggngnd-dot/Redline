// Redline Online, milestone N0: the city runs with no window as a server.
//
//   * a headless city builds and steps at 60 Hz with traffic and people;
//   * the player stands on the ground and stays there;
//   * two cities built with the same seed and fed the same inputs end up in
//     the same place (the player to the millimetre, the same traffic and
//     people counts): what netcode's prediction and replays rely on;
//   * more players join: each walks on its own input on ground loaded round
//     them (one 400 m away, where nothing was loaded), and a run with three
//     players is as repeatable as a run with one;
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

    std::printf("More players in the city (Redline Online):\n");
    const auto crowd = [&](glm::vec3* far, glm::vec3* farStart, size_t* count) {
        net::HeadlessCity city(options);
        Simulation& sim = city.sim();
        const glm::vec3 home = sim.player().feet();
        const uint32_t near = sim.addPlayer(home + glm::vec3(3.0f, 0.0f, 0.0f), 0.0f);
        const uint32_t away = sim.addPlayer(home + glm::vec3(400.0f, 1.0f, 0.0f), 1.57f);
        city.run(120); // let both settle on their ground
        *farStart = sim.otherPlayer(away)->feet();
        PlayerInput walk;
        walk.move = {0.0f, 1.0f};
        walk.cameraYaw = 1.57f;
        sim.setPlayerInput(away, walk);
        PlayerInput jog = walk;
        jog.cameraYaw = 3.14f;
        jog.sprint = true;
        sim.setPlayerInput(near, jog);
        for (uint64_t s2 = 0; s2 < 600; ++s2)
            city.step(walkInput(s2));
        *far = sim.otherPlayer(away)->feet();
        *count = sim.playerCount();
        const bool removed = sim.removePlayer(near) && sim.otherPlayer(near) == nullptr && sim.playerCount() == 2;
        city.run(10);
        std::printf("  %s; far player from (%.1f, %.1f, %.1f) to (%.1f, %.1f, %.1f)\n", city.counts().line().c_str(), farStart->x,
                    farStart->y, farStart->z, far->x, far->y, far->z);
        std::printf("  Step cost with three players: %s\n", city.times().line().c_str());
        return removed;
    };
    glm::vec3 farA{0.0f}, farStartA{0.0f}, farB{0.0f}, farStartB{0.0f};
    size_t countA = 0, countB = 0;
    const bool removedA = crowd(&farA, &farStartA, &countA);
    crowd(&farB, &farStartB, &countB);
    check(countA == 3, "three players in the city", double(countA));
    const float farWalk = glm::distance(glm::vec2(farA.x, farA.z), glm::vec2(farStartA.x, farStartA.z));
    check(farWalk > 20.0f, "the player 400 m away walks on their own input", farWalk);
    check(std::isfinite(farA.y) && farA.y > -5.0f && std::fabs(farA.y - farStartA.y) < 3.0f,
          "... on ground loaded round them (not the safety floor)", farA.y - farStartA.y);
    check(removedA, "a player who leaves is gone", removedA ? 1 : 0);
    const float farApart = glm::distance(farA, farB);
    check(farApart < 0.001f, "two runs with three players end the same", farApart);

    if (g_failures)
        std::printf("%d check(s) FAILED\n", g_failures);
    else
        std::printf("All server checks passed.\n");
    return g_failures ? 1 : 0;
}
