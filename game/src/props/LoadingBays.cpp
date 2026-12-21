#include "props/LoadingBays.h"

#include "Random.h"
#include "StreetProps.h"
#include "WorldMeshes.h"
#include "props/BackLots.h"
#include "props/Shopfronts.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::props {

namespace {

void footprint(const PlacedProp& q, glm::vec2& lo, glm::vec2& hi)
{
    const glm::vec3 s = kitPropInfo(q.id).size;
    const float c = std::abs(std::cos(q.yaw)), sn = std::abs(std::sin(q.yaw));
    const glm::vec2 h{0.5f * (s.x * c + s.z * sn), 0.5f * (s.x * sn + s.z * c)};
    lo = glm::vec2(q.position.x, q.position.z) - h, hi = glm::vec2(q.position.x, q.position.z) + h;
}

// Lays props along the wall away from the bay: `dir` +1 toward the wall's end, -1 toward its start.
struct Row {
    const GarageOpening& g;
    float k, u, limit;
    int dir;
    std::vector<PlacedProp>& out;
    const std::vector<PlacedProp>& avoid;
    const std::vector<StreetProp>& street;
    bool put(KitProp id, Random& rng, bool sideways = false, float gap = 0.2f)
    {
        const glm::vec3 s = kitPropInfo(id).size;
        const float along = sideways ? s.z : s.x, depth = sideways ? s.x : s.z;
        const float far = u + float(dir) * along;
        if (dir > 0 ? far > limit : far < limit)
            return false;
        const float mid = u + float(dir) * along * 0.5f;
        const glm::vec2 p = g.origin + g.t * mid + g.n * (depth * 0.5f + 0.1f + rng.range(0.0f, 0.08f));
        const float face = std::atan2(g.n.x, g.n.y);
        const PlacedProp prop{id, {p.x, k, p.y}, face + (sideways ? 1.5708f : 0.0f) + rng.range(-0.04f, 0.04f)};
        u = far + float(dir) * gap;
        glm::vec2 lo, hi, lo2, hi2;
        footprint(prop, lo, hi);
        for (const std::vector<PlacedProp>* list : {&avoid, static_cast<const std::vector<PlacedProp>*>(&out)})
            for (const PlacedProp& o : *list) {
                footprint(o, lo2, hi2);
                if (lo.x < hi2.x && lo2.x < hi.x && lo.y < hi2.y && lo2.y < hi.y)
                    return false;
            }
        for (const StreetProp& sp : street) {
            glm::vec3 a, b;
            if (sp.kind == StreetPropKind::TrashBags) // soft, so no collider: keep clear of the heap anyway
                a = sp.position - glm::vec3(0.8f), b = sp.position + glm::vec3(0.8f);
            else if (sp.kind == StreetPropKind::Manhole || !streetPropCollider(sp, a, b))
                continue;
            if (lo.x < b.x + 0.2f && a.x - 0.2f < hi.x && lo.y < b.z + 0.2f && a.z - 0.2f < hi.y)
                return false;
        }
        out.push_back(prop);
        return true;
    }
};

} // namespace

void loadingBayPropsForBlock(const World& world, int bx, int bz, std::vector<PlacedProp>& out)
{
    const BlockPlan& block = world.planBlock(bx, bz);
    if (block.kind != BlockKind::Urban || block.lots.empty())
        return;
    const float k = world.settings().kerbHeight;
    std::vector<PlacedProp> avoid;
    std::vector<StreetProp> street;
    bool read = false;
    for (const Lot& lot : block.lots) {
        GarageOpening g;
        if (!garageOpeningFor(block, lot, g) || !g.loading)
            continue;
        if (!read) {
            backLotPropsForBlock(world, bx, bz, avoid);
            shopfrontPropsForBlock(world, bx, bz, avoid);
            streetPropsForBlock(world, bx, bz, street);
            read = true;
        }
        Random rng(hashOf(lot.seed, 99));
        if (rng.chance(0.12f))
            continue; // swept clean
        // Clear of the bay and its bollards; no further than about 7 m from it.
        const float a = g.along - g.width * 0.5f - 0.75f, b = g.along + g.width * 0.5f + 0.75f;
        Row left{g, k, a, std::max(0.4f, a - 7.0f), -1, out, avoid, street};
        Row right{g, k, b, std::min(g.wallLength - 0.4f, b + 7.0f), 1, out, avoid, street};
        // Beside the door: the pallet jack parked along the wall, or the forklift's gas.
        if (rng.chance(0.45f))
            left.put(KitProp::PalletJack, rng, true, 0.3f);
        if (rng.chance(0.35f))
            left.put(KitProp::PropaneRack, rng);
        if (rng.chance(0.3f))
            left.put(KitProp::SpillPallet, rng);
        if (rng.chance(0.2f))
            left.put(KitProp::CableReel, rng);
        // The other side: what's going out, and what came back.
        if (rng.chance(0.7f))
            right.put(KitProp::PalletStack, rng, false, 0.1f);
        if (rng.chance(0.5f))
            right.put(rng.chance(0.6f) ? KitProp::PalletLoad : KitProp::IbcTote, rng);
        if (rng.chance(0.3f))
            right.put(KitProp::Stillage, rng);
        if (rng.chance(0.2f))
            right.put(KitProp::IbcTote, rng);
    }
}

} // namespace sandbox::props
