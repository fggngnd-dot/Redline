#include "interiors/Furnish.h"
#include "interiors/Business.h"
#include "interiors/Clutter.h"
#include "interiors/HandBuilt.h"

#include "Random.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <queue>

namespace sandbox::interiors {

const char* fixtureName(Fixture f)
{
    static const char* names[] = {"model",   "kitchen run", "tub",      "toilet",     "vanity",    "wardrobe",
                                  "washer",  "tv stand",    "rug",      "mailboxes",  "shop shelf", "wall shelf",
                                  "counter", "pallet rack", "boiler"};
    static_assert(sizeof(names) / sizeof(names[0]) == size_t(Fixture::Count));
    return names[size_t(f)];
}

Rect Piece::rect() const
{
    const bool acrossU = facing <= 1; // front faces along v: its width runs along u
    const glm::vec2 half = acrossU ? glm::vec2(size.x, size.y) * 0.5f : glm::vec2(size.y, size.x) * 0.5f;
    return {at.x - half.x, at.y - half.y, at.x + half.x, at.y + half.y};
}

glm::vec2 Piece::front() const
{
    switch (facing) {
    case 0: return {0, 1};
    case 1: return {0, -1};
    case 2: return {1, 0};
    default: return {-1, 0};
    }
}

namespace {

bool overlaps(const Rect& a, const Rect& b, float gap = 0.0f)
{
    return a.u0 < b.u1 + gap && a.u1 > b.u0 - gap && a.v0 < b.v1 + gap && a.v1 > b.v0 - gap;
}

bool inside(const Rect& a, const Rect& in, float pad = 0.0f)
{
    return a.u0 >= in.u0 - pad && a.u1 <= in.u1 + pad && a.v0 >= in.v0 - pad && a.v1 <= in.v1 + pad;
}

// Chairs and stools tuck under tables and get pushed aside: they never block a path.
bool tucks(const Piece& p)
{
    if (p.fixture != Fixture::None)
        return false;
    switch (p.model) {
    case FurnitureId::DiningChair:
    case FurnitureId::WoodenChair:
    case FurnitureId::BarStool:
    case FurnitureId::MetalStool:
        return true;
    default:
        return false;
    }
}
bool isTable(const Piece& p)
{
    if (p.fixture == Fixture::Counter || p.fixture == Fixture::KitchenRun)
        return true;
    if (p.fixture != Fixture::None)
        return false;
    switch (p.model) {
    case FurnitureId::DiningTable:
    case FurnitureId::RoundTable:
    case FurnitureId::OfficeDesk:
        return true;
    default:
        return false;
    }
}

// The side a piece against wall `side` faces: away from that wall.
int facingFrom(int side) { return side; } // side 0 (v0 wall) -> faces +v (0); 1 -> -v; 2 -> +u; 3 -> -u
int opposite(int side) { return side ^ 1; }

// Pieces that must be reachable from a door (their front, or a bed's side).
bool needsAccess(const Piece& p)
{
    switch (p.fixture) {
    case Fixture::KitchenRun:
    case Fixture::Tub:
    case Fixture::Toilet:
    case Fixture::Vanity:
    case Fixture::Wardrobe:
    case Fixture::Washer:
    case Fixture::Counter:
    case Fixture::ShopShelf:
    case Fixture::WallShelf:
    case Fixture::PalletRack:
    case Fixture::Boiler:
        return true;
    case Fixture::None:
        switch (p.model) {
        case FurnitureId::Sofa:
        case FurnitureId::SofaChesterfield:
        case FurnitureId::SofaSectional:
        case FurnitureId::Bed:
        case FurnitureId::Dresser:
        case FurnitureId::Bookshelf:
        case FurnitureId::Sideboard:
        case FurnitureId::VintageCabinet:
        case FurnitureId::SteelShelves:
        case FurnitureId::DisplayShelves:
        case FurnitureId::ToolChest:
            return true;
        default:
            return false;
        }
    default:
        return false;
    }
}

// Where a person stands to use a piece: in front of it (a bed: beside it).
std::vector<glm::vec2> accessPoints(const Piece& p)
{
    const glm::vec2 f = p.front();
    const glm::vec2 side{f.y, -f.x};
    if (p.model == FurnitureId::Bed && p.fixture == Fixture::None) {
        const float w = p.size.x * 0.5f + 0.35f;
        return {p.at + side * w, p.at - side * w, p.at + f * (p.size.y * 0.5f + 0.35f)};
    }
    // In front, or at its front corners (a sofa behind a coffee table is
    // reached round the table's ends).
    const glm::vec2 c = p.at + f * (p.size.y * 0.5f + 0.35f);
    return {c, c + side * (p.size.x * 0.5f), c - side * (p.size.x * 0.5f)};
}

// The walk test: on a 20 cm grid, can every door reach every other door and
// every piece that needs reaching? Bodies need ~0.25 m round them.
class Walk {
public:
    Walk(const Rect& in, const std::vector<Rect>& solids) : m_in(in)
    {
        m_nu = std::max(1, int(std::ceil(in.width() / kCell)));
        m_nv = std::max(1, int(std::ceil(in.depth() / kCell)));
        m_free.assign(size_t(m_nu * m_nv), 0);
        // Cells whose centres lie strictly inside the open interval (a, b) along one axis.
        auto span = [&](float a, float b, float o, int n, int& lo, int& hi) {
            lo = std::max(0, int(std::floor((a - o) / kCell - 0.5f)));
            hi = std::min(n - 1, int(std::ceil((b - o) / kCell - 0.5f)));
            while (lo <= hi && !(o + (float(lo) + 0.5f) * kCell > a)) ++lo;
            while (hi >= lo && !(o + (float(hi) + 0.5f) * kCell < b)) --hi;
        };
        // The floor clear of the walls, then each solid stamped out (with a body's room
        // round it): a stamp per solid, not a test per cell per solid (big offices have
        // tens of thousands of cells and a hundred desks).
        int i0, i1, j0, j1;
        span(in.u0 + kBody, in.u1 - kBody, in.u0, m_nu, i0, i1);
        span(in.v0 + kBody, in.v1 - kBody, in.v0, m_nv, j0, j1);
        for (int j = j0; j <= j1; ++j)
            std::fill(m_free.begin() + (j * m_nu + i0), m_free.begin() + (j * m_nu + i1 + 1), char(1));
        for (const Rect& r : solids) {
            span(r.u0 - kBody, r.u1 + kBody, in.u0, m_nu, i0, i1);
            span(r.v0 - kBody, r.v1 + kBody, in.v0, m_nv, j0, j1);
            for (int j = j0; j <= j1; ++j)
                for (int i = i0; i <= i1; ++i)
                    m_free[size_t(j * m_nu + i)] = 0;
        }
    }
    // Floods from a point; false if it lands on a blocked cell.
    bool flood(glm::vec2 from)
    {
        m_seen.assign(m_free.size(), 0);
        int s = nearestFree(from);
        if (s < 0)
            return false;
        // A flat vector as the queue (MSVC's std::deque allocates every 16 bytes, which made
        // this flood several times slower on Windows), kept between floods.
        m_queue.clear();
        m_queue.push_back(s);
        m_seen[size_t(s)] = 1;
        for (size_t head = 0; head < m_queue.size(); ++head) {
            const int c = m_queue[head];
            const int i = c % m_nu, j = c / m_nu;
            const int nb[4][2] = {{i + 1, j}, {i - 1, j}, {i, j + 1}, {i, j - 1}};
            for (const auto& n : nb) {
                if (n[0] < 0 || n[1] < 0 || n[0] >= m_nu || n[1] >= m_nv)
                    continue;
                const int k = n[1] * m_nu + n[0];
                if (m_free[size_t(k)] && !m_seen[size_t(k)]) {
                    m_seen[size_t(k)] = 1;
                    m_queue.push_back(k);
                }
            }
        }
        return true;
    }
    bool reached(glm::vec2 p) const
    {
        const int k = nearestFree(p);
        return k >= 0 && m_seen[size_t(k)];
    }

private:
    static constexpr float kCell = 0.2f, kBody = 0.22f;
    Rect m_in;
    int m_nu = 1, m_nv = 1;
    std::vector<char> m_free, m_seen;
    std::vector<int> m_queue;
    glm::vec2 centre(int i, int j) const { return {m_in.u0 + (float(i) + 0.5f) * kCell, m_in.v0 + (float(j) + 0.5f) * kCell}; }
    // The free cell nearest a point, within ~0.35 m (a door's sill or a piece's front).
    int nearestFree(glm::vec2 p) const
    {
        const int ci = int((p.x - m_in.u0) / kCell), cj = int((p.y - m_in.v0) / kCell);
        int best = -1;
        float bestD = 1e9f;
        for (int j = cj - 2; j <= cj + 2; ++j)
            for (int i = ci - 2; i <= ci + 2; ++i) {
                if (i < 0 || j < 0 || i >= m_nu || j >= m_nv || !m_free[size_t(j * m_nu + i)])
                    continue;
                const glm::vec2 d = centre(i, j) - p;
                const float dd = glm::dot(d, d);
                if (dd < bestD && dd < 0.4f * 0.4f) {
                    bestD = dd;
                    best = j * m_nu + i;
                }
            }
        return best;
    }
};

struct WindowSpan {
    int side;
    float t0, t1;
};

class Layout {
public:
    Layout(const FloorPlan& plan, int ri, uint64_t seed)
        : p(plan), index(ri), room(plan.rooms[size_t(ri)]), in(innerRect(plan, room.r)), rng(hashOf(seed, 0xF0, ri)),
          lookSeed(hashOf(seed, 0x100C, ri))
    {
        const float e = 0.03f;
        // Doors: their opening and a metre in front of it stay clear.
        for (const Door& d : p.doors) {
            if (d.floor != room.floor || (d.a != ri && d.b != ri))
                continue;
            Rect z;
            const float t0 = d.t0 - 0.12f, t1 = d.t1 + 0.12f;
            if (d.alongU) {
                const bool above = room.r.centre().y > d.line;
                z = above ? Rect{t0, d.line, t1, d.line + 1.05f} : Rect{t0, d.line - 1.05f, t1, d.line};
            } else {
                const bool right = room.r.centre().x > d.line;
                z = right ? Rect{d.line, t0, d.line + 1.05f, t1} : Rect{d.line - 1.05f, t0, d.line, t1};
            }
            doorZones.push_back(z);
            const glm::vec2 c = d.centre();
            doorPoints.push_back(d.alongU ? glm::vec2(c.x, room.r.centre().y > d.line ? in.v0 + 0.3f : in.v1 - 0.3f)
                                          : glm::vec2(room.r.centre().x > d.line ? in.u0 + 0.3f : in.u1 - 0.3f, c.y));
        }
        // Stairs in this room keep their flights and landings clear (only mailboxes go in a stair hall).
        // Windows: nothing tall in front of them; the radiator's strip under them stays clear.
        const Shell& s = p.shell;
        for (int side = 0; side < 4; ++side) {
            const bool outside = side == 0 ? room.r.v0 < e : side == 1 ? room.r.v1 > s.D - e : side == 2 ? room.r.u0 < e : room.r.u1 > s.W - e;
            const float a0 = side <= 1 ? room.r.u0 : room.r.v0, a1 = side <= 1 ? room.r.u1 : room.r.v1;
            if (outside) {
                const float w = std::min(s.windowW, s.bay(side) - 0.5f) * 0.5f;
                for (float c : windowCentres(s, side, room.floor))
                    if (c + w > a0 && c - w < a1)
                        windows.push_back({side, std::max(a0, c - w), std::min(a1, c + w)});
                if (room.floor == 0 && s.storefront[side])
                    windows.push_back({side, a0, a1});
            }
            const float cw = std::min(s.windowW, s.bay(2) - 0.5f) * 0.5f;
            for (float c : courtWindows(p, ri, side))
                windows.push_back({side, c - cw, c + cw});
        }
        for (const WindowSpan& w : windows) {
            tallZones.push_back(band(w.side, w.t0 - 0.1f, w.t1 + 0.1f, 0.7f));
            lowZones.push_back(band(w.side, w.t0 - 0.05f, w.t1 + 0.05f, 0.3f));
        }
    }

    const FloorPlan& p;
    int index;
    const Room& room;
    Rect in;
    mutable Random rng;
    uint64_t lookSeed = 0;
    mutable uint64_t made = 0;
    mutable bool haveContext = false;
    mutable RoomContext where;

    // What the room is, for the hand-built pieces.
    const RoomContext& context() const
    {
        if (haveContext)
            return where;
        haveContext = true;
        where.room = room.kind;
        where.use = p.use;
        const Condition c = unitCondition(p, room.unit);
        where.upkeep = c.upkeep;
        where.shop = room.kind == RoomKind::ShopFloor;
        where.style = where.shop ? Style::Any : styleFor(p, room.unit, c.upkeep);
        if (where.shop)
            where.trade = businessFor(p, room.unit);
        using U = buildings::Use;
        const bool home = p.use != U::Office && p.use != U::OfficeTower && p.use != U::Hotel && p.use != U::Warehouse;
        if (room.unit >= 0 && home && !where.shop) {
            const Household h = householdFor(p, room.unit);
            where.squat = h.squat;
            // The household's own means move it a step either way (never out of a derelict building).
            int u = int(c.upkeep);
            if (c.upkeep != Upkeep::Derelict && !h.squat)
                u += h.wealth > 0.78f ? 1 : h.wealth < 0.22f ? -1 : 0;
            where.upkeep = Upkeep(std::clamp(u, int(Upkeep::Rundown), int(Upkeep::Luxury)));
            if (c.upkeep == Upkeep::Derelict)
                where.upkeep = Upkeep::Derelict;
            // A family's second bedroom (and any after it) is the children's.
            if (h.kids && room.kind == RoomKind::Bedroom) {
                int before = 0;
                for (int i = 0; i < index; ++i)
                    before += p.rooms[size_t(i)].unit == room.unit && p.rooms[size_t(i)].kind == RoomKind::Bedroom &&
                              p.rooms[size_t(i)].floor == room.floor;
                where.kids = before >= 1;
            }
        }
        return where;
    }
    // One of `options` in the place's style (a neighbouring one, else any), picked by `roll`; built-in
    // kinds only, before any hand-built piece stands in for it.
    FurnitureId styled(std::initializer_list<FurnitureId> options, uint32_t roll) const
    {
        const Style st = context().style;
        for (bool near : {false, true}) {
            std::vector<FurnitureId> keep;
            for (FurnitureId o : options)
                if (compatible(st, builtInStyle(o), near))
                    keep.push_back(o);
            if (!keep.empty())
                return keep[roll % keep.size()];
        }
        return *(options.begin() + roll % options.size());
    }
    std::vector<Rect> doorZones, tallZones, lowZones;
    std::vector<glm::vec2> doorPoints;
    std::vector<WindowSpan> windows;
    std::vector<Piece> out;

    float width() const { return in.width(); }
    float depth() const { return in.depth(); }
    float wallLength(int side) const { return side <= 1 ? in.width() : in.depth(); }
    bool hasWindow(int side) const
    {
        for (const WindowSpan& w : windows)
            if (w.side == side)
                return true;
        return false;
    }
    bool hasDoor(int side) const
    {
        for (const Rect& z : doorZones) {
            const bool on = side == 0 ? z.v0 <= in.v0 + 0.1f : side == 1 ? z.v1 >= in.v1 - 0.1f : side == 2 ? z.u0 <= in.u0 + 0.1f : z.u1 >= in.u1 - 0.1f;
            if (on)
                return true;
        }
        return false;
    }

    // A strip along a wall, `depth` into the room, between t0 and t1 along it.
    Rect band(int side, float t0, float t1, float d) const
    {
        switch (side) {
        case 0: return {t0, in.v0, t1, in.v0 + d};
        case 1: return {t0, in.v1 - d, t1, in.v1};
        case 2: return {in.u0, t0, in.u0 + d, t1};
        default: return {in.u1 - d, t0, in.u1, t1};
        }
    }

    Piece make(FurnitureId m) const
    {
        Piece pc;
        pc.model = m;
        // A hand-built piece in its place, if one suits the room (none installed: the built-in one).
        // Its own seed, never the layout's: with or without them, every room is laid out the same.
        pc.look = handBuiltFor(m, context(), hashOf(lookSeed, ++made, int(m)));
        const glm::vec3 sz = furnitureSize(pc.shown());
        pc.size = {sz.x, sz.z};
        pc.height = sz.y;
        return pc;
    }
    Piece make(Fixture f, float w, float d, float h) const
    {
        Piece pc;
        pc.fixture = f;
        pc.size = {w, d};
        pc.height = h;
        return pc;
    }

    // Is this footprint free for a piece of this height?
    bool fits(const Piece& pc) const
    {
        const Rect r = pc.rect();
        if (!inside(r, in, 0.005f))
            return false;
        for (const Rect& z : doorZones)
            if (overlaps(r, z))
                return false;
        if (pc.fixture != Fixture::Rug) {
            for (const Rect& z : lowZones)
                if (overlaps(r, z) && pc.height > 0.12f)
                    return false;
            if (pc.height > 1.0f)
                for (const Rect& z : tallZones)
                    if (overlaps(r, z))
                        return false;
        }
        for (const Piece& o : out) {
            if ((o.fixture == Fixture::Rug) != (pc.fixture == Fixture::Rug))
                continue; // rugs lie under furniture
            if ((tucks(pc) && isTable(o)) || (tucks(o) && isTable(pc)))
                continue; // a chair pushed in under its table
            if (overlaps(r, o.rect(), 0.04f))
                return false;
        }
        return true;
    }

    // Everyone can still get round: all doors connected, every piece reachable.
    bool walkable(const std::vector<Piece>& pieces, const std::vector<Rect>& extra = {}) const
    {
        if (doorPoints.empty())
            return true;
        std::vector<Rect> solids = extra;
        for (const Piece& o : pieces)
            if (o.solid() && o.height > 0.05f && !tucks(o))
                solids.push_back(o.rect());
        Walk w(in, solids);
        if (!w.flood(doorPoints.front()))
            return false;
        for (const glm::vec2& d : doorPoints)
            if (!w.reached(d))
                return false;
        for (const Piece& o : pieces) {
            if (!needsAccess(o))
                continue;
            bool any = false;
            for (const glm::vec2& a : accessPoints(o))
                any = any || w.reached(a);
            if (!any)
                return false;
        }
        return true;
    }

    // Puts it in if it fits and everyone can still get round.
    bool place(Piece pc)
    {
        pc.room = index;
        pc.floor = room.floor;
        if (!pc.seed)
            pc.seed = rng.next();
        if (!fits(pc))
            return false;
        out.push_back(pc);
        if (pc.solid() && !walkable(out)) {
            out.pop_back();
            return false;
        }
        return true;
    }

    // Against a wall, its back to it, as near `pref` (0..1 along the wall) as it goes.
    bool wall(Piece pc, int side, float pref = 0.5f, float off = 0.0f)
    {
        pc.facing = facingFrom(side);
        const float a0 = side <= 1 ? in.u0 : in.v0, a1 = side <= 1 ? in.u1 : in.v1;
        const float half = pc.size.x * 0.5f;
        if (a1 - a0 < pc.size.x)
            return false;
        const float target = a0 + half + (a1 - a0 - 2.0f * half) * std::clamp(pref, 0.0f, 1.0f);
        const float d = pc.size.y * 0.5f + off;
        std::vector<float> ts;
        for (float t = a0 + half; t <= a1 - half + 1e-4f; t += 0.05f)
            ts.push_back(t);
        std::sort(ts.begin(), ts.end(), [&](float x, float y) { return std::abs(x - target) < std::abs(y - target); });
        for (float t : ts) {
            switch (side) {
            case 0: pc.at = {t, in.v0 + d}; break;
            case 1: pc.at = {t, in.v1 - d}; break;
            case 2: pc.at = {in.u0 + d, t}; break;
            default: pc.at = {in.u1 - d, t}; break;
            }
            if (place(pc))
                return true;
        }
        return false;
    }
    // Free-standing at a point, facing a way.
    bool at(Piece pc, glm::vec2 c, int facing)
    {
        pc.at = c;
        pc.facing = facing;
        return place(pc);
    }
    // In a corner (plants, lamps): any of the four, the farthest from the doors first.
    bool corner(Piece pc)
    {
        std::vector<std::pair<float, glm::vec2>> cs;
        const float hx = std::max(pc.size.x, pc.size.y) * 0.5f + 0.02f;
        for (glm::vec2 c : {glm::vec2(in.u0 + hx, in.v0 + hx), glm::vec2(in.u1 - hx, in.v0 + hx), glm::vec2(in.u0 + hx, in.v1 - hx),
                            glm::vec2(in.u1 - hx, in.v1 - hx)}) {
            float dmin = 1e9f;
            for (const glm::vec2& d : doorPoints)
                dmin = std::min(dmin, glm::length(d - c));
            cs.push_back({-dmin + rng.range(0.0f, 0.5f), c});
        }
        std::sort(cs.begin(), cs.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& c : cs)
            if (at(pc, c.second, int(rng.next() % 4)))
                return true;
        return false;
    }

    // The walls in the order a big piece would like them: blind (no window,
    // no door), long, then the rest.
    std::vector<int> wallsFor(float need, bool tall, int avoid = -1) const
    {
        std::vector<std::pair<float, int>> order;
        for (int s = 0; s < 4; ++s) {
            if (s == avoid || wallLength(s) < need)
                continue;
            float score = wallLength(s);
            if (hasDoor(s)) score -= 3.0f;
            if (hasWindow(s)) score -= tall ? 6.0f : 1.5f;
            score += float(rng.next() % 100) * 0.001f;
            order.push_back({-score, s});
        }
        std::sort(order.begin(), order.end());
        std::vector<int> out;
        for (const auto& o : order)
            out.push_back(o.second);
        return out;
    }

    // ---- Rooms ------------------------------------------------------------------

    bool oldBuilding() const
    {
        return p.use == buildings::Use::TwoFlat || p.use == buildings::Use::Greystone || p.use == buildings::Use::Walkup ||
               p.use == buildings::Use::MixedUse;
    }

    // A sofa facing a TV, a coffee table and armchairs, a bookcase, plants.
    void livingRoom()
    {
        // One sofa, table and chairs in the flat's style (interiors/HandBuilt.h styleFor): a matched set,
        // not three junk-shop finds.
        const uint32_t sofaRoll = uint32_t(rng.next());
        FurnitureId sofaId = styled({FurnitureId::Sofa, FurnitureId::SofaChesterfield, FurnitureId::SofaSectional}, sofaRoll);
        Piece sofa = make(sofaId);
        if (sofa.size.x > std::max(width(), depth()) - 1.2f)
            sofa = make(FurnitureId::Sofa);
        int sofaSide = -1;
        for (int s : wallsFor(sofa.size.x + 0.4f, false)) {
            const float across = s <= 1 ? depth() : width();
            if (across < sofa.size.y + 0.45f + 0.5f + 0.9f + 0.45f)
                continue; // room for the coffee table, a path and the TV across
            if (wall(sofa, s, 0.5f)) {
                sofaSide = s;
                break;
            }
        }
        if (sofaSide < 0) {
            // A small front room: armchairs instead.
            for (int s : wallsFor(1.0f, false))
                if (wall(make(styled({FurnitureId::ArmChair, FurnitureId::ModernArmChair, FurnitureId::LoungeChair}, 0)), s, 0.3f))
                    break;
            corner(make(FurnitureId::PlantFern));
            return;
        }
        const Piece sf = out.back();
        const glm::vec2 f = sf.front();
        const glm::vec2 along{f.y, -f.x};
        // The TV straight across.
        Piece tv = make(Fixture::TvStand, 1.4f, 0.42f, 0.55f);
        const float a0 = sofaSide <= 1 ? in.u0 : in.v0, a1 = sofaSide <= 1 ? in.u1 : in.v1;
        const float t = sofaSide <= 1 ? sf.at.x : sf.at.y;
        wall(tv, opposite(sofaSide), (t - a0 - 0.7f) / std::max(0.01f, a1 - a0 - 1.4f));
        // Coffee table 45 cm off the sofa, a rug under them.
        const uint32_t tableRoll = uint32_t(rng.next());
        Piece ct = make(styled({FurnitureId::CoffeeTable, FurnitureId::ModernCoffeeTable, FurnitureId::IndustrialTable}, tableRoll));
        const glm::vec2 ctAt = sf.at + f * (sf.size.y * 0.5f + 0.45f + ct.size.y * 0.5f);
        const bool table = at(ct, ctAt, sf.facing);
        Piece rug = make(Fixture::Rug, std::min(sf.size.x + 0.6f, 3.0f), std::min(sf.size.y + 1.6f, 2.4f), 0.012f);
        at(rug, sf.at + f * (rug.size.y * 0.5f - sf.size.y * 0.5f + 0.1f), sf.facing);
        // Armchairs at the table's ends, turned to it.
        if (table) {
            const Piece c = out[out.size() - (out.back().fixture == Fixture::Rug ? 2 : 1)];
            const uint32_t chairRoll = uint32_t(rng.next());
            const FurnitureId chairId = styled({FurnitureId::ArmChair, FurnitureId::ModernArmChair, FurnitureId::LoungeChair}, chairRoll);
            for (float sgn : {1.0f, -1.0f}) {
                Piece ch = make(chairId);
                const glm::vec2 pos = c.at + along * sgn * (c.size.x * 0.5f + 0.45f + ch.size.y * 0.5f);
                const glm::vec2 face = -along * sgn;
                const int fc = std::abs(face.x) > 0.5f ? (face.x > 0 ? 2 : 3) : (face.y > 0 ? 0 : 1);
                at(ch, pos, fc);
            }
        }
        // A side table and lamp by the sofa's end.
        Piece st = make(FurnitureId::SideTable);
        wall(st, sofaSide, (t + (sf.size.x * 0.5f + 0.35f) * (sofaSide <= 1 ? 1.0f : 1.0f) - a0) / std::max(0.01f, a1 - a0));
        // A bookcase on another wall, plants in the corners.
        for (int s : wallsFor(1.0f, true, sofaSide))
            if (s != opposite(sofaSide) && wall(make(styled({FurnitureId::Bookshelf, FurnitureId::VintageCabinet, FurnitureId::Sideboard}, uint32_t(rng.next()))), s, rng.range(0.2f, 0.8f)))
                break;
        corner(make(rng.chance(0.5f) ? FurnitureId::PlantCalathea : FurnitureId::PlantFern));
        if (width() * depth() > 22.0f)
            corner(make(FurnitureId::PlantAnthurium));
    }

    // The bed's head on the best wall, nightstands, a dresser, a rug.
    void bedroom(bool hotel)
    {
        Piece bed = make(FurnitureId::Bed);
        int bedSide = -1;
        for (int s : wallsFor(bed.size.x, false)) {
            const float across = s <= 1 ? depth() : width();
            if (across < bed.size.y + 0.45f)
                continue; // 45 cm past its foot: tight, but railroad bedrooms live with it
            if (wall(bed, s, rng.range(0.35f, 0.65f))) {
                bedSide = s;
                break;
            }
        }
        if (bedSide < 0) {
            // Narrow: tuck it along a long wall.
            for (int s : wallsFor(bed.size.y, false))
                if (wall(bed, s, 0.5f)) { bedSide = s; break; }
            if (bedSide < 0)
                return;
        }
        const Piece b = out.back();
        const glm::vec2 f = b.front();
        const glm::vec2 along{f.y, -f.x};
        for (float sgn : {1.0f, -1.0f}) {
            Piece ns = make(FurnitureId::Nightstand);
            const glm::vec2 c = b.at - f * (b.size.y * 0.5f - ns.size.y * 0.5f) + along * sgn * (b.size.x * 0.5f + 0.08f + ns.size.x * 0.5f);
            at(ns, c, b.facing);
        }
        Piece rug = make(Fixture::Rug, b.size.x + 0.9f, 1.3f, 0.012f);
        at(rug, b.at + f * (b.size.y * 0.5f - 0.2f), b.facing);
        if (hotel) {
            // The TV across from the bed, square to it (else on a side wall).
            int tvSide = -1;
            {
                const int across = opposite(bedSide);
                const float a0 = across <= 1 ? in.u0 : in.v0, a1 = across <= 1 ? in.u1 : in.v1;
                const float t = across <= 1 ? b.at.x : b.at.y;
                if (wall(make(Fixture::TvStand, 1.2f, 0.42f, 0.55f), across, (t - a0 - 0.6f) / std::max(0.01f, a1 - a0 - 1.2f)))
                    tvSide = across;
                else
                    for (int s : wallsFor(1.0f, false, bedSide))
                        if (wall(make(Fixture::TvStand, 1.2f, 0.42f, 0.55f), s, 0.5f)) {
                            tvSide = s;
                            break;
                        }
            }
            for (int s : wallsFor(1.2f, false, bedSide)) {
                Piece desk = make(FurnitureId::OfficeDesk);
                if (wall(desk, s, rng.range(0.2f, 0.8f))) {
                    const Piece& d = out.back();
                    // The desk chair pulled in to the desk, its seat's front edge under the desk's.
                    Piece chair = make(FurnitureId::WoodenChair);
                    for (int tries = 0; tries < 2; ++tries) {
                        if (at(chair, d.at + d.front() * (d.size.y * 0.5f + chair.size.y * 0.5f - 0.14f), opposite(d.facing)))
                            break;
                        // No room for the hand-built chair: the plain one.
                        chair.look = FurnitureId::Count;
                        const glm::vec3 sz = furnitureSize(chair.model);
                        chair.size = {sz.x, sz.z};
                        chair.height = sz.y;
                    }
                    break;
                }
            }
            {
                // A luggage bench across the foot of the bed (after the desk: its chair matters more).
                Piece bench = make(FurnitureId::Ottoman);
                at(bench, b.at + f * (b.size.y * 0.5f + bench.size.y * 0.5f + 0.08f), b.facing);
            }
            // A wardrobe (or the hotel's own closet unit) on a free wall.
            for (int s : wallsFor(1.0f, true, bedSide)) {
                if (s == tvSide)
                    continue;
                Piece wd = make(FurnitureId::VintageCabinet);
                if (!compatible(context().style, pieceStyle(wd.shown()), true))
                    wd = make(Fixture::Wardrobe, 1.2f, 0.6f, 2.0f);
                if (wall(wd, s, rng.range(0.1f, 0.9f)))
                    break;
            }
            corner(make(styled({FurnitureId::LoungeChair, FurnitureId::ModernArmChair, FurnitureId::ArmChair}, 0)));
            const float sofaRoll = rng.range(0.3f, 0.7f);
            bool sofaPlaced = false;
            if (width() * depth() > 30.0f) {
                // A big room (a suite, a corner's): a sofa on a side wall, a low table in front of it,
                // never facing the TV wall from right in front of it.
                for (int s : wallsFor(2.0f, false, bedSide)) {
                    if (s == tvSide)
                        continue;
                    if (!wall(make(styled({FurnitureId::Sofa, FurnitureId::SofaSectional, FurnitureId::SofaChesterfield}, 0)), s,
                              sofaRoll))
                        continue;
                    const Piece so = out.back();
                    Piece table = make(styled({FurnitureId::ModernCoffeeTable, FurnitureId::CoffeeTable, FurnitureId::IndustrialTable}, 0));
                    at(table, so.at + so.front() * (so.size.y * 0.5f + 0.45f + table.size.y * 0.5f), so.facing);
                    sofaPlaced = true;
                    break;
                }
                if (!sofaPlaced) {
                    // No wall for a sofa: a second armchair and a little table in another corner.
                    corner(make(styled({FurnitureId::LoungeChair, FurnitureId::ModernArmChair, FurnitureId::ArmChair}, 0)));
                    corner(make(FurnitureId::SideTable));
                }
            }
            return;
        }
        for (int s : wallsFor(1.0f, false, bedSide))
            if (wall(make(rng.chance(0.6f) ? FurnitureId::Dresser : FurnitureId::VintageCabinet), s, rng.range(0.2f, 0.8f)))
                break;
        if (width() * depth() > 12.0f)
            corner(make(rng.chance(0.5f) ? FurnitureId::PlantCalathea : FurnitureId::ArmChair));
    }

    // A table in the middle, chairs round it, a sideboard.
    void diningRoom(FurnitureId chairId = FurnitureId::DiningChair, bool sideboard = true)
    {
        const bool longU = width() >= depth();
        Piece t = make(FurnitureId::DiningTable);
        // Table edge to wall: a seated chair plus a squeeze past it (~0.8 m;
        // 0.65 m is the tight minimum for a pushed-in chair, which small flats live with).
        const float need = 0.8f;
        if ((longU ? width() : depth()) < t.size.x + 2.0f * 0.65f || (longU ? depth() : width()) < t.size.y + 2.0f * need) {
            t = make(FurnitureId::RoundTable);
            if (std::min(width(), depth()) < t.size.x + 2.0f * 0.65f)
                return;
        }
        // The middle of the room, nudged off the doors.
        // A dining room in a railroad flat is a passage too: try spots near the
        // middle on a 10 cm grid until the table clears both doors' swing zones.
        const glm::vec2 c = in.centre();
        std::vector<glm::vec2> spots;
        for (float du = -1.5f; du <= 1.501f; du += 0.1f)
            for (float dv = -1.5f; dv <= 1.501f; dv += 0.1f)
                spots.push_back(c + glm::vec2(du, dv));
        std::sort(spots.begin(), spots.end(), [&](const glm::vec2& a, const glm::vec2& b) {
            return glm::dot(a - c, a - c) < glm::dot(b - c, b - c);
        });
        bool placed = false;
        for (const glm::vec2& at0 : spots)
            if (at(t, at0, longU ? 0 : 2)) {
                placed = true;
                break;
            }
        if (!placed)
            return;
        const Piece tb = out.back();
        const glm::vec2 f = tb.front();             // across the table's width (short way)
        const glm::vec2 along{f.y, -f.x};            // along its length
        const Piece probe = make(chairId);
        const int perSide = std::max(1, int((tb.size.x - 0.1f) / 0.62f));
        for (float sgn : {1.0f, -1.0f})
            for (int k = 0; k < perSide; ++k) {
                const float a = (float(k) + 0.5f) / float(perSide) - 0.5f;
                const glm::vec2 pos = tb.at + along * (a * tb.size.x) + f * sgn * (tb.size.y * 0.5f + probe.size.y * 0.5f - 0.05f);
                const glm::vec2 face = -f * sgn;
                at(make(chairId), pos, std::abs(face.x) > 0.5f ? (face.x > 0 ? 2 : 3) : (face.y > 0 ? 0 : 1));
            }
        if (tb.model == FurnitureId::DiningTable)
            for (float sgn : {1.0f, -1.0f}) {
                const glm::vec2 pos = tb.at + along * sgn * (tb.size.x * 0.5f + probe.size.y * 0.5f - 0.05f);
                const glm::vec2 face = -along * sgn;
                at(make(chairId), pos, std::abs(face.x) > 0.5f ? (face.x > 0 ? 2 : 3) : (face.y > 0 ? 0 : 1));
            }
        Piece rug = make(Fixture::Rug, tb.size.x + 1.4f, tb.size.y + 1.4f, 0.012f);
        at(rug, tb.at, tb.facing);
        if (sideboard)
            for (int s : wallsFor(1.4f, false))
                if (wall(make(FurnitureId::Sideboard), s, 0.5f))
                    break;
    }

    // Cabinets along the longest free wall (an L if there's room), a little table.
    void kitchen(bool table = true)
    {
        auto run = [&]() {
            for (int s : wallsFor(1.8f, false)) {
                const float across = s <= 1 ? depth() : width();
                if (across < 0.62f + 1.0f)
                    continue;
                // As long as the wall allows, between doors.
                for (float l = std::min(wallLength(s), 4.2f); l >= 1.8f; l -= 0.3f)
                    if (wall(make(Fixture::KitchenRun, l, 0.62f, 2.2f), s, rng.range(0.0f, 1.0f)))
                        return true;
            }
            return false;
        };
        if (!run())
            return;
        if (table && width() * depth() > 9.0f) {
            Piece t = make(FurnitureId::RoundTable);
            glm::vec2 c = in.centre();
            const Piece run = out.back();
            c += run.front() * 0.35f;
            if (at(t, c, 0)) {
                const Piece tb = out.back();
                for (const glm::vec2& d : {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1)}) {
                    const Piece ch = make(FurnitureId::WoodenChair);
                    const glm::vec2 pos = tb.at + d * (tb.size.x * 0.5f + ch.size.y * 0.5f - 0.08f);
                    const glm::vec2 face = -d;
                    at(ch, pos, std::abs(face.x) > 0.5f ? (face.x > 0 ? 2 : 3) : (face.y > 0 ? 0 : 1));
                }
            }
        }
    }

    // Tub across the end, toilet, basin.
    void bathroom(bool publicToilets)
    {
        if (publicToilets) {
            for (int s : wallsFor(0.8f, false)) {
                int n = 0;
                for (float pref : {0.15f, 0.5f, 0.85f})
                    n += wall(make(Fixture::Toilet, 0.42f, 0.7f, 0.8f), s, pref) ? 1 : 0;
                if (n)
                    break;
            }
            for (int s : wallsFor(0.7f, false))
                if (wall(make(Fixture::Vanity, 0.7f, 0.5f, 0.9f), s, 0.5f))
                    break;
            return;
        }
        // The tub along the shorter dimension's end wall if it fits across, else along a long wall.
        const bool tubAcrossU = width() >= 1.55f && width() <= depth();
        const float tubLen = std::min(1.7f, (tubAcrossU ? width() : depth()) - 0.02f);
        if (tubLen >= 1.4f) {
            const std::vector<int> ends = tubAcrossU ? std::vector<int>{1, 0} : std::vector<int>{3, 2};
            for (int s : ends)
                if (wall(make(Fixture::Tub, tubLen, 0.76f, 0.6f), s, 0.5f))
                    break;
        }
        for (int s : wallsFor(0.5f, false))
            if (wall(make(Fixture::Toilet, 0.42f, 0.7f, 0.8f), s, rng.chance(0.5f) ? 0.2f : 0.8f))
                break;
        for (int s : wallsFor(0.65f, false))
            if (wall(make(Fixture::Vanity, 0.65f, 0.48f, 0.9f), s, 0.5f))
                break;
    }

    // A closet: clothes on a rail, or a laundry; a box room: shelves and boxes.
    void closet()
    {
        const bool laundry = room.unit >= 0 && (rng.next() % 3 == 0) && width() * depth() > 2.5f;
        if (laundry) {
            for (int s : wallsFor(1.25f, false))
                if (wall(make(Fixture::Washer, 1.25f, 0.62f, 0.9f), s, 0.5f))
                    break;
            corner(make(FurnitureId::CardboardBox));
            return;
        }
        if (width() * depth() < 2.0f || std::min(width(), depth()) < 1.0f) {
            for (int s : wallsFor(0.8f, false))
                if (wall(make(Fixture::Wardrobe, std::min(wallLength(s), 1.6f), 0.55f, 2.0f), s, 0.5f))
                    break;
            return;
        }
        for (int s : wallsFor(1.0f, false)) {
            if (wall(make(Fixture::Wardrobe, std::min(wallLength(s) - 0.1f, 2.6f), 0.55f, 2.0f), s, 0.5f))
                break;
        }
        for (int s : wallsFor(1.0f, true))
            if (wall(make(FurnitureId::SteelShelves), s, rng.range(0.0f, 1.0f)))
                break;
        corner(make(FurnitureId::CardboardBox));
        corner(make(FurnitureId::Crate));
    }

    void office(bool open)
    {
        if (!open) {
            // A desk facing the door, a chair behind it and two before it, a bookcase.
            Piece desk = make(FurnitureId::OfficeDesk);
            for (int s : wallsFor(desk.size.x, false))
                if (wall(desk, s, 0.5f, 0.75f)) {
                    const Piece d = out.back();
                    at(make(FurnitureId::WoodenChair), d.at - d.front() * (d.size.y * 0.5f + 0.32f), d.facing);
                    const glm::vec2 along{d.front().y, -d.front().x};
                    for (float sgn : {1.0f, -1.0f})
                        at(make(FurnitureId::ModernArmChair), d.at + d.front() * (d.size.y * 0.5f + 0.75f) + along * sgn * 0.45f,
                           opposite(d.facing));
                    break;
                }
            for (int s : wallsFor(1.0f, true))
                if (wall(make(FurnitureId::Bookshelf), s, rng.range(0.1f, 0.9f)))
                    break;
            corner(make(FurnitureId::PlantAnthurium));
            return;
        }
        // Rows of desks back to back, aisles between.
        const bool rowsU = width() >= depth();
        const Piece probe = make(FurnitureId::OfficeDesk);
        const float pitchA = probe.size.x + 0.15f;      // along a row
        const float pitchB = 2.0f * probe.size.y + 1.9f; // a pair of desks plus chairs and an aisle
        const float a0 = rowsU ? in.u0 : in.v0, a1 = rowsU ? in.u1 : in.v1;
        const float b0 = rowsU ? in.v0 : in.u0, b1 = rowsU ? in.v1 : in.u1;
        for (float b = b0 + 1.6f + probe.size.y; b + probe.size.y + 1.1f < b1; b += pitchB)
            for (float a = a0 + 1.0f + probe.size.x * 0.5f; a + probe.size.x * 0.5f < a1 - 1.0f; a += pitchA)
                for (int k = 0; k < 2; ++k) {
                    // Desk k faces away from the pair's middle: its person sits on the outside.
                    const float bb = k == 0 ? b - probe.size.y * 0.5f : b + probe.size.y * 0.5f;
                    const int face = rowsU ? (k == 0 ? 1 : 0) : (k == 0 ? 3 : 2);
                    const glm::vec2 c = rowsU ? glm::vec2(a, bb) : glm::vec2(bb, a);
                    if (at(make(FurnitureId::OfficeDesk), c, opposite(face))) {
                        const Piece d = out.back();
                        at(make(FurnitureId::WoodenChair), d.at - d.front() * (d.size.y * 0.5f + 0.3f), d.facing);
                    }
                }
        for (int s : wallsFor(1.0f, true))
            if (wall(make(FurnitureId::SteelShelves), s, rng.range(0.1f, 0.9f)))
                break;
        corner(make(FurnitureId::PlantCalathea));
        corner(make(FurnitureId::PlantFern));
    }

    // A cafe table with chairs round it, at a point (diners, pizzerias, taverns, bakeries).
    bool cafeTable(glm::vec2 c, FurnitureId chair, int chairs)
    {
        if (!at(make(FurnitureId::RoundTable), c, 0))
            return false;
        const Piece t = out.back();
        const float r = t.size.x * 0.5f + make(chair).size.y * 0.5f - 0.08f;
        const glm::vec2 dirs[4] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}};
        const int faces[4] = {1, 0, 3, 2};
        for (int k = 0; k < std::min(chairs, 4); ++k)
            at(make(chair), t.at + dirs[k] * r, faces[k]);
        return true;
    }
    // A long counter along a wall (`off` out from it: a bar), stools in front.
    bool barCounter(float len, float off, FurnitureId stool, int pref)
    {
        for (int s : wallsFor(len + 0.4f, false)) {
            if (s == 0)
                continue; // the street wall is glass
            if (!wall(make(Fixture::Counter, len, 0.62f, kBarTop), s, pref == 0 ? 0.3f : 0.7f, off))
                continue;
            const Piece c = out.back();
            const glm::vec2 f = c.front(), along{f.y, -f.x};
            const int n = std::max(1, int((len - 0.3f) / 0.65f));
            for (int k = 0; k < n; ++k) {
                const float a = (float(k) + 0.5f) / float(n) - 0.5f;
                at(make(stool), c.at + along * (a * len) + f * (c.size.y * 0.5f + kBarStoolOut), c.facing ^ 1);
            }
            if (off > 0.5f) // the back-bar: shelves of bottles against the wall behind
                wall(make(Fixture::WallShelf, len, 0.4f, 2.0f), s, pref == 0 ? 0.3f : 0.7f);
            return true;
        }
        return false;
    }
    // Tables in the front half (by the window), on a grid.
    void cafeTables(FurnitureId chair, int chairs, float pitch = 1.9f)
    {
        for (float v = in.v0 + 1.3f; v < in.v0 + depth() * 0.6f; v += pitch)
            for (float u = in.u0 + 1.0f; u < in.u1 - 0.9f; u += pitch)
                cafeTable({u, v}, chair, chairs);
    }

    void shopFloor()
    {
        const Business biz = businessFor(p, room.unit);
        switch (biz) {
        case Business::Lounge:
            // A long bar, low lounge seating in the front window, room to stand.
            barCounter(std::min(std::max(width(), depth()) - 1.5f, 6.5f), 0.95f, FurnitureId::BarStool, 1);
            for (int s : {1, 3})
                wall(make(FurnitureId::SofaChesterfield), s, 0.2f, 0.4f);
            for (int k = 0; k < 2; ++k)
                wall(make(FurnitureId::LoungeChair), 0, 0.25f + 0.5f * float(k), 0.2f);
            corner(make(FurnitureId::PlantAnthurium));
            return;
        case Business::Takeout:
            // The order counter across the room, the kitchen behind it, a ledge and stools in the window.
            barCounter(std::min(width() - 1.0f, 4.0f), 0.0f, FurnitureId::MetalStool, 0);
            for (int k = 0; k < 3; ++k)
                wall(make(FurnitureId::MetalStool), 0, 0.2f + 0.3f * float(k), 0.15f);
            wall(make(Fixture::WallShelf, std::min(wallLength(2) - 1.0f, 3.0f), 0.45f, 2.0f), 2, 0.5f);
            return;
        case Business::Tattoo: {
            // Work chairs along a side wall with a shelf of inks, a flash wall, the waiting couch by the window.
            for (int s : wallsFor(3.0f, false)) {
                if (s == 0)
                    continue;
                const float len = std::min(wallLength(s) - 0.8f, 5.0f);
                const int chairs = std::max(1, int(len / 2.2f));
                for (int k = 0; k < chairs; ++k)
                    wall(make(FurnitureId::ModernArmChair), s, (float(k) + 0.5f) / float(chairs), 0.9f);
                wall(make(Fixture::WallShelf, len, 0.3f, 1.2f), s, 0.5f);
                break;
            }
            wall(make(FurnitureId::Sofa), 0, 0.5f, 0.2f);
            for (int s : wallsFor(1.8f, false))
                if (s != 0 && wall(make(Fixture::Counter, 1.6f, 0.6f, 1.0f), s, 0.15f, 0.6f))
                    break;
            corner(make(FurnitureId::PlantFern));
            return;
        }
        case Business::Tavern:
            barCounter(std::min(std::max(width(), depth()) - 2.0f, 5.5f), 0.95f, FurnitureId::BarStool, 1);
            cafeTables(FurnitureId::WoodenChair, 3);
            return;
        case Business::Diner:
        case Business::Pizzeria:
            barCounter(std::min(std::max(width(), depth()) - 2.5f, 4.5f), 0.0f, FurnitureId::BarStool, 1);
            cafeTables(biz == Business::Diner ? FurnitureId::DiningChair : FurnitureId::WoodenChair, 4);
            return;
        case Business::Bakery:
            barCounter(std::min(width() - 1.5f, 3.2f), 0.0f, FurnitureId::MetalStool, 1);
            for (int s : {1, 2, 3})
                if (wall(make(Fixture::WallShelf, std::min(wallLength(s) - 1.0f, 3.0f), 0.45f, 2.0f), s, 0.5f))
                    break;
            cafeTables(FurnitureId::WoodenChair, 2, 2.1f);
            return;
        case Business::Barber: {
            // Chairs facing a long mirror wall, a waiting bench by the window.
            for (int s : wallsFor(3.0f, false)) {
                if (s == 0)
                    continue;
                const float len = std::min(wallLength(s) - 0.8f, 6.0f);
                const int chairs = std::max(1, int(len / 1.6f));
                for (int k = 0; k < chairs; ++k)
                    if (wall(make(FurnitureId::ModernArmChair), s, (float(k) + 0.5f) / float(chairs), 0.75f))
                        out.back().facing ^= 1; // facing the mirror
                wall(make(Fixture::WallShelf, len, 0.3f, 1.0f), s, 0.5f);
                break;
            }
            for (int k = 0; k < 3; ++k)
                wall(make(FurnitureId::WoodenChair), 0, 0.2f + 0.3f * float(k), 0.15f);
            corner(make(FurnitureId::PlantFern));
            return;
        }
        case Business::Laundromat: {
            for (int s : {1, 2, 3})
                for (float pref = 0.05f; pref <= 0.951f; pref += 0.15f)
                    wall(make(Fixture::Washer, 1.25f, 0.62f, 0.9f), s, pref);
            Piece table = make(FurnitureId::IndustrialTable);
            at(table, in.centre(), 0);
            for (int k = 0; k < 4; ++k)
                wall(make(FurnitureId::WoodenChair), 0, 0.15f + 0.22f * float(k), 0.1f);
            return;
        }
        case Business::Boutique: {
            for (int s : {1, 2, 3})
                for (float pref : {0.2f, 0.8f})
                    wall(make(Fixture::Wardrobe, 1.6f, 0.6f, 1.9f), s, pref);
            for (int s : wallsFor(1.8f, false))
                if (s != 0 && wall(make(Fixture::Counter, 1.6f, 0.6f, 1.0f), s, 0.5f, 0.6f))
                    break;
            at(make(FurnitureId::Ottoman), in.centre(), 0);
            corner(make(FurnitureId::PlantCalathea));
            return;
        }
        default:
            break;
        }
        // Stores: the counter by the door (a pharmacy's at the back), the shelving in rows behind.
        const float counterPref = biz == Business::Pharmacy ? 0.9f : 0.15f;
        for (int s : wallsFor(1.8f, false))
            if (s != 0 && wall(make(Fixture::Counter, 1.8f, 0.6f, 1.0f), s, counterPref, 0.9f))
                break;
        const bool rowsV = depth() >= width();
        const float a0 = rowsV ? in.v0 + 2.2f : in.u0 + 1.0f, a1 = rowsV ? in.v1 - 1.0f : in.u1 - 1.0f;
        const float b0 = rowsV ? in.u0 : in.v0 + 2.2f, b1 = rowsV ? in.u1 : in.v1;
        const float len = std::min(a1 - a0, 3.6f);
        if (len > 1.2f)
            for (float b = b0 + 1.3f; b + 0.45f < b1 - 1.1f; b += 1.9f)
                at(make(Fixture::ShopShelf, len, 0.9f, 1.6f), rowsV ? glm::vec2(b, (a0 + a1) * 0.5f) : glm::vec2((a0 + a1) * 0.5f, b), rowsV ? 2 : 0);
        for (int s : {1, 2, 3})
            wall(make(Fixture::WallShelf, std::min(wallLength(s) - 1.0f, 4.0f), 0.45f, 2.0f), s, 0.5f);
    }

    void storeRoom()
    {
        for (int s : wallsFor(1.0f, true)) {
            for (float pref : {0.1f, 0.5f, 0.9f})
                wall(make(FurnitureId::SteelShelves), s, pref);
        }
        for (int k = 0; k < 3; ++k)
            corner(make(k == 1 ? FurnitureId::Crate : FurnitureId::CardboardBox));
    }

    void warehouse()
    {
        const bool rowsV = depth() >= width();
        const float a0 = rowsV ? in.v0 + 1.5f : in.u0 + 1.5f, a1 = rowsV ? in.v1 - 1.5f : in.u1 - 1.5f;
        const float b0 = rowsV ? in.u0 : in.v0, b1 = rowsV ? in.u1 : in.v1;
        const float len = std::min(a1 - a0, 12.0f);
        if (len > 2.5f)
            for (float b = b0 + 0.6f; b + 0.6f < b1; b += 4.2f)
                at(make(Fixture::PalletRack, len, 1.1f, 4.2f), rowsV ? glm::vec2(b, (a0 + a1) * 0.5f) : glm::vec2((a0 + a1) * 0.5f, b),
                   rowsV ? 2 : 0);
        for (int k = 0; k < 4; ++k)
            corner(make(k % 2 ? FurnitureId::Crate : FurnitureId::CardboardBox));
        corner(make(FurnitureId::ToolCart));
    }

    // A hand-built piece by name (the garage set), else `fallback`.
    Piece named(const char* prefix, FurnitureId fallback) const
    {
        Piece pc = make(fallback);
        const FurnitureId id = handBuiltNamed(prefix, hashOf(lookSeed, ++made, 0x6A7A));
        if (id != FurnitureId::Count) {
            pc.look = id;
            const glm::vec3 sz = furnitureSize(id);
            pc.size = {sz.x, sz.z};
            pc.height = sz.y;
        }
        return pc;
    }

    // A motor workshop: car bays down the floor, each with a job half done (a car's worth of stands,
    // a jack and a creeper; an engine out on its stand; a wheel change), tool chests and benches
    // along the walls by the bays, the compressor, shelving, wheels and drums in the corners.
    bool garage()
    {
        const bool longU = width() >= depth();
        const float L = longU ? width() : depth(), S = longU ? depth() : width();
        const float bayL = 5.2f, bayW = 2.6f;
        if (L < bayL + 1.6f || S < bayW + 2.4f)
            return false;
        const glm::vec2 c = in.centre(), al = longU ? glm::vec2(1, 0) : glm::vec2(0, 1), ac(al.y, al.x);
        const int alongFacing = longU ? 2 : 0, acrossFacing = longU ? 0 : 2;
        // Bays side by side across the long way (3.6 m apart), in one or two rows.
        const int across = std::max(1, std::min(6, int((L - 1.6f) / 3.8f)));
        const int rows = S >= 15.0f ? 2 : 1;
        for (int r = 0; r < rows; ++r)
            for (int k = 0; k < across; ++k) {
                const float a = (float(k) + 0.5f) / float(across) - 0.5f;
                const glm::vec2 bc = c + al * (a * (L - 1.6f)) + ac * (rows == 2 ? (r ? 1.0f : -1.0f) * S * 0.24f : 0.0f);
                // A bay runs across the room (cars nose in from the aisle).
                const int job = int(hashOf(p.seed, uint64_t(index), r * 8 + k) % 4);
                if (job == 3)
                    continue; // an empty bay, waiting for the next car
                if (job == 0) {
                    for (float sa : {-1.0f, 1.0f})
                        for (float sc : {-1.0f, 1.0f})
                            at(named("jack_stands", FurnitureId::Toolbox), bc + ac * (sa * 1.35f) + al * (sc * 0.75f), acrossFacing);
                    at(named("creeper", FurnitureId::Crate), bc + al * (bayW * 0.5f + 0.3f), alongFacing);
                } else if (job == 1) {
                    at(named("engine_stand", FurnitureId::ToolCart), bc + al * 0.2f, alongFacing);
                    at(named("creeper", FurnitureId::Crate), bc - ac * 1.4f, alongFacing);
                } else {
                    at(named("wheel_stack", FurnitureId::CardboardBox), bc + al * (bayW * 0.5f + 0.4f), acrossFacing);
                    for (float sa : {-1.0f, 1.0f})
                        at(named("jack_stands", FurnitureId::Toolbox), bc + ac * (sa * 1.35f) - al * 0.75f, acrossFacing);
                }
                at(named("floor_jack", FurnitureId::ToolCart), bc - ac * (bayL * 0.5f - 0.3f), rows == 2 && r == 0 ? (longU ? 1 : 3) : (longU ? 0 : 2));
                at(named("work_light", FurnitureId::ToolCart), bc - al * (bayW * 0.5f + 0.35f) + ac * 1.2f, alongFacing);
            }
        // The walls: a tool chest and a bench per bay along the long walls, the compressor, shelving.
        for (int s : {longU ? 0 : 2, longU ? 1 : 3})
            for (int k = 0; k < across; ++k) {
                const float pref = (float(k) + 0.5f) / float(across);
                if (!wall(make(FurnitureId::ToolChest), s, std::max(0.0f, pref - 0.06f)))
                    wall(make(FurnitureId::IndustrialTable), s, pref);
            }
        for (int s : wallsFor(0.8f, true))
            if (wall(named("air_compressor", FurnitureId::ToolCart), s, 0.9f))
                break;
        int shelves = 0;
        for (int s : wallsFor(1.0f, true))
            if (wall(make(FurnitureId::SteelShelves), s, 0.5f) && ++shelves >= 2)
                break;
        corner(named("wheel_stack", FurnitureId::CardboardBox));
        corner(named("oil_drum", FurnitureId::Crate));
        corner(named("oil_drum", FurnitureId::Crate));
        corner(named("wheel_stack", FurnitureId::CardboardBox));
        return true;
    }

    void workshop()
    {
        // Half the workshops on a street are motor shops.
        // (A big old factory floor is a body shop.)
        if ((hashOf(p.seed, uint64_t(index), 0x6A7A6E) % 2 == 0 || width() * depth() > 400.0f) && garage())
            return;
        Piece bench = make(FurnitureId::IndustrialTable);
        if (at(bench, in.centre(), 0)) {
            const Piece b = out.back();
            for (float sgn : {1.0f, -1.0f})
                at(make(FurnitureId::MetalStool), b.at + glm::vec2(0.0f, sgn * (b.size.y * 0.5f + 0.35f)), sgn > 0 ? 1 : 0);
        }
        for (int s : wallsFor(1.0f, true))
            if (wall(make(FurnitureId::SteelShelves), s, 0.3f))
                break;
        for (int s : wallsFor(0.8f, false))
            if (wall(make(FurnitureId::ToolChest), s, 0.7f))
                break;
        corner(make(FurnitureId::ToolCart));
    }

    void loft()
    {
        // Sleeping at the back, sitting at the front, the kitchen along a side.
        kitchen(false);
        bedroom(false);
        livingRoom();
        diningRoom(FurnitureId::WoodenChair, false);
    }

    void lobby()
    {
        for (int s : wallsFor(2.0f, false))
            if (s != 0 && wall(make(Fixture::Counter, 2.2f, 0.7f, 1.1f), s, 0.5f, 0.8f))
                break;
        Piece sofa = make(styled({FurnitureId::SofaChesterfield, FurnitureId::SofaSectional}, 0));
        for (int s : wallsFor(sofa.size.x, false))
            if (wall(sofa, s, 0.3f)) {
                const Piece sf = out.back();
                at(make(styled({FurnitureId::CoffeeTable, FurnitureId::ModernCoffeeTable, FurnitureId::IndustrialTable}, 0)), sf.at + sf.front() * (sf.size.y * 0.5f + 0.45f + 0.3f), sf.facing);
                break;
            }
        corner(make(FurnitureId::PlantFern));
        corner(make(FurnitureId::PlantAnthurium));
        mailboxes();
    }

    void mailboxes()
    {
        // On a side wall near the street door.
        for (int s : {2, 3, 1})
            if (wall(make(Fixture::Mailboxes, 0.9f, 0.14f, 1.6f), s, s == 1 ? 0.5f : 0.0f))
                return;
    }

    void porch()
    {
        corner(make(FurnitureId::WoodenChair));
        corner(make(FurnitureId::WoodenChair));
        corner(make(FurnitureId::PlantFern));
    }

    void utility()
    {
        for (int s : wallsFor(1.2f, false))
            if (wall(make(Fixture::Boiler, 1.2f, 1.0f, 1.9f), s, 0.5f))
                break;
        for (int s : wallsFor(1.0f, true))
            if (wall(make(FurnitureId::SteelShelves), s, 0.8f))
                break;
        corner(make(FurnitureId::Toolbox));
    }

    // One of these hand-built pieces (only installed ones count), in a free corner or against a
    // wall; nothing when none is installed. `salt` keeps the picks in one room apart.
    bool decor(std::initializer_list<const char*> names, int salt, bool againstWall = false)
    {
        std::vector<FurnitureId> ids;
        int k = 0;
        for (const char* n : names) {
            const FurnitureId id = handBuiltNamed(n, hashOf(lookSeed, uint64_t(salt), k++));
            if (id != FurnitureId::Count)
                ids.push_back(id);
        }
        if (ids.empty())
            return false;
        const uint64_t h = hashOf(lookSeed, 0xDEC0, salt);
        const FurnitureId id = ids[size_t(h % ids.size())];
        Piece pc = make(furnitureLike(id));
        pc.look = id;
        const glm::vec3 sz = furnitureSize(id);
        pc.size = {sz.x, sz.z};
        pc.height = sz.y;
        if (againstWall) {
            for (int s : wallsFor(pc.size.x + 0.2f, pc.height > 1.0f))
                if (wall(pc, s, 0.1f + 0.8f * float((h >> 8) % 100) / 100.0f))
                    return true;
            return false;
        }
        return corner(pc);
    }
    bool chance(int salt, float p01) const { return float(hashOf(lookSeed, 0xC4A, salt) % 1000u) < p01 * 1000.0f; }

    // The things a room has that no layout rule asks for: a jukebox in a tavern, a longcase clock in a
    // classic parlour, a water cooler in a break room. Only the hand-built ones (vvslov's packs): with
    // none installed, the room stays as it was.
    void extras()
    {
        const RoomContext& c = context();
        if (c.squat || c.upkeep == Upkeep::Derelict)
            return;
        using St = Style;
        switch (room.kind) {
        case RoomKind::Living: {
            const Household h = room.unit >= 0 ? householdFor(p, room.unit) : Household{};
            switch (c.style) {
            case St::Classic: decor({"longcase_clock", "telescope_brass"}, 1); break;
            case St::Glam: decor({"torchiere_lamp_black", "bar_cart"}, 1); break;
            case St::MidCentury: decor({"tripod_floor_lamp_oak", "telescope_navy"}, 1); break;
            case St::Modern: decor({"arc_floor_lamp_white", "aquarium_white"}, 1); break;
            case St::Rustic: decor({"whiskey_barrel_cabinet", "monstera_plant"}, 1); break;
            case St::Industrial: decor({"tripod_floor_lamp_black", "monstera_plant"}, 1); break;
            default: break;
            }
            if (h.gamer && h.wealth > 0.45f)
                decor({"arcade_cabinet_purple", "arcade_cabinet_yellow", "pinball_machine_blue", "pinball_machine_red"}, 2, true);
            if (h.musician)
                decor(c.upkeep >= Upkeep::Kept ? std::initializer_list<const char*>{"upright_piano_black", "upright_piano_mahogany"}
                                               : std::initializer_list<const char*>{"guitar_amp_black", "guitar_amp_cream"},
                      3, true);
            if (h.pet && chance(4, 0.3f))
                decor({"aquarium_black", "aquarium_white"}, 4, true);
            break;
        }
        case RoomKind::Bedroom: {
            const Household h = room.unit >= 0 ? householdFor(p, room.unit) : Household{};
            if (c.kids) {
                if (h.musician || chance(5, 0.15f))
                    decor({"drum_kit_blue", "drum_kit_red", "drum_kit_walnut"}, 5);
                break;
            }
            if (c.style == St::Classic || c.style == St::Glam)
                decor({"mirror_cheval_oval"}, 6);
            if (h.fit)
                decor({"exercise_bike_red", "exercise_bike_blue"}, 7);
            break;
        }
        case RoomKind::Kitchen: decor({"pedal_bin_steel", "pedal_bin_cream", "pedal_bin_red"}, 8); break;
        case RoomKind::Bath: decor({"wicker_hamper_natural", "wicker_hamper_white"}, 9); break;
        case RoomKind::Hall:
            if (room.unit >= 0 && (c.style == St::Classic || c.style == St::Rustic))
                decor({"oak_hall_tree"}, 10, true);
            break;
        case RoomKind::Breakroom:
            decor({"water_cooler_black", "water_cooler_white"}, 11);
            decor({"soda_machine_blue", "soda_machine_orange"}, 12, true);
            break;
        case RoomKind::Workshop:
        case RoomKind::Warehouse:
            decor({"gym_steel_locker"}, 13, true);
            decor({"garage_truck_bench"}, 14, true);
            break;
        case RoomKind::ShopFloor:
            switch (businessFor(p, room.unit)) {
            case Business::Tavern:
                decor({"jukebox_aqua", "jukebox_amber"}, 15, true);
                decor({"pinball_machine_blue", "pinball_machine_red", "arcade_cabinet_purple", "arcade_cabinet_yellow"}, 16, true);
                break;
            case Business::Diner:
                decor({"jukebox_aqua", "jukebox_amber"}, 15, true);
                decor({"gumball_machine_red", "gumball_machine_green", "gumball_machine_yellow"}, 17);
                break;
            case Business::Pizzeria:
            case Business::Takeout:
                decor({"soda_machine_blue", "soda_machine_orange"}, 12, true);
                decor({"arcade_cabinet_purple", "arcade_cabinet_yellow"}, 16);
                break;
            case Business::Lounge:
                decor({"upright_piano_black", "upright_piano_mahogany"}, 3, true);
                decor({"bar_cart"}, 18);
                break;
            case Business::Laundromat:
                decor({"soda_machine_blue", "soda_machine_orange"}, 12, true);
                decor({"gumball_machine_red", "gumball_machine_green", "gumball_machine_yellow"}, 17);
                decor({"pinball_machine_blue", "pinball_machine_red"}, 16);
                break;
            case Business::CornerStore:
            case Business::Liquor:
                decor({"gumball_machine_red", "gumball_machine_green", "gumball_machine_yellow"}, 17);
                decor({"soda_machine_blue", "soda_machine_orange"}, 12, true);
                break;
            case Business::Barber:
            case Business::Tattoo:
                decor({"water_cooler_black", "water_cooler_white"}, 11);
                break;
            default:
                break;
            }
            break;
        case RoomKind::Lobby:
            if (c.style == St::Classic || p.use == buildings::Use::Hotel)
                decor({"longcase_clock"}, 1);
            break;
        default:
            break;
        }
    }

    void furnish()
    {
        switch (room.kind) {
        case RoomKind::Living: livingRoom(); break;
        case RoomKind::Bedroom: bedroom(false); break;
        case RoomKind::HotelRoom: bedroom(true); break;
        case RoomKind::Dining: diningRoom(); break;
        case RoomKind::Kitchen: kitchen(); break;
        case RoomKind::Bath: bathroom(false); break;
        case RoomKind::Washroom: bathroom(true); break;
        case RoomKind::Closet: closet(); break;
        case RoomKind::OpenOffice: office(true); break;
        case RoomKind::Office: office(false); break;
        case RoomKind::BackOffice: office(false); break;
        case RoomKind::Meeting: diningRoom(FurnitureId::ModernArmChair, false); break;
        case RoomKind::Breakroom:
            kitchen(false);
            diningRoom(FurnitureId::WoodenChair, false);
            break;
        case RoomKind::ShopFloor: shopFloor(); break;
        case RoomKind::StockRoom: storeRoom(); break;
        case RoomKind::Warehouse: warehouse(); break;
        case RoomKind::Workshop: workshop(); break;
        case RoomKind::Loft: loft(); break;
        case RoomKind::Lobby: lobby(); break;
        case RoomKind::Porch: porch(); break;
        case RoomKind::Utility: utility(); break;
        case RoomKind::StairHall:
        case RoomKind::Vestibule:
            if (room.floor == 0 && p.streetDoor >= 0) {
                const Door& sd = p.doors[size_t(p.streetDoor)];
                if (sd.a == index)
                    mailboxes();
            }
            break;
        default: break;
        }
    }
};

// Stair flights and landings: nothing stands on them (mailboxes hang on the wall above the floor).
bool onStairs(const FloorPlan& p, const Piece& pc)
{
    for (const Stair& s : p.stairs)
        if ((s.floor == pc.floor || s.floor + 1 == pc.floor) && overlaps(pc.rect(), s.hall) && pc.fixture != Fixture::Mailboxes)
            return true;
    return false;
}

} // namespace

std::vector<Piece> furnishRoom(const FloorPlan& plan, int room, uint64_t seed)
{
    if (room < 0 || size_t(room) >= plan.rooms.size())
        return {};
    Layout l(plan, room, seed);
    l.furnish();
    l.extras();
    std::vector<Piece> out;
    for (const Piece& pc : l.out)
        if (!onStairs(plan, pc))
            out.push_back(pc);
    return out;
}

std::vector<Piece> furnishLived(const FloorPlan& plan, uint64_t seed)
{
    std::vector<Piece> out;
    for (size_t i = 0; i < plan.rooms.size(); ++i) {
        std::vector<Piece> r = furnishRoom(plan, int(i), seed);
        out.insert(out.end(), r.begin(), r.end());
    }
    return out;
}

bool builtIn(Fixture f)
{
    switch (f) {
    case Fixture::KitchenRun: case Fixture::Tub: case Fixture::Toilet: case Fixture::Vanity: case Fixture::Mailboxes:
    case Fixture::ShopShelf: case Fixture::WallShelf: case Fixture::Counter: case Fixture::PalletRack: case Fixture::Boiler:
        return true; // they stay when the people go
    default:
        return false; // furniture, rugs, the TV, the washer, the clothes in the closet: theirs
    }
}

std::vector<Piece> furnishPlan(const FloorPlan& plan, uint64_t seed)
{
    std::vector<Piece> lived = furnishLived(plan, seed);
    // I11b: empty and burnt units keep only what's built in. A long-derelict
    // flat keeps the odd thing nobody wanted (an old chair, a bare mattress).
    std::vector<Piece> out;
    out.reserve(lived.size());
    for (const Piece& pc : lived) {
        const int unit = pc.room >= 0 ? plan.rooms[size_t(pc.room)].unit : -1;
        const Condition c = unitCondition(plan, unit);
        if (c.burnt) {
            if (builtIn(pc.fixture))
                out.push_back(pc);
            continue;
        }
        if (c.vacant && !builtIn(pc.fixture)) {
            if (c.upkeep == Upkeep::Derelict && hashOf(pc.seed, 0xAB4D) % 100u < 18u)
                out.push_back(pc);
            continue;
        }
        out.push_back(pc);
    }
    return out;
}

std::vector<std::string> checkFurnishing(const FloorPlan& plan, const std::vector<Piece>& pieces)
{
    std::vector<std::string> out;
    char buf[256];
    auto fail = [&](const char* fmt, auto... args) {
        std::snprintf(buf, sizeof buf, fmt, args...);
        out.emplace_back(buf);
    };
    auto name = [](const Piece& p) { return p.fixture == Fixture::None ? furnitureInfo(p.model).name : fixtureName(p.fixture); };
    // Per room: inside, apart, doors clear, windows clear, walkable.
    std::vector<std::vector<Piece>> byRoom(plan.rooms.size());
    for (const Piece& p : pieces)
        if (p.room >= 0 && size_t(p.room) < plan.rooms.size())
            byRoom[size_t(p.room)].push_back(p);
        else
            fail("a %s has no room", name(p));
    for (size_t ri = 0; ri < byRoom.size(); ++ri) {
        const std::vector<Piece>& list = byRoom[ri];
        if (list.empty())
            continue;
        Layout l(plan, int(ri), 0);
        const Room& room = plan.rooms[ri];
        for (size_t i = 0; i < list.size(); ++i) {
            const Piece& p = list[i];
            const Rect r = p.rect();
            if (!inside(r, l.in, 0.01f))
                fail("%s in room %zu (%s) pokes through a wall", name(p), ri, roomName(room.kind));
            for (const Rect& z : l.doorZones)
                if (overlaps(r, z, -0.01f))
                    fail("%s in room %zu (%s) blocks a door", name(p), ri, roomName(room.kind));
            if (p.height > 1.0f && p.fixture != Fixture::Rug && p.fixture != Fixture::Mailboxes)
                for (const Rect& z : l.tallZones)
                    if (overlaps(r, z, -0.01f))
                        fail("%s in room %zu (%s) stands across a window", name(p), ri, roomName(room.kind));
            for (size_t j = i + 1; j < list.size(); ++j)
                if ((p.fixture == Fixture::Rug) == (list[j].fixture == Fixture::Rug) && overlaps(r, list[j].rect(), -0.01f) &&
                    !(tucks(p) && isTable(list[j])) && !(tucks(list[j]) && isTable(p)))
                    fail("%s and %s overlap in room %zu (%s)", name(p), name(list[j]), ri, roomName(room.kind));
        }
        if (!l.walkable(list))
            fail("room %zu (%s): can't get round the furniture", ri, roomName(room.kind));
    }
    return out;
}

RoomRules roomRules(const FloorPlan& plan, int room)
{
    Layout l(plan, room, 0);
    RoomRules r;
    r.in = l.in;
    r.doorZones = l.doorZones;
    r.tallZones = l.tallZones;
    r.lowZones = l.lowZones;
    for (const WindowSpan& w : l.windows)
        r.windows.push_back({w.side, w.t0, w.t1});
    const Room& rm = plan.rooms[size_t(room)];
    for (const Door& d : plan.doors) {
        if (d.floor != rm.floor || (d.a != room && d.b != room))
            continue;
        int side;
        if (d.alongU)
            side = rm.r.centre().y > d.line ? 0 : 1;
        else
            side = rm.r.centre().x > d.line ? 2 : 3;
        r.doors.push_back({side, d.t0, d.t1});
    }
    return r;
}

bool walkableWith(const FloorPlan& plan, int room, const std::vector<Piece>& pieces, const std::vector<Rect>& extra)
{
    Layout l(plan, room, 0);
    return l.walkable(pieces, extra);
}

bool pieceTucks(const Piece& p) { return tucks(p); }

} // namespace sandbox::interiors
