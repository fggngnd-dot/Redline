#pragma once
// How often each agent gets to think: AI level of detail and time-slicing.
//
// Every person, officer and driver in Redline used to run their whole brain
// every step. The games that keep big crowds smart (Assassin's Creed Unity's
// 40 full AIs out of 10,000 people, Halo 2's 30 Hz budget) do the opposite:
// only the few agents the player can notice think every frame, the rest think
// less often, and the far ones are only counts. This is that scheduler.
//
//   * Tier: Hero (fighting, chasing, being chased, or close on screen),
//     Near (on screen up to ~110 m), Far (to ~400 m), Virtual (beyond).
//   * Period: how many steps between thoughts in each tier. The periods are
//     prime (1, 3, 7, 13), so heavy jobs on different tiers rarely land on
//     the same step (the "egocentric AI" study found primes cut those
//     collisions from 4 to 1 in 105 frames). Each agent is offset by its id so
//     a tier's agents spread evenly over the period instead of all thinking
//     on the same step.
//   * Budget: expensive work (tactical queries, ray casts) asks for tickets;
//     once a step's tickets are gone the rest waits for the next step, the
//     most urgent first. Nothing is dropped, only delayed.
//
// Pure bookkeeping: no physics, no world. Tests drive it with a frame counter.

#include <array>
#include <cstdint>
#include <glm/vec3.hpp>

namespace sandbox::ai {

enum class Tier : uint8_t { Hero, Near, Far, Virtual, Count };
const char* toString(Tier t);

struct SchedulerSettings {
    float heroRange = 40.0f;    // metres: always full thinking this close
    float nearRange = 110.0f;   // on-screen people thinking at the Near rate
    float farRange = 400.0f;    // beyond this: Virtual
    std::array<uint32_t, size_t(Tier::Count)> period{1u, 3u, 7u, 13u}; // steps between thoughts
    int queriesPerStep = 6;     // tactical queries a step (each ~10 ray casts at most)
    int raysPerStep = 64;       // line-of-sight / cover rays a step
};

struct SchedulerStats {
    std::array<int, size_t(Tier::Count)> agents{};   // seen this step, by tier
    std::array<int, size_t(Tier::Count)> thought{};  // of them, due to think this step
    int queries = 0, queriesDeferred = 0;
    int rays = 0, raysDeferred = 0;
};

class AiScheduler {
public:
    SchedulerSettings settings;

    // Start of a simulation step.
    void beginStep(uint64_t step);
    uint64_t step() const { return m_step; }

    // Which tier an agent at `position` is in. `engaged`: in a fight or a
    // chase with the player (always Hero). `onScreen`: in the camera's view
    // (only tells Near from Far; Hero covers everyone close by anyway).
    Tier tierOf(const glm::vec3& position, const glm::vec3& viewer, bool engaged, bool onScreen = true) const;

    // Is it this agent's turn to think this step? (Also counts it in the stats.)
    bool due(uint32_t agentId, Tier tier);
    // The seconds between this agent's thoughts in `tier` at fixed step `dt`.
    float interval(Tier tier, float dt) const { return float(settings.period[size_t(tier)]) * dt; }

    // Budgeted work. `urgent` work (a cover that just got flanked) may take
    // one ticket past the budget per step, so it never waits behind routine
    // re-checks.
    bool takeQuery(bool urgent = false);
    bool takeRays(int count, bool urgent = false);
    int raysLeft() const { return settings.raysPerStep - m_stats.rays; }

    const SchedulerStats& stats() const { return m_stats; }
    const SchedulerStats& lastStats() const { return m_last; }

private:
    uint64_t m_step = 0;
    SchedulerStats m_stats, m_last;
    bool m_urgentQueryUsed = false, m_urgentRaysUsed = false;
};

} // namespace sandbox::ai
