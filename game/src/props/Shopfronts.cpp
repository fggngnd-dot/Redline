#include "props/Shopfronts.h"

#include "IndustrialYards.h"
#include "props/BackLots.h"
#include "Random.h"
#include "StreetProps.h"
#include "WorldMeshes.h"
#include "city/Zones.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::props {

namespace {

// A building's front: from `a` along `along` for `length` metres, `out` toward the street.
struct Front {
    glm::vec2 a{0.0f}, along{0.0f}, out{0.0f};
    float length = 0.0f;
};

Front frontOf(const Lot& lot, int side)
{
    switch (side) {
    case 0: return {{lot.x0, lot.z0}, {1, 0}, {0, -1}, lot.x1 - lot.x0};
    case 1: return {{lot.x1, lot.z1}, {-1, 0}, {0, 1}, lot.x1 - lot.x0};
    case 2: return {{lot.x0, lot.z1}, {0, -1}, {-1, 0}, lot.z1 - lot.z0};
    default: return {{lot.x1, lot.z0}, {0, 1}, {1, 0}, lot.z1 - lot.z0};
    }
}

// Lays props along a stretch of a front (u0..u1 metres), each its own depth off the wall, its front to the street.
// Its footprint, turned with it.
void footprint(const PlacedProp& q, glm::vec2& lo, glm::vec2& hi)
{
    const glm::vec3 s = kitPropInfo(q.id).size;
    const float c = std::abs(std::cos(q.yaw)), sn = std::abs(std::sin(q.yaw));
    const glm::vec2 h{0.5f * (s.x * c + s.z * sn), 0.5f * (s.x * sn + s.z * c)};
    lo = glm::vec2(q.position.x, q.position.z) - h, hi = glm::vec2(q.position.x, q.position.z) + h;
}

bool clearOf(const PlacedProp& p, const std::vector<PlacedProp>& others)
{
    glm::vec2 lo, hi, lo2, hi2;
    footprint(p, lo, hi);
    for (const PlacedProp& o : others) {
        footprint(o, lo2, hi2);
        if (lo.x < hi2.x && lo2.x < hi.x && lo.y < hi2.y && lo2.y < hi.y)
            return false;
    }
    return true;
}

struct Run {
    const Front& f;
    float k, u, end;
    std::vector<PlacedProp>& out;
    const std::vector<PlacedProp>* avoid = nullptr; // back-lot props round the corner
    bool put(KitProp id, Random& rng, float gap = 0.25f)
    {
        const KitPropInfo& info = kitPropInfo(id);
        if (u + info.size.x > end)
            return false;
        const float mid = u + info.size.x * 0.5f;
        const glm::vec2 p = f.a + f.along * mid + f.out * (info.size.z * 0.5f + 0.12f + rng.range(0.0f, 0.06f));
        const PlacedProp prop{id, {p.x, k, p.y}, std::atan2(f.out.x, f.out.y) + rng.range(-0.03f, 0.03f)};
        u += info.size.x + gap;
        if (avoid && !clearOf(prop, *avoid))
            return false;
        out.push_back(prop);
        return true;
    }
};

} // namespace

void shopfrontPropsForBlock(const World& world, int bx, int bz, std::vector<PlacedProp>& out)
{
    const BlockPlan& block = world.planBlock(bx, bz);
    if (block.kind != BlockKind::Urban || block.lots.empty())
        return;
    const float k = world.settings().kerbHeight;
    const bool industrial = block.style == DistrictKind::Industrial;
    std::vector<PlacedProp> backLots;
    backLotPropsForBlock(world, bx, bz, backLots);
    for (const Lot& lot : block.lots) {
        if (lot.place != PlaceId::None || lot.utility || lotRemoved(lot.seed) || isYardLot(block, lot))
            continue;
        Random rng(hashOf(lot.seed, 96));
        const Front f = frontOf(lot, lot.facing);
        if (f.length < 8.0f)
            continue;
        // Either side of the door (the middle of the front, 1.2 m wide, a step clear of it).
        Run left{f, k, 0.5f, f.length * 0.5f - 1.0f, out, &backLots};
        Run right{f, k, f.length * 0.5f + 1.0f, f.length - 0.5f, out, &backLots};
        const glm::vec2 centre{(lot.x0 + lot.x1) * 0.5f, (lot.z0 + lot.z1) * 0.5f};
        const int wealth = zoneAt(world, centre).wealth;
        switch (lot.shop) {
        case ShopKind::CornerStore:
            // Ice and propane by the wall, drinks on the other side, the day's deals by the door.
            if (rng.chance(0.6f))
                left.put(KitProp::IceChest, rng);
            if (rng.chance(wealth <= 5 ? 0.4f : 0.15f))
                left.put(KitProp::PropaneCage, rng);
            if (rng.chance(0.55f))
                right.u = std::max(right.u, right.end - 2.3f), right.put(KitProp::VendingSoda, rng, 0.1f);
            if (rng.chance(0.3f))
                right.put(KitProp::VendingSnack, rng);
            if (rng.chance(0.3f))
                left.u = std::max(left.u, left.end - 0.7f), left.put(KitProp::SandwichBoard, rng);
            break;
        case ShopKind::Diner:
            if (wealth >= 3 && rng.chance(0.65f)) {
                const int sets = rng.chance(0.5f) ? 2 : 1;
                for (int i = 0; i < sets; ++i)
                    right.put(KitProp::CafeSet, rng, 0.5f);
            }
            if (rng.chance(0.35f)) {
                Run byDoor{f, k, left.end - 2.2f, left.end - 0.8f, out, &backLots};
                byDoor.put(KitProp::Planter, rng);
                left.end = left.end - 2.2f - 0.2f; // the board goes past it, nearer the corner
            }
            if (rng.chance(0.7f))
                left.u = std::max(left.u, left.end - 0.7f), left.put(KitProp::SandwichBoard, rng);
            break;
        case ShopKind::Clothing:
            // Planters either side of the door.
            if (rng.chance(wealth >= 4 ? 0.75f : 0.4f)) {
                Run l{f, k, left.end - 1.35f, left.end, out, &backLots}, r{f, k, right.u, right.u + 1.35f, out, &backLots};
                l.put(KitProp::Planter, rng);
                r.put(KitProp::Planter, rng);
            }
            if (rng.chance(0.25f))
                left.put(KitProp::SandwichBoard, rng);
            break;
        default:
            // A clothing donation bin against a warehouse on an industrial street, now and then.
            if (industrial && rng.chance(0.08f)) {
                const float sw = world.settings().sidewalkWidth;
                const float edge[4] = {lot.z0 - (block.z0 + sw), (block.z1 - sw) - lot.z1, lot.x0 - (block.x0 + sw), (block.x1 - sw) - lot.x1};
                for (int side = 0; side < 4; ++side)
                    if (edge[side] < 0.6f) { // this side of the lot is on the sidewalk
                        const Front sf = frontOf(lot, side);
                        std::vector<PlacedProp> bin;
                        Run run{sf, k, rng.range(1.0f, std::max(1.0f, sf.length - 3.0f)), sf.length - 0.5f, bin, &backLots};
                        if (run.put(KitProp::DonationBin, rng)) {
                            // Not where the street's own dumpsters, bags and pallets stand.
                            std::vector<StreetProp> street;
                            streetPropsForBlock(world, bx, bz, street);
                            bool clear = true;
                            for (const StreetProp& sp : street)
                                if (glm::length(glm::vec2(sp.position.x - bin[0].position.x, sp.position.z - bin[0].position.z)) < 2.6f)
                                    clear = false;
                            if (clear)
                                out.push_back(bin[0]);
                        }
                        break;
                    }
            }
            break;
        }
    }
}

} // namespace sandbox::props
