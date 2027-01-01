#include "redline/Profiler.h"

#include <algorithm>
#include <cstring>

namespace redline::profile {
namespace {

struct Track {
    const char* name;
    double frameMs = 0.0;  // this frame so far
    double frameNestedMs = 0.0; // of that, run inside another section of its own family (see frameSum)
    double windowMs = 0.0; // summed over the averaging window
    double windowWorst = 0.0;
    double totalMs = 0.0;  // since resetTotals
    double totalWorst = 0.0;
};

std::vector<Track> g_tracks;
std::vector<Section> g_averages;
std::vector<Section> g_lastFrame;
Clock::time_point g_windowStart = Clock::now();
size_t g_windowFrames = 0;
size_t g_totalFrames = 0;
bool g_inFrame = false;

Track& track(const char* name)
{
    for (Track& t : g_tracks)
        if (t.name == name || std::strcmp(t.name, name) == 0)
            return t;
    g_tracks.push_back({name});
    return g_tracks.back();
}

void closeFrame()
{
    g_lastFrame.clear();
    for (Track& t : g_tracks) {
        if (t.frameMs > 0.0)
            g_lastFrame.push_back({t.name, float(t.frameMs), 0.0f});
        t.windowMs += t.frameMs;
        t.windowWorst = std::max(t.windowWorst, t.frameMs);
        t.totalMs += t.frameMs;
        t.totalWorst = std::max(t.totalWorst, t.frameMs);
        t.frameMs = 0.0;
        t.frameNestedMs = 0.0;
    }
    ++g_windowFrames;
    ++g_totalFrames;
}

} // namespace

void beginFrame()
{
    if (g_inFrame)
        closeFrame();
    g_inFrame = true;
    const Clock::time_point now = Clock::now();
    if (std::chrono::duration<double>(now - g_windowStart).count() >= 0.5 && g_windowFrames > 0) {
        g_averages.clear();
        for (Track& t : g_tracks) {
            g_averages.push_back({t.name, float(t.windowMs / double(g_windowFrames)), float(t.windowWorst)});
            t.windowMs = 0.0;
            t.windowWorst = 0.0;
        }
        g_windowFrames = 0;
        g_windowStart = now;
    }
}

void discardFrame()
{
    for (Track& t : g_tracks) {
        t.frameMs = 0.0;
        t.frameNestedMs = 0.0;
    }
}

void add(const char* name, double ms)
{
    track(name).frameMs += ms;
}

namespace {
// "sim: people" -> 5 ("sim: "), 0 when the name has no ": ".
size_t familyLength(const char* name)
{
    const char* colon = std::strstr(name, ": ");
    return colon ? size_t(colon - name) + 2 : 0;
}
} // namespace

thread_local Scope* Scope::s_open = nullptr;

void add(const char* name, double ms, const char* parent)
{
    Track& t = track(name);
    t.frameMs += ms;
    const size_t n = familyLength(name);
    if (parent && n > 0 && std::strncmp(parent, name, n) == 0)
        t.frameNestedMs += ms;
}

std::vector<Section> lastFrame()
{
    std::vector<Section> out = g_lastFrame;
    std::sort(out.begin(), out.end(), [](const Section& a, const Section& b) { return a.ms > b.ms; });
    return out;
}

std::vector<Section> thisFrame()
{
    std::vector<Section> out;
    for (const Track& t : g_tracks)
        if (t.frameMs > 0.0)
            out.push_back({t.name, float(t.frameMs), 0.0f});
    std::sort(out.begin(), out.end(), [](const Section& a, const Section& b) { return a.ms > b.ms; });
    return out;
}

double frameSum(const char* prefix)
{
    const size_t n = std::strlen(prefix);
    double sum = 0.0;
    for (const Track& t : g_tracks)
        if (std::strncmp(t.name, prefix, n) == 0)
            sum += t.frameMs - t.frameNestedMs;
    return sum;
}

const std::vector<Section>& averages()
{
    return g_averages;
}

Totals totals()
{
    Totals out;
    out.frames = g_totalFrames;
    for (const Track& t : g_tracks)
        out.sections.push_back({t.name, g_totalFrames ? float(t.totalMs / double(g_totalFrames)) : 0.0f, float(t.totalWorst)});
    return out;
}

void resetTotals()
{
    for (Track& t : g_tracks) {
        t.totalMs = 0.0;
        t.totalWorst = 0.0;
    }
    g_totalFrames = 0;
}

} // namespace redline::profile
