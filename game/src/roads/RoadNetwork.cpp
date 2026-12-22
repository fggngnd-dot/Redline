#include "RoadNetwork.h"
#include "../springfield/Springfield.h"
#include "LandRouter.h"
#include "../Random.h"
#include "../Streets.h"
#include "../GroundMeshes.h"
#include "../services/Places.h"

#include <algorithm>
#include <chrono>
#include <future>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>

namespace sandbox::roads {

const char* toString(RouteKind k)
{
    switch (k) {
    case RouteKind::Expressway: return "expressway";
    case RouteKind::Tollway: return "tollway";
    case RouteKind::Parkway: return "parkway";
    case RouteKind::Ramp: return "ramp";
    case RouteKind::Rail: return "rail";
    default: return "highway";
    }
}

const char* toString(RouteForm f)
{
    switch (f) {
    case RouteForm::AtGrade: return "at grade";
    case RouteForm::Trench: return "trench";
    case RouteForm::Cut: return "cut";
    case RouteForm::Elevated: return "elevated";
    case RouteForm::Bridge: return "bridge";
    default: return "tunnel";
    }
}

const char* toString(StreetClass c)
{
    switch (c) {
    case StreetClass::None: return "none";
    case StreetClass::Side: return "side street";
    case StreetClass::HalfMile: return "half-mile arterial";
    case StreetClass::Mile: return "mile arterial";
    default: return "county road";
    }
}

namespace {

constexpr float kStep = 8.0f;           // sample spacing along a route (metres)
constexpr float kLane = 3.7f;           // expressway lane (12 ft)
constexpr float kTrenchDepth = -6.5f;   // trench floor below the city streets
constexpr float kViaductHeight = 10.0f; // elevated deck above the city streets
constexpr float kTrenchCore = 12.0f;    // a trench's dig past its pavement edge (walls + a height cell's diagonal)
constexpr float kRampHalf = 4.6f;       // a one-lane ramp: 3.7 m lane, shoulders

// AASHTO minimum curve radius at 6% superelevation (TxDOT Table 4-6), mph -> ft.
float minRadiusFor(float kmh)
{
    static const float mph[] = {15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 70, 75, 80};
    static const float ft[] = {39, 81, 144, 231, 340, 485, 643, 833, 1060, 1330, 1660, 2040, 2500, 3050};
    const float v = kmh / 1.609344f;
    if (v <= mph[0])
        return ft[0] * 0.3048f;
    for (int i = 1; i < 14; ++i)
        if (v <= mph[i]) {
            const float t = (v - mph[i - 1]) / (mph[i] - mph[i - 1]);
            return glm::mix(ft[i - 1], ft[i], t) * 0.3048f;
        }
    return ft[13] * 0.3048f;
}

// The other way round: the design speed (km/h) a curve of this radius allows.
float speedForRadius(float radius)
{
    static const float mph[] = {15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 70, 75, 80};
    static const float ft[] = {39, 81, 144, 231, 340, 485, 643, 833, 1060, 1330, 1660, 2040, 2500, 3050};
    const float f = radius / 0.3048f;
    if (f <= ft[0])
        return mph[0] * std::sqrt(f / ft[0]) * 1.609344f;
    for (int i = 1; i < 14; ++i)
        if (f <= ft[i])
            return glm::mix(mph[i - 1], mph[i], (f - ft[i - 1]) / (ft[i] - ft[i - 1])) * 1.609344f;
    return mph[13] * 1.609344f;
}

float maxGradeFor(const RouteSpec& s)
{
    // Interstate standard: 4% level, 5% rolling, 6% mountainous. Two-lane
    // state roads may go to 8%, a mountain pass to 10%.
    if (s.kind == RouteKind::Rail)
        return s.designSpeedKmh < 60.0f ? 0.035f : 0.02f; // trains don't climb
    if (s.kind != RouteKind::Highway)
        return 0.05f;
    return s.designSpeedKmh <= 55.0f ? 0.10f : 0.07f;
}

float halfWidthFor(const RouteSpec& s)
{
    if (s.kind == RouteKind::Rail)
        return 6.5f; // two tracks on their ballast
    if (s.kind == RouteKind::Highway)
        return 3.6f + 2.4f; // a 3.6 m lane and a 2.4 m shoulder each side
    // Lanes, a 3 m right shoulder, a 1.2 m left shoulder, half the median
    // (a 3 m wall in the city and on parkways, grass in the country).
    const float median = s.kind == RouteKind::Parkway ? 8.0f : s.cityForm == RouteForm::AtGrade ? 12.0f : 10.0f;
    return float(s.lanesEachWay) * kLane + 3.0f + 1.2f + median * 0.5f;
}

float segmentDistance(glm::vec2 p, glm::vec2 a, glm::vec2 b, float* t)
{
    const glm::vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float u = len2 > 0.0f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    *t = u;
    return glm::length(p - (a + ab * u));
}

bool segmentsCross(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d, glm::vec2* at)
{
    auto cross = [](glm::vec2 u, glm::vec2 v) { return u.x * v.y - u.y * v.x; };
    const glm::vec2 r = b - a, s = d - c;
    const float den = cross(r, s);
    if (std::abs(den) < 1e-6f)
        return false;
    const float t = cross(c - a, s) / den, u = cross(c - a, r) / den;
    if (t < 0.0f || t > 1.0f || u < 0.0f || u > 1.0f)
        return false;
    *at = a + r * t;
    return true;
}

// The coast road: about 350 m in from the ocean shore all round the island.
// Short gaps (a river mouth, the break in the Saltmarsh crescent) are bridged;
// the one open end is at the Kaskaw Narrows, where the North Shore Tollway's
// bridge comes over. World metres.
std::vector<glm::vec2> coastLine(const World& w)
{
    const Island& island = w.island();
    struct P { glm::vec2 p; bool ok; float a; };
    std::vector<P> ring;
    const int steps = 120;
    for (int k = 0; k < steps; ++k) {
        const float a = float(k) / float(steps) * glm::two_pi<float>();
        const glm::vec2 dir(std::cos(a), std::sin(a));
        P best{{0, 0}, false, a};
        // March in from the open sea to the first land, then on inland.
        float landAt = -1.0f;
        for (float r = w.sizeMetres() * 0.5f - 90.0f; r > 2000.0f; r -= 20.0f) {
            const glm::vec2 p = dir * r;
            const bool land = island.heightAt(p) > 0.5f && !island.inLake(p) && island.isleAt(p, 80.0f) < 0;
            if (landAt < 0.0f && land)
                landAt = r;
            if (landAt > 0.0f && (landAt - r >= 350.0f || !land)) {
                // A thin spit: keep to its middle.
                const glm::vec2 q = land ? p : dir * ((landAt + r) * 0.5f);
                best = {q, landAt > 5000.0f && island.shoreDistance(q) > 60.0f, a};
                break;
            }
        }
        ring.push_back(best);
    }
    const int n = int(ring.size());
    // The open end: the gap nearest the Narrows (north-north-east of the island's middle).
    const float narrows = std::atan2(-6000.0f, 1400.0f) + glm::two_pi<float>();
    int openAt = -1;
    float bestOff = 1e9f;
    for (int i = 0; i < n; ++i) {
        if (ring[size_t(i)].ok)
            continue;
        float off = std::abs(ring[size_t(i)].a - narrows);
        off = std::min(off, glm::two_pi<float>() - off);
        if (off < bestOff) {
            bestOff = off;
            openAt = i;
        }
    }
    std::vector<glm::vec2> out;
    if (openAt < 0) {
        for (const P& p : ring)
            out.push_back(p.p);
        return out;
    }
    // Walk round from just after the open gap; drop the points in other gaps
    // (the straight between their neighbours becomes a bridge) unless a gap
    // runs on for more than about 3 km.
    int start = openAt;
    while (!ring[size_t(start % n)].ok)
        ++start;
    int gap = 0;
    for (int k = 0; k < n; ++k) {
        const P& p = ring[size_t((start + k) % n)];
        if (p.ok) {
            out.push_back(p.p);
            gap = 0;
        } else if (++gap > 8 || (start + k) % n == openAt) {
            break;
        }
    }
    // Ease the wiggles of the bays: a light average along the line.
    std::vector<glm::vec2> smooth = out;
    for (size_t i = 1; i + 1 < out.size(); ++i)
        smooth[i] = out[i] * 0.5f + (out[i - 1] + out[i + 1]) * 0.25f;
    return smooth;
}

} // namespace

RouteSample Route::at(float s) const
{
    if (samples.empty())
        return {};
    if (s <= 0.0f)
        return samples.front();
    if (s >= length)
        return samples.back();
    const auto it = std::lower_bound(samples.begin(), samples.end(), s,
                                     [](const RouteSample& a, float v) { return a.s < v; });
    const RouteSample& b = *it;
    const RouteSample& a = *(it - 1);
    const float t = (s - a.s) / std::max(b.s - a.s, 1e-4f);
    RouteSample r = t < 0.5f ? a : b;
    r.p = glm::mix(a.p, b.p, t);
    r.dir = glm::normalize(glm::mix(a.dir, b.dir, t));
    r.s = s;
    r.ground = glm::mix(a.ground, b.ground, t);
    r.height = glm::mix(a.height, b.height, t);
    r.curvature = glm::mix(a.curvature, b.curvature, t);
    r.deck = glm::mix(a.deck, b.deck, t);
    r.groundLo = glm::mix(a.groundLo, b.groundLo, t);
    r.street = glm::mix(a.street, b.street, t);
    return r;
}

namespace {

// A neighbour state's two-lane highways: the shortest network joining its towns and its city's
// site (a minimum spanning tree), each one only over its own island (a crossing of open sea
// waits for its bridge or ferry). Each runs from town edge to town edge, the land finding its
// way between (followLand), and is numbered like Kaskaw's state routes.
// The town street corner nearest p (within reach), for a neighbour state's road to run into: its
// centre, or p itself if there's none.
glm::vec2 streetCorner(const World& w, glm::vec2 p, float reach, bool* found = nullptr)
{
    const float pitch = w.pitch(), half = w.roadWidth() * 0.5f;
    const int cx = int(std::lround((p.x - w.origin().x - half) / pitch));
    const int cz = int(std::lround((p.y - w.origin().y - half) / pitch));
    const int r = int(reach / pitch) + 1;
    float best = reach;
    glm::vec2 out = p;
    if (found)
        *found = false;
    for (int z = cz - r; z <= cz + r; ++z)
        for (int x = cx - r; x <= cx + r; ++x) {
            if (x <= 0 || z <= 0 || x >= w.blocksPerSide() || z >= w.blocksPerSide() ||
                w.intersectionKind(x, z) != RoadKind::Street)
                continue;
            const glm::vec2 c = w.origin() + glm::vec2(float(x), float(z)) * pitch + glm::vec2(half);
            if (glm::distance(c, p) < best) {
                best = glm::distance(c, p);
                out = c;
                if (found)
                    *found = true;
            }
        }
    return out;
}

struct StateLink {
    size_t a = 0, b = 0; // settlements joined
    RouteSpec spec;
};
std::vector<StateLink> stateHighways(const World& world, const std::vector<std::pair<size_t, size_t>>& noWay)
{
    std::vector<StateLink> out;
    const std::vector<Settlement>& towns = world.settlements();
    const size_t n = towns.size();
    if (n < 2)
        return out;
    const Island& isl = world.island();
    auto overSea = [&](glm::vec2 a, glm::vec2 b) {
        float wet = 0.0f;
        const int steps = int(glm::distance(a, b) / 50.0f) + 1;
        for (int k = 0; k <= steps; ++k)
            wet += isl.mainlandDistance(glm::mix(a, b, float(k) / float(steps))) < 0.0f ? 50.0f : 0.0f;
        return wet;
    };
    // How hard a link is: its length, and every metre it would climb and drop on the straight line
    // (a road over Misery's plateau is many times the work of one along a valley), so the tree
    // prefers the valleys and the land search is only asked for ways it can find.
    std::vector<float> costs(n * n, -1.0f);
    auto cost = [&](size_t i, size_t j) {
        float& c = costs[std::min(i, j) * n + std::max(i, j)];
        if (c < 0.0f) {
            const glm::vec2 a = towns[i].centre, b = towns[j].centre;
            const int steps = int(glm::distance(a, b) / 60.0f) + 1;
            float climb = 0.0f, prev = std::max(isl.heightAt(a), 0.0f);
            for (int k = 1; k <= steps; ++k) {
                const float h = std::max(isl.heightAt(glm::mix(a, b, float(k) / float(steps))), 0.0f);
                climb += std::abs(h - prev);
                prev = h;
            }
            c = glm::distance(a, b) + climb * 25.0f;
        }
        return c;
    };
    // Prim's tree over the towns, by that cost; long stretches of open sea are no edge at all.
    std::vector<bool> in(n, false);
    std::vector<std::pair<size_t, size_t>> edges;
    for (size_t start = 0; start < n; ++start) {
        if (in[start])
            continue;
        in[start] = true;
        for (;;) {
            float best = 1e30f;
            size_t bi = 0, bj = 0;
            for (size_t i = 0; i < n; ++i)
                if (in[i])
                    for (size_t j = 0; j < n; ++j) {
                        if (in[j])
                            continue;
                        if (std::find(noWay.begin(), noWay.end(), std::make_pair(std::min(i, j), std::max(i, j))) !=
                            noWay.end())
                            continue; // (the land has no way there: tried already)
                        const float d = cost(i, j);
                        if (d < best && overSea(towns[i].centre, towns[j].centre) < 400.0f) {
                            best = d;
                            bi = i;
                            bj = j;
                        }
                    }
            if (best >= 1e29f)
                break;
            in[bj] = true;
            edges.push_back({bi, bj});
        }
    }
    const int base = world.state() == states::State::Misery ? 20 : 30;
    int number = 0;
    for (const auto& [i, j] : edges) {
        const Settlement& a = towns[i];
        const Settlement& b = towns[j];
        const glm::vec2 dir = glm::normalize(b.centre - a.centre);
        RouteSpec spec;
        spec.shortName = "Route " + std::to_string(base + 2 * number++);
        spec.name = spec.shortName + " (" + a.name + " - " + b.name + ")";
        spec.kind = RouteKind::Highway;
        spec.lanesEachWay = 1;
        // Over the high ground (Misery's plateau) a slower road, climbing by switchbacks.
        float top = 0.0f;
        for (int k = 0; k <= 40; ++k)
            top = std::max(top, isl.heightAt(glm::mix(a.centre, b.centre, float(k) / 40.0f)));
        spec.designSpeedKmh = top > 110.0f ? 55.0f : 90.0f;
        spec.cityForm = RouteForm::AtGrade;
        spec.median = "";
        // From a street corner on one town's edge to one on the other's, so it runs into their
        // streets (out past the edge first, so it leaves the town square to its grid).
        const glm::vec2 ea = a.centre + dir * a.radius, eb = b.centre - dir * b.radius;
        const glm::vec2 ca = streetCorner(world, ea, a.radius), cb = streetCorner(world, eb, b.radius);
        spec.metres = {ca, ca + dir * 90.0f, cb - dir * 90.0f, cb};
        out.push_back({std::min(i, j), std::max(i, j), std::move(spec)});
    }
    return out;
}

// A neighbour state's town on a river gets a street along its bank, bending with the water
// (the town's grid can't), from where the river comes into town to where it leaves.
std::vector<RouteSpec> riverDrives(const World& world)
{
    std::vector<RouteSpec> out;
    const Island& isl = world.island();
    static const char* const kNames[] = {"Front Street", "Water Street", "River Road", "Mill Street"};
    int k = 0;
    for (const Settlement& town : world.settlements()) {
        // A state's city has its riverfront on both banks (St. Lose: the wharf under the arch and
        // the yards across the water); Shy Town's river streets are its own.
        const bool city = town.isCity && town.radius > 0.0f && world.neighbourState();
        if (town.isCity && !city)
            continue;
        const float reach = town.radius * 0.95f;
        for (const Island::River& r : isl.rivers())
        for (int bank = 0; bank < (city ? 2 : 1); ++bank) {
            if (city && r.halfWidth < 60.0f)
                break; // (only along its big river)
            // The river's line, every 40 m, while it's in town.
            std::vector<glm::vec2> in;
            std::vector<glm::vec2> best;
            for (size_t i = 0; i + 1 < r.points.size(); ++i) {
                const glm::vec2 a = r.points[i], b = r.points[i + 1];
                const int steps = std::max(1, int(glm::distance(a, b) / 40.0f));
                for (int s = 0; s < steps; ++s) {
                    const glm::vec2 p = glm::mix(a, b, float(s) / float(steps));
                    if (glm::distance(p, town.centre) < reach) {
                        in.push_back(p);
                    } else {
                        if (in.size() > best.size())
                            best = in;
                        in.clear();
                    }
                }
            }
            if (in.size() > best.size())
                best = in;
            if (best.size() < 9) // (under ~350 m of river in town)
                continue;
            // Along the bank on the town's side (where more of the town is), clear of the water.
            const glm::vec2 mid = best[best.size() / 2];
            const glm::vec2 along = glm::normalize(best.back() - best.front());
            glm::vec2 side(-along.y, along.x);
            if (glm::dot(town.centre - mid, side) < 0.0f)
                side = -side;
            if (city) {
                // Bank 0: the right bank going downstream (World::cityBlock's downtown side).
                const glm::vec2 right(-along.y, along.x);
                side = bank == 0 ? right : -right;
            }
            RouteSpec spec;
            spec.shortName = city ? (bank == 0 ? "Wharf Street" : "Ferry Street") : kNames[k++ % 4];
            spec.name = spec.shortName + " (" + town.name + ")";
            spec.kind = RouteKind::Highway;
            spec.lanesEachWay = 1;
            spec.designSpeedKmh = 40.0f;
            spec.cityForm = RouteForm::AtGrade;
            for (size_t i = 0; i < best.size(); i += 2) {
                const glm::vec2 p = best[i];
                const RiverInfo ri = isl.river(p);
                glm::vec2 n(-ri.direction.y, ri.direction.x);
                if (glm::dot(n, side) < 0.0f)
                    n = -n;
                spec.metres.push_back(p + n * (r.halfWidth + 16.0f));
            }
            // Both ends at a street corner (never on past the last block into the grass): the
            // corner nearest each end, and the bank's points before it dropped.
            bool joined = true;
            for (int end = 0; end < 2 && joined; ++end) {
                std::vector<glm::vec2>& m = spec.metres;
                if (m.size() < 3)
                    break;
                bool found = false;
                const glm::vec2 c = streetCorner(world, end == 0 ? m.front() : m.back(), 240.0f, &found);
                if (!found) {
                    joined = false; // (no street there to join: no river street at all)
                    break;
                }
                // Drop the points nearer the corner's side than the corner itself.
                const glm::vec2 inward = glm::normalize((end == 0 ? m.back() : m.front()) - c);
                while (m.size() > 2 && glm::dot((end == 0 ? m.front() : m.back()) - c, inward) < 30.0f)
                    end == 0 ? (void)m.erase(m.begin()) : m.pop_back();
                end == 0 ? (void)m.insert(m.begin(), c) : m.push_back(c);
            }
            if (joined && spec.metres.size() >= 3)
                out.push_back(std::move(spec));
        }
    }
    return out;
}

// Debtroit's half-wheel (after Judge Woodward's 1807 plan for Detroit, of which only the downtown
// half-hexagon was built): avenues fanning out on the slant from Circus Park, a half-round park
// inland of the core, across the street grid to the city's edge, and Shore Avenue along the
// water. (Main Line Avenue, straight inland, is the grid street on the circus's own line.)
std::vector<RouteSpec> cityAvenues(const World& world)
{
    std::vector<RouteSpec> out;
    if (world.state() != states::State::Mittengan || world.settlements().empty())
        return out;
    const Settlement& city = world.settlements().front();
    if (!city.isCity || city.radius <= 0.0f)
        return out;
    const glm::vec2 circus = world.circusPark();
    struct Spoke {
        const char* name;
        float degrees; // from north (-z), clockwise
    };
    static const Spoke kSpokes[] = {{"Assembly Avenue", -78.0f}, {"Grand Rabid Road", -42.0f}, {"Garrison Avenue", 42.0f}, {"Harbor Avenue", 78.0f}};
    for (const Spoke& k : kSpokes) {
        const float a = glm::radians(k.degrees);
        const glm::vec2 dir(std::sin(a), -std::cos(a));
        RouteSpec spec;
        spec.shortName = k.name;
        spec.name = std::string(k.name) + " (" + city.name + ")";
        spec.kind = RouteKind::Highway;
        spec.lanesEachWay = 2;
        spec.designSpeedKmh = 45.0f;
        spec.cityForm = RouteForm::AtGrade;
        spec.throughBlocks = true;
        // Out from the circus's rim to the last of the city's blocks that way.
        const float rim = World::kCircusRadius + 12.0f;
        float reach = rim;
        for (float t = rim; t < city.radius * 1.2f; t += 20.0f) {
            const glm::vec2 p = circus + dir * t;
            if (world.island().shoreDistance(p) < 40.0f)
                break;
            if (world.cityStyle(p) >= 0)
                reach = t;
        }
        if (reach - rim < 500.0f)
            continue;
        bool found = false, started = false;
        const glm::vec2 end = streetCorner(world, circus + dir * reach, 160.0f, &found);
        const glm::vec2 start = streetCorner(world, circus + dir * rim, 120.0f, &started);
        if (!found || !started)
            continue;
        // Both ends on a street corner: the circus's rim road and the grid at the city's edge.
        spec.metres.push_back(start);
        for (float t = glm::dot(start - circus, dir) + 60.0f; t < glm::dot(end - circus, dir) - 40.0f; t += 40.0f)
            spec.metres.push_back(circus + dir * t);
        spec.metres.push_back(end);
        out.push_back(std::move(spec));
    }
    // Shore Avenue: along the water, 90 m in from the shore, the length of the city's front.
    {
        RouteSpec spec;
        spec.shortName = "Shore Avenue";
        spec.name = spec.shortName + " (" + city.name + ")";
        spec.kind = RouteKind::Highway;
        spec.lanesEachWay = 2;
        spec.designSpeedKmh = 45.0f;
        spec.cityForm = RouteForm::AtGrade;
        spec.throughBlocks = true;
        const glm::vec2 front = world.cityFront();
        std::vector<glm::vec2> line;
        for (float x = -1600.0f; x <= 1600.0f; x += 40.0f) {
            // From the front's line, find the shore straight south and stand back from it.
            const glm::vec2 top(front.x + x, front.y - 900.0f);
            float z = -1.0f;
            for (float t = 0.0f; t < 1800.0f; t += 10.0f)
                if (world.island().shoreDistance(top + glm::vec2(0.0f, t)) < 0.0f) {
                    z = top.y + t;
                    break;
                }
            // In from the beach to the first city block, then a little further onto it.
            glm::vec2 p(front.x + x, z);
            bool onCity = false;
            for (float in = 0.0f; z != -1.0f && in < 400.0f && !onCity; in += 10.0f)
                if (world.cityStyle(glm::vec2(p.x, z - in)) >= 0) {
                    p.y = z - in - 30.0f;
                    onCity = true;
                }
            if (onCity && glm::distance(p, city.centre) < city.radius)
                line.push_back(p);
            else if (line.size() > 10)
                break;
            else
                line.clear();
        }
        if (line.size() > 10) {
            bool a = false, b = false;
            const glm::vec2 s0 = streetCorner(world, line.front(), 160.0f, &a), s1 = streetCorner(world, line.back(), 160.0f, &b);
            if (a && b) {
                spec.metres.push_back(s0);
                for (size_t i = 2; i + 2 < line.size(); ++i)
                    spec.metres.push_back(line[i]);
                spec.metres.push_back(s1);
                out.push_back(std::move(spec));
            }
        }
    }
    return out;
}

// Whether a built state highway is fit to keep: one the land had no way for would sit in a deep cut.
bool stateHighwayFits(const Route& r)
{
    float worst = 0.0f;
    for (const RouteSample& sm : r.samples)
        worst = std::max(worst, sm.ground - sm.deck);
    return !r.samples.empty() && worst <= 12.0f;
}

} // namespace

RoadNetwork::RoadNetwork(const World& world) : m_world(world)
{
    // Each route is laid out on its own thread (finding a way over the
    // mountains takes a moment), the railroad alongside; then in plan order.
    std::future<void> rail = std::async(std::launch::async, [this] { buildRail(); });
    std::vector<std::future<std::vector<Route>>> jobs;
    if (const springfield::Map* town = world.springfield())
        for (const springfield::Freeway& f : town->freeways()) {
            RouteSpec spec;
            spec.name = f.name;
            spec.shortName = f.shield;
            spec.kind = RouteKind::Expressway;
            spec.lanesEachWay = f.lanesEachWay;
            spec.designSpeedKmh = 110.0f;
            spec.cityForm = RouteForm::AtGrade;
            spec.median = "grass";
            for (const glm::vec2& p : f.points)
                spec.metres.push_back(world.settlements().front().centre + p);
            m_plan.push_back(std::move(spec));
        }
    if (world.neighbourState()) {
        // A neighbour state's highways: the tree over its towns, and where the land has no way
        // for a link (it would sit in a deep cut), the tree again without it, so that every town
        // still joins the network by the next best link.
        std::vector<std::pair<size_t, size_t>> noWay, built;
        for (int round = 0; round < 4; ++round) {
            std::vector<StateLink> links = stateHighways(world, noWay);
            std::vector<std::pair<StateLink, std::future<std::vector<Route>>>> tries;
            for (StateLink& link : links) {
                if (std::find(built.begin(), built.end(), std::make_pair(link.a, link.b)) != built.end())
                    continue;
                auto job = std::async(std::launch::async, [this, spec = link.spec] {
                    std::vector<Route> r;
                    buildRoute(spec, r);
                    return r;
                });
                tries.emplace_back(std::move(link), std::move(job));
            }
            if (tries.empty())
                break;
            for (auto& [link, job] : tries) {
                std::vector<Route> r = job.get();
                if (r.empty() || !stateHighwayFits(r.front())) {
                    noWay.push_back({link.a, link.b});
                    continue;
                }
                built.push_back({link.a, link.b});
                // Numbered in the order they're kept (the same world always keeps the same).
                const std::string number =
                    "Route " + std::to_string((world.state() == states::State::Misery ? 20 : 30) + 2 * int(m_plan.size()));
                const std::string towns = link.spec.name.substr(link.spec.shortName.size());
                for (RouteSpec* sp : {&link.spec, &r.front().spec}) {
                    sp->shortName = number;
                    sp->name = number + towns;
                }
                m_plan.push_back(link.spec);
                for (Route& one : r)
                    m_routes.push_back(std::move(one));
            }
        }
    }
    if (world.neighbourState()) {
        for (RouteSpec& drive : riverDrives(world))
            m_plan.push_back(std::move(drive));
        for (RouteSpec& avenue : cityAvenues(world))
            m_plan.push_back(std::move(avenue));
    }
    for (const RouteSpec& spec : !world.kaskaw() ? m_plan : plan()) {
        if (world.neighbourState() && spec.kind == RouteKind::Highway && spec.designSpeedKmh > 45.0f)
            continue; // (built above)
        jobs.push_back(std::async(std::launch::async, [this, &spec] {
            std::vector<Route> built;
            buildRoute(spec, built);
            return built;
        }));
    }
    for (auto& job : jobs)
        for (Route& r : job.get())
            m_routes.push_back(std::move(r));
    // An avenue through the blocks rides over their pavement (kerb high), easing down onto the
    // street at each crossing, so neither hides the other.
    {
        const float kerb = world.settings().kerbHeight, pitch = world.pitch(), rw = world.roadWidth();
        for (Route& r : m_routes) {
            if (!r.spec.throughBlocks)
                continue;
            for (RouteSample& q : r.samples) {
                const glm::vec2 l = q.p - world.origin();
                const float lx = l.x - std::floor(l.x / pitch) * pitch, lz = l.y - std::floor(l.y / pitch) * pitch;
                const float into = std::min({lx - rw, pitch - lx, lz - rw, pitch - lz});
                const float lift = 0.03f + (kerb + 0.12f) * glm::smoothstep(0.0f, 7.0f, into);
                q.deck = std::max(q.deck, q.ground + lift);
                q.height = q.deck;
            }
        }
    }
    findInterchanges();
    buildRamps();
    buildIndex();
    for (const Route& r : m_routes)
        for (size_t i = 0; i < r.samples.size(); i += 3)
            if (r.samples[i].sunk || (i + 1 < r.samples.size() && r.samples[i + 1].sunk))
                m_sunkPoints.push_back(r.samples[i].p);
    rail.get();
}

void RoadNetwork::buildRail()
{
    if (!m_world.kaskaw())
        return; // (the Frisco comes with its own plan; a neighbour state's lines come with its roads)
    // The intercity line around the island, then the El (and its subways).
    for (const RailSpec& spec : railPlan()) {
        RouteSpec rs;
        rs.name = spec.name;
        rs.shortName = spec.operatorName;
        rs.kind = RouteKind::Rail;
        rs.lanesEachWay = 1;
        rs.designSpeedKmh = spec.designSpeedKmh;
        rs.cityForm = RouteForm::AtGrade;
        rs.map = spec.map;
        std::vector<Route> built;
        buildRoute(rs, built);
        if (built.empty())
            continue;
        RailLine line;
        line.name = spec.name;
        line.operatorName = spec.operatorName;
        line.intercity = true;
        line.track = std::move(built.front());
        for (const auto& st : spec.stations) {
            const glm::vec2 want = shytown::toWorld(st.second, m_world.origin());
            float best = 1e9f;
            Station station;
            station.name = st.first;
            for (const RouteSample& s : line.track.samples)
                if (glm::distance(s.p, want) < best) {
                    best = glm::distance(s.p, want);
                    station.at = s.p;
                    station.s = s.s;
                }
            line.stations.push_back(station);
        }
        m_rail.push_back(std::move(line));
    }

    const float pitch = m_world.pitch();
    for (const ElLine& el : shytown::elLines()) {
        RouteSpec rs;
        rs.name = el.name;
        rs.shortName = "CTA";
        rs.kind = RouteKind::Rail;
        rs.lanesEachWay = 1;
        rs.designSpeedKmh = 25.0f; // the El turns street corners
        rs.map = el.path;
        std::vector<Route> built;
        buildRoute(rs, built);
        if (built.empty())
            continue;
        RailLine line;
        line.name = el.name;
        line.operatorName = "Shy Town Transit Authority";
        line.intercity = false;
        line.track = std::move(built.front());
        // Up on the El's steel, except the Crimson and Blue Lines, which go
        // under the downtown streets in their subways.
        const std::string n = el.name;
        const bool subwayLine = n.rfind("Crimson", 0) == 0 || n.rfind("Blue", 0) == 0;
        for (RouteSample& s : line.track.samples) {
            const District* d = m_world.districtAt(s.p);
            const bool subway = subwayLine && d && d->kind == DistrictKind::Downtown;
            s.form = subway ? RouteForm::Tunnel : RouteForm::Elevated;
            s.height = subway ? -12.0f : 7.5f;
        }
        // A station every six blocks or so, named for the cross street.
        float last = -1e9f;
        for (size_t i = 0; i < line.track.samples.size(); ++i) {
            const RouteSample& s = line.track.samples[i];
            const bool end = i == 0 || i + 1 == line.track.samples.size();
            if (!end && s.s - last < pitch * 6.0f)
                continue;
            if (end && i > 0 && s.s - last < pitch * 2.5f)
                continue;
            Station station;
            station.at = s.p;
            station.s = s.s;
            station.subway = s.form == RouteForm::Tunnel;
            const glm::vec2 g = (s.p - m_world.origin()) / pitch;
            station.name = std::abs(s.dir.x) > std::abs(s.dir.y) ? services::streetAlongZ(int(std::lround(g.x)))
                                                                  : services::streetAlongX(int(std::lround(g.y)));
            line.stations.push_back(station);
            last = s.s;
        }
        m_rail.push_back(std::move(line));
    }
}

void RoadNetwork::computeDecks(Route& route) const
{
    // First drivable pass: viaducts and bridges keep the planned height;
    // everything else rides just above the ground across its whole width
    // (or higher where the plan builds it up on an embankment). Trenches
    // and tunnels are dug in a later pass.
    std::vector<RouteSample>& out = route.samples;
    const size_t n = out.size();
    const float hw = route.halfWidth;
    std::vector<float> floorH(n);
    std::vector<uint8_t> flat(n);
    for (size_t i = 0; i < n; ++i) {
        RouteSample& s = out[i];
        const glm::vec2 side{-s.dir.y, s.dir.x};
        float hi = -1e9f, lo = 1e9f;
        // Across the road here and halfway to the next sample.
        for (int half = 0; half < 2; ++half) {
            if (half == 1 && i + 1 >= n)
                break;
            const glm::vec2 c = half == 0 ? s.p : (s.p + out[i + 1].p) * 0.5f;
            for (int k = -4; k <= 4; ++k) {
                const float g = groundAt(m_world, c + side * (hw * float(k) / 4.0f));
                hi = std::max(hi, g);
                if (std::abs(k) == 4)
                    lo = std::min(lo, g);
            }
        }
        if (i > 0) // halfway back to the previous one too
            for (int k = -4; k <= 4; ++k)
                hi = std::max(hi, groundAt(m_world, (s.p + out[i - 1].p) * 0.5f + side * (hw * float(k) / 4.0f)));
        const bool flatCity = m_world.districtAt(s.p) != nullptr && std::abs(hi) < 0.6f;
        floorH[i] = std::max(hi, kWaterLevel) + (flatCity ? 0.2f : 0.3f);
        s.groundLo = lo;
        s.street = std::max(hi, 0.0f);
        s.raised = s.form == RouteForm::Bridge || s.form == RouteForm::Elevated;
        s.carved = !s.raised && !flatCity;
        // Viaducts and bridges keep the plan's height; in the flat city the
        // road sits on the street, or down in its trench where the plan sinks
        // it; in the country the ground is cut and filled to the plan's
        // smoothed height (carve()).
        // Not beside the river's walls (the bank is made ground at street level there).
        bool riverside = false;
        for (int k = -1; k <= 1 && !riverside; ++k) {
            const RiverInfo rv = m_world.island().river(s.p + side * ((hw + kTrenchCore) * float(k)));
            riverside = rv.walled && rv.distance < rv.halfWidth + 14.0f;
        }
        const bool trench = flatCity && !s.raised && !riverside && route.spec.cityForm == RouteForm::Trench &&
                            s.height < floorH[i];
        s.deck = s.raised ? std::max(s.height, floorH[i] + 0.3f) : trench ? s.height : flatCity ? floorH[i] : s.height;
        flat[i] = flatCity;
    }
    // No sudden steps where those meet: ease the lower side up.
    for (int pass = 0; pass < 2; ++pass) {
        for (size_t i = 1; i < n; ++i)
            out[i].deck = std::max(out[i].deck, out[i - 1].deck - 0.08f * (out[i].s - out[i - 1].s));
        for (size_t i = n - 1; i-- > 0;)
            out[i].deck = std::max(out[i].deck, out[i + 1].deck - 0.08f * (out[i + 1].s - out[i].s));
    }
    for (size_t i = 0; i < n; ++i) {
        RouteSample& s = out[i];
        if (!s.carved && s.deck - std::max(s.groundLo, kWaterLevel) > 3.0f)
            s.raised = true;
        // (on the centre line: a road along a hillside also sits on a bench
        // cut into the slope above it, as every mountain road does)
        s.cut = s.carved && !flat[i] ? std::max(0.0f, s.ground - s.deck) : 0.0f;
        // Down in the trench: below the street by more than a kerb.
        s.sunk = flat[i] && !s.raised && s.deck < s.street - 0.3f;
        // Easing down into it: cut the ground to meet the pavement.
        if (flat[i] && !s.raised && !s.sunk && s.deck < floorH[i] - 0.05f)
            s.carved = true;
    }
}

float RoadNetwork::carve(glm::vec2 p, float h) const
{
    const auto* c = cell(m_world.blockX(p.x), m_world.blockZ(p.y));
    if (!c)
        return h;
    // The nearest point of each route near p.
    struct Near {
        float d = 1e9f, t = 0.0f;
        size_t k = 0;
    };
    std::vector<std::pair<uint16_t, Near>> nearOf;
    nearOf.reserve(8);
    for (const SegRef& sr : *c) {
        const Route& r = m_routes[sr.route];
        float t;
        const float d = segmentDistance(p, r.samples[sr.k].p, r.samples[sr.k + 1].p, &t) - r.halfWidth;
        auto it = std::find_if(nearOf.begin(), nearOf.end(), [&](const auto& e) { return e.first == sr.route; });
        if (it == nearOf.end()) {
            nearOf.push_back({sr.route, Near{}});
            it = nearOf.end() - 1;
        }
        if (d < it->second.d)
            it->second = {d, t, sr.k};
    }
    const float core = 10.0f; // past the pavement's edge by more than a height-grid cell
    float result = h, bestD = 1e9f, lowestCore = 1e9f;
    for (const auto& [ir, n] : nearOf) {
        if (n.d >= kCorridorPad)
            continue;
        const Route& r = m_routes[ir];
        const RouteSample& s0 = r.samples[n.k];
        const RouteSample& s1 = r.samples[n.k + 1];
        const RouteSample& ns = n.t < 0.5f ? s0 : s1;
        const float deck = glm::mix(s0.deck, s1.deck, n.t);
        if (ns.sunk) {
            // A city trench: dug out to the walls and a cell past them (so the
            // 8 m height grid never rises through the pavement), then a ring
            // just under the street level, hidden by the caps beside the walls
            // (RoadMeshes); past that the ground is left alone.
            float v = h;
            if (n.d <= kTrenchCore) {
                v = deck - 0.25f;
                lowestCore = std::min(lowestCore, v);
            } else if (n.d <= kTrenchCore + 9.0f) {
                v = std::min(h, std::min(ns.street, 0.0f) - 0.3f);
            }
            if (n.d < bestD) {
                bestD = n.d;
                result = v;
            }
            continue;
        }
        if (!ns.carved && !ns.raised)
            continue; // the flat city: the street is the ground
        // Cut and fill to just under the pavement; under a viaduct only clear the hills.
        // (0.4 m under: on a steep bend the 8 m height grid's triangles must
        // not poke up through the pavement between its points)
        const float target = ns.carved ? deck - 0.4f : std::min(h, deck - 3.0f);
        float v;
        if (n.d <= core) {
            v = target;
            lowestCore = std::min(lowestCore, target);
        } else if (!m_world.kaskaw() && ns.carved) {
            // (The other states.) Cut banks and embankments at the slopes earth stands at, out from
            // the pavement until they meet the natural ground: never a wall beside the road.
            const float out = n.d - core;
            v = h > target ? std::min(h, target + out * 0.9f) : std::max(h, target - out * 0.6f);
        } else {
            const float spread = std::clamp(std::abs(h - target) * 1.5f + 2.0f, 2.0f, kCorridorPad - core - 1.0f);
            float w = std::clamp((core + spread - n.d) / spread, 0.0f, 1.0f);
            w = w * w * (3.0f - 2.0f * w);
            v = glm::mix(h, target, w);
        }
        if (n.d < bestD) {
            bestD = n.d;
            result = v;
        }
    }
    // Where two roads meet, the ground goes down to the lower one.
    return std::min(result, lowestCore);
}

void RoadNetwork::buildIndex()
{
    const World& w = m_world;
    m_cellsPerSide = w.blocksPerSide();
    m_cells.assign(size_t(m_cellsPerSide) * size_t(m_cellsPerSide), {});
    for (size_t ir = 0; ir < m_routes.size(); ++ir) {
        const Route& r = m_routes[ir];
        const float pad = r.halfWidth + kCorridorPad;
        for (size_t k = 0; k + 1 < r.samples.size(); ++k) {
            const glm::vec2 a = r.samples[k].p, b = r.samples[k + 1].p;
            const int x0 = w.blockX(std::min(a.x, b.x) - pad), x1 = w.blockX(std::max(a.x, b.x) + pad);
            const int z0 = w.blockZ(std::min(a.y, b.y) - pad), z1 = w.blockZ(std::max(a.y, b.y) + pad);
            for (int bz = std::max(z0, 0); bz <= std::min(z1, m_cellsPerSide - 1); ++bz)
                for (int bx = std::max(x0, 0); bx <= std::min(x1, m_cellsPerSide - 1); ++bx)
                    m_cells[size_t(bz) * size_t(m_cellsPerSide) + size_t(bx)].push_back({uint16_t(ir), uint32_t(k)});
        }
    }
}

const std::vector<RoadNetwork::SegRef>* RoadNetwork::cell(int bx, int bz) const
{
    if (bx < 0 || bz < 0 || bx >= m_cellsPerSide || bz >= m_cellsPerSide)
        return nullptr;
    const auto& c = m_cells[size_t(bz) * size_t(m_cellsPerSide) + size_t(bx)];
    return c.empty() ? nullptr : &c;
}

bool RoadNetwork::onCorridor(glm::vec2 p, float margin) const
{
    const auto* c = cell(m_world.blockX(p.x), m_world.blockZ(p.y));
    if (!c)
        return false;
    margin = std::min(margin, kCorridorPad);
    for (const SegRef& sr : *c) {
        const Route& r = m_routes[sr.route];
        float t;
        if (segmentDistance(p, r.samples[sr.k].p, r.samples[sr.k + 1].p, &t) < r.halfWidth + margin)
            return true;
    }
    return false;
}

bool RoadNetwork::onAvenue(glm::vec2 p, float margin) const
{
    const auto* c = cell(m_world.blockX(p.x), m_world.blockZ(p.y));
    if (!c)
        return false;
    for (const SegRef& sr : *c) {
        const Route& r = m_routes[sr.route];
        float t;
        if (r.spec.throughBlocks && segmentDistance(p, r.samples[sr.k].p, r.samples[sr.k + 1].p, &t) < r.halfWidth + margin)
            return true;
    }
    return false;
}

bool RoadNetwork::blockOnCorridor(int bx, int bz, float margin) const
{
    const auto* c = cell(bx, bz);
    if (!c)
        return false;
    margin = std::min(margin, kCorridorPad);
    const glm::vec2 lo = m_world.blockMin(bx, bz), hi = lo + glm::vec2(m_world.settings().blockSize);
    for (const SegRef& sr : *c) {
        const Route& r = m_routes[sr.route];
        if (r.spec.throughBlocks)
            continue; // (an avenue keeps the block's buildings either side of it)
        const glm::vec2 a = r.samples[sr.k].p, b = r.samples[sr.k + 1].p;
        // Distance from the segment to the rectangle: check a few points along it.
        for (int i = 0; i <= 4; ++i) {
            const glm::vec2 q = glm::mix(a, b, float(i) / 4.0f);
            const glm::vec2 d = glm::max(glm::max(lo - q, q - hi), glm::vec2(0.0f));
            if (glm::length(d) < r.halfWidth + margin)
                return true;
        }
    }
    return false;
}

void RoadNetwork::segmentsStartingIn(int bx, int bz, std::vector<SegRef>& out) const
{
    const auto* c = cell(bx, bz);
    if (!c)
        return;
    for (const SegRef& sr : *c) {
        const glm::vec2 p = m_routes[sr.route].samples[sr.k].p;
        if (m_world.blockX(p.x) == bx && m_world.blockZ(p.y) == bz)
            out.push_back(sr);
    }
}

const Route* RoadNetwork::find(const std::string& name) const
{
    for (const Route& r : m_routes)
        if (r.spec.name == name)
            return &r;
    return nullptr;
}

namespace {
// Does the way come back within `gap` metres of itself, or of the road
// already laid before it (`before`)? Then its pavements (and the ground cut
// and banked for them) would run into each other: a loop round onto itself,
// or a switchback's lines squeezed together. Only points at least 150 m
// apart along the road count.
bool tooClose(const std::vector<glm::vec2>& before, const std::vector<glm::vec2>& way, float gap)
{
    std::vector<glm::vec2> all;
    const size_t tail = std::min<size_t>(before.size(), 200);
    all.insert(all.end(), before.end() - long(tail), before.end());
    all.insert(all.end(), way.begin(), way.end());
    // Resample every 8 m.
    std::vector<glm::vec2> pts;
    std::vector<float> s;
    float run = 0.0f;
    for (size_t i = 0; i + 1 < all.size(); ++i) {
        const float len = glm::distance(all[i], all[i + 1]);
        for (float t = 0.0f; t < len; t += 8.0f) {
            pts.push_back(glm::mix(all[i], all[i + 1], t / std::max(len, 0.01f)));
            s.push_back(run + t);
        }
        run += len;
    }
    const size_t firstNew = pts.size() > 0 ? size_t(std::max<long>(0, long(pts.size()) - long(way.size()) * 4)) : 0;
    for (size_t i = 0; i < pts.size(); ++i)
        for (size_t k = i + 1; k < pts.size(); ++k) {
            if (s[k] - s[i] < 150.0f)
                continue;
            if (k < firstNew)
                continue; // both in the road already laid
            if (glm::distance(pts[i], pts[k]) < gap) {
                if (std::getenv("REDLINE_ROUTER_DEBUG"))
                    std::printf("      too close: (%.0f, %.0f) s %.0f and (%.0f, %.0f) s %.0f, %.0f m apart\n", pts[i].x, pts[i].y, s[i],
                                pts[k].x, pts[k].y, s[k], glm::distance(pts[i], pts[k]));
                return true;
            }
        }
    return false;
}
} // namespace

std::vector<glm::vec2> RoadNetwork::followLand(const std::vector<glm::vec2>& pts, Route& route) const
{
    const Island& island = m_world.island();
    const float grade = route.maxGrade;
    // Would the straight leg from a to b slice into the land? Its profile as
    // buildRoute will lay it (the ground smoothed over ~30 m, held to the
    // grade), against the ground across the road's width.
    auto slices = [&](glm::vec2 a, glm::vec2 b) {
        const float len = glm::distance(a, b);
        const int n = std::max(2, int(std::ceil(len / kStep)) + 1);
        const glm::vec2 dir = (b - a) / std::max(len, 0.01f), side(-dir.y, dir.x);
        const size_t count = size_t(n);
        std::vector<float> gnd(count), hiAcross(count), h(count);
        std::vector<uint8_t> wet(count);
        for (int i = 0; i < n; ++i) {
            const glm::vec2 p = glm::mix(a, b, float(i) / float(n - 1));
            gnd[size_t(i)] = island.heightAt(p);
            wet[size_t(i)] = gnd[size_t(i)] < kWaterLevel + 0.6f || island.inLake(p);
            hiAcross[size_t(i)] = std::max({gnd[size_t(i)], island.heightAt(p + side * route.halfWidth),
                                            island.heightAt(p - side * route.halfWidth)});
        }
        for (int i = 0; i < n; ++i) {
            float sum = 0.0f;
            int count = 0;
            for (int k = -2; k <= 2; ++k)
                if (i + k >= 0 && i + k < n) {
                    sum += std::max(gnd[size_t(i + k)], 0.0f);
                    ++count;
                }
            h[size_t(i)] = sum / float(count);
        }
        const float step = len / float(n - 1) * grade;
        for (int pass = 0; pass < 2; ++pass) {
            for (int i = 1; i < n; ++i)
                h[size_t(i)] = std::clamp(h[size_t(i)], h[size_t(i - 1)] - step, h[size_t(i - 1)] + step);
            for (int i = n - 2; i >= 0; --i)
                h[size_t(i)] = std::clamp(h[size_t(i)], h[size_t(i + 1)] - step, h[size_t(i + 1)] + step);
        }
        for (int i = 0; i < n; ++i) {
            if (wet[size_t(i)])
                continue;
            if (hiAcross[size_t(i)] - h[size_t(i)] > 4.0f || h[size_t(i)] - gnd[size_t(i)] > 14.0f)
                return true;
        }
        return false;
    };

    LandRouteRules rules;
    rules.maxGrade = grade * 0.92f; // leave the smoothing a little room
    rules.cell = route.spec.kind == RouteKind::Rail ? 24.0f : 16.0f;
    // Trains and the faster highways turn gently (22.5 degrees a step at most);
    // a mountain pass road may take hairpins.
    rules.maxTurnSteps = route.spec.kind == RouteKind::Rail || route.spec.designSpeedKmh > 55.0f ? 2 : 3;
    rules.maxCut = route.spec.kind == RouteKind::Rail ? 8.0f : 4.0f;  // a railway takes a cutting or a tunnel
    rules.maxFill = route.spec.kind == RouteKind::Rail ? 20.0f : 9.0f;
    rules.tunnelCost = route.spec.kind == RouteKind::Rail ? 5.0f : 0.0f; // roads climb over by switchbacks
    if (!m_world.kaskaw() && route.spec.kind == RouteKind::Highway) {
        // The other states' highways: through a ridge in a short tunnel where climbing over it
        // would take a long way round, and a search that gives up quickly where there's no way.
        rules.tunnelCost = 8.0f;
        rules.maxExpanded = 600000;
    }
    rules.minBend = route.spec.kind == RouteKind::Highway && route.spec.designSpeedKmh <= 55.0f ? 18.0f : 36.0f;
    // Switchback lines far enough apart that the ground between them can
    // fall from one to the other on the 8 m height grid (no step, no wall).
    rules.lineGap = route.halfWidth * 2.0f + 28.0f;
    rules.turnCost = 4.0f * std::max(1.0f, route.spec.designSpeedKmh / 40.0f) * std::max(1.0f, route.spec.designSpeedKmh / 40.0f);
    rules.hairpinCost = route.spec.kind == RouteKind::Highway && route.spec.designSpeedKmh <= 55.0f ? 160.0f : 0.0f;
    rules.blocked = [&](glm::vec2 p) {
        // Not along the top of a sea cliff (the rock face and its lip).
        if (island.mainlandDistance(p) < 80.0f && island.cliffHeight(p) > 2.0f)
            return true;
        // Not through a mountain lake (with room for its shore).
        for (const Island::Tarn& t : island.tarns())
            if (glm::distance(p, t.centre) < t.radius + 25.0f)
                return true;
        return false;
    };

    // Leg by leg. Where no way is found between two of the plan's points
    // (one of them sits on a steep mountainside, or on a peak since the land
    // grew), the point is let go and the way is sought on to the next one,
    // up to about 7 km at a time.
    const bool debug = std::getenv("REDLINE_ROUTER_DEBUG") != nullptr;
    std::vector<glm::vec2> out{pts.front()};
    size_t i = 0;
    while (i + 1 < pts.size()) {
        const glm::vec2 a = pts[i];
        if (!slices(a, pts[i + 1])) {
            out.push_back(pts[i + 1]);
            ++i;
            continue;
        }
        // A run of legs that all cut into the land is found in one go, from
        // its first point to its last (its points in between let go), so the
        // way never has to double back to pass through one of them; failing
        // that, shorter runs, then on past its end.
        // (Only the coast road's points, worked out from the shore, may be
        // let go so; a planned route's points are its towns and stations.)
        size_t runEnd = i + 1;
        if (route.spec.map.empty() && route.spec.isles.empty()) {
            float along = glm::distance(pts[i], pts[i + 1]);
            while (runEnd + 1 < pts.size() && along + glm::distance(pts[runEnd], pts[runEnd + 1]) <= 7000.0f &&
                   slices(pts[runEnd], pts[runEnd + 1])) {
                along += glm::distance(pts[runEnd], pts[runEnd + 1]);
                ++runEnd;
            }
        }
        std::vector<size_t> tries;
        for (size_t j = runEnd; j > i; --j)
            tries.push_back(j);
        for (size_t j = runEnd + 1; j < pts.size(); ++j)
            tries.push_back(j);
        bool found = false;
        // (A way that comes too close to itself, kept in case nothing better turns up.)
        std::vector<glm::vec2> closeWay;
        size_t closeTo = 0;
        for (size_t j : tries) {
            const glm::vec2 b = pts[j];
            float along = 0.0f;
            for (size_t k = i; k < j; ++k)
                along += glm::distance(pts[k], pts[k + 1]);
            if (j > i + 1 && along > 7000.0f)
                break;
            // Look beside the straight line, and as far out as the plan's own way went.
            float off = 0.0f;
            for (size_t k = i + 1; k < j; ++k) {
                float t;
                off = std::max(off, segmentDistance(pts[k], a, b, &t));
            }
            rules.margin = std::clamp(std::max(glm::distance(a, b) * 0.5f, off + 500.0f), 500.0f, 2400.0f);
            // Carry on the way the road came in (no kink at the plan's point).
            glm::vec2 heading(0.0f);
            if (out.size() >= 2 && glm::distance(out[out.size() - 1], out[out.size() - 2]) > 0.01f)
                heading = glm::normalize(out[out.size() - 1] - out[out.size() - 2]);
            // ...and arrive going the way the plan goes on from there.
            // (Only where the plan goes straight on from b; where the next leg
            // is found over the land too, that one sets off the way this ends.)
            glm::vec2 arrive(0.0f);
            if (j + 1 < pts.size() && !slices(b, pts[j + 1]))
                arrive = glm::normalize(pts[j + 1] - b);
            const auto t0 = std::chrono::steady_clock::now();
            std::vector<glm::vec2> way = routeOverLand(island, a, b, rules, heading, arrive);
            // Switchbacks too close together: again with the hairpins wider apart.
            LandRouteRules wider = rules;
            for (int again = 0; again < 3 && !way.empty() && wider.hairpinCost > 0.0f &&
                                tooClose(out, way, route.halfWidth * 2.0f + 23.0f);
                 ++again) {
                wider.hairpinMin += 16.0f;
                wider.hairpinMax += 24.0f;
                wider.hairpinCost *= 1.5f;
                way = routeOverLand(island, a, b, wider, heading, arrive);
            }
            if (debug)
                std::printf("    leg %s %zu-%zu: (%.0f,%.0f) h %.0f -> (%.0f,%.0f) h %.0f, %.0f m: %s in %.0f ms\n", route.spec.name.c_str(), i, j,
                            a.x, a.y, island.heightAt(a), b.x, b.y, island.heightAt(b), glm::distance(a, b),
                            way.empty() ? "NO WAY" : "found",
                            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            // A way that crosses itself (round a loop to come at the point
            // from the right side) is no way: let the point go instead.
            if (!way.empty() && tooClose(out, way, route.halfWidth * 2.0f + 23.0f)) {
                if (debug)
                    std::printf("      (comes too close to itself: letting the point go)\n");
                if (closeWay.empty()) {
                    closeWay = way;
                    closeTo = j;
                }
                way.clear();
            }
            if (way.empty())
                continue;
            if (debug) {
                size_t top = 0;
                for (size_t k = 0; k < way.size(); ++k)
                    if (island.heightAt(way[k]) > island.heightAt(way[top]))
                        top = k;
                const glm::vec2 m = shytown::toMap(way[top], m_world.origin());
                std::printf("      highest point (%.0f, %.0f) h %.0f = map (%.1f, %.1f); %zu points\n", way[top].x, way[top].y,
                            island.heightAt(way[top]), m.x, m.y, way.size());
            }
            ++route.legsRouted;
            // Round the grid's corners off, then keep a point every few metres
            // of bend (the curves between them come out as the land allows).
            way = simplifyPath(way, 0.4f);
            out.insert(out.end(), way.begin() + 1, way.end());
            i = j;
            found = true;
            break;
        }
        if (!found && !closeWay.empty()) {
            ++route.legsRouted;
            ++route.legsCramped;
            closeWay = simplifyPath(closeWay, 0.4f);
            out.insert(out.end(), closeWay.begin() + 1, closeWay.end());
            i = closeTo;
            found = true;
        }
        if (!found) {
            ++route.legsUnrouted;
            out.push_back(pts[i + 1]);
            ++i;
        }
    }
    return out;
}

void RoadNetwork::buildRoute(const RouteSpec& spec, std::vector<Route>& into)
{
    Route route;
    route.spec = spec;
    route.minRadius = minRadiusFor(spec.designSpeedKmh);
    route.maxGrade = maxGradeFor(spec);
    route.halfWidth = halfWidthFor(spec);

    // Control points in world metres.
    std::vector<glm::vec2> pts;
    if (spec.map.empty() && spec.shortName == "Route 1")
        pts = coastLine(m_world);
    for (const glm::vec2& m : spec.map)
        pts.push_back(shytown::toWorld(m, m_world.origin()));
    for (const glm::vec2& q : spec.isles)
        pts.push_back(shytown::growState(q));
    pts.insert(pts.end(), spec.metres.begin(), spec.metres.end());
    if (pts.size() < 2)
        return;
    // Out in the hills a two-lane highway or the railroad takes the land as
    // it lies: wherever the straight line between two of the plan's points
    // would slice into a hillside, the road finds its way along the valleys,
    // over the saddles and up the slopes by switchbacks instead.
    if (spec.kind == RouteKind::Highway || (spec.kind == RouteKind::Rail && spec.designSpeedKmh >= 60.0f))
        pts = followLand(pts, route);

    // Straights joined by circular curves: at each corner the curve is as wide
    // as the design speed wants, or as wide as half of each straight allows.
    struct Piece { glm::vec2 a, b; bool arc; glm::vec2 centre; float radius, a0, sweep; };
    std::vector<Piece> pieces;
    glm::vec2 cursor = pts.front();
    for (size_t i = 1; i + 1 < pts.size(); ++i) {
        const glm::vec2 inDir = glm::normalize(pts[i] - pts[i - 1]);
        const glm::vec2 outDir = glm::normalize(pts[i + 1] - pts[i]);
        const float turn = std::acos(std::clamp(glm::dot(inDir, outDir), -1.0f, 1.0f));
        if (turn < glm::radians(0.5f))
            continue;
        const float lenIn = glm::length(pts[i] - pts[i - 1]) * (i == 1 ? 1.0f : 0.5f);
        const float lenOut = glm::length(pts[i + 1] - pts[i]) * (i + 2 == pts.size() ? 1.0f : 0.5f);
        const float tanHalf = std::tan(turn * 0.5f);
        float tangent = std::min({route.minRadius * 1.25f * tanHalf, lenIn * 0.98f, lenOut * 0.98f});
        tangent = std::min(tangent, glm::length(pts[i] - cursor) * 0.98f);
        const float radius = tangent / tanHalf;
        const glm::vec2 start = pts[i] - inDir * tangent, end = pts[i] + outDir * tangent;
        const float side = inDir.x * outDir.y - inDir.y * outDir.x; // > 0: turning toward +90 degrees
        const glm::vec2 normal = side > 0.0f ? glm::vec2(-inDir.y, inDir.x) : glm::vec2(inDir.y, -inDir.x);
        const glm::vec2 centre = start + normal * radius;
        const glm::vec2 r0 = start - centre;
        pieces.push_back({cursor, start, false, {}, 0, 0, 0});
        pieces.push_back({start, end, true, centre, radius, std::atan2(r0.y, r0.x), side > 0.0f ? turn : -turn});
        cursor = end;
    }
    pieces.push_back({cursor, pts.back(), false, {}, 0, 0, 0});

    // Sample every few metres.
    std::vector<RouteSample>& out = route.samples;
    auto add = [&](glm::vec2 p, glm::vec2 dir, float curvature) {
        RouteSample s;
        s.p = p;
        s.dir = dir;
        s.curvature = curvature;
        s.s = out.empty() ? 0.0f : out.back().s + glm::length(p - out.back().p);
        if (!out.empty() && s.s - out.back().s < 0.05f)
            return;
        out.push_back(s);
    };
    for (const Piece& pc : pieces) {
        if (!pc.arc) {
            const float len = glm::length(pc.b - pc.a);
            if (len < 0.01f)
                continue;
            const glm::vec2 dir = (pc.b - pc.a) / len;
            const int n = std::max(1, int(std::ceil(len / kStep)));
            for (int k = out.empty() ? 0 : 1; k <= n; ++k)
                add(pc.a + dir * (len * float(k) / float(n)), dir, 0.0f);
        } else {
            const float arcLen = std::abs(pc.sweep) * pc.radius;
            const int n = std::max(2, int(std::ceil(arcLen / kStep)));
            for (int k = 1; k <= n; ++k) {
                const float a = pc.a0 + pc.sweep * float(k) / float(n);
                const glm::vec2 radial(std::cos(a), std::sin(a));
                const glm::vec2 tangent = pc.sweep > 0.0f ? glm::vec2(-radial.y, radial.x) : glm::vec2(radial.y, -radial.x);
                add(pc.centre + radial * pc.radius, tangent, 1.0f / pc.radius);
            }
        }
    }
    if (out.size() < 2)
        return;
    route.length = out.back().s;
    // Curves tighter than the design speed wants (switchbacks, bends the land
    // forced): the speed posted for each, in steps of 5 mph as Kaskaw signs it.
    for (RouteSample& s : out)
        if (s.curvature > 0.0f && 1.0f / s.curvature < route.minRadius * 0.999f) {
            const float mph = speedForRadius(1.0f / s.curvature) / 1.609344f;
            s.advisoryKmh = std::max(10.0f, std::floor(mph / 5.0f) * 5.0f) * 1.609344f;
        }

    // Heights. Ground under the centre line, then what the road wants there:
    // sunk into its trench or up on its viaduct through Shy Town, lifted
    // clear of water, and otherwise riding a smoothed version of the land.
    const Island& island = m_world.island();
    const size_t n = out.size();
    std::vector<float> ground(n), want(n);
    std::vector<uint8_t> city(n), water(n), riverFloor(n, 0);
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2 p = out[i].p;
        ground[i] = island.heightAt(p);
        water[i] = ground[i] < kWaterLevel + 0.6f || island.inLake(p);
        city[i] = m_world.districtAt(p) != nullptr && std::abs(ground[i]) < 0.6f;
        out[i].ground = ground[i];
    }
    // A highway rides the land closely (a smoothing of about 30 m); the
    // expressways smooth it out over 160 m.
    const int window = int((spec.kind == RouteKind::Highway ? 16.0f : 80.0f) / kStep);
    for (size_t i = 0; i < n; ++i) {
        float sum = 0.0f;
        int count = 0;
        for (int k = -window; k <= window; ++k) {
            const long j = long(i) + k;
            if (j < 0 || j >= long(n))
                continue;
            sum += std::max(ground[size_t(j)], 0.0f);
            ++count;
        }
        float h = sum / float(count);
        if (city[i] && !water[i]) {
            if (spec.cityForm == RouteForm::Trench)
                h = kTrenchDepth;
            else if (spec.cityForm == RouteForm::Elevated)
                h = kViaductHeight;
            else
                h = 0.0f;
        }
        if (water[i]) {
            // Clearance over the water: a ship channel at the Narrows, river boats elsewhere.
            // Out over open sea (a long span between keys, 200 m and more
            // from any shore) the bridge humps up for the fishing boats and
            // sailboats to pass under, as the old overseas spans do.
            // Over the shallow sound behind a barrier island a low trestle
            // does: only skiffs and kayaks pass under it.
            const bool open = island.inLake(out[i].p);
            const bool openSea = !open && island.shoreDistance(out[i].p) < -200.0f;
            const int isle = open ? -1 : island.isleAt(out[i].p, 450.0f);
            const bool sound = isle >= 0 && island.isles()[size_t(isle)].kind == IsleKind::Barrier;
            // Between the keys the channels are shallow flats: the bridges
            // ride low, a few metres up, and the road stays down on the keys.
            const bool keys = isle >= 0 && island.isles()[size_t(isle)].kind == IsleKind::Key;
            // Over the city's walled river: a fixed span 6 m up, as the
            // river's fixed bridges stand (tour boats and barges pass under;
            // the street bridges lift for anything taller).
            const RiverInfo rv = island.river(out[i].p);
            const bool cityRiver = rv.walled && rv.distance < rv.halfWidth + 4.0f;
            riverFloor[i] = cityRiver;
            h = std::max(h, kWaterLevel + (open ? 42.0f : openSea ? 20.0f : sound ? 6.0f : keys ? 4.0f : cityRiver ? 6.0f : 10.0f));
        }
        want[i] = h;
    }
    // Keep within the grade: a forward and a backward pass that each only
    // let the height change by maxGrade per metre.
    std::vector<float> h = want;
    for (int pass = 0; pass < 2; ++pass) {
        for (size_t i = 1; i < n; ++i) {
            const float ds = out[i].s - out[i - 1].s, g = route.maxGrade * ds;
            h[i] = std::clamp(h[i], h[i - 1] - g, h[i - 1] + g);
        }
        for (size_t i = n - 1; i-- > 0;) {
            const float ds = out[i + 1].s - out[i].s, g = route.maxGrade * ds;
            h[i] = std::clamp(h[i], h[i + 1] - g, h[i + 1] + g);
        }
    }
    // The clearance over the river is a floor the grade may not pull down (a
    // trench either side of a narrow river would otherwise drag the bridge
    // down to the water): where it was, the approaches climb to meet it.
    // (Only over the city's walled river, where boats must pass; elsewhere a
    // short low crossing of a creek or a channel is fine as the grade leaves it.)
    std::vector<float> floor(n, -1e9f);
    for (size_t i = 0; i < n; ++i)
        if (riverFloor[i])
            floor[i] = want[i];
    for (size_t i = 1; i < n; ++i)
        floor[i] = std::max(floor[i], floor[i - 1] - route.maxGrade * (out[i].s - out[i - 1].s));
    for (size_t i = n - 1; i-- > 0;)
        floor[i] = std::max(floor[i], floor[i + 1] - route.maxGrade * (out[i + 1].s - out[i].s));
    for (size_t i = 0; i < n; ++i)
        h[i] = std::max(h[i], floor[i]);
    for (size_t i = 0; i < n; ++i) {
        RouteSample& s = out[i];
        s.height = h[i];
        const float rise = h[i] - ground[i];
        if (water[i])
            s.form = RouteForm::Bridge;
        else if (rise > 6.0f)
            s.form = RouteForm::Elevated;
        else if (rise < -4.0f && city[i])
            s.form = RouteForm::Trench;
        else if (rise < -24.0f)
            s.form = RouteForm::Tunnel;
        else if (rise < -4.0f)
            s.form = RouteForm::Cut;
        else
            s.form = RouteForm::AtGrade;
    }

    route.min = glm::vec2(1e9f);
    route.max = glm::vec2(-1e9f);
    for (const RouteSample& s : out) {
        route.min = glm::min(route.min, s.p - glm::vec2(route.halfWidth));
        route.max = glm::max(route.max, s.p + glm::vec2(route.halfWidth));
    }
    computeDecks(route);
    into.push_back(std::move(route));
}

void RoadNetwork::findInterchanges()
{
    struct Named { const char* name; glm::vec2 map; };
    static const Named kNamed[] = {{"The Tangle", {580, 650}}, {"The Junction", {300, 300}}};
    auto nameFor = [&](glm::vec2 at, const Route& a, const Route& b) {
        for (const Named& nm : kNamed)
            if (glm::distance(at, shytown::toWorld(nm.map, m_world.origin())) < 400.0f)
                return std::string(nm.name);
        return a.spec.name + " / " + b.spec.name;
    };
    auto limited = [](const Route& r) { return r.spec.kind != RouteKind::Highway; };
    auto nearSystem = [&](glm::vec2 at, float within) {
        for (const Interchange& ic : m_interchanges)
            if (glm::distance(ic.at, at) < within)
                return true;
        return false;
    };

    // System interchanges: where one route ends on another, or two cross.
    for (int ia = 0; ia < int(m_routes.size()); ++ia)
        for (int ib = 0; ib < int(m_routes.size()); ++ib) {
            if (ia == ib)
                continue;
            const Route& a = m_routes[size_t(ia)];
            const Route& b = m_routes[size_t(ib)];
            const bool system = limited(a) && limited(b);
            // a's ends onto b.
            for (int end = 0; end < 2; ++end) {
                const RouteSample& e = end == 0 ? a.samples.front() : a.samples.back();
                const Hit hit = [&] {
                    Hit best;
                    for (size_t k = 0; k + 1 < b.samples.size(); ++k) {
                        float t;
                        const float d = segmentDistance(e.p, b.samples[k].p, b.samples[k + 1].p, &t);
                        if (d < best.distance) {
                            best.distance = d;
                            best.s = glm::mix(b.samples[k].s, b.samples[k + 1].s, t);
                            best.point = glm::mix(b.samples[k].p, b.samples[k + 1].p, t);
                            best.route = ib;
                        }
                    }
                    return best;
                }();
                if (hit.distance < 120.0f && !nearSystem(e.p, 300.0f)) {
                    Interchange ic;
                    ic.at = hit.point;
                    ic.system = system;
                    ic.routeA = ia;
                    ic.routeB = ib;
                    ic.sA = e.s;
                    ic.sB = hit.s;
                    ic.name = system ? nameFor(hit.point, a, b) : a.spec.name + " at " + b.spec.name;
                    m_interchanges.push_back(ic);
                }
            }
            // Crossings (each pair once).
            if (ib < ia)
                continue;
            for (size_t i = 0; i + 1 < a.samples.size(); i += 1) {
                const glm::vec2 p0 = a.samples[i].p, p1 = a.samples[i + 1].p;
                if (std::max(p0.x, p1.x) < b.min.x || std::min(p0.x, p1.x) > b.max.x ||
                    std::max(p0.y, p1.y) < b.min.y || std::min(p0.y, p1.y) > b.max.y)
                    continue;
                for (size_t k = 0; k + 1 < b.samples.size(); ++k) {
                    if (k % 16 == 0) {
                        // Skip 16 samples at a time when this step is nowhere near them.
                        const size_t e = std::min(k + 16, b.samples.size() - 1);
                        glm::vec2 lo(1e9f), hi(-1e9f);
                        for (size_t q = k; q <= e; ++q) {
                            lo = glm::min(lo, b.samples[q].p);
                            hi = glm::max(hi, b.samples[q].p);
                        }
                        if (std::max(p0.x, p1.x) < lo.x || std::min(p0.x, p1.x) > hi.x ||
                            std::max(p0.y, p1.y) < lo.y || std::min(p0.y, p1.y) > hi.y) {
                            k = e - 1;
                            continue;
                        }
                    }
                    glm::vec2 at;
                    if (!segmentsCross(p0, p1, b.samples[k].p, b.samples[k + 1].p, &at))
                        continue;
                    if (nearSystem(at, 300.0f))
                        continue;
                    Interchange ic;
                    ic.at = at;
                    ic.system = system;
                    ic.routeA = ia;
                    ic.routeB = ib;
                    ic.sA = a.samples[i].s;
                    ic.sB = b.samples[k].s;
                    ic.name = system ? nameFor(at, a, b) : b.spec.name + " at " + a.spec.name;
                    m_interchanges.push_back(ic);
                }
            }
        }

    // Service interchanges onto the street grid: the mile and half-mile
    // arterials in Shy Town (at least 400 m apart),
    // each town the route passes, and county roads every 3 km or so outside.
    const float p = m_world.pitch(), rw = m_world.roadWidth();
    for (int ir = 0; ir < int(m_routes.size()); ++ir) {
        const Route& r = m_routes[size_t(ir)];
        if (!limited(r))
            continue;
        float last = -1e9f;
        for (size_t i = 0; i + 1 < r.samples.size(); ++i) {
            const RouteSample& s0 = r.samples[i];
            const RouteSample& s1 = r.samples[i + 1];
            // Which grid lines does this step cross?
            const glm::vec2 g0 = (s0.p - m_world.origin() - glm::vec2(rw * 0.5f)) / p;
            const glm::vec2 g1 = (s1.p - m_world.origin() - glm::vec2(rw * 0.5f)) / p;
            for (int axis = 0; axis < 2; ++axis) {
                const int l0 = int(std::floor(g0[axis])), l1 = int(std::floor(g1[axis]));
                if (l0 == l1)
                    continue;
                const int line = std::max(l0, l1);
                const glm::vec2 at = glm::mix(s0.p, s1.p, 0.5f);
                const bool inCity = m_world.districtAt(at) != nullptr;
                const int along = axis == 0 ? m_world.blockZ(at.y) : m_world.blockX(at.x);
                // axis 0: crossing a line of constant X (a street running along Z).
                const StreetClass c = axis == 0 ? classZ(line, along) : classX(along, line);
                const bool wanted = inCity ? (c == StreetClass::Mile || c == StreetClass::HalfMile)
                                           : (c == StreetClass::County || c == StreetClass::Mile) &&
                                                 (m_world.settlementAt(at) != nullptr || s0.s - last > 3000.0f);
                // Chicago's expressways exit about every half mile in the city.
                const float spacing = inCity ? 400.0f : 1500.0f;
                if (!wanted || s0.s - last < spacing || nearSystem(at, 500.0f))
                    continue;
                if (s0.form == RouteForm::Bridge || s0.form == RouteForm::Tunnel)
                    continue;
                Interchange ic;
                ic.at = at;
                ic.system = false;
                ic.routeA = ir;
                ic.sA = s0.s;
                ic.streetAxis = axis;
                ic.streetAt = (axis == 0 ? m_world.origin().x : m_world.origin().y) + float(line) * p + rw * 0.5f;
                ic.name = r.spec.shortName + " exit " + std::to_string(int(s0.s / 1609.344f) + 1);
                m_interchanges.push_back(ic);
                last = s0.s;
            }
        }
    }
}

StreetClass RoadNetwork::lineClass(int line, bool lineAlongX, int along) const
{
    const RoadKind kind = lineAlongX ? m_world.roadX(along, line) : m_world.roadZ(line, along);
    if (kind == RoadKind::None)
        return StreetClass::None;
    if (kind == RoadKind::Country)
        return StreetClass::County;
    // A point in the middle of the strip, to ask which district or town it's in.
    const glm::vec2 mid = lineAlongX ? glm::vec2(m_world.origin().x + (float(along) + 0.5f) * m_world.pitch() + m_world.roadWidth() * 0.5f,
                                                 m_world.origin().y + float(line) * m_world.pitch() + m_world.roadWidth() * 0.5f)
                                     : glm::vec2(m_world.origin().x + float(line) * m_world.pitch() + m_world.roadWidth() * 0.5f,
                                                 m_world.origin().y + (float(along) + 0.5f) * m_world.pitch() + m_world.roadWidth() * 0.5f);
    auto byOffset = [](int k) {
        k = std::abs(k);
        return k % 8 == 0 ? StreetClass::Mile : k % 4 == 0 ? StreetClass::HalfMile : StreetClass::Side;
    };
    if (const springfield::Map* town = m_world.springfield()) {
        const int k = std::abs(line - springfield::kSquareLine);
        if ((lineAlongX ? town->streetX(along, line) : town->streetZ(line, along)) == 1)
            return StreetClass::Mile;
        // The city's arterials: Commercial, Division, Grand, Sunshine, Battlefield, Republic; National, Campbell and the rest.
        static const int alongX[] = {-23, -20, -17, 0, 12, 14, 29, 31, 54, 55, 77, 79}, alongZ[] = {-43, -35, -14, -2, 0, 13, 15, 18, 42};
        const int l = line - springfield::kSquareLine;
        const bool main = lineAlongX ? std::find(std::begin(alongX), std::end(alongX), l) != std::end(alongX)
                                     : std::find(std::begin(alongZ), std::end(alongZ), l) != std::end(alongZ);
        return main ? StreetClass::HalfMile : k <= 2 ? StreetClass::HalfMile : StreetClass::Side;
    }
    if (m_world.districtAt(mid) != nullptr)
        return byOffset(line - (lineAlongX ? kZeroLineZ : kZeroLineX));
    if (const Settlement* town = m_world.settlementAt(mid)) {
        // A town's main streets cross at its centre.
        const int centreLine = lineAlongX ? int(std::lround((town->centre.y - m_world.origin().y) / m_world.pitch()))
                                          : int(std::lround((town->centre.x - m_world.origin().x) / m_world.pitch()));
        const int k = line - centreLine;
        return k == 0 ? StreetClass::Mile : k % 4 == 0 ? StreetClass::HalfMile : StreetClass::Side;
    }
    // Shy Town's grid runs on past its districts into the suburbs.
    return byOffset(line - (lineAlongX ? kZeroLineZ : kZeroLineX));
}

StreetClass RoadNetwork::classX(int bx, int lineZ) const { return lineClass(lineZ, true, bx); }
StreetClass RoadNetwork::classZ(int lineX, int bz) const { return lineClass(lineX, false, bz); }

bool RoadNetwork::alley(int bx, int bz, bool* alongX) const
{
    if (m_world.blockKind(bx, bz) != BlockKind::Urban)
        return false;
    const glm::vec2 c = m_world.blockMin(bx, bz) + glm::vec2(m_world.settings().blockSize * 0.5f);
    Random rng(hashOf(m_world.settings().seed, 0xA11E7, legacyBlock(bx), legacyBlock(bz)));
    uint64_t areaHash = 0;
    float share = 0.0f;
    if (const District* d = m_world.districtAt(c)) {
        // About 9 in 10 of Chicago's residential blocks have an alley; the
        // Loop has service alleys behind some towers; the yards have none.
        switch (d->kind) {
        case DistrictKind::Downtown: share = 0.45f; break;
        case DistrictKind::Industrial: share = 0.0f; break;
        default: share = 0.9f; break;
        }
        for (const char* q = d->id; *q; ++q)
            areaHash = areaHash * 131u + uint64_t(*q);
    } else if (const Settlement* town = m_world.settlementAt(c)) {
        share = m_world.density(c) > 0.3f ? 0.7f : 0.35f;
        for (char q : town->name)
            areaHash = areaHash * 131u + uint64_t(q);
    } else {
        share = 0.6f; // Shy Town's grid running on into the suburbs
        areaHash = 7;
    }
    if (!rng.chance(share))
        return false;
    if (alongX) {
        // One direction per neighbourhood, so the alleys line up block to block.
        *alongX = (hashOf(m_world.settings().seed, areaHash) & 1u) != 0;
    }
    return true;
}

RoadNetwork::Edge RoadNetwork::nearestEdge(glm::vec2 p, int exclude) const
{
    Edge best;
    const auto* c = cell(m_world.blockX(p.x), m_world.blockZ(p.y));
    if (!c)
        return best;
    for (const SegRef& sr : *c) {
        if (int(sr.route) == exclude)
            continue;
        const Route& r = m_routes[sr.route];
        float t;
        const float d = segmentDistance(p, r.samples[sr.k].p, r.samples[sr.k + 1].p, &t) - r.halfWidth;
        if (d < best.distance) {
            best.distance = d;
            best.route = sr.route;
            const RouteSample& s0 = r.samples[sr.k];
            const RouteSample& s1 = r.samples[sr.k + 1];
            best.deck = glm::mix(s0.deck, s1.deck, t);
            best.street = glm::mix(s0.street, s1.street, t);
            best.sunk = t < 0.5f ? s0.sunk : s1.sunk;
            best.dir = s0.dir;
        }
    }
    return best;
}

bool RoadNetwork::inStreetStrip(glm::vec2 p, bool* alongXOut, bool* alongZOut) const
{
    const float pitch = m_world.pitch(), rw = m_world.roadWidth();
    const glm::vec2 g = (p - m_world.origin()) / pitch;
    const int bx = int(std::floor(g.x)), bz = int(std::floor(g.y));
    const glm::vec2 local = (g - glm::vec2(float(bx), float(bz))) * pitch;
    const bool alongX = local.y < rw, alongZ = local.x < rw;
    if (alongXOut)
        *alongXOut = alongX;
    if (alongZOut)
        *alongZOut = alongZ;
    if (alongX && alongZ)
        return m_world.intersectionKind(bx, bz) != RoadKind::None;
    if (alongX)
        return m_world.roadX(bx, bz) != RoadKind::None;
    if (alongZ)
        return m_world.roadZ(bx, bz) != RoadKind::None;
    return false;
}

bool RoadNetwork::dryBelowSea(glm::vec2 p) const
{
    // Any trench near enough: the dig, the ring under the caps, and the slope back up.
    // Never the river itself: a trench runs beside the walled river in
    // places, and the river's channel keeps its water.
    const auto* c = cell(m_world.blockX(p.x), m_world.blockZ(p.y));
    if (!c)
        return false;
    bool near = false;
    for (const SegRef& sr : *c) {
        const Route& r = m_routes[sr.route];
        const RouteSample& s0 = r.samples[sr.k];
        const RouteSample& s1 = r.samples[sr.k + 1];
        if (!s0.sunk && !s1.sunk)
            continue;
        float t;
        if (segmentDistance(p, s0.p, s1.p, &t) - r.halfWidth < kTrenchCore + 21.0f) {
            near = true;
            break;
        }
    }
    if (!near)
        return false;
    const RiverInfo river = m_world.island().river(p);
    return river.distance > river.halfWidth + 1.0f;
}

bool RoadNetwork::trenchNear(glm::vec2 p, float radius) const
{
    const float r2 = (radius + 60.0f) * (radius + 60.0f);
    for (const glm::vec2& q : m_sunkPoints)
        if (glm::dot(q - p, q - p) < r2)
            return true;
    return false;
}

RoadNetwork::Over RoadNetwork::streetOverTrench(glm::vec2 p) const
{
    bool alongX = false, alongZ = false;
    if (!inStreetStrip(p, &alongX, &alongZ))
        return Over::None;
    {
        // Only city streets (a river bridge's deck stands clear of it anyway).
        const glm::vec2 g = (p - m_world.origin()) / m_world.pitch();
        const int bx = int(std::floor(g.x)), bz = int(std::floor(g.y));
        const RoadKind kind = alongX && alongZ ? m_world.intersectionKind(bx, bz)
                              : alongX       ? m_world.roadX(bx, bz)
                                             : m_world.roadZ(bx, bz);
        if (kind != RoadKind::Street)
            return Over::None;
    }
    const Edge e = nearestEdge(p);
    if (e.route < 0 || e.distance > 0.6f || !e.sunk)
        return Over::None;
    const bool parallel = alongX != alongZ && (alongX ? std::abs(e.dir.x) : std::abs(e.dir.y)) > 0.9f;
    return parallel || e.deck > std::min(e.street, 0.0f) - 5.2f ? Over::Cut : Over::Bridge;
}

void RoadNetwork::buildRamps()
{
    // A diamond at each service interchange where the route runs well above
    // or below the street (a city trench, a viaduct, a deep cut or a high
    // fill): four one-lane ramps running alongside the route's outer edges,
    // leaving it (or joining it) level with its pavement and climbing (or
    // dropping) to the street over the last stretch, at most 9%, so a ramp
    // in a trench is still deep under the side street a block back. Traffic
    // keeps right: on the right of increasing s, exits come before the
    // street and entrances after it; the other carriageway the other way round.
    const float rw = m_world.roadWidth();
    const size_t mainCount = m_routes.size();
    for (const Interchange& ic : m_interchanges) {
        if (ic.system || ic.streetAxis < 0 || ic.routeA < 0 || size_t(ic.routeA) >= mainCount)
            continue;
        const Route main = m_routes[size_t(ic.routeA)]; // copy: m_routes grows below
        if (main.spec.kind == RouteKind::Highway)
            continue;
        auto across = [&](glm::vec2 q) { return ic.streetAxis == 0 ? q.x : q.y; };
        // Where the centre line crosses the street's centre line.
        float sc = ic.sA;
        for (float s = std::max(0.0f, ic.sA - 24.0f); s < std::min(main.length, ic.sA + 24.0f); s += 0.5f) {
            const float v0 = across(main.at(s).p) - ic.streetAt, v1 = across(main.at(s + 0.5f).p) - ic.streetAt;
            if ((v0 <= 0.0f) != (v1 <= 0.0f)) {
                sc = s + 0.25f;
                break;
            }
        }
        const RouteSample mid = main.at(sc);
        const bool city = m_world.districtAt(mid.p) != nullptr;
        const float level = city ? 0.0f : groundAt(m_world, mid.p);
        const float rise = mid.deck - level;
        if (std::abs(rise) < 2.5f)
            continue; // the street meets it about level: a plain junction
        const float run = 60.0f; // alongside at the route's own level first
        for (int side = -1; side <= 1; side += 2)
            for (int before = 0; before < 2; ++before)
            for (int attempt = 0; attempt < 4; ++attempt) {
                // Longer each try, where the route's own slope adds to the ramp's.
                const float climb = std::abs(rise) / 0.09f * std::pow(1.35f, float(attempt));
                const float o = float(side) * (main.halfWidth + kRampHalf);
                const float dirS = before ? -1.0f : 1.0f; // walking away from the street
                auto pointAt = [&](float s) {
                    const RouteSample m = main.at(s);
                    return m.p + glm::vec2(-m.dir.y, m.dir.x) * o;
                };
                // Where the ramp's centre line leaves the street strip.
                float sEdge = sc;
                bool found = false;
                for (float d = 0.0f; d < 80.0f; d += 0.5f) {
                    const float s = sc + dirS * d;
                    if (std::abs(across(pointAt(s)) - ic.streetAt) >= rw * 0.5f - 0.5f) {
                        sEdge = s;
                        found = true;
                        break;
                    }
                }
                const float sFar = sEdge + dirS * (climb + run);
                if (!found || sFar < 16.0f || sFar > main.length - 16.0f)
                    break;
                const bool exit = (side > 0) == (before == 1);
                Route ramp;
                ramp.spec.kind = RouteKind::Ramp;
                ramp.spec.name = main.spec.name + " " + (exit ? "exit" : "entrance") + " ramp at " + ic.name;
                ramp.spec.shortName = main.spec.shortName;
                ramp.spec.lanesEachWay = 1;
                ramp.spec.designSpeedKmh = 50.0f;
                ramp.spec.cityForm = main.spec.cityForm;
                ramp.halfWidth = kRampHalf;
                ramp.maxGrade = 0.09f;
                ramp.minRadius = main.minRadius;
                ramp.parent = ic.routeA;
                // Samples in the route's own direction, so the ramp's sides match it.
                const float s0 = std::min(sEdge, sFar), s1 = std::max(sEdge, sFar);
                const int steps = std::max(2, int(std::ceil((s1 - s0) / kStep)));
                for (int j = 0; j <= steps; ++j) {
                    const float s = glm::mix(s0, s1, float(j) / float(steps));
                    const RouteSample m = main.at(s);
                    RouteSample q;
                    q.p = pointAt(s);
                    q.dir = m.dir;
                    q.s = s - s0;
                    q.curvature = m.curvature;
                    q.ground = groundAt(m_world, q.p);
                    // 0 at the street end, 1 where the climb starts.
                    const float fromStreet = std::abs(s - sEdge);
                    const float u = std::clamp(1.0f - fromStreet / climb, 0.0f, 1.0f);
                    q.deck = glm::mix(level + (city ? 0.02f : 0.25f), m.deck, u); // a steady climb
                    q.height = q.deck;
                    const glm::vec2 sideV{-q.dir.y, q.dir.x};
                    float hi = -1e9f, lo = 1e9f;
                    for (int k = -2; k <= 2; ++k) {
                        const float g = groundAt(m_world, q.p + sideV * (kRampHalf * float(k) / 2.0f));
                        hi = std::max(hi, g);
                        lo = std::min(lo, g);
                    }
                    q.groundLo = lo;
                    q.street = city ? std::max(hi, 0.0f) : hi;
                    q.raised = (m.raised && q.deck > hi + 1.5f) || q.deck - std::max(lo, kWaterLevel) > 3.0f;
                    q.sunk = city && !q.raised && q.deck < q.street - 0.3f;
                    q.carved = !q.raised && !q.sunk;
                    q.form = q.raised ? RouteForm::Elevated : q.sunk ? RouteForm::Trench : RouteForm::AtGrade;
                    ramp.samples.push_back(q);
                }
                // Steeper than a ramp should be (the route itself climbing too): try a longer one.
                float worst = 0.0f;
                for (size_t j = 1; j < ramp.samples.size(); ++j)
                    worst = std::max(worst, std::abs(ramp.samples[j].deck - ramp.samples[j - 1].deck) /
                                                std::max(ramp.samples[j].s - ramp.samples[j - 1].s, 0.5f));
                if (worst > 0.095f)
                    continue;
                ramp.length = ramp.samples.back().s;
                ramp.min = glm::vec2(1e9f);
                ramp.max = glm::vec2(-1e9f);
                for (const RouteSample& q : ramp.samples) {
                    ramp.min = glm::min(ramp.min, q.p - glm::vec2(ramp.halfWidth));
                    ramp.max = glm::max(ramp.max, q.p + glm::vec2(ramp.halfWidth));
                }
                m_routes.push_back(std::move(ramp));
                break;
            }
    }
}

RoadNetwork::Hit RoadNetwork::nearest(glm::vec2 p, float maxDistance) const
{
    Hit best;
    best.distance = maxDistance;
    for (int ir = 0; ir < int(m_routes.size()); ++ir) {
        const Route& r = m_routes[size_t(ir)];
        if (p.x < r.min.x - maxDistance || p.x > r.max.x + maxDistance || p.y < r.min.y - maxDistance ||
            p.y > r.max.y + maxDistance)
            continue;
        for (size_t k = 0; k + 1 < r.samples.size(); ++k) {
            float t;
            const float d = segmentDistance(p, r.samples[k].p, r.samples[k + 1].p, &t);
            if (d < best.distance) {
                best.distance = d;
                best.route = ir;
                best.s = glm::mix(r.samples[k].s, r.samples[k + 1].s, t);
                best.point = glm::mix(r.samples[k].p, r.samples[k + 1].p, t);
            }
        }
    }
    if (best.route < 0)
        best.distance = 1e9f;
    return best;
}

} // namespace sandbox::roads
