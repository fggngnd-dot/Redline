#include "props/WallLights.h"

#include "Random.h"
#include "WorldMeshes.h"
#include "IndustrialYards.h"
#include "buildings/Catalog.h"
#include "buildings/NeonPlan.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::props {

namespace {

using buildings::Use;

struct Wall {
    int side = 0;
    glm::vec3 a{0.0f}, b{0.0f}; // ends, left to right seen from outside
    glm::vec3 out{0.0f};
    float length = 0.0f;
};

Wall wallOf(float x0, float z0, float x1, float z1, int side)
{
    Wall w;
    w.side = side;
    switch (side) {
    case 0: w.out = {0, 0, -1}; w.a = {x1, 0, z0}; w.b = {x0, 0, z0}; break;
    case 1: w.out = {0, 0, 1}; w.a = {x0, 0, z1}; w.b = {x1, 0, z1}; break;
    case 2: w.out = {-1, 0, 0}; w.a = {x0, 0, z0}; w.b = {x0, 0, z1}; break;
    default: w.out = {1, 0, 0}; w.a = {x1, 0, z1}; w.b = {x1, 0, z0}; break;
    }
    w.length = glm::length(w.b - w.a);
    return w;
}

// Is anything built right up against this wall (another lot within a couple of metres)?
bool blocked(const BlockPlan& block, const Lot& lot, const Wall& w)
{
    const glm::vec3 mid = (w.a + w.b) * 0.5f + w.out * 1.5f;
    for (const Lot& o : block.lots)
        if (&o != &lot && mid.x > o.x0 - 0.5f && mid.x < o.x1 + 0.5f && mid.z > o.z0 - 0.5f && mid.z < o.z1 + 0.5f)
            return true;
    return false;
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

void put(std::vector<PlacedProp>& out, KitProp id, const Wall& w, float t, float y)
{
    const glm::vec3 p = w.a + (w.b - w.a) * t + w.out * 0.02f;
    out.push_back({id, {p.x, y, p.z}, std::atan2(w.out.x, w.out.z)});
}

// Keeps lights off the stretch of wall a neon sign hangs on.
bool nearNeon(const std::vector<buildings::NeonSpot>& neon, int lotIndex, const Wall& w, float t, float y, float reach)
{
    const glm::vec3 p = w.a + (w.b - w.a) * t;
    for (const buildings::NeonSpot& n : neon) {
        if (n.lot != lotIndex || glm::dot(n.out, w.out) < 0.9f)
            continue;
        const float along = std::abs(glm::dot(n.centre - p, glm::normalize(w.b - w.a)));
        const float half = n.vertical ? 0.6f : n.maxWidth * 0.5f + 0.5f;
        if (along < half + reach && std::abs(n.centre.y - y) < 4.0f + (n.vertical ? 6.0f : 0.0f))
            return true;
    }
    return false;
}

} // namespace

void wallLightsForBlock(const World& world, int bx, int bz, std::vector<PlacedProp>& out)
{
    const BlockPlan& block = world.planBlock(bx, bz);
    if (block.lots.empty() || block.kind == BlockKind::Corridor)
        return;
    const float k = world.settings().kerbHeight;
    std::vector<buildings::NeonSpot> neon;
    bool neonRead = false;
    for (size_t li = 0; li < block.lots.size(); ++li) {
        const Lot& lot = block.lots[li];
        if (lot.place != PlaceId::None || lot.utility || lotRemoved(lot.seed))
            continue;
        Random rng(hashOf(lot.seed, 94));
        if (lot.house) {
            if (block.coastTown != CoastTown::None)
                continue; // island towns' houses are coast/'s
            // A lantern by the front door, a jelly jar over the back one.
            const HouseShape h = houseShape(lot);
            const Wall front = wallOf(h.x0, h.z0, h.x1, h.z1, lot.facing);
            if (front.length > 3.0f)
                put(out, KitProp::Sconce, front, 0.5f + (rng.chance(0.5f) ? 0.12f : -0.12f), k + 2.0f);
            const int back = lot.facing ^ 1;
            const Wall rear = wallOf(h.x0, h.z0, h.x1, h.z1, back);
            if (rear.length > 3.0f && rng.chance(0.7f))
                put(out, KitProp::JellyJar, rear, rng.range(0.3f, 0.7f), k + 2.2f);
            continue;
        }
        if (isYardLot(block, lot))
            continue;
        if (!neonRead) {
            neon = buildings::neonSpots(block);
            neonRead = true;
        }
        const buildings::BuildingInfo info = buildings::catalogEntry(block, lot);
        const Use use = info.use;
        const bool shop = lot.shop != ShopKind::None || use == Use::MixedUse || use == Use::CornerShop;
        const bool flats = use == Use::TwoFlat || use == Use::Greystone || use == Use::Walkup || use == Use::Apartments;
        const bool works = use == Use::Warehouse || use == Use::Loft;
        for (int side = 0; side < 4; ++side) {
            const Wall w = wallOf(lot.x0, lot.z0, lot.x1, lot.z1, side);
            if (w.length < 4.0f || blocked(block, lot, w))
                continue;
            const bool street = streetSide(block, lot, side);
            const bool front = street && (side == lot.facing || !streetSide(block, lot, lot.facing));
            if (front && shop) {
                // Goosenecks over the shop front (if neon isn't there already).
                const int n = std::clamp(int(w.length / 3.2f), 1, 4);
                for (int i = 0; i < n; ++i) {
                    const float t = 0.5f + (float(i) - 0.5f * float(n - 1)) * 3.0f / w.length;
                    if (!nearNeon(neon, int(li), w, t, k + 4.5f, 0.6f))
                        put(out, KitProp::Gooseneck, w, t, k + 4.5f);
                }
            } else if (front && flats) {
                // A pair of lanterns either side of the front door.
                for (float d : {-1.0f, 1.0f})
                    if (!nearNeon(neon, int(li), w, 0.5f + d * 1.0f / w.length, k + 2.1f, 0.3f))
                        put(out, KitProp::Sconce, w, 0.5f + d * 1.0f / w.length, k + 2.1f);
            } else if (front && works) {
                put(out, KitProp::Floodlight, w, rng.range(0.3f, 0.7f), k + 5.2f);
            } else if (front) {
                if (rng.chance(0.5f))
                    for (float d : {-1.4f, 1.4f})
                        put(out, KitProp::Bulkhead, w, 0.5f + d / w.length, k + 2.6f);
            } else {
                // A side or back wall: wall packs down its length, a light over a back door.
                const float pitch = rng.range(9.0f, 14.0f);
                const int n = std::max(1, int(w.length / pitch));
                const float y = k + rng.range(3.6f, 4.6f);
                for (int i = 0; i < n; ++i) {
                    const float t = (float(i) + 0.5f) / float(n);
                    if (!nearNeon(neon, int(li), w, t, y, 0.6f))
                        put(out, works ? (i % 2 ? KitProp::Floodlight : KitProp::WallPack) : KitProp::WallPack, w, t, y);
                }
                if (!street && rng.chance(0.75f))
                    put(out, rng.chance(0.5f) ? KitProp::Bulkhead : KitProp::JellyJar, w, rng.range(0.15f, 0.85f), k + 2.4f);
            }
        }
    }
}

} // namespace sandbox::props
