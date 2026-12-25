#include "Tenants.h"
#include "HandBuilt.h"

#include "../Random.h"

#include <algorithm>
#include <glm/glm.hpp>
#include <cmath>
#include <map>

namespace sandbox::interiors {

const char* spotKindName(Spot::Kind k)
{
    switch (k) {
    case Spot::Kind::Bed: return "bed";
    case Spot::Kind::Seat: return "seat";
    case Spot::Kind::Stand: return "stand";
    case Spot::Kind::Desk: return "desk";
    case Spot::Kind::Counter: return "counter";
    case Spot::Kind::Floor: return "floor";
    default: return "?";
    }
}

namespace {

bool isHome(UnitKind k) { return k == UnitKind::Flat || k == UnitKind::Loft; }
// A unit people work in (the census's workers on the block go to these).
bool isWork(UnitKind k)
{
    return k == UnitKind::Shop || k == UnitKind::Office || k == UnitKind::Workshop || k == UnitKind::Warehouse;
}

glm::vec2 across(glm::vec2 front) { return {-front.y, front.x}; }

// The posts each kind of worker takes (and which they'd take at a pinch).
int postRank(life::Occupation o, Spot::Kind k)
{
    using O = life::Occupation;
    using K = Spot::Kind;
    switch (o) {
    case O::Office:
    case O::Public:
    case O::Health:
    case O::Teacher:
        return k == K::Desk ? 0 : k == K::Counter ? 2 : -1;
    case O::Retail:
    case O::Food:
    case O::Bar:
        return k == K::Counter ? 0 : k == K::Floor ? 1 : -1;
    case O::Warehouse:
    case O::Trades:
    case O::Driver:
        return k == K::Floor ? 0 : -1;
    case O::Security:
        return k == K::Counter ? 0 : k == K::Desk ? 1 : -1; // the lobby desk
    default:
        return -1;
    }
}

} // namespace

std::vector<Spot> planSpots(const FloorPlan& plan, const std::vector<Piece>& pieces)
{
    std::vector<Spot> out;
    auto unitKindOf = [&](int unit) { return unit >= 0 ? plan.units[size_t(unit)].kind : UnitKind::Office; };
    auto add = [&](Spot::Kind k, const Piece& pc, glm::vec2 at, glm::vec2 face, float seat) {
        Spot s;
        s.kind = k;
        s.room = pc.room;
        s.unit = pc.room >= 0 ? plan.rooms[size_t(pc.room)].unit : -1;
        s.floor = pc.floor;
        s.at = at;
        s.face = face;
        s.seat = seat;
        s.customer = s.unit >= 0 && plan.units[size_t(s.unit)].kind == UnitKind::Shop && k == Spot::Kind::Seat;
        s.piece = pc.at;
        s.pieceSize = pc.size;
        if (pc.fixture == Fixture::None && pc.model != FurnitureId::Count && pc.look == FurnitureId::Count)
            s.footrest = furnitureFootrest(pc.model); // a catalogue stool's own ring
        switch (pc.model) {
        case FurnitureId::Sofa:
        case FurnitureId::SofaChesterfield:
        case FurnitureId::SofaSectional:
        case FurnitureId::ArmChair:
        case FurnitureId::ModernArmChair:
        case FurnitureId::LoungeChair: s.lounge = k == Spot::Kind::Seat; break;
        default: break;
        }
        out.push_back(s);
    };
    // Desks, to tell a desk chair from a dining chair.
    std::vector<const Piece*> desks;
    for (const Piece& pc : pieces)
        if (pc.fixture == Fixture::None && pc.model == FurnitureId::OfficeDesk)
            desks.push_back(&pc);

    for (const Piece& pc : pieces) {
        if (pc.room < 0)
            continue;
        const Room& room = plan.rooms[size_t(pc.room)];
        const int unit = room.unit;
        const UnitKind uk = unitKindOf(unit);
        const bool home = unit >= 0 && isHome(uk);
        const bool work = unit < 0 ? room.kind == RoomKind::Lobby : isWork(uk);
        if (!home && !work)
            continue; // hotel rooms: guests, not residents (later)
        const glm::vec2 f = pc.front(), x = across(f);
        if (pc.fixture == Fixture::None && pc.look != FurnitureId::Count) {
            // A hand-built piece: its own seats and mattress height, from its parts file.
            const FurnitureId like = pc.model;
            if (like == FurnitureId::Bed) {
                if (!home)
                    continue;
                const float lie = handBuiltLie(pc.look) > 0.1f ? handBuiltLie(pc.look) : 0.52f;
                // On the mattress, between the head and foot boards; the covers (Occupants::duvets) fit it.
                float ma = 0.0f, mf = 0.0f;
                glm::vec2 msize = pc.size;
                const bool known = handBuiltMattress(pc.look, ma, mf, msize);
                const glm::vec2 middle = known ? pc.at - x * ma + f * mf : pc.at;
                // The head (0.68 m above the pelvis) on the pillows, a third of a metre off the headboard; the
                // toes (0.95 m below) stay under the cover's drape at the foot.
                const glm::vec2 pelvis = middle - f * std::clamp(1.03f - msize.y * 0.5f, -0.2f, 0.16f);
                const size_t first = out.size();
                if (msize.x >= 1.25f) {
                    add(Spot::Kind::Bed, pc, pelvis - x * (msize.x * 0.24f), f, lie);
                    add(Spot::Kind::Bed, pc, pelvis + x * (msize.x * 0.24f), f, lie);
                } else {
                    add(Spot::Kind::Bed, pc, pelvis, f, lie);
                }
                for (size_t k = first; k < out.size(); ++k) {
                    out[k].piece = middle;
                    // The covers hang a little over the mattress's sides, over the bed's own quilt.
                    out[k].pieceSize = known ? glm::vec2(msize.x + 0.16f, msize.y) : msize;
                }
                continue;
            }
            if (home && handBuiltSeats(pc.look).empty() && handBuiltOpens(pc.look) && pc.size.y > 0.3f) {
                // A wardrobe or a chest of drawers: stood at it, getting dressed or putting things away
                // (PieceUse opens its doors and drawers for them now and then).
                add(Spot::Kind::Stand, pc, pc.at + f * (pc.size.y * 0.5f + 0.45f), -f, -1.0f);
                continue;
            }
            const bool stool = like == FurnitureId::BarStool || like == FurnitureId::MetalStool;
            if (stool && !work)
                continue;
            bool atDesk = false;
            for (const Piece* d : desks)
                if (d->room == pc.room && glm::length(d->at - pc.at) < 1.25f)
                    atDesk = true;
            for (const HandBuiltSeat& seat : handBuiltSeats(pc.look)) {
                // (The model's +x is to the left of its front as you face it: -across.)
                const float c = std::cos(seat.yaw), sn = std::sin(seat.yaw);
                const glm::vec2 face = f * c - x * sn;
                // In a sofa or an armchair, sat well back against it (the model's seat point is the cushion's middle).
                const bool deep = like == FurnitureId::Sofa || like == FurnitureId::SofaChesterfield || like == FurnitureId::SofaSectional ||
                                  like == FurnitureId::ArmChair || like == FurnitureId::ModernArmChair || like == FurnitureId::LoungeChair;
                add(atDesk && work ? Spot::Kind::Desk : Spot::Kind::Seat, pc, pc.at - x * seat.across + f * seat.forward - face * (deep ? 0.07f : 0.0f),
                    face, seat.height);
            }
            continue;
        }
        if (pc.fixture == Fixture::None) {
            switch (pc.model) {
            case FurnitureId::Bed: {
                if (!home)
                    break;
                // Head on the pillows at the headboard, feet towards the front.
                const glm::vec2 pelvis = pc.at - f * 0.12f;
                if (pc.size.x >= 1.3f) {
                    add(Spot::Kind::Bed, pc, pelvis - x * (pc.size.x * 0.22f), f, 0.52f);
                    add(Spot::Kind::Bed, pc, pelvis + x * (pc.size.x * 0.22f), f, 0.52f);
                } else {
                    add(Spot::Kind::Bed, pc, pelvis, f, 0.52f);
                }
                break;
            }
            case FurnitureId::Sofa:
            case FurnitureId::SofaChesterfield:
            case FurnitureId::SofaSectional: {
                const int n = std::clamp(int(pc.size.x / 0.68f), 1, 3);
                for (int i = 0; i < n; ++i) {
                    const float t = (float(i) + 0.5f) / float(n) - 0.5f;
                    add(Spot::Kind::Seat, pc, pc.at + x * (t * (pc.size.x - 0.5f)) + f * 0.06f, f, furnitureSeat(pc.model));
                }
                break;
            }
            case FurnitureId::ArmChair:
            case FurnitureId::ModernArmChair:
            case FurnitureId::LoungeChair:
                add(Spot::Kind::Seat, pc, pc.at + f * 0.04f, f, furnitureSeat(pc.model));
                break;
            case FurnitureId::BarStool:
            case FurnitureId::MetalStool:
                // Up on a stool at the bar or the counter, feet on the rail.
                if (work)
                    add(Spot::Kind::Seat, pc, pc.at + f * 0.02f, f, furnitureSeat(pc.model));
                break;
            case FurnitureId::DiningChair:
            case FurnitureId::WoodenChair: {
                bool atDesk = false;
                for (const Piece* d : desks)
                    if (d->room == pc.room && glm::length(d->at - pc.at) < 1.25f)
                        atDesk = true;
                // A chair's front faces the table: so do they.
                add(atDesk && work ? Spot::Kind::Desk : Spot::Kind::Seat, pc, pc.at + f * 0.03f, f, furnitureSeat(pc.model));
                break;
            }
            default:
                break;
            }
            continue;
        }
        switch (pc.fixture) {
        case Fixture::KitchenRun:
            // At the counter, facing it (cooking, washing up).
            add(work ? Spot::Kind::Floor : Spot::Kind::Stand, pc, pc.at + f * (pc.size.y * 0.5f + 0.34f), -f, -1.0f);
            break;
        case Fixture::Counter: {
            if (!work)
                break;
            // Behind it, between the counter and the wall, facing the customers;
            // a counter right up against the wall is served from the front.
            const glm::vec2 behind = pc.at - f * (pc.size.y * 0.5f + 0.38f);
            if (room.r.contains(behind, -0.22f))
                add(Spot::Kind::Counter, pc, behind, f, -1.0f);
            else
                add(Spot::Kind::Counter, pc, pc.at + f * (pc.size.y * 0.5f + 0.4f), -f, -1.0f);
            break;
        }
        case Fixture::PalletRack:
        case Fixture::ShopShelf:
        case Fixture::WallShelf:
            if (!work)
                break;
            // Stocking the shelves, picking an order (one post per run of shelving).
            if (pc.fixture == Fixture::PalletRack || uk == UnitKind::Warehouse)
                add(Spot::Kind::Floor, pc, pc.at + f * (pc.size.y * 0.5f + 0.45f), -f, -1.0f);
            break;
        case Fixture::TvStand:
            if (home) // in front of the telly, standing (the sofa is a seat already)
                add(Spot::Kind::Stand, pc, pc.at + f * (pc.size.y * 0.5f + 1.3f), -f, -1.0f);
            break;
        case Fixture::Washer:
            if (home)
                add(Spot::Kind::Stand, pc, pc.at + f * (pc.size.y * 0.5f + 0.32f), -f, -1.0f);
            break;
        default:
            break;
        }
    }
    return out;
}

Tenancy lease(const life::Census& census, int bx, int bz, const std::vector<HomeSlot>& homes,
              const std::vector<Spot::Kind>& posts)
{
    Tenancy t;
    t.household.resize(homes.size());
    t.staff.resize(posts.size());
    if (!census.inside(bx, bz))
        return t;

    // The households on the block, in the census's order.
    std::map<int, std::vector<life::ResidentId>> byHousehold;
    const int n = census.block(bx, bz).homes;
    for (int u = 0; u < n; ++u) {
        const life::ResidentId id = census.residentOn(bx, bz, u);
        if (!census.valid(id))
            continue;
        byHousehold[census.resident(id).household].push_back(id);
    }
    t.households = int(byHousehold.size());
    // Who gets a real flat: a fair shuffle (by the household's own hash), then
    // each takes the free home that fits them best (the smallest that sleeps
    // them all, else the biggest left).
    std::vector<std::pair<uint64_t, const std::vector<life::ResidentId>*>> order;
    for (const auto& [h, members] : byHousehold)
        order.push_back({hashOf(0x7E4A47ull, uint64_t(members.front()), uint64_t(h)), &members});
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<bool> taken(homes.size(), false);
    size_t free = homes.size();
    for (const auto& entry : order) {
        const auto* members = entry.second;
        if (free == 0) {
            ++t.upstairs;
            continue;
        }
        const int want = int(members->size());
        int best = -1;
        for (size_t i = 0; i < homes.size(); ++i) {
            if (taken[i])
                continue;
            if (best < 0) {
                best = int(i);
                continue;
            }
            const int b = homes[size_t(best)].beds, c = homes[i].beds;
            const bool bFits = b >= want, cFits = c >= want;
            if ((cFits && !bFits) || (cFits && bFits && c < b) || (!cFits && !bFits && c > b))
                best = int(i);
        }
        taken[size_t(best)] = true;
        --free;
        t.household[size_t(best)] = *members;
        ++t.housed;
    }

    // The workers on the block, at the posts.
    const std::vector<Spot::Kind>& postKinds = posts;
    auto& staff = t.staff;
    staff.resize(postKinds.size());
    const auto [list, count] = census.workersOn(bx, bz);
    t.workers = count;
    if (postKinds.empty())
        return t;
    std::vector<std::pair<uint64_t, life::ResidentId>> workOrder;
    for (int i = 0; i < count; ++i)
        workOrder.push_back({hashOf(0x57AFF5ull, uint64_t(list[i])), list[i]});
    std::sort(workOrder.begin(), workOrder.end());
    // Round-robin: every post gets one worker before any gets a second (the
    // other shifts), at most three to a post; best-ranked posts first.
    constexpr int kShifts = 3;
    for (const auto& [h, id] : workOrder) {
        const life::Resident r = census.resident(id);
        int best = -1, bestRank = 99;
        size_t bestLoad = 99;
        for (size_t p = 0; p < postKinds.size(); ++p) {
            const int rank = postRank(r.job, postKinds[p]);
            if (rank < 0 || staff[p].size() >= size_t(kShifts))
                continue;
            if (staff[p].size() < bestLoad || (staff[p].size() == bestLoad && rank < bestRank)) {
                best = int(p);
                bestRank = rank;
                bestLoad = staff[p].size();
            }
        }
        if (best >= 0) {
            staff[size_t(best)].push_back(id);
            ++t.posted;
        }
    }
    return t;
}

} // namespace sandbox::interiors
