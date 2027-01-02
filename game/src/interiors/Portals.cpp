#include "interiors/Portals.h"

#include "interiors/InteriorPieces.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::interiors {

namespace {

constexpr float kEdge = 0.03f;

redline::Bounds worldBox(const Frame& fr, float u0, float v0, float u1, float v1, float y0, float y1)
{
    const glm::vec3 a = fr.P(u0, v0, y0), b = fr.P(u1, v1, y1);
    redline::Bounds bb;
    bb.min = glm::min(a, b);
    bb.max = glm::max(a, b);
    return bb;
}

bool outerSide(const FloorPlan& p, const Rect& r, int side)
{
    switch (side) {
    case 0: return r.v0 < kEdge;
    case 1: return r.v1 > p.shell.D - kEdge;
    case 2: return r.u0 < kEdge;
    default: return r.u1 > p.shell.W - kEdge;
    }
}

float sideLine(const Rect& r, int side) { return side == 0 ? r.v0 : side == 1 ? r.v1 : side == 2 ? r.u0 : r.u1; }

} // namespace

std::vector<WallOpening> wallOpenings(const FloorPlan& p, int index, int side)
{
    using Opening = WallOpening;
    const Room& r = p.rooms[size_t(index)];
    const bool alongU = side <= 1;
    const float line = sideLine(r.r, side);
    const float a0 = alongU ? r.r.u0 : r.r.v0, a1 = alongU ? r.r.u1 : r.r.v1;
    const float pad = 0.04f;
    std::vector<Opening> out;
    for (size_t di = 0; di < p.doors.size(); ++di) {
        const Door& d = p.doors[di];
        if (d.floor != r.floor || d.alongU != alongU || std::abs(d.line - line) > 0.05f)
            continue;
        if (d.a != index && d.b != index)
            continue;
        out.push_back({d.t0 - pad, d.t1 + pad, 0.0f, d.height + pad, false, int(di)});
    }
    float sy0, sy1;
    windowSpan(p, r.floor, sy0, sy1);
    if (side >= 2) {
        const float ww = std::min(p.shell.windowW, p.shell.bay(2) - 0.5f) * 0.5f;
        for (float c : courtWindows(p, index, side))
            out.push_back({c - ww - pad, c + ww + pad, p.shell.sill - pad, sy1 + pad, true, -1});
    }
    if (outerSide(p, r.r, side)) {
        const float ww = std::min(p.shell.windowW, p.shell.bay(side) - 0.5f) * 0.5f;
        if (r.floor == 0 && p.shell.storefront[side]) {
            const float len = p.shell.sideLength(side);
            out.push_back({std::max(0.45f, a0) - pad, std::min(len - 0.45f, a1) + pad, 0.55f - pad, 3.0f + pad, true, -1});
        } else {
            const float top = std::min(sy1, p.storeyHeight(r.floor) - p.shell.slab - 0.02f);
            for (float c : windowCentres(p.shell, side, r.floor))
                if (c + ww > a0 && c - ww < a1)
                    out.push_back({c - ww - pad, c + ww + pad, p.shell.sill - pad, top + pad, true, -1});
        }
    }
    for (Opening& o : out) {
        o.t0 = std::max(o.t0, a0);
        o.t1 = std::min(o.t1, a1);
    }
    out.erase(std::remove_if(out.begin(), out.end(), [](const Opening& o) { return o.t1 - o.t0 < 0.05f; }), out.end());
    std::sort(out.begin(), out.end(), [](const Opening& x, const Opening& y) { return x.t0 < y.t0; });
    return out;
}

PortalGraph portalGraph(const PlacedPlan& pp)
{
    const FloorPlan& p = pp.plan;
    const Frame& fr = pp.frame;
    PortalGraph g;
    g.byRoom.resize(p.rooms.size());
    g.roomBox.resize(p.rooms.size());
    g.openToSky.assign(p.rooms.size(), 0);
    for (size_t i = 0; i < p.rooms.size(); ++i) {
        const Room& r = p.rooms[i];
        g.roomBox[i] = worldBox(fr, r.r.u0, r.r.v0, r.r.u1, r.r.v1, p.floorY(r.floor), p.ceilingY(r.floor));
        g.openToSky[i] = r.kind == RoomKind::LightCourt ? 1 : 0;
    }
    g.box = worldBox(fr, 0.0f, 0.0f, p.shell.W, p.shell.D, p.floorY(0) - 0.5f, p.floorY(std::max(p.floors, 1)));
    auto add = [&](Portal portal) {
        const int idx = int(g.portals.size());
        g.portals.push_back(portal);
        if (portal.a >= 0)
            g.byRoom[size_t(portal.a)].push_back(idx);
        if (portal.b >= 0)
            g.byRoom[size_t(portal.b)].push_back(idx);
    };
    auto vertical = [&](bool alongU, float line, float t0, float t1, float y0, float y1, Portal portal) {
        auto at = [&](float t, float y) { return alongU ? fr.P(t, line, y) : fr.P(line, t, y); };
        portal.corner[0] = at(t0, y0);
        portal.corner[1] = at(t1, y0);
        portal.corner[2] = at(t1, y1);
        portal.corner[3] = at(t0, y1);
        add(portal);
    };
    // Door and cased openings (inside and out).
    g.leafOf.assign(p.doors.size(), -1);
    int leaves = 0;
    for (size_t di = 0; di < p.doors.size(); ++di) {
        const Door& d = p.doors[di];
        if (d.kind == DoorKind::Street || d.kind == DoorKind::Unit || d.kind == DoorKind::Rear)
            g.leafOf[di] = leaves++; // InteriorSystem::buildBlock makes their leaves in this order
        if (d.a < 0 || d.kind == DoorKind::Lift)
            continue;
        Portal portal;
        portal.a = d.a;
        portal.b = d.b;
        portal.door = int(di);
        const float y0 = p.floorY(d.floor);
        vertical(d.alongU, d.line, d.t0, d.t1, y0, y0 + d.height, portal);
    }
    // Windows: to the street, the yard, a light court (open sky: outside too).
    for (size_t i = 0; i < p.rooms.size(); ++i) {
        const Room& r = p.rooms[i];
        if (r.kind == RoomKind::LightCourt || r.kind == RoomKind::LiftShaft)
            continue;
        for (int side = 0; side < 4; ++side) {
            const float line = sideLine(r.r, side);
            const float y0 = p.floorY(r.floor);
            for (const WallOpening& o : wallOpenings(p, int(i), side)) {
                if (!o.window)
                    continue;
                Portal portal;
                portal.a = int(i);
                portal.b = -1;
                portal.window = true;
                vertical(side <= 1, line, o.t0, o.t1, y0 + o.y0, y0 + o.y1, portal);
            }
        }
    }
    // Stair wells: the hall's open well between one floor and the next.
    for (const Stair& s : p.stairs) {
        const int lo = p.roomAt(s.floor, s.hall.centre()), hi = p.roomAt(s.floor + 1, s.hall.centre());
        if (lo < 0 || hi < 0)
            continue;
        Portal portal;
        portal.a = lo;
        portal.b = hi;
        portal.stairWell = true;
        const float y = p.floorY(s.floor + 1) - p.shell.slab * 0.5f;
        portal.corner[0] = fr.P(s.hall.u0, s.hall.v0, y);
        portal.corner[1] = fr.P(s.hall.u1, s.hall.v0, y);
        portal.corner[2] = fr.P(s.hall.u1, s.hall.v1, y);
        portal.corner[3] = fr.P(s.hall.u0, s.hall.v1, y);
        add(portal);
    }
    return g;
}

int roomContaining(const PlacedPlan& pp, const glm::vec3& at)
{
    const FloorPlan& p = pp.plan;
    const glm::vec2 q = pp.frame.toPlan({at.x, at.z});
    if (q.x < 0.0f || q.y < 0.0f || q.x > p.shell.W || q.y > p.shell.D)
        return -1;
    const float y = at.y - pp.frame.baseY;
    for (int f = 0; f < p.floors; ++f)
        if (y >= p.floorY(f) - 0.02f && y < p.ceilingY(f) + 0.02f)
            return p.roomAt(f, q);
    return -1;
}

namespace portals_detail {

bool clip(const Portal& p, const glm::vec3& eye, const glm::mat4& viewProj, const glm::vec4& rect, glm::vec4& out)
{
    // Standing in the opening (a doorway, at the top of the stairs): it fills the view.
    {
        const glm::vec3 n = glm::cross(p.corner[1] - p.corner[0], p.corner[3] - p.corner[0]);
        const float len = glm::length(n);
        if (len > 1e-6f) {
            const float dist = std::abs(glm::dot(eye - p.corner[0], n / len));
            glm::vec3 lo = glm::min(glm::min(p.corner[0], p.corner[1]), glm::min(p.corner[2], p.corner[3]));
            glm::vec3 hi = glm::max(glm::max(p.corner[0], p.corner[1]), glm::max(p.corner[2], p.corner[3]));
            lo -= glm::vec3(0.3f);
            hi += glm::vec3(0.3f);
            if (dist < 0.35f && glm::all(glm::greaterThanEqual(eye, lo)) && glm::all(glm::lessThanEqual(eye, hi))) {
                out = rect;
                return true;
            }
        }
    }
    glm::vec2 lo(1e9f), hi(-1e9f);
    int behind = 0;
    for (const glm::vec3& c : p.corner) {
        const glm::vec4 h = viewProj * glm::vec4(c, 1.0f);
        if (h.w < 0.05f) {
            ++behind;
            continue;
        }
        const glm::vec2 s = glm::vec2(h) / h.w;
        lo = glm::min(lo, s);
        hi = glm::max(hi, s);
    }
    if (behind == 4)
        return false;
    if (behind > 0) {
        // Crosses the eye's plane: the part in front could be anywhere along that edge. Keep it simple and safe.
        out = rect;
        return true;
    }
    out = glm::vec4(std::max(lo.x, rect.x), std::max(lo.y, rect.y), std::min(hi.x, rect.z), std::min(hi.y, rect.w));
    return out.x < out.z && out.y < out.w;
}

} // namespace portals_detail

void wallOccluders(const PlacedPlan& pp, const PortalGraph& g, const PortalView& v, const glm::vec3& eye, size_t maxBoxes,
                   std::vector<redline::OccluderBox>& out)
{
    if (v.room < 0 || v.seen.size() != g.roomBox.size())
        return;
    const FloorPlan& p = pp.plan;
    const Frame& fr = pp.frame;
    std::vector<std::pair<float, redline::OccluderBox>> boxes;
    auto push = [&](float u0, float v0, float u1, float v1, float y0, float y1) {
        if (u1 - u0 < 0.02f || v1 - v0 < 0.02f || y1 - y0 < 0.02f)
            return;
        const redline::Bounds b = worldBox(fr, u0, v0, u1, v1, y0, y1);
        const glm::vec3 lo = b.min - glm::vec3(0.08f), hi = b.max + glm::vec3(0.08f);
        if (glm::all(glm::greaterThanEqual(eye, lo)) && glm::all(glm::lessThanEqual(eye, hi)))
            return; // the eye's in it (or right against it)
        const glm::vec3 size = b.max - b.min;
        const float face = std::max(size.x * size.y, std::max(size.z * size.y, size.x * size.z));
        const glm::vec3 c = (b.min + b.max) * 0.5f;
        const float d2 = std::max(glm::dot(c - eye, c - eye), 1.0f);
        boxes.push_back({face / d2, {b.min, b.max, false}});
    };
    for (size_t i = 0; i < p.rooms.size(); ++i) {
        if (!v.seen[i])
            continue;
        const Room& r = p.rooms[i];
        const float y0 = p.floorY(r.floor), y1 = p.ceilingY(r.floor);
        for (int side = 0; side < 4; ++side) {
            const bool alongU = side <= 1;
            const bool outer = outerSide(p, r.r, side);
            const float line = sideLine(r.r, side);
            const float inward = side == 0 || side == 2 ? 1.0f : -1.0f;
            // The wall's slab across its line: the outside shell from the facade inward, a partition either side.
            float w0, w1;
            if (outer) {
                w0 = std::min(line, line + inward * kOuterWallInset);
                w1 = std::max(line, line + inward * kOuterWallInset);
            } else {
                w0 = line - kPartitionHalf;
                w1 = line + kPartitionHalf;
            }
            const float a0 = alongU ? r.r.u0 : r.r.v0, a1 = alongU ? r.r.u1 : r.r.v1;
            auto piece = [&](float t0, float t1, float py0, float py1) {
                if (alongU)
                    push(t0, w0, t1, w1, py0, py1);
                else
                    push(w0, t0, w1, t1, py0, py1);
            };
            float from = a0;
            for (const WallOpening& o : wallOpenings(p, int(i), side)) {
                piece(from, o.t0, y0, y1);                  // the pier before it
                piece(o.t0, o.t1, y0, y0 + o.y0);           // below (a sill)
                piece(o.t0, o.t1, y0 + o.y1, y1);           // above (a lintel)
                from = std::max(from, o.t1);
            }
            piece(from, a1, y0, y1);
        }
        // Floor and ceiling (not over a stair well or a court open to the sky).
        if (r.kind == RoomKind::StairHall || r.kind == RoomKind::LightCourt || r.kind == RoomKind::LiftShaft)
            continue;
        // Kept a few centimetres off the walking surface and the ceiling: flush with them, the
        // software depth test counted a piece standing on the floor as under it (a nightstand
        // vanished from across the room, leaving its lamp in the air).
        push(r.r.u0, r.r.v0, r.r.u1, r.r.v1, y0 - p.shell.slab, y0 - 0.06f);
        push(r.r.u0, r.r.v0, r.r.u1, r.r.v1, y1 + 0.06f, y1 + p.shell.slab);
    }
    std::sort(boxes.begin(), boxes.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
    for (size_t k = 0; k < boxes.size() && k < maxBoxes; ++k)
        out.push_back(boxes[k].second);
}

} // namespace sandbox::interiors
