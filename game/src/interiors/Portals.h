#pragma once
// I11a: rooms and portals. A generated building is a set of cells (its rooms)
// linked by portals: door openings, cased openings, stair wells and windows
// (the outside, or a light court open to the sky). From the room the camera
// stands in, the portals it can see through are followed outward, each one
// narrowing the window on the screen the next room is seen through (classic
// cell-and-portal visibility, Teller & Sequin / Luebke & Georges 1995). What
// comes out:
//
//   * which rooms of this building can be seen at all (the rest are not drawn:
//     their furniture, kit and clutter are skipped),
//   * whether the outside can be seen (through a window, a glazed street door,
//     a light court) and where on screen: when it can't, nothing outside this
//     building is drawn but what casts light in,
//   * the walls, floor and ceiling of the rooms seen as occluder boxes for the
//     renderer's occlusion buffer, so the street, the next buildings and the
//     floors above and below are culled behind them.
//
// The graph is our own floor plans' (FloorPlan's doors and stairs, the
// facade's window grid); nothing is authored by hand. Pure maths: no world,
// renderer state or threads.

#include "interiors/Interiors.h"

#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <redline/Mesh.h>
#include <redline/Occlusion.h>
#include <algorithm>
#include <cstdint>
#include <vector>

namespace sandbox::interiors {

struct Portal {
    int a = -1, b = -1;      // rooms either side (b = -1: the outside)
    glm::vec3 corner[4]{};   // world, round the opening
    int door = -1;           // the plan door it is (-1: a window or a stair well)
    bool window = false;
    bool stairWell = false;
};

struct PortalGraph {
    std::vector<Portal> portals;
    std::vector<std::vector<int>> byRoom;   // portals out of each room
    std::vector<redline::Bounds> roomBox;   // each room's volume (world, inside its walls, floor to ceiling)
    std::vector<uint8_t> openToSky;         // per room: a light court (seen into, it counts as the outside)
    std::vector<int> leafOf;                // per plan door: its swinging leaf's index among the building's leaves (-1: none)
    redline::Bounds box;                    // the whole planned building
};
PortalGraph portalGraph(const PlacedPlan& pp);

// An opening in one side of a room (0 v0, 1 v1, 2 u0, 3 u1): along the side (t, plan
// metres) and above the floor's finished floor (y), as InteriorMeshes cuts it, a few
// centimetres wider (a portal that's too big only shows more; an occluder or a mark
// that stops short of it never covers it).
struct WallOpening {
    float t0, t1, y0, y1;
    bool window;
    int door; // the plan door (-1: a window)
};
std::vector<WallOpening> wallOpenings(const FloorPlan& plan, int room, int side);

// The room a point is in (-1: not in one of this building's rooms).
int roomContaining(const PlacedPlan& pp, const glm::vec3& p);

struct PortalView {
    int room = -1;                    // the room the eye is in (-1: not inside: nothing culled)
    std::vector<uint8_t> seen;        // per room
    bool outside = false;             // the outside shows through somewhere
    glm::vec4 outsideRect{0.0f};      // where (NDC x0, y0, x1, y1), the union of what shows
    int roomsSeen = 0;
    int portalsTested = 0;
    // However the camera turns: the fewest portals between the eye's room and the
    // open (1 = a window or street door in this room; -1 = none reachable through
    // open doors), and how far the nearest way out is (the centre of a portal to
    // the outside, any room, metres; a big number when there's none).
    int hopsOut = -1;
    float exitMetres = 1e9f;
};

// Portals P3: the rooms of a building seen from OUTSIDE it, through its windows, glazed
// street doors and open doors on screen (and on through the rooms behind them). room = -1;
// outside = true.
template <class Open>
PortalView seeInFrom(const PlacedPlan& pp, const PortalGraph& g, const glm::vec3& eye, const glm::mat4& viewProj,
                     const Open& open);

// The hopsOut / exitMetres part of a PortalView: a walk of the graph that
// ignores the camera (turning round shows what it reaches).
template <class Open>
void reachOutside(const PlacedPlan& pp, const PortalGraph& g, int room, const glm::vec3& eye, const Open& open, PortalView& v);

// What can be seen from `eye` (in room `room`) with this camera. `open(door)`:
// is that plan door's leaf open (shut flat doors block; glazed street doors never do).
template <class Open>
PortalView seeFrom(const PlacedPlan& pp, const PortalGraph& g, int room, const glm::vec3& eye, const glm::mat4& viewProj,
                   const Open& open);

// The walls, floor and ceiling round the rooms seen, as axis-aligned boxes for
// the occlusion buffer: window and door openings left clear, nothing the eye
// stands in, the biggest on screen first, at most `maxBoxes`.
void wallOccluders(const PlacedPlan& pp, const PortalGraph& g, const PortalView& v, const glm::vec3& eye, size_t maxBoxes,
                   std::vector<redline::OccluderBox>& out);

// ---- implementation detail (the template needs it) ----
namespace portals_detail {
struct Step {
    int room;
    glm::vec4 rect;
    int depth;
    int from; // portal came through
};
// The portal's screen rectangle clipped to `rect`; false if it's off it (or faces away and is behind).
bool clip(const Portal& p, const glm::vec3& eye, const glm::mat4& viewProj, const glm::vec4& rect, glm::vec4& out);
} // namespace portals_detail

template <class Open>
PortalView seeFrom([[maybe_unused]] const PlacedPlan& pp, const PortalGraph& g, int room, const glm::vec3& eye, const glm::mat4& viewProj,
                   const Open& open)
{
    using namespace portals_detail;
    PortalView v;
    v.seen.assign(g.roomBox.size(), 0);
    if (room < 0 || room >= int(g.roomBox.size()))
        return v;
    v.room = room;
    std::vector<Step> stack{{room, glm::vec4(-1.0f, -1.0f, 1.0f, 1.0f), 0, -1}};
    int steps = 0;
    while (!stack.empty() && steps < 600) {
        const Step s = stack.back();
        stack.pop_back();
        ++steps;
        if (!v.seen[size_t(s.room)]) {
            v.seen[size_t(s.room)] = 1;
            ++v.roomsSeen;
        }
        if (s.depth >= 14)
            continue;
        for (int pi : g.byRoom[size_t(s.room)]) {
            if (pi == s.from)
                continue;
            const Portal& p = g.portals[size_t(pi)];
            if (p.door >= 0 && !open(p.door))
                continue;
            ++v.portalsTested;
            glm::vec4 r;
            if (!clip(p, eye, viewProj, s.rect, r))
                continue;
            const int to = p.a == s.room ? p.b : p.a;
            const bool court = to >= 0 && g.openToSky[size_t(to)];
            if (to < 0 || court) {
                // Out into the open (a light court is open to the sky).
                v.outsideRect = v.outside ? glm::vec4(glm::min(glm::vec2(v.outsideRect), glm::vec2(r)),
                                                      glm::max(glm::vec2(v.outsideRect.z, v.outsideRect.w), glm::vec2(r.z, r.w)))
                                          : r;
                v.outside = true;
                if (to < 0)
                    continue;
            }
            stack.push_back({to, r, s.depth + 1, pi});
        }
    }
    reachOutside(pp, g, room, eye, open, v);
    return v;
}

template <class Open>
PortalView seeInFrom([[maybe_unused]] const PlacedPlan& pp, const PortalGraph& g, const glm::vec3& eye, const glm::mat4& viewProj,
                     const Open& open)
{
    using namespace portals_detail;
    PortalView v;
    v.seen.assign(g.roomBox.size(), 0);
    v.outside = true;
    auto isOut = [&](int to) { return to < 0 || g.openToSky[size_t(to)] != 0; };
    std::vector<Step> stack;
    const glm::vec4 full(-1.0f, -1.0f, 1.0f, 1.0f);
    for (size_t pi = 0; pi < g.portals.size(); ++pi) {
        const Portal& p = g.portals[pi];
        const bool aOut = isOut(p.a), bOut = isOut(p.b);
        if (aOut == bOut)
            continue; // inside to inside (or court to street)
        if (p.door >= 0 && !open(p.door))
            continue;
        ++v.portalsTested;
        glm::vec4 r;
        if (clip(p, eye, viewProj, full, r))
            stack.push_back({aOut ? p.b : p.a, r, 1, int(pi)});
    }
    int steps = 0;
    while (!stack.empty() && steps < 600) {
        const Step s = stack.back();
        stack.pop_back();
        ++steps;
        if (!v.seen[size_t(s.room)]) {
            v.seen[size_t(s.room)] = 1;
            ++v.roomsSeen;
        }
        if (s.depth >= 6)
            continue; // (a few rooms deep through a window is all that shows from the street)
        for (int pi : g.byRoom[size_t(s.room)]) {
            if (pi == s.from)
                continue;
            const Portal& p = g.portals[size_t(pi)];
            if (p.door >= 0 && !open(p.door))
                continue;
            const int to = p.a == s.room ? p.b : p.a;
            if (isOut(to))
                continue;
            ++v.portalsTested;
            glm::vec4 r;
            if (!clip(p, eye, viewProj, s.rect, r))
                continue;
            stack.push_back({to, r, s.depth + 1, pi});
        }
    }
    return v;
}

template <class Open>
void reachOutside([[maybe_unused]] const PlacedPlan& pp, const PortalGraph& g, int room, const glm::vec3& eye, const Open& open, PortalView& v)
{
    v.hopsOut = -1;
    v.exitMetres = 1e9f;
    if (room < 0 || room >= int(g.roomBox.size()))
        return;
    auto isOut = [&](int to) { return to < 0 || g.openToSky[size_t(to)] != 0; };
    for (const Portal& p : g.portals) {
        if (!(isOut(p.a) || isOut(p.b)))
            continue;
        const glm::vec3 c = (p.corner[0] + p.corner[1] + p.corner[2] + p.corner[3]) * 0.25f;
        v.exitMetres = std::min(v.exitMetres, glm::length(c - eye));
    }
    // Breadth first through open doors.
    std::vector<int> hops(g.roomBox.size(), -1);
    std::vector<int> queue{room};
    hops[size_t(room)] = 0;
    for (size_t qi = 0; qi < queue.size(); ++qi) {
        const int r = queue[qi];
        for (int pi : g.byRoom[size_t(r)]) {
            const Portal& p = g.portals[size_t(pi)];
            if (p.door >= 0 && !open(p.door))
                continue;
            const int to = p.a == r ? p.b : p.a;
            if (isOut(to)) {
                v.hopsOut = hops[size_t(r)] + 1;
                return;
            }
            if (hops[size_t(to)] < 0) {
                hops[size_t(to)] = hops[size_t(r)] + 1;
                queue.push_back(to);
            }
        }
    }
}

} // namespace sandbox::interiors
