#include "interiors/FloorPlan.h"

#include "Random.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <queue>

namespace sandbox::interiors {

using buildings::Use;

const char* roomName(RoomKind k)
{
    static const char* names[] = {"stair hall", "vestibule",   "hall",       "corridor",  "living room", "dining room",
                                  "kitchen",    "bedroom",     "bathroom",   "closet",    "back porch",  "lobby",
                                  "open office","office",      "meeting room","break room","washroom",   "shop floor",
                                  "stock room", "back office", "hotel room", "loft",      "workshop",    "warehouse",
                                  "utility room","lift shaft", "light court"};
    static_assert(sizeof(names) / sizeof(names[0]) == size_t(RoomKind::Count));
    return names[size_t(k)];
}

bool habitable(RoomKind k)
{
    switch (k) {
    case RoomKind::Living:
    case RoomKind::Dining:
    case RoomKind::Bedroom:
    case RoomKind::OpenOffice:
    case RoomKind::Office:
    case RoomKind::HotelRoom:
    case RoomKind::Loft:
        return true;
    default:
        return false;
    }
}

bool plannable(Use use)
{
    switch (use) {
    case Use::TwoFlat:
    case Use::Greystone:
    case Use::Walkup:
    case Use::MixedUse:
    case Use::Apartments:
    case Use::Office:
    case Use::Hotel:
    case Use::Loft:
    case Use::Warehouse:
        return true;
    default:
        return false;
    }
}

int FloorPlan::roomAt(int floor, glm::vec2 p) const
{
    for (size_t i = 0; i < rooms.size(); ++i)
        if (rooms[i].floor == floor && rooms[i].r.contains(p))
            return int(i);
    return -1;
}

std::vector<float> windowCentres(const Shell& shell, int side, int floor)
{
    std::vector<float> out;
    if (floor < 0 || floor >= 32 || !(shell.windows[side] & (1u << floor)))
        return out;
    const int n = std::max(1, shell.bays[side]);
    const float bay = shell.bay(side);
    const float half = std::min(shell.windowW, bay - 0.5f) * 0.5f;
    for (int b = 0; b < n; ++b)
        if (bay * (float(b) + 0.5f) + half < shell.sideLength(side) - 0.3f) // past a cut-off plan: not ours
            out.push_back(bay * (float(b) + 0.5f));
    return out;
}

Rect innerRect(const FloorPlan& p, const Rect& r)
{
    const float e = 0.03f;
    Rect o = r;
    o.u0 += r.u0 < e ? kOuterWallInset : kPartitionHalf;
    o.v0 += r.v0 < e ? kOuterWallInset : kPartitionHalf;
    o.u1 -= r.u1 > p.shell.W - e ? kOuterWallInset : kPartitionHalf;
    o.v1 -= r.v1 > p.shell.D - e ? kOuterWallInset : kPartitionHalf;
    return o;
}

std::vector<float> courtWindows(const FloorPlan& p, int index, int side)
{
    std::vector<float> out;
    if (side < 2 || index < 0 || size_t(index) >= p.rooms.size())
        return out; // court windows are in the walls along v (the court runs back along a side wall)
    const Room& r = p.rooms[size_t(index)];
    const bool court = r.kind == RoomKind::LightCourt;
    const float line = side == 2 ? r.r.u0 : r.r.u1;
    const float bay = p.shell.bay(2);
    const float half = std::min(p.shell.windowW, bay - 0.5f) * 0.5f;
    for (const Room& o : p.rooms) {
        if (o.floor != r.floor || &o == &r || (o.kind == RoomKind::LightCourt) == court)
            continue;
        const float oline = side == 2 ? o.r.u1 : o.r.u0;
        if (std::abs(oline - line) > 0.03f)
            continue;
        const float a = std::max(r.r.v0, o.r.v0) + 0.12f, b = std::min(r.r.v1, o.r.v1) - 0.12f;
        for (int k = int(std::floor(a / bay)); k <= int(std::ceil(b / bay)); ++k) {
            const float c = bay * (float(k) + 0.5f);
            if (c - half >= a && c + half <= b)
                out.push_back(c);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

void windowSpan(const FloorPlan& plan, int floor, float& y0, float& y1)
{
    const Shell& s = plan.shell;
    const float h = plan.storeyHeight(floor);
    y0 = s.sill;
    y1 = std::min(s.sill + s.windowH, h - s.headroom);
}

const char* upkeepName(Upkeep u)
{
    switch (u) {
    case Upkeep::Derelict: return "derelict";
    case Upkeep::Rundown: return "run-down";
    case Upkeep::Worn: return "worn";
    case Upkeep::Kept: return "kept";
    case Upkeep::Smart: return "smart";
    case Upkeep::Luxury: return "luxury";
    default: return "?";
    }
}

Condition unitCondition(const FloorPlan& plan, int unit)
{
    Condition c = plan.condition;
    if (unit < 0 || c.burnt)
        return c;
    Random r(hashOf(plan.seed, 0xC0D1, uint64_t(unit + 1)));
    if (c.upkeep == Upkeep::Derelict) {
        c.vacant = !r.chance(0.12f); // a squat now and then
        return c;
    }
    const float roll = r.unit();
    int step = 0;
    if (roll < 0.12f)
        step = -1; // let go
    else if (roll > 0.86f)
        step = 1;  // just done up
    const int u = std::clamp(int(c.upkeep) + step, int(Upkeep::Rundown), int(Upkeep::Luxury));
    c.upkeep = Upkeep(u);
    c.grime = std::clamp(c.grime + float(-step) * 0.2f + r.range(-0.1f, 0.1f), 0.0f, 1.0f);
    c.vacant = r.chance(c.upkeep == Upkeep::Rundown ? 0.1f : 0.04f); // between tenants
    return c;
}

namespace {

constexpr float kWall = 0.12f;        // partition thickness
constexpr float kHall = 1.15f;        // a flat's hall (clear ~1.0 m)
constexpr float kMaxRise = 0.185f;    // Redline's own stair riser limit (code allows 0.197)
constexpr float kTread = 0.28f;

float windowWidth(const Shell& s, int side)
{
    return std::min(s.windowW, s.bay(side) - 0.5f);
}

// Building a plan: rooms, then the doors between them.
class Planner {
public:
    Planner(FloorPlan& plan, uint64_t seed) : p(plan), rng(seed)
    {
        bu = p.shell.bay(0);
        bv = p.shell.bay(2);
    }

    FloorPlan& p;
    Random rng;
    float bu = 3.0f, bv = 3.0f; // the window grid along u (front) and v (sides)

    float W() const { return p.shell.W; }
    float D() const { return p.shell.D; }
    // Snap a length along v to whole side bays (at least one).
    float baysV(float metres) const { return std::max(1.0f, std::round(metres / bv)) * bv; }
    float baysVUp(float metres) const { return std::max(1.0f, std::ceil(metres / bv - 0.02f)) * bv; }

    int room(int floor, Rect r, RoomKind kind, int unit = -1)
    {
        p.rooms.push_back({r, floor, kind, unit});
        return int(p.rooms.size()) - 1;
    }

    int unit(UnitKind kind, int floor, const std::string& label, int bedrooms = 0)
    {
        Unit u;
        u.id = int(p.units.size());
        u.kind = kind;
        u.floor = floor;
        u.label = label;
        u.bedrooms = bedrooms;
        p.units.push_back(u);
        return u.id;
    }

    // Puts a door on the line two rooms share. `where` 0..1 along the
    // shared stretch (-1: near the end closest to room a's centre).
    int connect(int a, int b, DoorKind kind, float where = -1.0f, float width = 0.0f)
    {
        const Room& A = p.rooms[size_t(a)];
        const Room& B = p.rooms[size_t(b)];
        if (A.floor != B.floor)
            return -1;
        Door d;
        d.floor = A.floor;
        d.a = a;
        d.b = b;
        d.kind = kind;
        float lo, hi;
        const float eps = 0.02f;
        if (std::abs(A.r.v1 - B.r.v0) < eps || std::abs(A.r.v0 - B.r.v1) < eps) {
            d.alongU = true;
            d.line = std::abs(A.r.v1 - B.r.v0) < eps ? A.r.v1 : A.r.v0;
            lo = std::max(A.r.u0, B.r.u0);
            hi = std::min(A.r.u1, B.r.u1);
        } else if (std::abs(A.r.u1 - B.r.u0) < eps || std::abs(A.r.u0 - B.r.u1) < eps) {
            d.alongU = false;
            d.line = std::abs(A.r.u1 - B.r.u0) < eps ? A.r.u1 : A.r.u0;
            lo = std::max(A.r.v0, B.r.v0);
            hi = std::min(A.r.v1, B.r.v1);
        } else {
            return -1;
        }
        return place(d, lo, hi, where, width, A.r.centre());
    }

    // A door in an outside wall of room a (side 0 front .. 3 high u), centred at `at` along it.
    int outside(int a, int side, float at, DoorKind kind, float width)
    {
        const Room& A = p.rooms[size_t(a)];
        Door d;
        d.floor = A.floor;
        d.a = a;
        d.b = -1;
        d.kind = kind;
        d.alongU = side <= 1;
        d.line = side == 0 ? A.r.v0 : side == 1 ? A.r.v1 : side == 2 ? A.r.u0 : A.r.u1;
        d.t0 = at - width * 0.5f;
        d.t1 = at + width * 0.5f;
        d.height = kind == DoorKind::Street ? 2.4f : 2.15f;
        p.doors.push_back(d);
        return int(p.doors.size()) - 1;
    }

    int place(Door d, float lo, float hi, float where, float width, glm::vec2 nearTo)
    {
        if (width <= 0.0f) {
            switch (d.kind) {
            case DoorKind::Cased: width = std::min(1.6f, (hi - lo) - 0.3f); break;
            case DoorKind::Unit: width = 0.95f; break;
            case DoorKind::Street: width = 1.1f; break;
            case DoorKind::Rear: width = 0.9f; break;
            case DoorKind::Lift: width = 1.1f; break;
            default: width = 0.85f; break;
            }
        }
        const float margin = 0.15f;
        if (hi - lo < width + 2.0f * margin)
            width = hi - lo - 2.0f * margin;
        if (width < 0.7f)
            return -1;
        float c;
        if (where >= 0.0f) {
            c = lo + margin + width * 0.5f + where * std::max(0.0f, hi - lo - 2.0f * margin - width);
        } else {
            // Near the end closer to room a's middle: doors usually sit by a corner.
            const float t = d.alongU ? nearTo.x : nearTo.y;
            c = std::abs(t - lo) < std::abs(t - hi) ? lo + margin + width * 0.5f : hi - margin - width * 0.5f;
        }
        // Not on top of another door on the same line.
        for (int tries = 0; tries < 4; ++tries) {
            bool clash = false;
            for (const Door& o : p.doors)
                if (o.floor == d.floor && o.alongU == d.alongU && std::abs(o.line - d.line) < 0.05f &&
                    c + width * 0.5f + 0.1f > o.t0 && c - width * 0.5f - 0.1f < o.t1) {
                    clash = true;
                    c = (c < (o.t0 + o.t1) * 0.5f) ? o.t0 - 0.1f - width * 0.5f : o.t1 + 0.1f + width * 0.5f;
                }
            if (!clash)
                break;
        }
        if (c - width * 0.5f < lo + 0.05f || c + width * 0.5f > hi - 0.05f)
            return -1;
        d.t0 = c - width * 0.5f;
        d.t1 = c + width * 0.5f;
        d.height = d.kind == DoorKind::Cased ? 2.3f : d.kind == DoorKind::Lift ? 2.2f : 2.1f;
        p.doors.push_back(d);
        return int(p.doors.size()) - 1;
    }

    // A side that is a blind party wall on some floor above the ground. (Where
    // the facade does have a window on that side, it looks into the court.)
    bool sideDark(int side) const
    {
        if (p.shell.street[side])
            return false;
        for (int f = 1; f < std::max(2, p.floors); ++f)
            if (!(p.shell.windows[side] & (1u << f)))
                return true;
        return p.floors == 1 && !(p.shell.windows[side] & 1u);
    }

    // ---- Stairs ----
    // The depth a stair hall needs for the tallest storey.
    float stairDepth() const
    {
        const float h = std::max(p.shell.groundH, p.shell.floorH) * 0.5f;
        const int risers = int(std::ceil(h / kMaxRise));
        const float run = float(risers - 1) * kTread;
        return baysVUp(1.2f + run + 1.15f);
    }
    // Stairs up from every floor below the top in a stair hall stacked on each floor.
    void stairs(const std::vector<int>& halls, bool firstOnLow)
    {
        for (size_t f = 0; f + 1 < halls.size(); ++f) {
            if (halls[f] < 0 || halls[f + 1] < 0)
                continue;
            const Room& r = p.rooms[size_t(halls[f])];
            Stair s;
            s.floor = r.floor;
            s.hall = r.r;
            s.firstOnLow = firstOnLow;
            const float half = p.storeyHeight(r.floor) * 0.5f;
            s.risers = int(std::ceil(half / kMaxRise));
            s.rise = half / float(s.risers);
            s.tread = kTread;
            s.width = (r.r.width() - 0.1f) * 0.5f;
            s.halfLanding = 1.15f;
            s.landing = r.r.depth() - s.halfLanding - s.flightRun();
            p.stairs.push_back(s);
        }
    }

    // ---- A railroad flat ----
    // `front`: the front room (living room), already sized; `body`: the flat
    // behind it (v from body.v0 to body.v1, the back wall). The hall runs
    // along the body's high-u side if hallHigh, else its low-u side.
    // Returns the living room's index.
    int railroadFlat(int floor, int unitId, Rect front, Rect body, bool hallHigh, bool porch)
    {
        const int living = room(floor, front, RoomKind::Living, unitId);
        // Back: kitchen (and an enclosed porch behind it).
        const float bodyD = body.depth();
        const int bodyBays = std::max(1, int(std::round(bodyD / bv)));
        const bool withPorch = porch && bodyBays >= 4;
        const float porchD = withPorch ? bv : 0.0f;
        const float kitchenD = bv * (bodyBays >= 6 && bv < 3.2f ? 2.0f : 1.0f);
        const float kv1 = body.v1 - porchD, kv0 = std::max(body.v0, kv1 - kitchenD);
        int kitchen = -1, porchRoom = -1;
        if (kv1 - kv0 > 1.5f)
            kitchen = room(floor, {body.u0, kv0, body.u1, kv1}, RoomKind::Kitchen, unitId);
        if (withPorch)
            porchRoom = room(floor, {body.u0, kv1, body.u1, body.v1}, RoomKind::Porch, unitId);
        // Middle: rooms along a hall.
        const float m0 = body.v0, m1 = kv0;
        const int midBays = int(std::round((m1 - m0) / bv));
        int bedrooms = 0;
        if (midBays <= 0) {
            // No middle: the kitchen opens off the living room; the bath off the kitchen's corner? No:
            // split the kitchen bay into kitchen + bath along u.
            if (kitchen >= 0) {
                Rect k = p.rooms[size_t(kitchen)].r;
                const float split = hallHigh ? k.u1 - 2.2f : k.u0 + 2.2f;
                Rect bath = k;
                if (hallHigh) { p.rooms[size_t(kitchen)].r.u1 = split; bath.u0 = split; }
                else { p.rooms[size_t(kitchen)].r.u0 = split; bath.u1 = split; }
                const int b = room(floor, bath, RoomKind::Bath, unitId);
                connect(living, kitchen, DoorKind::Cased);
                connect(b, living, DoorKind::Interior);
            }
            if (porchRoom >= 0 && kitchen >= 0)
                connect(kitchen, porchRoom, DoorKind::Rear);
            return living;
        }
        const bool withHall = body.width() - kHall >= 2.6f;
        Rect hall{};
        int hallRoom = -1;
        float r0 = body.u0, r1 = body.u1; // the rooms' u span
        // A light court: where the wall across from the hall is a blind party
        // wall on every floor, the middle rooms would have no windows. Real
        // Chicago flats cut a light court into the side there, open to the
        // sky, and the bedrooms look onto it. Same place on every floor.
        const int courtSide = hallHigh ? 2 : 3;
        const bool onEdge = courtSide == 2 ? body.u0 < 0.05f : body.u1 > W() - 0.05f;
        if (withHall && onEdge && midBays >= 2 && sideDark(courtSide)) {
            const float roomsW = body.width() - kHall;
            const float cw = std::clamp(std::round(std::max(roomsW * 0.3f, roomsW - 5.6f) * 10.0f) / 10.0f, 1.8f, 3.6f);
            if (roomsW - cw >= 3.0f) {
                const Rect court = courtSide == 2 ? Rect{body.u0, m0, body.u0 + cw, m1} : Rect{body.u1 - cw, m0, body.u1, m1};
                room(floor, court, RoomKind::LightCourt);
                if (courtSide == 2) r0 = court.u1;
                else r1 = court.u0;
            }
        }
        if (withHall) {
            if (hallHigh) {
                hall = {body.u1 - kHall, m0, body.u1, m1};
                r1 = body.u1 - kHall;
            } else {
                hall = {body.u0, m0, body.u0 + kHall, m1};
                r0 = body.u0 + kHall;
            }
            hallRoom = room(floor, hall, RoomKind::Hall, unitId);
        }
        // What goes in the middle, front to back, and how many bays each takes.
        // A deep building doesn't get a dozen bedrooms: at most four, a study
        // past that, and the rooms grow (a long Chicago flat's rooms are big).
        std::vector<RoomKind> seq;
        const bool dining = midBays >= 4 && rng.chance(0.8f);
        if (dining)
            seq.push_back(RoomKind::Dining);
        const int beds = std::clamp(midBays - int(seq.size()) - 1, withHall ? 0 : 1, 4);
        const bool study = withHall && midBays - int(seq.size()) - 1 - beds >= 2;
        std::vector<RoomKind> rest;
        for (int i = 0; i < beds; ++i)
            rest.push_back(RoomKind::Bedroom);
        if (study)
            rest.push_back(RoomKind::Office);
        // The bath: one bay, second along (after the first bedroom) when there's room.
        const size_t bathAt = std::min<size_t>(rest.size(), rest.size() >= 2 ? 1 : rest.size());
        if (withHall)
            rest.insert(rest.begin() + std::ptrdiff_t(bathAt), RoomKind::Bath);
        seq.insert(seq.end(), rest.begin(), rest.end());
        if (!withHall) {
            // Too narrow for a hall: a true railroad flat, the rooms in a row,
            // the dining room last before the kitchen, the bath beside the kitchen.
            seq.assign(size_t(std::clamp(midBays, 1, 5)), RoomKind::Bedroom);
            if (seq.size() >= 2)
                seq.back() = RoomKind::Dining;
        }
        std::vector<std::pair<RoomKind, int>> rooms;
        for (RoomKind k : seq)
            rooms.push_back({k, 1});
        int spare = midBays - int(rooms.size());
        if (spare > 0) {
            // Share the spare bays out, the living end first, never to the bath.
            for (size_t i = 0; spare > 0; i = (i + 1) % rooms.size()) {
                if (rooms[i].first == RoomKind::Bath && rooms.size() > 1)
                    continue;
                rooms[i].second++;
                --spare;
            }
        } else {
            // Merge thin bays into bigger bedrooms (bays under 3.1 m: two make a room).
            std::vector<std::pair<RoomKind, int>> merged;
            for (const auto& r : rooms) {
                if (!merged.empty() && r.first == RoomKind::Bedroom && merged.back().first == RoomKind::Bedroom &&
                    merged.back().second == 1 && bv < 3.1f && rng.chance(0.55f))
                    merged.back().second++;
                else
                    merged.push_back(r);
            }
            rooms.swap(merged);
        }
        float v = m0;
        int prev = living;
        bool first = true;
        for (size_t ri = 0; ri < rooms.size(); ++ri) {
            const RoomKind kind = rooms[ri].first;
            const int n = rooms[ri].second;
            const float vEnd = ri + 1 == rooms.size() ? m1 : std::min(m1, v + bv * float(n));
            Rect r{r0, v, r1, vEnd};
            int idx = -1;
            if (kind == RoomKind::Bath && r.width() > 4.6f) {
                // A long bay: the bath on the hall side, a closet past it.
                Rect bath = r, closet = r;
                if (hallHigh) { bath.u0 = r.u1 - 2.6f; closet.u1 = bath.u0; }
                else { bath.u1 = r.u0 + 2.6f; closet.u0 = bath.u1; }
                idx = room(floor, bath, RoomKind::Bath, unitId);
                const int c = room(floor, closet, RoomKind::Closet, unitId);
                if (!first && p.rooms[size_t(prev)].kind == RoomKind::Bedroom)
                    connect(prev, c, DoorKind::Interior); // a walk-in closet off the bedroom in front
                else
                    connect(c, idx, DoorKind::Interior);
            } else {
                idx = room(floor, r, kind, unitId);
            }
            if (kind == RoomKind::Bedroom)
                ++bedrooms;
            if (hallRoom >= 0) {
                connect(idx, hallRoom, DoorKind::Interior);
                if (first && kind == RoomKind::Dining)
                    connect(living, idx, DoorKind::Cased, 0.4f);
            } else {
                // A true railroad flat: each room opens into the next.
                const RoomKind pk = p.rooms[size_t(prev)].kind;
                const bool bedPair = pk == RoomKind::Bedroom && kind == RoomKind::Bedroom;
                connect(prev, idx, pk == RoomKind::Living && kind == RoomKind::Dining ? DoorKind::Cased : DoorKind::Interior,
                        bedPair ? 0.5f : -1.0f);
            }
            prev = idx;
            first = false;
            v = vEnd;
        }
        if (hallRoom >= 0) {
            connect(living, hallRoom, DoorKind::Cased);
            if (kitchen >= 0)
                connect(hallRoom, kitchen, DoorKind::Interior);
        } else if (kitchen >= 0) {
            connect(prev, kitchen, DoorKind::Interior);
            Rect k = p.rooms[size_t(kitchen)].r;
            if (k.width() > 4.4f) {
                Rect bath = k;
                bath.u1 = k.u0 + 2.0f;
                p.rooms[size_t(kitchen)].r.u0 = bath.u1;
                const int b = room(floor, bath, RoomKind::Bath, unitId);
                connect(b, prev, DoorKind::Interior);
            }
        }
        if (porchRoom >= 0 && kitchen >= 0)
            connect(kitchen, porchRoom, DoorKind::Rear);
        p.units[size_t(unitId)].bedrooms = bedrooms;
        return living;
    }

    // ---- Shared building parts ----
    std::string label(int floor, const char* suffix) const
    {
        char b[32];
        std::snprintf(b, sizeof b, "%d%s", floor + 1, suffix);
        return b;
    }

    // Pattern A: stair hall at the front of one side, one railroad flat per floor.
    void sideCoreFlats(bool porch, bool shopGround)
    {
        const bool coreLow = rng.chance(0.5f);
        const float cw = bu * std::max(1.0f, std::ceil(2.5f / bu - 0.02f));
        const float cd = std::min(stairDepth(), D() - bv * 2.0f);
        const Rect core = coreLow ? Rect{0.0f, 0.0f, cw, cd} : Rect{W() - cw, 0.0f, W(), cd};
        std::vector<int> halls;
        for (int f = 0; f < p.floors; ++f) {
            const int hall = room(f, core, RoomKind::StairHall);
            halls.push_back(hall);
            if (f == 0) {
                p.streetDoor = outside(hall, 0, (core.u0 + core.u1) * 0.5f, DoorKind::Street, 1.1f);
                if (shopGround) {
                    groundShop(hall, core, coreLow);
                    continue;
                }
            }
            const int u = unit(UnitKind::Flat, f, label(f, ""));
            const Rect front = coreLow ? Rect{cw, 0.0f, W(), cd} : Rect{0.0f, 0.0f, W() - cw, cd};
            const Rect body{0.0f, cd, W(), D()};
            const int living = railroadFlat(f, u, front, body, coreLow, porch);
            const int d = connect(hall, living, DoorKind::Unit, 0.0f);
            if (d >= 0)
                p.units[size_t(u)].door = p.doors[size_t(d)].centre();
        }
        stairs(halls, !coreLow);
    }

    // The ground floor of flats over shops with the stair on one side: the
    // shop beside the stair, its stock room, office and toilet behind, and a
    // passage behind the stair to the boiler room.
    void groundShop(int hall, Rect core, bool coreLow)
    {
        const int u = unit(UnitKind::Shop, 0, "Shop");
        const float sd = std::clamp(baysV(D() * 0.62f), core.depth() + bv, D() - bv);
        const Rect shop = coreLow ? Rect{core.u1, 0.0f, W(), sd} : Rect{0.0f, 0.0f, core.u0, sd};
        const int floorRoom = room(0, shop, RoomKind::ShopFloor, u);
        outside(floorRoom, 0, (shop.u0 + shop.u1) * 0.5f, DoorKind::Street, 1.1f);
        p.units[size_t(u)].door = {(shop.u0 + shop.u1) * 0.5f, 0.0f};
        // Behind the stair: the boiler room off the stair hall.
        const Rect passage = coreLow ? Rect{0.0f, core.v1, core.u1, D()} : Rect{core.u0, core.v1, W(), D()};
        const int util = room(0, passage, RoomKind::Utility);
        connect(hall, util, DoorKind::Interior);
        // Behind the shop: an office and toilet (one bay wide), the stock room.
        const Rect back = coreLow ? Rect{core.u1, sd, W(), D()} : Rect{0.0f, sd, core.u0, D()};
        if (back.depth() < 4.4f && back.width() > bu * 2.0f - 0.1f) {
            // A shallow back: toilet, office and stock room side by side, a
            // window bay each (partitions stay on the bay lines).
            const float a = coreLow ? back.u0 : back.u1;
            const float dir = coreLow ? 1.0f : -1.0f;
            auto span = [&](float from, float to) {
                return Rect{std::min(a + dir * from, a + dir * to), back.v0, std::max(a + dir * from, a + dir * to), back.v1};
            };
            const int wc = room(0, span(0.0f, bu), RoomKind::Washroom, u);
            connect(floorRoom, wc, DoorKind::Interior);
            const bool office = back.width() > bu * 3.0f - 0.1f;
            if (office)
                connect(floorRoom, room(0, span(bu, bu * 2.0f), RoomKind::BackOffice, u), DoorKind::Interior);
            const int st = room(0, span(office ? bu * 2.0f : bu, back.width()), RoomKind::StockRoom, u);
            connect(floorRoom, st, DoorKind::Interior);
        } else if (back.width() > bu * 2.0f + 0.5f) {
            const Rect officeCol = coreLow ? Rect{back.u0, back.v0, back.u0 + bu, back.v1} : Rect{back.u1 - bu, back.v0, back.u1, back.v1};
            const Rect stock = coreLow ? Rect{back.u0 + bu, back.v0, back.u1, back.v1} : Rect{back.u0, back.v0, back.u1 - bu, back.v1};
            const float split = officeCol.v0 + std::max(2.0f, officeCol.depth() * 0.55f);
            const int office = room(0, {officeCol.u0, officeCol.v0, officeCol.u1, split}, RoomKind::BackOffice, u);
            const int wc = room(0, {officeCol.u0, split, officeCol.u1, officeCol.v1}, RoomKind::Washroom, u);
            const int st = room(0, stock, RoomKind::StockRoom, u);
            connect(floorRoom, office, DoorKind::Interior);
            connect(office, wc, DoorKind::Interior);
            connect(floorRoom, st, DoorKind::Interior);
        } else {
            const int st = room(0, back, RoomKind::StockRoom, u);
            connect(floorRoom, st, DoorKind::Interior);
        }
    }

    // Room for a flat at least 3.75 m wide (a hall and rooms) either side of a centre core.
    bool centreFits(bool lift) const
    {
        const int nu = std::max(1, int(std::round(W() / bu)));
        const int k = (nu - (lift ? 2 : 1)) / 2;
        return bu * float(k) >= 3.75f && W() - bu * float(k + (lift ? 2 : 1)) >= 3.75f;
    }

    // Pattern B: stair (and lift) in the middle at the front, a flat each side.
    void centreCoreFlats(bool lift, bool shopsGround, const char* lowName, const char* highName)
    {
        const int nu = std::max(1, int(std::round(W() / bu)));
        const int coreBays = lift ? 2 : 1;
        const int k = (nu - coreBays) / 2;
        const float cu0 = bu * float(k), cu1 = cu0 + bu * float(coreBays);
        const float cd = std::min(stairDepth(), D() - bv * 2.0f);
        const Rect stairRect{cu0, 0.0f, cu0 + bu, cd};
        std::vector<int> halls;
        for (int f = 0; f < p.floors; ++f) {
            const int hall = room(f, stairRect, RoomKind::StairHall);
            halls.push_back(hall);
            int liftLobby = -1;
            if (lift) {
                const float shaftD = 2.4f;
                const Rect lobby{cu0 + bu, 0.0f, cu1, cd - shaftD};
                const Rect shaft{cu0 + bu, cd - shaftD, cu1, cd};
                liftLobby = room(f, lobby, RoomKind::Vestibule);
                const int s = room(f, shaft, RoomKind::LiftShaft);
                connect(hall, liftLobby, DoorKind::Cased, 0.5f);
                connect(liftLobby, s, DoorKind::Lift, 0.5f);
                if (f == 0)
                    p.lifts.push_back({shaft, 0, p.floors - 1});
            }
            if (f == 0)
                p.streetDoor = outside(lift ? liftLobby : hall, 0, lift ? (cu0 + bu + cu1) * 0.5f : (cu0 + cu0 + bu) * 0.5f,
                                       DoorKind::Street, 1.2f);
            // Behind the core: storerooms for the flats either side (or the shops' toilets).
            const float colMid = cd + std::max(bv, std::round((D() - cd) * 0.5f / bv) * bv);
            const bool split = D() - cd >= 2.0f * bv;
            const Rect colA{cu0, cd, cu1, split ? colMid : D()};
            const Rect colB{cu0, colMid, cu1, D()};
            if (f == 0 && shopsGround) {
                const int util = room(0, {cu0, cd, cu1, D()}, RoomKind::Utility);
                connect(hall, util, DoorKind::Interior);
                for (int side = 0; side < 2; ++side) {
                    const Rect zone = side == 0 ? Rect{0.0f, 0.0f, cu0, D()} : Rect{cu1, 0.0f, W(), D()};
                    if (zone.width() < 3.0f)
                        continue;
                    const int u = unit(UnitKind::Shop, 0, side == 0 ? "Shop A" : "Shop B");
                    const float sd = std::clamp(baysV(D() * 0.65f), bv, D() - bv);
                    const int shop = room(0, {zone.u0, 0.0f, zone.u1, sd}, RoomKind::ShopFloor, u);
                    const int stock = room(0, {zone.u0, sd, zone.u1, D()}, RoomKind::StockRoom, u);
                    outside(shop, 0, (zone.u0 + zone.u1) * 0.5f, DoorKind::Street, 1.1f);
                    connect(shop, stock, DoorKind::Interior);
                    p.units[size_t(u)].door = {(zone.u0 + zone.u1) * 0.5f, 0.0f};
                }
                continue;
            }
            const int uA = unit(UnitKind::Flat, f, label(f, lowName));
            const int uB = unit(UnitKind::Flat, f, label(f, highName));
            const int livA = railroadFlat(f, uA, {0.0f, 0.0f, cu0, cd}, {0.0f, cd, cu0, D()}, true, false);
            const int livB = railroadFlat(f, uB, {cu1, 0.0f, W(), cd}, {cu1, cd, W(), D()}, false, false);
            const int dA = connect(hall, livA, DoorKind::Unit, 0.0f);
            const int dB = connect(lift ? liftLobby : hall, livB, DoorKind::Unit, 0.0f);
            if (dA >= 0) p.units[size_t(uA)].door = p.doors[size_t(dA)].centre();
            if (dB >= 0) p.units[size_t(uB)].door = p.doors[size_t(dB)].centre();
            // Behind the core, a bay at a time: storerooms and a laundry for
            // each flat in turn, off its own hall.
            (void)colA;
            (void)colB;
            (void)split;
            const int bays = std::max(1, int(std::round((D() - cd) / bv)));
            for (int j = 0; j < bays; ++j) {
                const float v0 = cd + bv * float(j), v1 = j + 1 == bays ? D() : cd + bv * float(j + 1);
                const int owner = (j % 2 == 0) ? uA : uB;
                const int c = room(f, {cu0, v0, cu1, v1}, RoomKind::Closet, owner);
                connectToHall(c, owner);
            }
        }
        stairs(halls, true);
    }

    void connectToHall(int roomIdx, int unitId)
    {
        for (size_t i = 0; i < p.rooms.size(); ++i)
            if (p.rooms[i].unit == unitId && p.rooms[i].kind == RoomKind::Hall)
                if (connect(roomIdx, int(i), DoorKind::Interior) >= 0)
                    return;
        // No hall touching it: off any room of the flat that isn't a bedroom pair.
        for (size_t i = 0; i < p.rooms.size(); ++i)
            if (int(i) != roomIdx && p.rooms[i].unit == unitId && p.rooms[i].kind != RoomKind::Bath)
                if (connect(roomIdx, int(i), DoorKind::Interior) >= 0)
                    return;
    }

    // Offices and hotels: a core at the back middle (stair, lift, washrooms).
    struct BackCore {
        float cu0, cu1, cd;
        Rect stair, liftCol;
    };
    BackCore backCore()
    {
        const int nu = std::max(1, int(std::round(W() / bu)));
        const int k = (nu - 2) / 2;
        BackCore c;
        c.cu0 = bu * float(k);
        c.cu1 = c.cu0 + 2.0f * bu;
        c.cd = std::min(stairDepth(), D() - bv * 2.0f);
        c.stair = {c.cu0, D() - c.cd, c.cu0 + bu, D()};
        c.liftCol = {c.cu0 + bu, D() - c.cd, c.cu1, D()};
        return c;
    }
    // The lift (front of the column, opening onto `front`) and a washroom behind it off the stair hall.
    void coreColumn(int f, const BackCore& c, int hall, int front)
    {
        const Rect shaft{c.liftCol.u0, c.liftCol.v0, c.liftCol.u1, c.liftCol.v0 + 2.4f};
        const Rect wc{c.liftCol.u0, shaft.v1, c.liftCol.u1, c.liftCol.v1};
        const int s = room(f, shaft, RoomKind::LiftShaft);
        const int w = room(f, wc, RoomKind::Washroom);
        connect(front, s, DoorKind::Lift, 0.5f);
        connect(hall, w, DoorKind::Interior);
        if (f == 0)
            p.lifts.push_back({shaft, 0, p.floors - 1});
    }

    void offices()
    {
        const BackCore c = backCore();
        const float frontD = D() - c.cd;
        std::vector<int> halls;
        for (int f = 0; f < p.floors; ++f) {
            const int hall = room(f, c.stair, RoomKind::StairHall);
            halls.push_back(hall);
            int front;
            char suite[32];
            std::snprintf(suite, sizeof suite, "Suite %d00", f + 1);
            const int u = f == 0 ? -1 : unit(UnitKind::Office, f, suite);
            if (f == 0) {
                // The lobby: a reception desk, the lifts, offices for the building's manager behind.
                const float lobbyD = frontD > 4.0f * bv ? baysV(frontD * 0.6f) : frontD;
                front = room(0, {0.0f, 0.0f, W(), lobbyD}, RoomKind::Lobby);
                p.streetDoor = outside(front, 0, W() * 0.5f, DoorKind::Street, 1.8f);
                if (lobbyD < frontD - 0.5f) {
                    const int mu = unit(UnitKind::Office, 0, "Management");
                    const int corr = room(0, {c.cu0, lobbyD, c.cu1, frontD}, RoomKind::Corridor);
                    connect(front, corr, DoorKind::Cased, 0.5f);
                    connect(corr, hall, DoorKind::Interior, 0.5f);
                    for (int side = 0; side < 2; ++side) {
                        const Rect z = side == 0 ? Rect{0.0f, lobbyD, c.cu0, frontD} : Rect{c.cu1, lobbyD, W(), frontD};
                        if (z.width() < 2.0f) continue;
                        const int o = room(0, z, RoomKind::Office, mu);
                        connect(corr, o, DoorKind::Interior);
                    }
                    // The lift opens onto the corridor.
                    coreColumn(0, c, hall, corr);
                    const int lowOffice = p.roomAt(0, {c.cu0 * 0.5f, (lobbyD + frontD) * 0.5f});
                    const int highOffice = p.roomAt(0, {(c.cu1 + W()) * 0.5f, (lobbyD + frontD) * 0.5f});
                    backCorners(0, c, mu, lowOffice, highOffice);
                    continue;
                }
                connect(front, hall, DoorKind::Interior, 0.5f);
            } else {
                front = room(f, {0.0f, 0.0f, W(), frontD}, RoomKind::OpenOffice, u);
                connect(front, hall, DoorKind::Interior, 0.5f);
                p.units[size_t(u)].door = p.doors.back().centre();
            }
            coreColumn(f, c, hall, front);
            backCorners(f, c, u, front, front);
        }
        stairs(halls, true);
    }
    // The back corners beside the core: private offices, a meeting room, a break room.
    void backCorners(int f, const BackCore& c, int u, int frontLow, int frontHigh)
    {
        int n = 0;
        for (int side = 0; side < 2; ++side) {
            const float a = side == 0 ? 0.0f : c.cu1, b = side == 0 ? c.cu0 : W();
            const int bays = int(std::round((b - a) / bu));
            float x = a;
            for (int i = 0; i < bays; ++i, ++n) {
                const int span = (i == 0 && bays >= 3) ? 2 : 1;
                const float x1 = std::min(b, x + bu * float(span));
                RoomKind k = RoomKind::Office;
                if (n == 0) k = RoomKind::Meeting;
                else if (n == 1 && f > 0) k = RoomKind::Breakroom;
                const int r = room(f, {x, D() - c.cd, x1, D()}, k, u);
                const int front = side == 0 ? frontLow : frontHigh;
                if (front < 0 || connect(front, r, DoorKind::Interior) < 0) {
                    // Off the room beside it instead.
                    if (r > 0 && p.rooms[size_t(r - 1)].floor == f)
                        connect(r - 1, r, DoorKind::Interior);
                }
                x = x1;
                if (span == 2) ++i;
            }
        }
    }

    void hotel()
    {
        const BackCore c = backCore();
        const float corrD = bv;
        const float frontD = D() - c.cd - corrD;
        std::vector<int> halls;
        for (int f = 0; f < p.floors; ++f) {
            const int hall = room(f, c.stair, RoomKind::StairHall);
            halls.push_back(hall);
            if (f == 0) {
                // Lobby across the front, the lounge bar and the back office beside the core.
                const int lobby = room(0, {0.0f, 0.0f, W(), D() - c.cd}, RoomKind::Lobby);
                p.streetDoor = outside(lobby, 0, W() * 0.5f, DoorKind::Street, 1.8f);
                connect(lobby, hall, DoorKind::Interior, 0.5f);
                coreColumn(0, c, hall, lobby);
                const int bar = unit(UnitKind::Shop, 0, "Lounge");
                if (c.cu0 > 2.5f) {
                    const int lounge = room(0, {0.0f, D() - c.cd, c.cu0, D()}, RoomKind::Dining, bar);
                    connect(lobby, lounge, DoorKind::Cased);
                }
                if (W() - c.cu1 > 2.5f) {
                    const int office = room(0, {c.cu1, D() - c.cd, W(), D()}, RoomKind::BackOffice);
                    connect(lobby, office, DoorKind::Interior);
                }
                continue;
            }
            const int corr = room(f, {0.0f, frontD, W(), D() - c.cd}, RoomKind::Corridor);
            connect(corr, hall, DoorKind::Interior, 0.5f);
            coreColumn(f, c, hall, corr);
            int number = 1;
            // Front rooms (on the street) and back rooms (beside the core).
            for (int row = 0; row < 2; ++row) {
                for (int side = 0; side < (row == 0 ? 1 : 2); ++side) {
                    float a, b, v0, v1;
                    if (row == 0) { a = 0.0f; b = W(); v0 = 0.0f; v1 = frontD; }
                    else { a = side == 0 ? 0.0f : c.cu1; b = side == 0 ? c.cu0 : W(); v0 = D() - c.cd; v1 = D(); }
                    const int bays = int(std::round((b - a) / bu));
                    float x = a;
                    for (int i = 0; i < bays; ++i) {
                        int span = (bu < 3.6f || (i % 5 == 4 && bays - i >= 2)) && i + 1 < bays ? 2 : 1;
                        // Never leave one narrow bay at the end: the last room takes it.
                        if (bu < 3.6f && bays - i == 3)
                            span = 3;
                        const float x1 = i + span >= bays ? b : std::min(b, x + bu * float(span));
                        hotelRoom(f, corr, {x, v0, x1, v1}, row == 0, number++);
                        x = x1;
                        i += span - 1;
                    }
                }
            }
        }
        stairs(halls, true);
    }
    // A hotel room: a short entry and the bathroom by the door, the bedroom on the windows.
    void hotelRoom(int f, int corr, Rect r, bool front, int number)
    {
        char name[32];
        std::snprintf(name, sizeof name, "Room %d%02d", f + 1, number);
        const int u = unit(UnitKind::HotelRoom, f, name, 1);
        const float entryD = bv; // whole bays: the line meets the side walls
        Rect entry = r, bed = r;
        if (front) { entry.v0 = r.v1 - entryD; bed.v1 = entry.v0; }
        else { entry.v1 = r.v0 + entryD; bed.v0 = entry.v1; }
        if (bed.depth() < 2.4f) {
            const int room0 = room(f, r, RoomKind::HotelRoom, u);
            const int d = connect(corr, room0, DoorKind::Unit);
            if (d >= 0) p.units[size_t(u)].door = p.doors[size_t(d)].centre();
            return;
        }
        Rect bath = entry, hall = entry;
        const float bw = std::min(1.9f, entry.width() * 0.5f);
        bath.u1 = entry.u0 + bw;
        hall.u0 = bath.u1;
        // A deep building would leave one bedroom 15 m long: past about 8 m the room becomes a suite,
        // the bedroom on the windows and a sitting room between it and the entry (with a dressing room
        // off it if there's still depth to spare). Lines on the bay grid, as the entry's.
        Rect sitting{}, dressing{};
        bool suite = false, closet = false;
        if (bed.depth() > 8.0f) {
            const float bedD = bv * std::max(1.0f, std::round(5.2f / bv));
            sitting = bed;
            if (front) { bed.v0 = bed.v1 - bedD; sitting.v1 = bed.v0; }
            else { bed.v1 = bed.v0 + bedD; sitting.v0 = bed.v1; }
            suite = sitting.depth() >= 2.4f;
            if (!suite) {
                bed = r; // (put back as it was)
                if (front) bed.v1 = entry.v0; else bed.v0 = entry.v1;
            } else if (sitting.depth() > 7.6f) {
                // The part by the entry: a dressing room the width of the bath, the rest still sitting room.
                const float dd = bv * std::max(1.0f, std::round((sitting.depth() - 5.2f) / bv));
                dressing = sitting;
                if (front) { dressing.v0 = dressing.v1 - dd; } else { dressing.v1 = dressing.v0 + dd; }
                dressing.u1 = std::min(dressing.u1, dressing.u0 + std::max(bw, 1.9f));
                closet = dressing.depth() >= 1.2f && sitting.width() - dressing.width() >= 2.4f;
            }
        }
        const int h = room(f, hall, RoomKind::Hall, u);
        const int b = room(f, bath, RoomKind::Bath, u);
        const int d = connect(corr, h, DoorKind::Unit, 0.5f);
        if (d >= 0) p.units[size_t(u)].door = p.doors[size_t(d)].centre();
        connect(h, b, DoorKind::Interior);
        if (!suite) {
            const int bd = room(f, bed, RoomKind::HotelRoom, u);
            connect(h, bd, DoorKind::Cased, 0.5f);
            return;
        }
        int sit;
        if (closet) {
            // The sitting room wraps the dressing room: two rects, the beside part and the rest.
            Rect beside = dressing, rest = sitting;
            beside.u0 = dressing.u1;
            beside.u1 = sitting.u1;
            if (front) rest.v1 = dressing.v0; else rest.v0 = dressing.v1;
            const int dr = room(f, dressing, RoomKind::Closet, u);
            sit = room(f, rest, RoomKind::Living, u);
            const int by = room(f, beside, RoomKind::Hall, u);
            connect(h, by, DoorKind::Cased, 0.5f);
            connect(by, sit, DoorKind::Cased, 0.5f);
            connect(by, dr, DoorKind::Interior);
        } else {
            sit = room(f, sitting, RoomKind::Living, u);
            connect(h, sit, DoorKind::Cased, 0.5f);
        }
        const int bd = room(f, bed, RoomKind::HotelRoom, u);
        connect(sit, bd, DoorKind::Interior, 0.5f);
    }

    void lofts()
    {
        const bool coreLow = rng.chance(0.5f);
        const float cw = bu * std::max(1.0f, std::ceil(2.5f / bu - 0.02f));
        const float cd = std::min(stairDepth(), D() - bv * 2.0f);
        const Rect core = coreLow ? Rect{0.0f, 0.0f, cw, cd} : Rect{W() - cw, 0.0f, W(), cd};
        const Rect open = coreLow ? Rect{cw, 0.0f, W(), D()} : Rect{0.0f, 0.0f, W() - cw, D()};
        const Rect col = coreLow ? Rect{0.0f, cd, cw, D()} : Rect{W() - cw, cd, W(), D()};
        std::vector<int> halls;
        for (int f = 0; f < p.floors; ++f) {
            const int hall = room(f, core, RoomKind::StairHall);
            halls.push_back(hall);
            if (f == 0)
                p.streetDoor = outside(hall, 0, (core.u0 + core.u1) * 0.5f, DoorKind::Street, 1.2f);
            const bool shop = f == 0;
            const int u = unit(shop ? UnitKind::Workshop : UnitKind::Loft, f, shop ? "Studio" : label(f, ""));
            const int main = room(f, open, shop ? RoomKind::Workshop : RoomKind::Loft, u);
            const int d = connect(hall, main, DoorKind::Unit, 0.0f);
            if (d >= 0) p.units[size_t(u)].door = p.doors[size_t(d)].centre();
            // The column behind the stair: bath (and a kitchen bay, or a storeroom).
            const float bathD = bv;
            const int bath = room(f, {col.u0, col.v0, col.u1, col.v0 + bathD}, shop ? RoomKind::Washroom : RoomKind::Bath, u);
            connect(main, bath, DoorKind::Interior);
            if (col.depth() - bathD > 1.5f) {
                const int rest = room(f, {col.u0, col.v0 + bathD, col.u1, col.v1}, shop ? RoomKind::StockRoom : RoomKind::Kitchen, u);
                connect(main, rest, shop ? DoorKind::Interior : DoorKind::Cased);
            }
        }
        stairs(halls, !coreLow);
    }

    void warehouse()
    {
        const float cd = std::min(stairDepth(), D() - bv * 2.0f);
        const int nu = std::max(1, int(std::round(W() / bu)));
        if (nu < 4) {
            lofts();
            return;
        }
        const float officeU1 = bu * float(nu >= 6 ? 3 : 2);
        const float officeV1 = std::min(D() - bv, cd + bv);
        std::vector<int> halls;
        for (int f = 0; f < p.floors; ++f) {
            const bool needStair = p.floors > 1;
            int hall = -1;
            if (needStair) {
                hall = room(f, {0.0f, 0.0f, bu, cd}, RoomKind::StairHall);
                halls.push_back(hall);
            }
            const int u = unit(UnitKind::Warehouse, f, f == 0 ? "Warehouse" : label(f, ""));
            const int main = room(f, {officeU1, 0.0f, W(), D()}, RoomKind::Warehouse, u);
            const int back = room(f, {0.0f, officeV1, officeU1, D()}, RoomKind::Warehouse, u);
            // The two halves of the floor are one space.
            connect(main, back, DoorKind::Cased, 0.5f, std::max(1.0f, (D() - officeV1) - 0.6f));
            const float officeU0 = needStair ? bu : 0.0f;
            const int office = room(f, {officeU0, 0.0f, officeU1, officeV1}, f == 0 ? RoomKind::Office : RoomKind::StockRoom, u);
            connect(office, main, DoorKind::Interior);
            if (needStair) {
                const int wc = room(f, {0.0f, cd, bu, officeV1}, RoomKind::Washroom, u);
                connect(hall, office, DoorKind::Interior);
                if (officeV1 - cd > 1.4f)
                    connect(hall, wc, DoorKind::Interior);
                else
                    connect(office, wc, DoorKind::Interior);
                if (f == 0)
                    p.streetDoor = outside(hall, 0, bu * 0.5f, DoorKind::Street, 1.1f);
            } else if (f == 0) {
                p.streetDoor = outside(office, 0, (officeU0 + officeU1) * 0.5f, DoorKind::Street, 1.1f);
            }
            p.units[size_t(u)].door = {(officeU0 + officeU1) * 0.5f, 0.0f};
        }
        stairs(halls, false);
    }

    // Rooms that should have a window but don't (a party wall with no
    // light-well windows on that floor) become storerooms or closets.
    void windowlessRooms()
    {
        for (Room& r : p.rooms) {
            if (!habitable(r.kind))
                continue;
            if (hasWindow(p, r))
                continue;
            switch (r.kind) {
            case RoomKind::Bedroom:
            case RoomKind::Dining: r.kind = RoomKind::Closet; break;
            case RoomKind::Office: // a flat's study becomes a box room; an office floor's, a store
                r.kind = r.unit >= 0 && p.units[size_t(r.unit)].kind == UnitKind::Flat ? RoomKind::Closet : RoomKind::StockRoom;
                break;
            case RoomKind::HotelRoom: r.kind = RoomKind::Utility; break; // linen and housekeeping
            default: break;
            }
        }
    }

public:
    static bool hasWindow(const FloorPlan& p, const Room& r)
    {
        const Shell& s = p.shell;
        const float eps = 0.05f;
        const int index = int(&r - p.rooms.data());
        if (index >= 0 && size_t(index) < p.rooms.size() &&
            (!courtWindows(p, index, 2).empty() || !courtWindows(p, index, 3).empty()))
            return true;
        for (int side = 0; side < 4; ++side) {
            float a0, a1;
            bool on = false;
            switch (side) {
            case 0: on = r.r.v0 < eps; a0 = r.r.u0; a1 = r.r.u1; break;
            case 1: on = r.r.v1 > s.D - eps; a0 = r.r.u0; a1 = r.r.u1; break;
            case 2: on = r.r.u0 < eps; a0 = r.r.v0; a1 = r.r.v1; break;
            default: on = r.r.u1 > s.W - eps; a0 = r.r.v0; a1 = r.r.v1; break;
            }
            if (!on)
                continue;
            const float w = windowWidth(s, side) * 0.5f;
            for (float c : windowCentres(s, side, r.floor))
                if (c - w >= a0 - eps && c + w <= a1 + eps)
                    return true;
            // A storefront: the whole ground-floor front is glass.
            if (r.floor == 0 && s.storefront[side])
                return true;
        }
        return false;
    }
};

} // namespace

FloorPlan planBuilding(Use use, const Shell& shell, uint64_t seed, int maxFloors)
{
    FloorPlan p;
    p.use = use;
    p.shell = shell;
    p.seed = seed;
    if (!plannable(use) || shell.W < 6.5f || shell.D < 8.0f || shell.floors < 1)
        return p;
    p.floors = std::clamp(shell.floors, 1, std::max(1, maxFloors));
    Planner pl(p, hashOf(seed, 0x1F));
    const float bu = pl.bu;
    if (p.floors > 1 && shell.D < pl.stairDepth() + 2.0f * pl.bv) {
        p.floors = 0; // too shallow for a stair and rooms
        return p;
    }
    const float W = shell.W;
    switch (use) {
    case Use::TwoFlat:
    case Use::Greystone:
        // A wide one is a "double": two flats a floor either side of the stair.
        if (pl.centreFits(false)) pl.centreCoreFlats(false, false, "W", "E");
        else pl.sideCoreFlats(true, false);
        break;
    case Use::Walkup:
        if (pl.centreFits(false)) pl.centreCoreFlats(false, false, "W", "E");
        else pl.sideCoreFlats(true, false);
        break;
    case Use::Apartments:
        if (pl.centreFits(false)) pl.centreCoreFlats(pl.centreFits(true), false, "A", "B");
        else pl.sideCoreFlats(false, false);
        break;
    case Use::MixedUse:
        if (pl.centreFits(false)) pl.centreCoreFlats(false, true, "W", "E");
        else pl.sideCoreFlats(false, true);
        break;
    case Use::Office:
        if (W >= bu * 4.0f - 0.1f && shell.D >= 12.0f) pl.offices();
        else pl.lofts();
        break;
    case Use::Hotel:
        if (W >= bu * 4.0f - 0.1f && shell.D >= 15.0f) pl.hotel();
        else if (W >= bu * 4.0f - 0.1f && shell.D >= 12.0f) pl.offices();
        else pl.sideCoreFlats(false, false);
        break;
    case Use::Loft:
        pl.lofts();
        break;
    case Use::Warehouse:
        pl.warehouse();
        break;
    default:
        break;
    }
    pl.windowlessRooms();
    return p;
}

// ---- Rules ---------------------------------------------------------------------

std::vector<std::string> checkPlan(const FloorPlan& p)
{
    std::vector<std::string> out;
    char buf[256];
    auto fail = [&](const char* fmt, auto... args) {
        std::snprintf(buf, sizeof buf, fmt, args...);
        out.emplace_back(buf);
    };
    if (!p.valid()) {
        fail("no plan");
        return out;
    }
    const Shell& s = p.shell;
    const float eps = 0.03f;
    // Rooms inside the shell, big enough, not overlapping.
    for (size_t i = 0; i < p.rooms.size(); ++i) {
        const Room& r = p.rooms[i];
        if (r.r.u0 < -eps || r.r.v0 < -eps || r.r.u1 > s.W + eps || r.r.v1 > s.D + eps)
            fail("room %zu (%s, floor %d) sticks out of the building", i, roomName(r.kind), r.floor);
        const float minSide = habitable(r.kind) ? 2.4f
                              : r.kind == RoomKind::Hall || r.kind == RoomKind::Closet ? 0.9f
                              : r.kind == RoomKind::Bath ? 1.2f : 1.4f;
        if (std::min(r.r.width(), r.r.depth()) < minSide - eps)
            fail("room %zu (%s, floor %d) is too narrow: %.2f x %.2f m", i, roomName(r.kind), r.floor, r.r.width(), r.r.depth());
        for (size_t j = i + 1; j < p.rooms.size(); ++j) {
            const Room& o = p.rooms[j];
            if (o.floor != r.floor)
                continue;
            const float ou = std::min(r.r.u1, o.r.u1) - std::max(r.r.u0, o.r.u0);
            const float ov = std::min(r.r.v1, o.r.v1) - std::max(r.r.v0, o.r.v0);
            if (ou > 0.05f && ov > 0.05f)
                fail("rooms %zu (%s) and %zu (%s) overlap on floor %d", i, roomName(r.kind), j, roomName(o.kind), r.floor);
        }
    }
    // Doors: wide enough, on a real shared wall, clear of corners; no forbidden pairs.
    for (size_t i = 0; i < p.doors.size(); ++i) {
        const Door& d = p.doors[i];
        const float minW = d.kind == DoorKind::Street || d.kind == DoorKind::Unit ? 0.9f : 0.75f;
        if (d.width() < minW - eps)
            fail("door %zu is %.2f m wide (needs %.2f)", i, d.width(), minW);
        if (d.height < 2.0f)
            fail("door %zu is only %.2f m tall", i, d.height);
        if (d.a < 0 || size_t(d.a) >= p.rooms.size()) {
            fail("door %zu has no room", i);
            continue;
        }
        const Room& A = p.rooms[size_t(d.a)];
        auto along = [&](const Room& r, float& lo, float& hi) {
            if (d.alongU) { lo = r.r.u0; hi = r.r.u1; } else { lo = r.r.v0; hi = r.r.v1; }
        };
        float lo, hi;
        along(A, lo, hi);
        if (d.b >= 0) {
            float lo2, hi2;
            along(p.rooms[size_t(d.b)], lo2, hi2);
            lo = std::max(lo, lo2);
            hi = std::min(hi, hi2);
            const RoomKind ka = A.kind, kb = p.rooms[size_t(d.b)].kind;
            auto pair = [&](RoomKind x, RoomKind y) { return (ka == x && kb == y) || (ka == y && kb == x); };
            if (d.kind != DoorKind::Lift) {
                if (pair(RoomKind::Bedroom, RoomKind::Bedroom) && A.unit != p.rooms[size_t(d.b)].unit)
                    fail("door %zu joins two flats' bedrooms", i);
                if (pair(RoomKind::Bedroom, RoomKind::Kitchen))
                    fail("door %zu opens a bedroom into a kitchen", i);
                if (pair(RoomKind::Bath, RoomKind::Kitchen))
                    fail("door %zu opens a bathroom into a kitchen", i);
            }
        }
        if (d.t0 < lo + 0.05f - eps || d.t1 > hi - 0.05f + eps)
            fail("door %zu (%.2f..%.2f) runs off its wall (%.2f..%.2f) on floor %d", i, d.t0, d.t1, lo, hi, d.floor);
        // Outside doors: not through a window of the facade.
        if (d.b < 0) {
            const int side = d.alongU ? (d.line < 0.5f ? 0 : 1) : (d.line < 0.5f ? 2 : 3);
            const float w = std::min(s.windowW, s.bay(side) - 0.5f) * 0.5f;
            if (d.floor > 0)
                for (float c : windowCentres(s, side, d.floor))
                    if (d.t1 > c - w && d.t0 < c + w)
                        fail("outside door %zu runs into a window", i);
        }
    }
    // Every room reachable from the street, through doors and up the stairs.
    {
        std::vector<std::vector<int>> next(p.rooms.size());
        std::vector<char> seen(p.rooms.size(), 0);
        std::queue<int> q;
        for (const Door& d : p.doors) {
            if (d.b >= 0) {
                next[size_t(d.a)].push_back(d.b);
                next[size_t(d.b)].push_back(d.a);
            } else if (d.kind == DoorKind::Street && d.a >= 0 && !seen[size_t(d.a)]) {
                seen[size_t(d.a)] = 1;
                q.push(d.a);
            }
        }
        for (const Stair& st : p.stairs) {
            const int a = p.roomAt(st.floor, st.hall.centre()), b = p.roomAt(st.floor + 1, st.hall.centre());
            if (a >= 0 && b >= 0) {
                next[size_t(a)].push_back(b);
                next[size_t(b)].push_back(a);
            } else {
                fail("stair from floor %d has no stair hall at one end", st.floor);
            }
        }
        if (q.empty())
            fail("no street door");
        while (!q.empty()) {
            const int r = q.front();
            q.pop();
            for (int n : next[size_t(r)])
                if (!seen[size_t(n)]) {
                    seen[size_t(n)] = 1;
                    q.push(n);
                }
        }
        for (size_t i = 0; i < p.rooms.size(); ++i)
            if (!seen[i] && p.rooms[i].kind != RoomKind::LiftShaft && p.rooms[i].kind != RoomKind::LightCourt)
                fail("room %zu (%s, floor %d) can't be reached from the street", i, roomName(p.rooms[i].kind), p.rooms[i].floor);
    }
    // Windows: every habitable room has one, and no room cuts through one.
    for (size_t i = 0; i < p.rooms.size(); ++i) {
        const Room& r = p.rooms[i];
        if (habitable(r.kind) && !Planner::hasWindow(p, r))
            fail("room %zu (%s, floor %d) has no window", i, roomName(r.kind), r.floor);
        for (int side = 0; side < 4; ++side) {
            float a0, a1;
            bool on;
            switch (side) {
            case 0: on = r.r.v0 < eps; a0 = r.r.u0; a1 = r.r.u1; break;
            case 1: on = r.r.v1 > s.D - eps; a0 = r.r.u0; a1 = r.r.u1; break;
            case 2: on = r.r.u0 < eps; a0 = r.r.v0; a1 = r.r.v1; break;
            default: on = r.r.u1 > s.W - eps; a0 = r.r.v0; a1 = r.r.v1; break;
            }
            if (!on)
                continue;
            const float w = std::min(s.windowW, s.bay(side) - 0.5f) * 0.5f;
            for (float c : windowCentres(s, side, r.floor)) {
                const bool inside = c - w >= a0 - eps && c + w <= a1 + eps;
                const bool outsideIt = c + w <= a0 + eps || c - w >= a1 - eps;
                if (!inside && !outsideIt)
                    fail("a wall of room %zu (%s, floor %d) cuts through a window on side %d", i, roomName(r.kind), r.floor, side);
            }
        }
    }
    // Stairs.
    for (const Stair& st : p.stairs) {
        if (st.rise > 0.197f + 1e-4f) fail("stair from floor %d: risers %.3f m (max 0.197)", st.floor, st.rise);
        if (st.tread < 0.254f) fail("stair from floor %d: treads %.3f m (min 0.254)", st.floor, st.tread);
        if (st.width < 0.9f) fail("stair from floor %d: %.2f m wide (min 0.9)", st.floor, st.width);
        if (st.landing < 1.0f) fail("stair from floor %d: floor landing only %.2f m", st.floor, st.landing);
        const float headroom = p.storeyHeight(st.floor + 1 < p.floors ? st.floor + 1 : st.floor) - p.shell.slab;
        if (headroom < 2.03f) fail("stair from floor %d: %.2f m headroom (min 2.03)", st.floor, headroom);
    }
    // Every flat has a kitchen, a bath and a room to sit in.
    for (const Unit& u : p.units) {
        if (u.kind != UnitKind::Flat && u.kind != UnitKind::Loft)
            continue;
        bool kitchen = false, bath = false, sit = false;
        for (const Room& r : p.rooms) {
            if (r.unit != u.id) continue;
            kitchen |= r.kind == RoomKind::Kitchen || r.kind == RoomKind::Loft;
            bath |= r.kind == RoomKind::Bath;
            sit |= r.kind == RoomKind::Living || r.kind == RoomKind::Loft;
        }
        if (!kitchen) fail("flat %s has no kitchen", u.label.c_str());
        if (!bath) fail("flat %s has no bathroom", u.label.c_str());
        if (!sit) fail("flat %s has no living room", u.label.c_str());
    }
    return out;
}

} // namespace sandbox::interiors
