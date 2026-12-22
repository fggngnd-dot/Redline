#pragma once
#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

namespace redline::profile {

// A light CPU profiler for the main thread: named sections of each frame
// ("simulation", "streaming", "render submit"...). Times are averaged over
// half a second so the dev menu (` key) and benchmark runs can show where a
// frame's time goes. Sections may nest; each is timed on its own (a parent
// includes its children).
//
//     { redline::profile::Scope s("simulation"); sim.update(...); }
//
// Not thread-safe: use it on the main thread only.

using Clock = std::chrono::steady_clock;

// Starts a new frame (call once, at the top of the frame loop).
void beginFrame();
// Adds `ms` to a section of the current frame (Scope does this for you).
void add(const char* name, double ms);

struct Section {
    const char* name = "";
    float ms = 0.0f;     // average per frame over the last half second
    float worstMs = 0.0f; // slowest single frame in that window
};
// The sections, in the order they first ran, averaged over the last half second.
const std::vector<Section>& averages();
// Every frame since the last reset: average and slowest per section (for benchmarks).
struct Totals {
    std::vector<Section> sections;
    size_t frames = 0;
};
Totals totals();
// The sections of the last finished frame (ms each, worstMs unused), slowest
// first: what a hitch was spent on.
std::vector<Section> lastFrame();
// The sections of the frame in progress so far (ms each), slowest first.
std::vector<Section> thisFrame();
// The time so far this frame of every section whose name starts with `prefix`
// (for working out what a parent spent outside its named children).
double frameSum(const char* prefix);
void resetTotals();

class Scope {
public:
    explicit Scope(const char* name) : m_name(name), m_start(Clock::now()) {}
    ~Scope() { add(m_name, std::chrono::duration<double, std::milli>(Clock::now() - m_start).count()); }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

private:
    const char* m_name;
    Clock::time_point m_start;
};

} // namespace redline::profile
