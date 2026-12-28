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
// Forgets what has been timed since the last beginFrame without counting it as a frame (the loading before the
// first game frame: its waits are not that frame's work).
void discardFrame();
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
// (for working out what a parent spent outside its named children). A section
// that ran inside another section of the same family (the name up to ": ",
// say "sim: people" inside "sim: look around") isn't counted twice.
double frameSum(const char* prefix);
void resetTotals();

// Adds `ms` to a section that ran inside `parent` (the innermost open Scope, or null).
void add(const char* name, double ms, const char* parent);

class Scope {
public:
    explicit Scope(const char* name) : m_name(name), m_parent(s_open), m_start(Clock::now()) { s_open = this; }
    ~Scope()
    {
        s_open = m_parent;
        add(m_name, std::chrono::duration<double, std::milli>(Clock::now() - m_start).count(), m_parent ? m_parent->m_name : nullptr);
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    // The innermost open section on this thread ("" outside any): who made or freed a mesh, for the log.
    static const char* openName() { return s_open ? s_open->m_name : ""; }

private:
    const char* m_name;
    Scope* m_parent;
    Clock::time_point m_start;
    static thread_local Scope* s_open;
};

} // namespace redline::profile
