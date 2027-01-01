#pragma once
// Redline Online, milestone N0: the city with no window, no renderer and no
// sound, stepped at the simulation's fixed 60 Hz. RedlineServer runs it; the
// same code will run inside the game as the solo server, so solo play, CI and
// online all go through one path.
//
// It owns the World and the Simulation and times every step, so a run says
// what one city costs a server's CPU (the number that sets hosting cost).

#include "Simulation.h"
#include "World.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sandbox::net {

struct HeadlessCityOptions {
    uint64_t seed = 1987;
    // Every run plays out the same (collision built in step with the game,
    // not on background threads). Netcode relies on this; tests turn it on.
    bool deterministic = true;
    // Where the first player stands (x, z on the ground), unless spawnAtWorldStart.
    float spawnX = 0.0f, spawnZ = 0.0f;
    bool spawnAtWorldStart = true;
};

// Step timings over a run (wall clock, milliseconds).
struct StepTimes {
    uint64_t steps = 0;
    double total = 0.0;
    float p50 = 0.0f, p95 = 0.0f, p99 = 0.0f, worst = 0.0f;
    std::string line() const; // "steps 600, p50 1.2 ms, p95 ..."
};

// A snapshot of what's in the city right now (for logs and checks).
struct CityCounts {
    int players = 1, trafficPhysics = 0, trafficGhosts = 0, people = 0;
    glm::vec3 playerFeet{0.0f};
    std::string line() const;
};

class HeadlessCity {
public:
    explicit HeadlessCity(const HeadlessCityOptions& options = {});
    ~HeadlessCity();

    // One fixed step (1/60 s) with this input for the player.
    void step(const SimInput& input = {});
    // `count` steps with no input.
    void run(uint64_t count);

    Simulation& sim() { return *m_sim; }
    const Simulation& sim() const { return *m_sim; }
    const World& world() const { return *m_world; }
    uint64_t steps() const { return m_steps; }
    double seconds() const { return double(m_steps) * Simulation::kStep; }

    CityCounts counts() const;
    // Timings since the start, or since the last resetTimes().
    StepTimes times() const;
    void resetTimes() { m_stepMs.clear(); }

private:
    std::shared_ptr<const World> m_world;
    std::unique_ptr<Simulation> m_sim;
    uint64_t m_steps = 0;
    std::vector<float> m_stepMs;
};

} // namespace sandbox::net
