#include "net/HeadlessCity.h"

#include <algorithm>
#include <chrono>
#include <cstdio>

namespace sandbox::net {

namespace {

float percentile(std::vector<float> sorted, float p)
{
    if (sorted.empty())
        return 0.0f;
    std::sort(sorted.begin(), sorted.end());
    const size_t i = std::min(sorted.size() - 1, size_t(p * float(sorted.size() - 1) + 0.5f));
    return sorted[i];
}

} // namespace

std::string StepTimes::line() const
{
    char buf[200];
    std::snprintf(buf, sizeof buf, "steps %llu, avg %.2f ms, p50 %.2f ms, p95 %.2f ms, p99 %.2f ms, worst %.2f ms (budget 16.67 ms)",
                  (unsigned long long)steps, steps ? total / double(steps) : 0.0, p50, p95, p99, worst);
    return buf;
}

std::string CityCounts::line() const
{
    char buf[200];
    std::snprintf(buf, sizeof buf, "%d player(s), traffic %d physics + %d ghosts, %d people, first player at (%.1f, %.1f, %.1f)",
                  players, trafficPhysics, trafficGhosts, people, playerFeet.x, playerFeet.y, playerFeet.z);
    return buf;
}

HeadlessCity::HeadlessCity(const HeadlessCityOptions& options)
{
    WorldSettings settings;
    settings.seed = options.seed;
    m_world = std::make_shared<const World>(settings);
    Simulation::deterministic = options.deterministic;
    m_sim = std::make_unique<Simulation>(m_world);
    // A server steps whatever the wall clock does: no dropped steps, the
    // server loop itself keeps time (RedlineServer sleeps to the next tick).
    m_sim->stepBudgetMs = 0.0f;
    if (!options.spawnAtWorldStart)
        m_sim->dropPlayerAt(options.spawnX, options.spawnZ, 0.0f);
}

HeadlessCity::~HeadlessCity() = default;

void HeadlessCity::step(const SimInput& input)
{
    const auto t0 = std::chrono::steady_clock::now();
    m_sim->update(input, Simulation::kStep);
    const auto t1 = std::chrono::steady_clock::now();
    m_stepMs.push_back(std::chrono::duration<float, std::milli>(t1 - t0).count());
    ++m_steps;
}

void HeadlessCity::run(uint64_t count)
{
    const SimInput idle;
    for (uint64_t i = 0; i < count; ++i)
        step(idle);
}

CityCounts HeadlessCity::counts() const
{
    CityCounts c;
    const TrafficStats ts = m_sim->traffic().stats();
    c.trafficPhysics = ts.physics;
    c.trafficGhosts = ts.ghosts;
    c.people = m_sim->pedestrians().stats().total;
    c.playerFeet = m_sim->player().feet();
    c.players = int(m_sim->playerCount());
    return c;
}

StepTimes HeadlessCity::times() const
{
    StepTimes t;
    t.steps = m_stepMs.size();
    for (float ms : m_stepMs) {
        t.total += ms;
        t.worst = std::max(t.worst, ms);
    }
    t.p50 = percentile(m_stepMs, 0.50f);
    t.p95 = percentile(m_stepMs, 0.95f);
    t.p99 = percentile(m_stepMs, 0.99f);
    return t;
}

} // namespace sandbox::net
