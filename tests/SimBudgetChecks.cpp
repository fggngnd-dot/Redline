// CPU budgets per game system (perf round 2): the simulation run headless
// (no window, no renderer) through busy scenes, each system's main-thread
// time per 60 Hz step measured with the profiler's "sim: ..." sections, and
// held to tools/perf/sim_budget.json.
//
// Scenes (fixed seed, fixed start, the same steps every run):
//   * downtown-noon: on foot on a downtown street at lunchtime (crowds, traffic, services);
//   * downtown-drive: driving east through the same streets;
//   * evening-rush: on foot at 17:30, the busiest crowd hour.
//
// A budget is a CI runner's average with plenty of room on top (runners
// are shared and vary ~2x): it catches a system that got several times
// slower, not a few percent. The JSON written next to the program
// (sim-budget-result.json) has every section's numbers, for --update:
//
//   python3 tools/perf/check_sim_budget.py --update sim-budget-result.json
//
// Run RedlineSimBudgetChecks [budget.json]; non-zero exit if a system is
// over its budget (or a scene couldn't run). Without a budget file found it
// only reports.

#include "Simulation.h"
#include "Traffic.h"
#include "World.h"

#include <redline/Profiler.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace sandbox;

namespace {

struct SceneResult {
    std::string name;
    std::map<std::string, std::pair<double, double>> sections; // name -> avg ms per step, worst
    double stepMs = 0.0;   // whole step, average
    double stepWorst = 0.0;
    int steps = 0;
    size_t people = 0;
    int cars = 0;
};

struct Scene {
    const char* name;
    glm::vec3 at;
    float yaw;
    float hour;
    bool drive;
};

SceneResult run(const std::shared_ptr<const World>& world, const Scene& scene, int warmup, int measured)
{
    SceneResult r;
    r.name = scene.name;
    Simulation sim(world);
    sim.setHourOfDay(scene.hour);
    sim.pedestrians().hour = scene.hour;
    if (scene.drive)
        sim.spawnPlayerInCar(0, scene.at, scene.yaw);
    else
        sim.spawnPlayer(scene.at, scene.yaw);
    SimInput in;
    // Driving: town speed (40 km/h) holding the lane, so the scene stays on the same streets every run instead of
    // ending up in a wreck or the lake. Steered from the velocity: no need to know which axis is the car's nose.
    auto drive = [&] {
        if (!scene.drive || !sim.playerCar() || !sim.playerCar()->vehicle)
            return;
        const redline::physics::VehicleState& st = sim.playerCar()->vehicle->state();
        const float speed = st.forwardSpeed;
        in.drive.throttle = speed < 10.0f ? 0.45f : speed < 11.0f ? 0.2f : 0.0f;
        in.drive.brake = speed > 13.0f ? 0.3f : 0.0f;
        const glm::vec3 v(st.velocity.x, 0.0f, st.velocity.z);
        if (glm::length(v) < 1.0f) {
            in.drive.steer = 0.0f;
            return;
        }
        const glm::vec3 heading = glm::normalize(v);
        const glm::vec3 want = glm::normalize(glm::vec3(1.0f, 0.0f, std::clamp((scene.at.z - st.position.z) * 0.15f, -0.5f, 0.5f)));
        const glm::vec3 right = glm::cross(heading, glm::vec3(0.0f, 1.0f, 0.0f));
        in.drive.steer = std::clamp(glm::dot(right, want) * 3.0f, -1.0f, 1.0f);
    };
    for (int i = 0; i < warmup; ++i) {
        redline::profile::beginFrame(); // (the very first call only opens a frame: it must come before any section)
        drive();
        sim.update(in, Simulation::kStep);
    }

    redline::profile::beginFrame(); // (the warm-up's last sections close here, before the reset)
    redline::profile::resetTotals();
    std::vector<double> stepMs;
    stepMs.reserve(size_t(measured));
    for (int i = 0; i < measured; ++i) {
        redline::profile::beginFrame();
        drive();
        const auto t0 = std::chrono::steady_clock::now();
        sim.update(in, Simulation::kStep);
        stepMs.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    }
    redline::profile::beginFrame(); // closes the last step's sections
    for (const redline::profile::Section& s : redline::profile::totals().sections)
        if (std::strncmp(s.name, "sim: ", 5) == 0)
            r.sections[s.name] = {double(s.ms), double(s.worstMs)};
    double sum = 0.0;
    for (double v : stepMs) {
        sum += v;
        r.stepWorst = std::max(r.stepWorst, v);
    }
    r.steps = measured;
    if (scene.drive && sim.playerCar() && sim.playerCar()->vehicle)
        std::printf("(%s: the car ended at %.0f, %.0f)\n", scene.name, sim.playerCar()->vehicle->state().position.x,
                    sim.playerCar()->vehicle->state().position.z);
    else if (scene.drive)
        std::printf("(%s: Teo is out of the car)\n", scene.name);
    r.stepMs = stepMs.empty() ? 0.0 : sum / double(stepMs.size());
    r.people = sim.pedestrians().people().size();
    const TrafficStats ts = sim.traffic().stats();
    r.cars = ts.physics + ts.ghosts;
    return r;
}

// A tiny reader for {"scene": {"section": number, ...}, ...} (our own file).
std::map<std::string, std::map<std::string, double>> readBudgets(const std::string& path)
{
    std::map<std::string, std::map<std::string, double>> out;
    std::ifstream f(path);
    if (!f)
        return out;
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string t = ss.str();
    size_t i = 0;
    auto skip = [&] {
        while (i < t.size() && (std::isspace(uint8_t(t[i])) || t[i] == ',' || t[i] == ':'))
            ++i;
    };
    auto str = [&]() -> std::string {
        skip();
        if (i >= t.size() || t[i] != '"')
            return {};
        const size_t end = t.find('"', i + 1);
        std::string s = t.substr(i + 1, end - i - 1);
        i = end + 1;
        return s;
    };
    skip();
    if (i < t.size() && t[i] == '{')
        ++i;
    for (;;) {
        skip();
        if (i >= t.size() || t[i] == '}')
            break;
        const std::string scene = str();
        skip();
        if (i >= t.size() || t[i] != '{') { // "_comment": "..."
            str();
            continue;
        }
        ++i;
        for (;;) {
            skip();
            if (i >= t.size() || t[i] == '}') {
                ++i;
                break;
            }
            const std::string key = str();
            skip();
            char* end = nullptr;
            const double v = std::strtod(t.c_str() + i, &end);
            i = size_t(end - t.c_str());
            out[scene][key] = v;
        }
    }
    return out;
}

} // namespace

int main(int argc, char** argv)
{
    std::string budgetPath = argc > 1 ? argv[1] : "";
    if (budgetPath.empty()) {
        // From the build folder (out/build/<preset>/bin) or the repo root.
        for (const char* c : {"../../../../tools/perf/sim_budget.json", "tools/perf/sim_budget.json",
                              "../tools/perf/sim_budget.json"})
            if (std::filesystem::exists(c)) {
                budgetPath = c;
                break;
            }
    }
    const auto budgets = readBudgets(budgetPath);
    if (budgets.empty())
        std::printf("(no budget file found: reporting only)\n");

    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    // Downtown, a street the perf scenes use (tools/perf: street camera at 1012, -530).
    const float lane = settings.laneWidth;
    // The east-west road nearest the street camera's z (roads run along the start of each block pitch).
    const float row = std::floor((-530.0f - world->origin().y) / world->pitch() + 0.5f);
    const float roadZ = world->origin().y + row * world->pitch() + world->roadWidth() * 0.5f;
    const Scene scenes[] = {
        {"downtown-noon", {1012.0f, 0.0f, -530.0f}, 0.0f, 12.5f, false},
        {"downtown-drive", {900.0f, 0.4f, roadZ + lane * 0.5f}, 1.5707963f, 12.5f, true},
        {"evening-rush", {1012.0f, 0.0f, -530.0f}, 0.0f, 17.5f, false},
    };
    const int warmup = std::getenv("SIM_BUDGET_QUICK") ? 120 : 600;   // 10 s for the streets to fill
    const int measured = std::getenv("SIM_BUDGET_QUICK") ? 240 : 900; // then 15 s measured

    int failures = 0;
    std::string json = "{\n";
    for (size_t k = 0; k < std::size(scenes); ++k) {
        const SceneResult r = run(world, scenes[k], warmup, measured);
        std::printf("\n== %s: %d steps, %.2f ms per step on average (worst %.1f), %zu people, %d cars\n", r.name.c_str(),
                    r.steps, r.stepMs, r.stepWorst, r.people, r.cars);
        std::vector<std::pair<std::string, std::pair<double, double>>> order(r.sections.begin(), r.sections.end());
        std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.second.first > b.second.first; });
        double named = 0.0;
        for (const auto& [n, v] : order)
            named += v.first;
        const auto sb = budgets.find(r.name);
        for (const auto& [n, v] : order) {
            double budget = 0.0;
            if (sb != budgets.end())
                if (const auto b = sb->second.find(n); b != sb->second.end())
                    budget = b->second;
            const bool over = budget > 0.0 && v.first > budget;
            std::printf("  %-24s %7.3f ms  worst %7.2f  %s\n", n.c_str(), v.first, v.second,
                        budget > 0.0 ? (over ? ("OVER budget " + std::to_string(budget)).c_str() : "ok") : "(no budget)");
            if (over) {
                ++failures;
                std::printf("::error::%s: %s %.3f ms per step, budget %.3f ms\n", r.name.c_str(), n.c_str(), v.first, budget);
            }
        }
        std::printf("  %-24s %7.3f ms\n", "(rest of the step)", std::max(0.0, r.stepMs - named));
        if (sb != budgets.end())
            if (const auto b = sb->second.find("step"); b != sb->second.end() && r.stepMs > b->second) {
                ++failures;
                std::printf("::error::%s: whole step %.3f ms, budget %.3f ms\n", r.name.c_str(), r.stepMs, b->second);
            }
        if (r.people == 0 || r.cars == 0) {
            ++failures;
            std::printf("::error::%s: the scene is empty (%zu people, %d cars): budgets mean nothing\n", r.name.c_str(), r.people, r.cars);
        }
        char line[160];
        json += "  \"" + r.name + "\": {\n";
        std::snprintf(line, sizeof line, "    \"step\": %.4f,\n    \"people\": %zu,\n    \"cars\": %d", r.stepMs, r.people, r.cars);
        json += line;
        for (const auto& [n, v] : r.sections) {
            std::snprintf(line, sizeof line, ",\n    \"%s\": %.4f", n.c_str(), v.first);
            json += line;
        }
        json += k + 1 < std::size(scenes) ? "\n  },\n" : "\n  }\n";
    }
    json += "}\n";
    if (std::FILE* f = std::fopen("sim-budget-result.json", "w")) {
        std::fputs(json.c_str(), f);
        std::fclose(f);
    }
    std::printf("\n%s\n", failures ? "SOME SYSTEMS ARE OVER BUDGET" : "every system within budget");
    return failures ? 1 : 0;
}
