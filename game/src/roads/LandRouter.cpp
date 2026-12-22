#include "LandRouter.h"

#include "../Island.h"

#include <algorithm>
#include <glm/gtc/constants.hpp>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <limits>
#include <queue>

namespace sandbox::roads {

namespace {

// What the land is like along one step of the search, worked out once.
enum : uint8_t { kUnknown, kOpen, kWet, kBlocked };
struct LandStep {
    float across = 0.0f;   // slope across the road
    int8_t hi = 0, lo = 0; // ground above / below the line (half metres)
    uint8_t kind = kUnknown;
};

// Thirty-two headings, in turning order (8 to 18 degrees apart): every
// step to a grid point up to three cells away that no nearer one lies on.
constexpr int kDirs = 32;
constexpr int kOff[kDirs][2] = {{1, 0},   {3, 1},   {2, 1},   {3, 2},   {1, 1},   {2, 3},   {1, 2},   {1, 3},
                                {0, 1},   {-1, 3},  {-1, 2},  {-2, 3},  {-1, 1},  {-3, 2},  {-2, 1},  {-3, 1},
                                {-1, 0},  {-3, -1}, {-2, -1}, {-3, -2}, {-1, -1}, {-2, -3}, {-1, -2}, {-1, -3},
                                {0, -1},  {1, -3},  {1, -2},  {2, -3},  {1, -1},  {3, -2},  {2, -1},  {3, -1}};
constexpr float kInf = std::numeric_limits<float>::infinity();

float segDistance(glm::vec2 p, glm::vec2 a, glm::vec2 b)
{
    const glm::vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float u = len2 > 0.0f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * u));
}

} // namespace

std::vector<glm::vec2> routeOverLand(const Island& island, glm::vec2 a, glm::vec2 b, const LandRouteRules& rules,
                                     glm::vec2 heading, glm::vec2 arrive)
{
    const glm::vec2 lo = glm::min(a, b) - glm::vec2(rules.margin);
    const glm::vec2 hi = glm::max(a, b) + glm::vec2(rules.margin);
    // A coarser grid for a long way (keeps the search to about 120 000 points).
    const float cell = std::max(rules.cell, std::sqrt((hi.x - lo.x) * (hi.y - lo.y) / 120000.0f));
    const int nx = int(std::ceil((hi.x - lo.x) / cell)) + 1;
    const int nz = int(std::ceil((hi.y - lo.y) / cell)) + 1;
    const size_t cells = size_t(nx) * size_t(nz);
    auto node = [&](int x, int z) { return lo + glm::vec2(float(x), float(z)) * cell; };
    const int sx = int(std::lround((a.x - lo.x) / cell)), sz = int(std::lround((a.y - lo.y) / cell));
    const int gx = int(std::lround((b.x - lo.x) / cell)), gz = int(std::lround((b.y - lo.y) / cell));
    if (sx < 0 || sz < 0 || sx >= nx || sz >= nz || gx < 0 || gz < 0 || gx >= nx || gz >= nz)
        return {};

    // The ground under each grid point, smoothed over about 40 m: the
    // little rises and dips a road evens out with a bank or a shallow cut.
    std::vector<float> smooth(cells);
    for (int z = 0; z < nz; ++z)
        for (int x = 0; x < nx; ++x) {
            const glm::vec2 p = node(x, z);
            float sum = 0.0f;
            for (int k = -1; k <= 1; ++k)
                for (int l = -1; l <= 1; ++l)
                    sum += std::max(island.heightAt(p + glm::vec2(float(k), float(l)) * 14.0f), kWaterLevel);
            smooth[size_t(z) * nx + size_t(x)] = sum / 9.0f;
        }
    auto smoothAt = [&](int x, int z) { return smooth[size_t(z) * nx + size_t(x)]; };
    // Water and no-go ground at each grid point (the costly questions, asked once).
    std::vector<uint8_t> wetAt(cells), noGo(cells);
    for (int z = 0; z < nz; ++z)
        for (int x = 0; x < nx; ++x) {
            const glm::vec2 p = node(x, z);
            const size_t i = size_t(z) * nx + size_t(x);
            const float h = island.heightAt(p);
            wetAt[i] = h < kWaterLevel + 0.6f || (h < 3.0f && island.inLake(p));
            noGo[i] = rules.blocked && rules.blocked(p);
        }
    // Along the grid line from (x, z) by (ox, oz): a grid point in each quarter.
    auto along = [&](int x, int z, int ox, int oz, const std::vector<uint8_t>& flag) {
        for (int k = 1; k <= 4; ++k) {
            const int px = x + int(std::lround(float(ox) * float(k) / 4.0f)), pz = z + int(std::lround(float(oz) * float(k) / 4.0f));
            if (flag[size_t(pz) * nx + size_t(px)])
                return true;
        }
        return flag[size_t(z) * nx + size_t(x)] != 0;
    };

    // What the land is like along each step, worked out the first time the
    // search asks: how far the ground strays above and below the straight
    // line between the smoothed ends, how steep it is across, water.
    // (Step lives at namespace scope: MSVC can't value-construct a vector
    // of a function-local class with member initializers.)
    std::vector<LandStep> steps(cells * kDirs);
    auto stepAt = [&](int x, int z, int d) -> const LandStep& {
        LandStep& st = steps[(size_t(z) * nx + size_t(x)) * kDirs + size_t(d)];
        if (st.kind != kUnknown)
            return st;
        st.kind = kBlocked;
        const int x1 = x + kOff[d][0], z1 = z + kOff[d][1];
        if (x1 < 0 || z1 < 0 || x1 >= nx || z1 >= nz)
            return st;
        const glm::vec2 p0 = node(x, z), p1 = node(x1, z1);
        const float s0 = smoothAt(x, z), s1 = smoothAt(x1, z1);
        if (along(x, z, kOff[d][0], kOff[d][1], noGo))
            return st;
        float eHi = 0.0f, eLo = 0.0f;
        bool anyWet = along(x, z, kOff[d][0], kOff[d][1], wetAt);
        for (int k = 0; k <= 4; ++k) {
            const glm::vec2 q = glm::mix(p0, p1, float(k) / 4.0f);
            const float h = island.heightAt(q);
            anyWet = anyWet || h < kWaterLevel + 0.6f;
            const float e = h - glm::mix(s0, s1, float(k) / 4.0f);
            eHi = std::max(eHi, e);
            eLo = std::min(eLo, e);
        }
        const glm::vec2 dir = glm::normalize(p1 - p0), side(-dir.y, dir.x), mid = (p0 + p1) * 0.5f;
        st.across = std::abs(island.heightAt(mid + side * 9.0f) - island.heightAt(mid - side * 9.0f)) / 18.0f;
        st.hi = int8_t(std::clamp(eHi * 2.0f, 0.0f, 127.0f));
        st.lo = int8_t(std::clamp(eLo * 2.0f, -127.0f, 0.0f));
        st.kind = anyWet ? kWet : kOpen;
        return st;
    };

    // The search. Its state is a grid point and a heading; each state also
    // remembers how far its road runs above (+) or below (-) the smoothed
    // ground there, in half metres: a step lays the road as close to the
    // ground as the grade lets it, and a cut or a bank that grows too deep
    // ends that way.
    constexpr float kQ = 0.5f;
    const int offLo = -int(rules.maxCut / kQ), offHi = int(rules.maxFill / kQ);
    const size_t states = cells * kDirs;
    std::vector<float> best(states, kInf);
    std::vector<int32_t> from(states, -1);
    std::vector<int8_t> offOf(states, 0);
    // How the road came into each state: 0 straight on, 1 turning, 2 out of
    // a hairpin. A hairpin is entered and left on a straight.
    std::vector<uint8_t> cameBy(states, 0);
    // Metres of road since the last hairpin (capped).
    std::vector<uint16_t> sincePin(states, 60000);
    // The heading the road left its last hairpin on: until it has gone
    // hairpinEvery metres it holds to it (give or take a step), so the line
    // it climbs on can't drift back onto the one below.
    std::vector<int8_t> pinDir(states, -1);
    // Where that hairpin began (a grid point): for the next 600 m the road
    // keeps lineGap clear of the line it climbed in on.
    std::vector<int32_t> pinAt(states, -1);
    constexpr float kLineWatch = 600.0f;
    struct Open {
        float f;
        int32_t state;
        bool operator<(const Open& o) const { return f > o.f; }
    };
    std::priority_queue<Open> open;
    const glm::vec2 goalAt = node(gx, gz);
    auto heuristic = [&](int x, int z) { return glm::distance(node(x, z), goalAt) * rules.greed; };
    auto stateOf = [&](int x, int z, int d) { return int32_t((size_t(z) * nx + size_t(x)) * kDirs + size_t(d)); };
    // Set off along the way the road came in, give or take a step's turn.
    auto nearestDir = [&](glm::vec2 v) {
        int pick = -1;
        float bestDot = -2.0f;
        if (glm::dot(v, v) > 0.5f)
            for (int d = 0; d < kDirs; ++d) {
                const float dot = glm::dot(glm::normalize(glm::vec2(float(kOff[d][0]), float(kOff[d][1]))), v);
                if (dot > bestDot) {
                    bestDot = dot;
                    pick = d;
                }
            }
        return pick;
    };
    auto dirGap = [](int d0, int d1) { return std::min((d1 - d0 + kDirs) % kDirs, (d0 - d1 + kDirs) % kDirs); };
    const int startDir = nearestDir(heading), arriveDir = nearestDir(arrive);
    float turnAngle[kDirs][kDirs];
    for (int d0 = 0; d0 < kDirs; ++d0)
        for (int d1 = 0; d1 < kDirs; ++d1) {
            const glm::vec2 u = glm::normalize(glm::vec2(float(kOff[d0][0]), float(kOff[d0][1])));
            const glm::vec2 v = glm::normalize(glm::vec2(float(kOff[d1][0]), float(kOff[d1][1])));
            turnAngle[d0][d1] = std::acos(std::clamp(glm::dot(u, v), -1.0f, 1.0f));
        }
    for (int d = 0; d < kDirs; ++d) {
        if (startDir >= 0 && dirGap(d, startDir) > rules.maxTurnSteps * 2)
            continue;
        best[size_t(stateOf(sx, sz, d))] = 0.0f;
        open.push({heuristic(sx, sz), stateOf(sx, sz, d)});
    }
    // Lay the road from a state onto grid point (x1, z1), `run` metres of
    // road away. Returns false if the grade can't be kept without cutting
    // or banking deeper than allowed.
    auto lay = [&](int x0, int z0, int off0, int x1, int z1, float run, float gradeScale, int* off1) {
        const float deck0 = smoothAt(x0, z0) + float(off0) * kQ;
        const float s1 = smoothAt(x1, z1), reach = rules.maxGrade * gradeScale * run;
        const float deck1 = std::clamp(s1, deck0 - reach, deck0 + reach);
        int o = int(std::lround((deck1 - s1) / kQ));
        // Rounding must not steepen the step past the grade.
        if (std::abs(s1 + float(o) * kQ - deck0) > reach + 0.01f)
            o += (s1 + float(o) * kQ > deck0) ? -1 : 1;
        if (o < offLo || o > offHi)
            return false;
        *off1 = o;
        return true;
    };
    int32_t goal = -1;
    size_t expanded = 0;
    const size_t budget = rules.maxExpanded ? std::min(states, rules.maxExpanded) : states;
    while (!open.empty() && expanded < budget) {
        const Open o = open.top();
        open.pop();
        const int32_t st = o.state;
        const int d = st % kDirs;
        const int c = st / kDirs;
        const int x = c % nx, z = c / nx;
        const float g = best[size_t(st)];
        if (o.f > g + heuristic(x, z) + 0.01f)
            continue; // already reached more cheaply
        ++expanded;
        if (x == gx && z == gz && (arriveDir < 0 || dirGap(d, arriveDir) <= rules.maxTurnSteps * 2)) {
            goal = st;
            break;
        }
        const int off0 = offOf[size_t(st)];
        const bool first = x == sx && z == sz && g == 0.0f;
        const uint8_t came = cameBy[size_t(st)];
        const float since = float(sincePin[size_t(st)]);
        const int pinned = since < rules.hairpinEvery ? pinDir[size_t(st)] : -1;
        const int32_t pinCell = since < kLineWatch ? pinAt[size_t(st)] : -1;
        // Clear of the line below this hairpin? (It came in heading opposite
        // to pinDir; the line runs back from the hairpin's start.)
        auto clearOfLine = [&](int x1, int z1) {
            if (pinCell < 0)
                return true;
            const glm::vec2 a0 = node(pinCell % nx, pinCell / nx);
            const int back = pinDir[size_t(st)];
            const glm::vec2 u = glm::normalize(glm::vec2(float(kOff[back][0]), float(kOff[back][1])));
            const glm::vec2 q = node(x1, z1) - a0;
            const float t = std::clamp(glm::dot(q, u), 0.0f, kLineWatch);
            return glm::length(q - u * t) >= rules.lineGap;
        };
        auto relax = [&](int x1, int z1, int nd, float cost, int off1, uint8_t by, float run) {
            const int32_t ns = stateOf(x1, z1, nd);
            const float ng = g + cost;
            if (ng < best[size_t(ns)]) {
                best[size_t(ns)] = ng;
                from[size_t(ns)] = st;
                offOf[size_t(ns)] = int8_t(off1);
                cameBy[size_t(ns)] = by;
                sincePin[size_t(ns)] = uint16_t(std::min(by == 2 ? 0.0f : since + run, 60000.0f));
                pinDir[size_t(ns)] = int8_t(by == 2 ? nd : pinDir[size_t(st)]);
                pinAt[size_t(ns)] = by == 2 ? c : pinAt[size_t(st)];
                open.push({ng + heuristic(x1, z1), ns});
            }
        };
        for (int turn = -rules.maxTurnSteps; turn <= rules.maxTurnSteps; ++turn) {
            if ((first || came == 2) && turn != 0)
                continue; // the start already holds every heading; out of a hairpin, straight on
            const int nd = (d + turn + kDirs) % kDirs;
            if (pinned >= 0 && dirGap(nd, pinned) > 2)
                continue;
            if (!clearOfLine(x + kOff[nd][0], z + kOff[nd][1]))
                continue;
            const LandStep& sp = stepAt(x, z, nd);
            if (sp.kind == kBlocked)
                continue;
            const int x1 = x + kOff[nd][0], z1 = z + kOff[nd][1];
            const float len = cell * std::sqrt(float(kOff[nd][0] * kOff[nd][0] + kOff[nd][1] * kOff[nd][1]));
            if (turn != 0 && turnAngle[d][nd] > len / rules.minBend)
                continue; // tighter than the road may bend here
            const bool end = first || (x1 == gx && z1 == gz);
            int off1 = 0;
            if (sp.kind == kWet) {
                // Over the water on a bridge: level enough, and dearer.
                if (!lay(x, z, off0, x1, z1, len, 1.0f, &off1))
                    off1 = 0;
                relax(x1, z1, nd, len * rules.bridgeCost + float(std::abs(turn)) * rules.turnCost, off1, turn != 0, len);
                continue;
            }
            if (!lay(x, z, off0, x1, z1, len, end ? 1.6f : 1.0f, &off1))
                continue;
            const float mid = float(off0 + off1) * 0.5f * kQ;
            const float cut = std::max({float(sp.hi) * 0.5f - mid, -float(off0) * kQ, -float(off1) * kQ, 0.0f});
            const float fill = std::max({mid - float(sp.lo) * 0.5f, float(off0) * kQ, float(off1) * kQ, 0.0f});
            float under = 1.0f, cutCost = cut, fillCost = fill;
            if (cut > rules.maxCut) {
                if (rules.tunnelCost <= 0.0f)
                    continue;
                under = rules.tunnelCost;
                cutCost = 0.0f;
            } else if (fill > rules.maxFill) {
                if (rules.viaductCost <= 0.0f)
                    continue;
                under = rules.viaductCost;
                fillCost = 0.0f;
            }
            const float rise = std::abs(smoothAt(x1, z1) + float(off1) * kQ - smoothAt(x, z) - float(off0) * kQ) / len;
            const float gr = rise / rules.maxGrade;
            const float cost = len * (under + 1.0f * gr * gr + 1.5f * sp.across * sp.across +
                                      0.05f * (cutCost * cutCost + 0.4f * fillCost * fillCost)) +
                               float(std::abs(turn)) * rules.turnCost;
            relax(x1, z1, nd, cost, off1, turn != 0, len);
        }
        // A hairpin: right round onto the parallel line beside this one,
        // 30-60 m over, built as half a circle that climbs at the road's
        // grade. On a steep slope its platform is dug into the hill on one
        // side and built out on the other, which the road's offset carries.
        if (rules.hairpinCost > 0.0f && !first && came == 0 && since >= rules.hairpinEvery)
            for (int side = -kDirs / 4; side <= kDirs / 4; side += kDirs / 2)
                for (int scale = 1; scale <= 3; ++scale) {
                    const int pd = (d + side + kDirs) % kDirs;
                    const int x1 = x + kOff[pd][0] * scale, z1 = z + kOff[pd][1] * scale;
                    if (x1 < 0 || z1 < 0 || x1 >= nx || z1 >= nz)
                        continue;
                    const glm::vec2 p0 = node(x, z), p1 = node(x1, z1);
                    const float sep = glm::distance(p0, p1);
                    if (sep < rules.hairpinMin || sep > rules.hairpinMax)
                        continue;
                    const int ox = kOff[pd][0] * scale, oz = kOff[pd][1] * scale;
                    if (along(x, z, ox, oz, noGo) || along(x, z, ox, oz, wetAt))
                        continue;
                    int off1 = 0;
                    if (!lay(x, z, off0, x1, z1, glm::pi<float>() * sep * 0.5f, 1.0f, &off1))
                        continue;
                    const float dig = float(std::max(std::abs(off0), std::abs(off1))) * kQ;
                    relax(x1, z1, (d + kDirs / 2) % kDirs, rules.hairpinCost + sep * 1.6f + 6.0f * dig * dig, off1, 2, sep);
                }
    }
    if (goal < 0) {
        if (std::getenv("REDLINE_ROUTER_DEBUG")) {
            float closest = 1e9f;
            size_t reached = 0;
            for (size_t s = 0; s < states; ++s)
                if (best[s] < kInf) {
                    ++reached;
                    const int c = int(s / kDirs);
                    closest = std::min(closest, glm::distance(node(c % nx, c / nx), b));
                }
            std::printf("      no way: %zu of %zu states reached, closest %.0f m from the end; %zu expanded\n", reached, states,
                        closest, expanded);
        }
        return {};
    }

    // Back from the goal: runs of grid steps, rounded off, joined by the
    // hairpins drawn as half circles round the bend's own centre.
    struct Back {
        glm::vec2 p;
        int dir;
    };
    std::vector<Back> chain;
    for (int32_t st = goal; st >= 0; st = from[size_t(st)]) {
        const int c = st / kDirs;
        chain.push_back({node(c % nx, c / nx), st % kDirs});
    }
    std::reverse(chain.begin(), chain.end());
    chain.front().p = a;
    chain.back().p = b;
    std::vector<glm::vec2> path, run;
    auto flush = [&] {
        if (run.empty())
            return;
        const std::vector<glm::vec2> r = run.size() >= 3 ? roundPath(simplifyPath(run, 2.0f), 3) : run;
        for (const glm::vec2& q : r)
            if (path.empty() || glm::distance(path.back(), q) > 0.01f)
                path.push_back(q);
        run.clear();
    };
    for (size_t i = 0; i < chain.size(); ++i) {
        run.push_back(chain[i].p);
        const bool hairpin = i + 1 < chain.size() && (chain[i + 1].dir - chain[i].dir + kDirs) % kDirs == kDirs / 2 &&
                             glm::distance(chain[i].p, chain[i + 1].p) >= rules.hairpinMin - 1.0f;
        if (!hairpin)
            continue;
        const glm::vec2 p0 = chain[i].p, p1 = chain[i + 1].p, mid = (p0 + p1) * 0.5f;
        const glm::vec2 fwd = glm::normalize(glm::vec2(float(kOff[chain[i].dir][0]), float(kOff[chain[i].dir][1])));
        const float r = glm::distance(p0, p1) * 0.5f;
        const glm::vec2 out = (p0 - mid) / r;
        std::vector<glm::vec2> arc;
        for (int k = 1; k < 12; ++k) {
            const float t = glm::pi<float>() * float(k) / 12.0f;
            arc.push_back(mid + (out * std::cos(t) + fwd * std::sin(t)) * r);
        }
        // The bend's first point ends the run before it (so the corner into
        // the bend is rounded too); its last starts the run after.
        run.push_back(arc.front());
        flush();
        path.insert(path.end(), arc.begin() + 1, arc.end() - 1);
        run.push_back(arc.back());
    }
    flush();
    return path;
}

std::vector<glm::vec2> roundPath(const std::vector<glm::vec2>& path, int passes)
{
    std::vector<glm::vec2> cur = path;
    for (int p = 0; p < passes && cur.size() >= 3; ++p) {
        std::vector<glm::vec2> next{cur.front()};
        for (size_t i = 0; i + 1 < cur.size(); ++i) {
            const glm::vec2 a = cur[i], b = cur[i + 1];
            if (i > 0)
                next.push_back(glm::mix(a, b, 0.25f));
            if (i + 2 < cur.size())
                next.push_back(glm::mix(a, b, 0.75f));
        }
        next.push_back(cur.back());
        cur = std::move(next);
    }
    return cur;
}

std::vector<glm::vec2> simplifyPath(const std::vector<glm::vec2>& path, float tolerance)
{
    if (path.size() < 3)
        return path;
    std::vector<glm::vec2> out{path.front()};
    size_t i = 0;
    while (i + 1 < path.size()) {
        size_t j = i + 1;
        while (j + 1 < path.size()) {
            bool fits = true;
            for (size_t k = i + 1; k <= j && fits; ++k)
                fits = segDistance(path[k], path[i], path[j + 1]) <= tolerance;
            if (!fits)
                break;
            ++j;
        }
        out.push_back(path[j]);
        i = j;
    }
    return out;
}

} // namespace sandbox::roads
