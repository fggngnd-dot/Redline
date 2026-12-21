#include "props/BackLots.h"

#include "IndustrialYards.h"
#include "Random.h"
#include "WorldMeshes.h"
#include "buildings/Catalog.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::props {

namespace {

using buildings::Use;

struct Wall {
    glm::vec3 a{0.0f}, b{0.0f}, out{0.0f};
    float length = 0.0f;
};

Wall wallOf(float x0, float z0, float x1, float z1, int side)
{
    Wall w;
    switch (side) {
    case 0: w.out = {0, 0, -1}; w.a = {x1, 0, z0}; w.b = {x0, 0, z0}; break;
    case 1: w.out = {0, 0, 1}; w.a = {x0, 0, z1}; w.b = {x1, 0, z1}; break;
    case 2: w.out = {-1, 0, 0}; w.a = {x0, 0, z0}; w.b = {x0, 0, z1}; break;
    default: w.out = {1, 0, 0}; w.a = {x1, 0, z1}; w.b = {x1, 0, z0}; break;
    }
    w.length = glm::length(w.b - w.a);
    return w;
}

// Room in front of the wall (nothing built within `room` metres of it, along its middle stretch).
bool open(const BlockPlan& block, const Lot& self, const Wall& w, float room)
{
    for (float t : {0.2f, 0.5f, 0.8f}) {
        const glm::vec3 p = w.a + (w.b - w.a) * t + w.out * room;
        for (const Lot& o : block.lots)
            if (&o != &self && p.x > o.x0 - 0.3f && p.x < o.x1 + 0.3f && p.z > o.z0 - 0.3f && p.z < o.z1 + 0.3f)
                return false;
    }
    return true;
}

bool streetSide(const BlockPlan& block, const Lot& lot, int side)
{
    float x0 = 1e9f, z0 = 1e9f, x1 = -1e9f, z1 = -1e9f;
    for (const Lot& l : block.lots) {
        x0 = std::min(x0, l.x0);
        z0 = std::min(z0, l.z0);
        x1 = std::max(x1, l.x1);
        z1 = std::max(z1, l.z1);
    }
    constexpr float eps = 0.6f;
    switch (side) {
    case 0: return std::abs(lot.z0 - z0) < eps;
    case 1: return std::abs(lot.z1 - z1) < eps;
    case 2: return std::abs(lot.x0 - x0) < eps;
    default: return std::abs(lot.x1 - x1) < eps;
    }
}

// Lays props along a wall from t, each standing off it by its own depth, front turned out.
struct Row {
    const Wall& w;
    float k;
    float t;              // where along the wall (0..1) the next one goes
    std::vector<PlacedProp>& out;
    void put(KitProp id, Random& rng, float gap = 0.12f, float turn = 0.0f)
    {
        const KitPropInfo& info = kitPropInfo(id);
        // A little off square, but never so much that a corner swings into the wall or the next one.
        const float swing = std::min(0.12f, 0.1f / (0.5f * info.size.x));
        // Its footprint along the wall and out from it, turned (a cart left at an angle takes more room).
        const float c = std::abs(std::cos(std::abs(turn) + swing)), s = std::abs(std::sin(std::abs(turn) + swing));
        const float along = info.size.x * c + info.size.z * s, depth = info.size.x * s + info.size.z * c;
        const float half = along * 0.5f / w.length;
        if (t + half > 0.95f)
            return;
        t += half;
        const glm::vec3 p = w.a + (w.b - w.a) * t + w.out * (depth * 0.5f + 0.15f + rng.range(0.0f, 0.12f));
        out.push_back({id, {p.x, k, p.z}, std::atan2(w.out.x, w.out.z) + turn + rng.range(-swing, swing)});
        t += half + gap / w.length;
    }
};

} // namespace

void backLotPropsForBlock(const World& world, int bx, int bz, std::vector<PlacedProp>& out)
{
    const BlockPlan& block = world.planBlock(bx, bz);
    if (block.lots.empty() || block.kind == BlockKind::Corridor)
        return;
    const float k = world.settings().kerbHeight;
    for (const Lot& lot : block.lots) {
        if (lot.place != PlaceId::None || lot.utility || lotRemoved(lot.seed) || isYardLot(block, lot))
            continue;
        if (lot.house && block.coastTown != CoastTown::None)
            continue;
        Random rng(hashOf(lot.seed, 95));
        float x0 = lot.x0, z0 = lot.z0, x1 = lot.x1, z1 = lot.z1;
        if (lot.house) {
            const HouseShape h = houseShape(lot);
            x0 = h.x0, z0 = h.z0, x1 = h.x1, z1 = h.z1;
        }
        const Use use = lot.house ? Use::House : buildings::catalogEntry(block, lot).use;
        // The back (opposite the front), else a side, with room to stand things.
        const int sides[4] = {lot.facing ^ 1, lot.facing < 2 ? 2 : 0, lot.facing < 2 ? 3 : 1, lot.facing};
        int side = -1;
        for (int s : sides) {
            const Wall w = wallOf(x0, z0, x1, z1, s);
            if (w.length > 4.0f && open(block, lot, w, lot.house ? 1.6f : 2.2f) && (s != lot.facing || lot.house) &&
                (lot.house || !streetSide(block, lot, s) || s != lot.facing)) {
                side = s;
                break;
            }
        }
        if (side < 0)
            continue;
        const Wall w = wallOf(x0, z0, x1, z1, side);
        Row row{w, k, rng.range(0.08f, 0.35f), out};
        // A building being gutted: a roll-off along its open side, and the carts beyond it.
        if (!lot.house && w.length > 9.0f && rng.chance(0.05f) && open(block, lot, w, 3.2f)) {
            row.t = 0.06f;
            row.put(KitProp::RollOff, rng, 0.5f);
        }
        const bool flats = use == Use::TwoFlat || use == Use::Greystone || use == Use::Walkup || use == Use::Apartments || use == Use::MixedUse;
        const bool shop = lot.shop != ShopKind::None || use == Use::CornerShop || use == Use::MixedUse || use == Use::Hotel;
        const bool works = use == Use::Warehouse || use == Use::Loft;
        if (lot.house || flats) {
            // A black cart (or a few, for a building of flats) and the blue one.
            const int carts = lot.house ? 1 : std::clamp(rng.range(1, 3), 1, 3);
            for (int i = 0; i < carts; ++i)
                row.put(KitProp::GarbageCart, rng);
            if (rng.chance(0.8f))
                row.put(KitProp::RecyclingCart, rng);
            if (rng.chance(0.06f))
                row.put(rng.chance(0.5f) ? KitProp::Sofa : KitProp::Mattress, rng, 0.3f);
            if (rng.chance(0.15f))
                row.put(KitProp::BagPile, rng, 0.2f);
        }
        if (shop) {
            row.t += 0.05f;
            row.put(KitProp::BagPile, rng, 0.3f);
            if (rng.chance(0.7f))
                row.put(KitProp::BoxPile, rng, 0.3f);
            if (rng.chance(0.08f))
                row.put(KitProp::ShoppingCart, rng, 0.3f, rng.range(-1.0f, 1.0f));
        }
        if (works) {
            if (rng.chance(0.45f))
                row.put(KitProp::TyreStack, rng, 0.4f);
            if (rng.chance(0.5f))
                row.put(KitProp::BoxPile, rng, 0.3f);
            row.put(KitProp::GarbageCart, rng);
        }
        if (rng.chance(0.015f))
            row.put(KitProp::ShoppingCart, rng, 0.3f, rng.range(-1.2f, 1.2f));
    }
}

} // namespace sandbox::props
