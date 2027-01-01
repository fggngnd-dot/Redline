// Redline Online city server (milestone N0): runs the city with no window,
// no renderer and no sound, at the simulation's fixed 60 Hz. No networking
// yet (that is N1); for now it proves the city runs headless and measures
// what one city costs the server's CPU.
//
//   RedlineServer                  run in real time until Ctrl+C, report every 10 s
//   RedlineServer --seconds 120    run 2 minutes of real time, then stop
//   RedlineServer --steps 3600     run 3,600 steps as fast as the CPU can (no sleeping)
//   RedlineServer --report 5       report every 5 s of game time
//   RedlineServer --seed 42        another city seed
//   RedlineServer --at X Z         the first player stands at (X, Z) instead of the world's spawn
//   RedlineServer --players N      N players in all: the rest are bots walking loops round the
//                                  first one's spot (a first load test; the real one is milestone N5)
//   RedlineServer --spread M       bots start up to M metres away (default 300)
//
// Exit code 0 when it ran; 1 on bad arguments.

#include "net/HeadlessCity.h"


#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

namespace {

std::atomic<bool> g_stop{false};

void onSignal(int) { g_stop = true; }

void usage()
{
    std::printf("RedlineServer [--seconds S] [--steps N] [--report S] [--seed N] [--at X Z] [--players N] [--spread M]\n");
}

} // namespace

int main(int argc, char** argv)
{
    using namespace sandbox;
    double seconds = 0.0; // 0 = until stopped
    long long fastSteps = -1;
    double reportEvery = 10.0;
    int players = 1;
    float spread = 300.0f;
    net::HeadlessCityOptions options;
    options.deterministic = false; // a real server builds collision on its worker threads
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&](double& v) {
            if (i + 1 >= argc)
                return false;
            v = std::atof(argv[++i]);
            return true;
        };
        double v = 0.0;
        if (a == "--seconds" && next(v))
            seconds = v;
        else if (a == "--steps" && next(v))
            fastSteps = (long long)v;
        else if (a == "--report" && next(v))
            reportEvery = v > 0.0 ? v : 10.0;
        else if (a == "--seed" && next(v))
            options.seed = uint64_t(v);
        else if (a == "--players" && next(v))
            players = std::max(1, int(v));
        else if (a == "--spread" && next(v))
            spread = float(v);
        else if (a == "--at" && i + 2 < argc) {
            options.spawnX = float(std::atof(argv[++i]));
            options.spawnZ = float(std::atof(argv[++i]));
            options.spawnAtWorldStart = false;
        } else if (a == "--deterministic")
            options.deterministic = true;
        else {
            usage();
            return a == "--help" || a == "-h" ? 0 : 1;
        }
    }
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    const auto built0 = std::chrono::steady_clock::now();
    std::printf("RedlineServer: building the city (seed %llu)...\n", (unsigned long long)options.seed);
    std::fflush(stdout);
    net::HeadlessCity city(options);
    const double buildS = std::chrono::duration<double>(std::chrono::steady_clock::now() - built0).count();
    std::printf("RedlineServer: city ready in %.1f s. %s\n", buildS, city.counts().line().c_str());
    std::fflush(stdout);

    // Bots: spread on a spiral round the first player, each walking its own loop.
    struct Bot {
        uint32_t id;
        float phase;
    };
    std::vector<Bot> bots;
    {
        const glm::vec3 home = city.sim().player().feet();
        for (int b = 1; b < players; ++b) {
            const float t = float(b) / float(std::max(1, players - 1));
            const float ang = float(b) * 2.39996f; // the golden angle: an even spread
            const float r = 10.0f + spread * std::sqrt(t);
            const glm::vec3 at = home + glm::vec3(std::cos(ang) * r, 1.0f, std::sin(ang) * r);
            bots.push_back({city.sim().addPlayer(at, ang), float(b) * 0.7f});
        }
        if (!bots.empty())
            std::printf("RedlineServer: %zu bot players added within %.0f m.\n", bots.size(), spread);
    }
    const auto driveBots = [&]() {
        const float t = float(city.seconds());
        for (const Bot& b : bots) {
            PlayerInput in;
            in.move = {0.0f, 1.0f};
            in.cameraYaw = b.phase + t * 0.15f; // a slow circle
            in.sprint = std::fmod(t + b.phase * 3.0f, 20.0f) < 5.0f;
            city.sim().setPlayerInput(b.id, in);
        }
    };

    const auto tick = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
        std::chrono::duration<double>(double(Simulation::kStep)));
    auto nextTick = std::chrono::steady_clock::now();
    uint64_t late = 0;
    double nextReport = reportEvery;
    const auto report = [&]() {
        std::printf("RedlineServer: %.0f s game time | %s | %s | late ticks %llu\n", city.seconds(), city.times().line().c_str(),
                    city.counts().line().c_str(), (unsigned long long)late);
        std::fflush(stdout);
        city.resetTimes();
    };
    while (!g_stop) {
        if (fastSteps >= 0 && (long long)city.steps() >= fastSteps)
            break;
        if (seconds > 0.0 && city.seconds() >= seconds)
            break;
        if (!bots.empty() && city.steps() % 30 == 0)
            driveBots();
        city.step();
        if (city.seconds() + 1e-9 >= nextReport) {
            report();
            nextReport += reportEvery;
        }
        if (fastSteps < 0) { // real time: wait for the next 1/60 s tick
            nextTick += tick;
            const auto now = std::chrono::steady_clock::now();
            if (now < nextTick)
                std::this_thread::sleep_until(nextTick);
            else if (now - nextTick > tick * 5) { // far behind: count it, don't try to catch up
                ++late;
                nextTick = now;
            }
        }
    }
    if (city.times().steps > 0)
        report();
    std::printf("RedlineServer: stopped after %llu steps (%.1f s of game time).\n", (unsigned long long)city.steps(), city.seconds());
    return 0;
}
