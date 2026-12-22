#pragma once

// Finding a way for a road over the land as it lies (R2.5): no cutting into
// the hills. A search over a grid of the island's natural ground in which
// every step keeps within the road's grade and the ground under each step
// stays close to the straight line between its ends, so the road climbs a
// mountainside by switchbacks, keeps to the valleys and over the saddles,
// and only crosses water where a bridge can.
//
// After the approach of Galin, Peytavie, Marechal and Guerin, "Procedural
// Generation of Roads" (Eurographics 2010): a weighted anisotropic shortest
// path whose neighbourhood mask stands in for the road's curvature, here
// with the heading kept in the search state so that a turn is limited per
// step, and hairpins are moves of their own (a half circle onto the line
// beside), entered and left on a straight.

#include <glm/glm.hpp>

#include <functional>
#include <vector>

namespace sandbox {
class Island;
}

namespace sandbox::roads {

struct LandRouteRules {
    float maxGrade = 0.08f;     // steepest slope between two steps
    float cell = 16.0f;         // grid spacing (metres)
    float margin = 900.0f;      // how far beside the straight line the search looks
    float maxCut = 4.0f;        // deepest cut the road may sit in (the ground above the pavement)
    float maxFill = 9.0f;       // highest bank it may ride (the pavement above the ground)
    float bridgeCost = 5.0f;    // a metre over water costs this many on land
    int maxTurnSteps = 3;       // heading steps (8 to 18 degrees each) allowed per step
    float turnCost = 4.0f;      // metres added per heading step turned (straighter for faster roads)
    float minBend = 18.0f;      // tightest bend (metres of radius) outside a hairpin
    float greed = 1.25f;        // weight on the distance still to go (above 1: faster, a little less short)
    // Where the ground rises more than maxCut over a step: a tunnel at this
    // many times the cost of a metre in the open (0: never; the railroad).
    float tunnelCost = 0.0f;
    // Where it falls more than maxFill under it: a viaduct over the ravine.
    float viaductCost = 4.0f;
    // Switchbacks: the road may turn right round in a hairpin onto a line
    // 30-45 m up or down the slope, at this cost in metres (0: never). The
    // search puts them where the slope is gentlest (a spur or a bench), as
    // road builders do; the bend itself gets a level platform.
    float hairpinCost = 0.0f;
    float hairpinMin = 40.0f, hairpinMax = 72.0f; // how far apart the two lines of a hairpin run
    float hairpinEvery = 160.0f; // least road between two hairpins (so the lines stack well apart up the slope)
    float lineGap = 40.0f;      // least distance, centre to centre, between the lines of a switchback
    // Where the road may not go at all (a mountain lake, a town's houses...).
    std::function<bool(glm::vec2)> blocked;
    // At most this many search states looked at before giving up (0: the whole search area).
    size_t maxExpanded = 0;
};

// A way from `a` to `b` (world metres) that the land allows, as a polyline
// with points every few tens of metres, `a` first and `b` last. Empty when
// there is none inside the search area. The grade is measured on the ground
// smoothed over about 40 m (a road evens out the little rises and dips with
// a bank or a shallow cut); the cut and the fill against the ground itself.
// `heading` (unit, or zero for any) is the way the road arrives at `a`: the
// way found sets off no more than a step's turn from it; `arrive`, the way
// it must be going at `b`. Hairpins come back
// already drawn as half circles; the rest is the grid's path, rounded.
std::vector<glm::vec2> routeOverLand(const Island& island, glm::vec2 a, glm::vec2 b, const LandRouteRules& rules,
                                     glm::vec2 heading = glm::vec2(0.0f), glm::vec2 arrive = glm::vec2(0.0f));

// Rounder: corner cutting (Chaikin), `passes` times; the ends stay put.
std::vector<glm::vec2> roundPath(const std::vector<glm::vec2>& path, int passes);

// Fewer points: drop every point the straight line from the last kept one
// passes within `tolerance` metres of (the curves round the corners again).
std::vector<glm::vec2> simplifyPath(const std::vector<glm::vec2>& path, float tolerance);

} // namespace sandbox::roads
