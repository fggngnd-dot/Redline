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
//
// Exit code 0 when it ran; 1 on bad arguments.

#include "net/HeadlessCity.h"


#include <atomic>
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
    std::printf("RedlineServer [--seconds S] [--steps N] [--report S] [--seed N] [--at X Z]\n");
}

} // namespace

int main(int argc, char** argv)
{
    using namespace sandbox;
    double seconds = 0.0; // 0 = until stopped
    long long fastSteps = -1;
    double reportEvery = 10.0;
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
