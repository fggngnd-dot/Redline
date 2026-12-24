#include "destruction/GlassSystem.h"

#include "destruction/Blast.h"
#include <redline/Profiler.h>
#include "Random.h"
#include "World.h"

#include <redline/Log.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <future>
#include <cstdio>
#include <cmath>
#include <glm/geometric.hpp>
#include <ostream>
#include <sstream>

namespace sandbox::destruction {

// Panes for a front's lots, built on a worker in the front's order.
struct PanePrefetch {
    std::vector<std::vector<WindowPane>> panes; // by target
    std::vector<char> wanted;                   // not cached when the blast went off
    std::atomic<size_t> ready{0};               // targets [0, ready) are built
    std::atomic<bool> cancelled{false};
    std::future<void> job;
};

namespace {

constexpr float kSoundSpeed = 343.0f;  // m/s: how fast the front moves out (close in it's faster; near enough)
constexpr double kBudgetMs = 1.5;      // per step for building lots' panes
constexpr float kWeakest = 1.6f;       // kPa: nothing breaks below this (big old shop windows)
constexpr size_t kMaxCachedLots = 400;

float rectDistance(glm::vec2 p, glm::vec2 lo, glm::vec2 hi)
{
    const glm::vec2 d = glm::max(glm::max(lo - p, p - hi), glm::vec2(0.0f));
    return glm::length(d);
}

glm::vec3 paneCentre(const WindowPane& p) { return (p.corner[0] + p.corner[1] + p.corner[2] + p.corner[3]) * 0.25f; }

float paneArea(const WindowPane& p) { return glm::length(p.corner[1] - p.corner[0]) * glm::length(p.corner[3] - p.corner[0]); }

} // namespace

GlassSystem::GlassSystem(std::shared_ptr<const World> world) : m_world(std::move(world)) {}
GlassSystem::~GlassSystem() { cancel(m_fronts); }

void GlassSystem::cancel(std::deque<Front>& fronts)
{
    for (Front& f : fronts)
        if (f.prefetch)
            f.prefetch->cancelled = true;
    for (Front& f : fronts)
        if (f.prefetch && f.prefetch->job.valid())
            f.prefetch->job.wait();
}

float GlassSystem::strengthOf(const WindowPane& p, uint64_t lotSeed, size_t index)
{
    // Annealed float glass: a wide spread from flaws and how it's set in the
    // frame (2-7 kPa for ordinary windows); bigger panes take less.
    const float u = float(hashOf(lotSeed, 0x61A55, uint64_t(index)) & 0xFFFF) / 65535.0f;
    const float size = std::clamp(1.6f / std::sqrt(std::max(paneArea(p), 0.1f)), 0.55f, 1.5f);
    return std::max(kWeakest, (2.2f + 4.8f * u * u) * size);
}

float GlassSystem::loadOn(const WindowPane& p, const glm::vec3& centre, float tntKg)
{
    const glm::vec3 c = paneCentre(p);
    const glm::vec3 d = centre - c;
    const float dist = glm::length(d);
    float kpa = overpressureKpa(tntKg, dist);
    const float facing = dist > 1e-3f ? glm::dot(p.normal, d / dist) : 1.0f;
    // Facing the blast: the wave reflects off the wall (about double for a
    // weak wave head on). Side-on: the plain pressure. Behind its own
    // building: what diffracts round the corner, a fraction.
    if (facing > 0.0f)
        kpa *= 1.0f + facing;
    else
        kpa *= std::max(0.25f, 1.0f + facing * 0.75f);
    return kpa;
}

LotGlass* GlassSystem::lotGlass(int bx, int bz, int lot)
{
    const World& w = *m_world;
    const BlockPlan plan = w.planBlock(bx, bz);
    if (lot < 0 || size_t(lot) >= plan.lots.size())
        return nullptr;
    const Lot& l = plan.lots[size_t(lot)];
    auto it = m_lots.find(l.seed);
    if (it != m_lots.end()) {
        it->second->lastUsed = m_clock;
        return it->second.get();
    }
    std::vector<WindowPane> panes;
    windowPanes(plan, l, w.settings().kerbHeight, panes);
    return addLot(bx, bz, lot, l, std::move(panes));
}

LotGlass* GlassSystem::addLot(int bx, int bz, int lot, const Lot& l, std::vector<WindowPane> panes)
{
    evict(); // (before adding: the new one must survive)
    auto g = std::make_unique<LotGlass>();
    g->bx = bx;
    g->bz = bz;
    g->lot = lot;
    g->seed = l.seed;
    g->ground = m_world->settings().kerbHeight;
    g->panes = std::move(panes);
    g->state.assign(g->panes.size(), PaneState::Intact);
    glm::vec3 c(0.0f);
    for (const WindowPane& p : g->panes)
        c += paneCentre(p);
    g->centre = g->panes.empty() ? glm::vec3((l.x0 + l.x1) * 0.5f, g->ground, (l.z0 + l.z1) * 0.5f) : c / float(g->panes.size());
    g->lastUsed = m_clock;
    LotGlass* out = g.get();
    m_lots[l.seed] = std::move(g);
    return out;
}

void GlassSystem::evict()
{
    if (m_lots.size() <= kMaxCachedLots)
        return;
    // Forget the lots whose windows are all whole, least recently used first.
    std::vector<std::pair<float, uint64_t>> whole;
    for (const auto& kv : m_lots)
        if (kv.second->broken == 0)
            whole.push_back({kv.second->lastUsed, kv.first});
    std::sort(whole.begin(), whole.end());
    for (size_t i = 0; i < whole.size() && m_lots.size() > kMaxCachedLots * 3 / 4; ++i)
        m_lots.erase(whole[i].second);
}

void GlassSystem::blast(const glm::vec3& centre, float tntKg, float maxReach)
{
    if (tntKg <= 0.0f || !fakeRoomsBreak)
        return;
    // Out past this even a face-on big pane holds (reflection doubles it at most).
    float reach = rangeForKpa(tntKg, kWeakest * 0.5f);
    if (maxReach > 0.0f)
        reach = std::min(reach, maxReach);
    const World& w = *m_world;
    Front f;
    f.centre = centre;
    f.tntKg = tntKg;
    const glm::vec2 p{centre.x, centre.z};
    const int bx0 = w.blockX(p.x - reach), bx1 = w.blockX(p.x + reach);
    const int bz0 = w.blockZ(p.y - reach), bz1 = w.blockZ(p.y + reach);
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide() || w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const BlockPlan plan = w.planBlock(bx, bz);
            for (size_t i = 0; i < plan.lots.size(); ++i) {
                const Lot& l = plan.lots[i];
                const float d = rectDistance(p, {l.x0, l.z0}, {l.x1, l.z1});
                if (d <= reach)
                    f.targets.push_back({d, bx, bz, int(i), l.seed});
            }
        }
    std::sort(f.targets.begin(), f.targets.end(), [](const Front::Target& a, const Front::Target& b) { return a.distance < b.distance; });
    if (f.targets.empty())
        return;
    auto pre = std::make_shared<PanePrefetch>();
    pre->panes.resize(f.targets.size());
    pre->wanted.resize(f.targets.size());
    bool any = false;
    for (size_t i = 0; i < f.targets.size(); ++i) {
        pre->wanted[i] = m_lots.count(f.targets[i].seed) == 0;
        any = any || pre->wanted[i];
    }
    if (any && m_background) {
        std::shared_ptr<const World> world = m_world;
        std::vector<Front::Target> targets = f.targets;
        PanePrefetch* raw = pre.get();
        pre->job = std::async(std::launch::async, [world, targets = std::move(targets), raw] {
            const float kerb = world->settings().kerbHeight;
            for (size_t i = 0; i < targets.size(); ++i) {
                if (raw->cancelled.load(std::memory_order_relaxed))
                    return;
                if (raw->wanted[i]) {
                    const BlockPlan plan = world->planBlock(targets[i].bx, targets[i].bz);
                    if (size_t(targets[i].lot) < plan.lots.size())
                        windowPanes(plan, plan.lots[size_t(targets[i].lot)], kerb, raw->panes[i]);
                }
                raw->ready.store(i + 1, std::memory_order_release);
            }
        });
        f.prefetch = std::move(pre);
    }
    m_fronts.push_back(std::move(f));
}

int GlassSystem::strike(const glm::vec3& point, float radius, const glm::vec3& from)
{
    if (!fakeRoomsBreak)
        return 0; // (painted rooms: the pane stays)
    const World& w = *m_world;
    const glm::vec2 p{point.x, point.z};
    const float reach = radius + 0.6f;
    const int bx0 = w.blockX(p.x - reach), bx1 = w.blockX(p.x + reach);
    const int bz0 = w.blockZ(p.y - reach), bz1 = w.blockZ(p.y + reach);
    int total = 0;
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide() || w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const BlockPlan plan = w.planBlock(bx, bz);
            for (size_t i = 0; i < plan.lots.size(); ++i) {
                const Lot& l = plan.lots[i];
                if (rectDistance(p, {l.x0, l.z0}, {l.x1, l.z1}) > reach)
                    continue;
                LotGlass* g = lotGlass(bx, bz, int(i));
                if (!g)
                    continue;
                GlassBreak b;
                b.from = from;
                glm::vec3 sum(0.0f);
                for (size_t k = 0; k < g->panes.size(); ++k) {
                    if (g->state[k] != PaneState::Intact)
                        continue;
                    const WindowPane& wp = g->panes[k];
                    const glm::vec3 e1 = wp.corner[1] - wp.corner[0], e2 = wp.corner[3] - wp.corner[0];
                    const float l1 = glm::length(e1), l2 = glm::length(e2);
                    if (l1 < 1e-3f || l2 < 1e-3f)
                        continue;
                    const glm::vec3 d = point - wp.corner[0];
                    const float off = std::abs(glm::dot(d, wp.normal));
                    if (off > 0.4f + radius * 0.5f)
                        continue;
                    // Distance from the point to the pane's rectangle, in its plane.
                    const float u = glm::dot(d, e1) / l1, v = glm::dot(d, e2) / l2;
                    const float du = std::max({0.0f, -u, u - l1}), dv = std::max({0.0f, -v, v - l2});
                    if (du * du + dv * dv > radius * radius + 1e-4f)
                        continue;
                    g->state[k] = PaneState::Broken;
                    ++g->broken;
                    ++b.panes;
                    b.area += paneArea(wp);
                    sum += paneCentre(wp);
                }
                if (b.panes == 0)
                    continue;
                g->brokenFor = 0.0f;
                ++g->version;
                b.position = sum / float(b.panes);
                m_breaks.push_back(b);
                total += b.panes;
            }
        }
    return total;
}

void GlassSystem::breakLot(LotGlass& g, const glm::vec3& centre, float tntKg)
{
    if (!fakeRoomsBreak)
        return;
    GlassBreak b;
    b.from = centre;
    glm::vec3 sum(0.0f);
    for (size_t i = 0; i < g.panes.size(); ++i) {
        if (g.state[i] != PaneState::Intact)
            continue; // (boarded holes: the plywood takes it, or blows in: either way no glass left)
        const WindowPane& p = g.panes[i];
        if (loadOn(p, centre, tntKg) < strengthOf(p, g.seed, i))
            continue;
        g.state[i] = PaneState::Broken;
        ++g.broken;
        ++b.panes;
        b.area += paneArea(p);
        sum += paneCentre(p);
    }
    if (b.panes == 0)
        return;
    g.brokenFor = 0.0f;
    ++g.version;
    b.position = sum / float(b.panes);
    m_breaks.push_back(b);
}

void GlassSystem::step(float dt, const glm::vec3& viewer)
{
    m_clock += dt;
    if (!m_fronts.empty()) {
        redline::profile::Scope scope("destruction: glass");
        const auto start = std::chrono::steady_clock::now();
        for (Front& f : m_fronts) {
            f.elapsed += dt;
            const float reached = f.elapsed * kSoundSpeed + 2.0f;
            const size_t ready = f.prefetch ? f.prefetch->ready.load(std::memory_order_acquire) : f.targets.size();
            while (f.next < f.targets.size() && f.targets[f.next].distance <= reached) {
                const size_t i = f.next;
                const Front::Target& t = f.targets[i];
                LotGlass* g = nullptr;
                auto cached = m_lots.find(t.seed);
                if (cached != m_lots.end()) {
                    g = cached->second.get();
                    g->lastUsed = m_clock;
                } else if (f.prefetch && f.prefetch->wanted[i]) { // (built on the worker)
                    if (i >= ready)
                        break; // its panes are still being built: a moment late, nobody can tell
                    const BlockPlan plan = m_world->planBlock(t.bx, t.bz);
                    if (size_t(t.lot) < plan.lots.size())
                        g = addLot(t.bx, t.bz, t.lot, plan.lots[size_t(t.lot)], std::move(f.prefetch->panes[i]));
                } else {
                    g = lotGlass(t.bx, t.bz, t.lot); // built here: no worker, or cached at the blast and dropped since
                }
                ++f.next;
                if (g)
                    breakLot(*g, f.centre, f.tntKg);
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
                if (ms > kBudgetMs)
                    break; // the rest next step (a little late: nobody can tell)
            }
        }
        while (!m_fronts.empty() && m_fronts.front().next >= m_fronts.front().targets.size()) {
            char line[160];
            std::snprintf(line, sizeof line, "Glass: a %.1f kg blast reached %zu lots in %.2f s; %d panes broken in the city now",
                          m_fronts.front().tntKg, m_fronts.front().targets.size(), m_fronts.front().elapsed, brokenPanes());
            redline::log::info(line);
            m_fronts.pop_front();
        }
    }
    // Patching up, out of sight.
    for (auto it = m_lots.begin(); it != m_lots.end(); ++it) {
        LotGlass& g = *it->second;
        if (g.broken == 0)
            continue;
        g.brokenFor += dt;
        const float away = glm::length(glm::vec2(g.centre.x - viewer.x, g.centre.z - viewer.z));
        if (away < kOutOfSight)
            continue;
        if (g.brokenFor > kGlazeAfter) {
            int gone = 0;
            for (PaneState& s : g.state)
                if (s == PaneState::Gone)
                    ++gone;
                else
                    s = PaneState::Intact;
            if (g.broken != gone) {
                g.broken = gone;
                ++g.version;
            }
        } else if (g.brokenFor > kBoardAfter) {
            bool changed = false;
            for (PaneState& s : g.state)
                if (s == PaneState::Broken) {
                    s = PaneState::Boarded;
                    changed = true;
                }
            if (changed)
                ++g.version;
        }
    }
}

void GlassSystem::setGone(uint64_t lotSeed, const glm::vec3& inside, int pane, bool gone)
{
    LotGlass* g = nullptr;
    auto it = m_lots.find(lotSeed);
    if (it != m_lots.end()) {
        g = it->second.get();
    } else {
        const World& w = *m_world;
        const int bx = w.blockX(inside.x), bz = w.blockZ(inside.z);
        if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide())
            return;
        const BlockPlan plan = w.planBlock(bx, bz);
        for (size_t i = 0; i < plan.lots.size() && !g; ++i)
            if (plan.lots[i].seed == lotSeed) {
                if (!gone)
                    return; // never loaded: already all glass
                g = lotGlass(bx, bz, int(i));
            }
    }
    if (!g || pane < 0 || size_t(pane) >= g->state.size())
        return;
    PaneState& s = g->state[size_t(pane)];
    const PaneState next = gone ? PaneState::Gone : PaneState::Intact;
    if (s == next)
        return;
    g->broken += (s == PaneState::Intact ? 1 : 0) - (next == PaneState::Intact ? 1 : 0);
    s = next;
    if (gone)
        g->brokenFor = 0.0f;
    g->lastUsed = m_clock;
    ++g->version;
}

void GlassSystem::clear()
{
    cancel(m_fronts);
    m_lots.clear();
    m_fronts.clear();
    m_breaks.clear();
}

std::vector<GlassBreak> GlassSystem::takeBreaks() { return std::exchange(m_breaks, {}); }

int GlassSystem::brokenPanes() const
{
    int n = 0;
    for (const auto& kv : m_lots)
        n += kv.second->broken;
    return n;
}

void GlassSystem::save(std::ostream& f) const
{
    for (const auto& kv : m_lots) {
        const LotGlass& g = *kv.second;
        if (g.broken == 0)
            continue;
        // Runs of the same state: "0x120,1x6,0x40,2x3".
        f << "glass " << g.bx << " " << g.bz << " " << g.lot << " " << int(g.brokenFor) << " " << g.state.size() << " ";
        size_t i = 0;
        bool first = true;
        while (i < g.state.size()) {
            size_t j = i;
            while (j < g.state.size() && g.state[j] == g.state[i])
                ++j;
            f << (first ? "" : ",") << int(g.state[i]) << "x" << (j - i);
            first = false;
            i = j;
        }
        f << "\n";
    }
}

bool GlassSystem::loadLine(const std::string& line)
{
    if (line.rfind("glass ", 0) != 0)
        return false;
    std::istringstream in(line.substr(6));
    int bx = 0, bz = 0, lot = 0, seconds = 0;
    size_t count = 0;
    std::string runs;
    if (!(in >> bx >> bz >> lot >> seconds >> count >> runs))
        return true;
    LotGlass* g = lotGlass(bx, bz, lot);
    if (!g || g->panes.size() != count) {
        redline::log::warn("Glass: saved windows don't match the building any more");
        return true;
    }
    size_t at = 0;
    std::istringstream rs(runs);
    std::string run;
    g->broken = 0;
    while (std::getline(rs, run, ',')) {
        const size_t x = run.find('x');
        if (x == std::string::npos)
            break;
        const int st = std::stoi(run.substr(0, x));
        const size_t n = size_t(std::stoul(run.substr(x + 1)));
        for (size_t k = 0; k < n && at < g->state.size(); ++k, ++at) {
            g->state[at] = PaneState(std::clamp(st, 0, 3));
            g->broken += st != 0 ? 1 : 0;
        }
    }
    g->brokenFor = float(seconds);
    ++g->version;
    return true;
}

} // namespace sandbox::destruction
