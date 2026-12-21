#include "props/RoofProps.h"

#include "Random.h"
#include "WorldMeshes.h"
#include "buildings/Catalog.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::props {

namespace {

using buildings::Use;

struct Roof {
    const RoofTop& top;
    std::vector<glm::vec4> used; // x0, z0, x1, z1
    Random rng;
};

bool overlaps(const glm::vec4& a, const glm::vec4& b)
{
    return a.x < b.z && b.x < a.z && a.y < b.w && b.y < a.w;
}

// Puts one prop somewhere free on the roof (a few tries), turned square to the roof.
bool place(Roof& r, KitProp id, std::vector<PlacedProp>& out, float margin = 0.7f, const glm::vec2* near = nullptr,
           float nearRadius = 0.0f)
{
    const KitPropInfo& info = kitPropInfo(id);
    const glm::vec2 lo = r.top.min + glm::vec2(1.1f), hi = r.top.max - glm::vec2(1.1f);
    for (int attempt = 0; attempt < 14; ++attempt) {
        const bool turned = r.rng.chance(0.5f);
        const float hx = 0.5f * (turned ? info.size.z : info.size.x), hz = 0.5f * (turned ? info.size.x : info.size.z);
        if (hi.x - lo.x < 2.0f * hx || hi.y - lo.y < 2.0f * hz)
            return false;
        glm::vec2 c;
        if (near) {
            c = *near + glm::vec2(r.rng.range(-nearRadius, nearRadius), r.rng.range(-nearRadius, nearRadius));
            c = glm::clamp(c, lo + glm::vec2(hx, hz), hi - glm::vec2(hx, hz));
        } else {
            c = {r.rng.range(lo.x + hx, hi.x - hx), r.rng.range(lo.y + hz, hi.y - hz)};
        }
        const glm::vec4 box{c.x - hx - margin, c.y - hz - margin, c.x + hx + margin, c.y + hz + margin};
        bool clear = true;
        for (const glm::vec4& t : r.top.taken)
            clear = clear && !overlaps(box, t);
        for (const glm::vec4& u : r.used)
            clear = clear && !overlaps(box, u);
        if (!clear)
            continue;
        r.used.push_back({c.x - hx, c.y - hz, c.x + hx, c.y + hz});
        // Square to the roof, either way round (a quarter or half turn more now and then).
        const float yaw = (turned ? 1.5707963f : 0.0f) + (r.rng.chance(0.5f) ? 3.1415927f : 0.0f);
        out.push_back({id, {c.x, r.top.y + 0.02f, c.y}, yaw});
        return true;
    }
    return false;
}

void commercial(Roof& r, float area, bool kitchen, std::vector<PlacedProp>& out)
{
    // About one packaged unit per 150-250 m2 of roof (cooling load of a city block building).
    const int units = std::clamp(int(area / r.rng.range(150.0f, 260.0f)), 1, 9);
    const KitProp big = area > 900.0f ? KitProp::RtuLarge : area > 350.0f ? KitProp::RtuMedium : KitProp::RtuSmall;
    for (int i = 0; i < units; ++i) {
        const float roll = r.rng.unit();
        const KitProp id = roll < 0.55f ? big : roll < 0.85f ? KitProp::RtuMedium : KitProp::RtuSmall;
        if (place(r, id, out) && r.rng.chance(0.35f)) {
            const glm::vec2 at{out.back().position.x, out.back().position.z};
            place(r, KitProp::PipeRun, out, 0.3f, &at, 4.0f);
        }
    }
    if (kitchen)
        for (int i = r.rng.range(1, 2); i > 0; --i)
            place(r, KitProp::ExhaustFan, out);
    for (int i = r.rng.range(1, 3); i > 0; --i)
        place(r, r.rng.chance(0.6f) ? KitProp::MushroomVent : KitProp::VentStacks, out);
    if (r.rng.chance(0.25f))
        place(r, KitProp::SatelliteDish, out);
}

void flats(Roof& r, float area, bool old, std::vector<PlacedProp>& out)
{
    // A condenser per flat or two that has its own AC, lined up along one edge.
    const int condensers = std::clamp(int(area / r.rng.range(40.0f, 90.0f)), 1, 12);
    glm::vec2 row = r.rng.chance(0.5f) ? glm::vec2(r.top.min.x + 2.0f, r.top.min.y + 2.0f) : glm::vec2(r.top.max.x - 2.0f, r.top.max.y - 2.0f);
    for (int i = 0; i < condensers; ++i) {
        place(r, KitProp::Condenser, out, 0.4f, &row, 3.5f);
        row += glm::vec2(1.4f, 0.0f) * (r.top.max.x - r.top.min.x > r.top.max.y - r.top.min.y ? 1.0f : 0.0f) +
               glm::vec2(0.0f, 1.4f) * (r.top.max.x - r.top.min.x > r.top.max.y - r.top.min.y ? 0.0f : 1.0f);
    }
    for (int i = r.rng.range(1, 3); i > 0; --i)
        place(r, KitProp::VentStacks, out, 0.4f);
    for (int i = r.rng.range(0, 3); i > 0; --i)
        place(r, KitProp::SatelliteDish, out, 0.4f);
    if (old && r.rng.chance(0.4f))
        place(r, KitProp::Aerial, out, 1.2f);
    if (r.rng.chance(0.5f))
        place(r, KitProp::TurbineVent, out, 0.4f);
    if (r.rng.chance(0.3f))
        place(r, KitProp::Skylight, out);
    if (area > 300.0f && r.rng.chance(0.4f))
        place(r, KitProp::RtuSmall, out); // the common parts
}

void industrial(Roof& r, float area, std::vector<PlacedProp>& out)
{
    // Rows of skylights down the middle, whirlybirds between, a unit or two.
    const glm::vec2 c = (r.top.min + r.top.max) * 0.5f;
    const bool alongX = r.top.max.x - r.top.min.x > r.top.max.y - r.top.min.y;
    const float len = alongX ? r.top.max.x - r.top.min.x : r.top.max.y - r.top.min.y;
    const int n = std::clamp(int((len - 4.0f) / 4.0f), 1, 10);
    for (int i = 0; i < n; ++i) {
        const float t = (float(i) + 0.5f) / float(n) - 0.5f;
        const glm::vec2 at = c + (alongX ? glm::vec2(t * (len - 4.0f), 0.0f) : glm::vec2(0.0f, t * (len - 4.0f)));
        place(r, i % 3 == 1 ? KitProp::TurbineVent : KitProp::Skylight, out, 0.3f, &at, 0.3f);
    }
    for (int i = r.rng.range(1, std::clamp(int(area / 400.0f), 1, 4)); i > 0; --i)
        place(r, area > 600.0f ? KitProp::RtuMedium : KitProp::RtuSmall, out);
    for (int i = r.rng.range(1, 3); i > 0; --i)
        place(r, KitProp::TurbineVent, out, 0.4f);
}

} // namespace

void roofPropsForBlock(const World& world, int bx, int bz, std::vector<PlacedProp>& out)
{
    const BlockPlan& block = world.planBlock(bx, bz);
    if (block.lots.empty())
        return;
    std::vector<RoofTop> roofs;
    roofTops(block, world.settings().kerbHeight, roofs);
    for (const RoofTop& top : roofs) {
        Roof r{top, {}, Random(hashOf(top.seed, 93))};
        const glm::vec2 rs = top.max - top.min;
        const float area = rs.x * rs.y;
        // Every roof: its hatch (unless the stair housing's door is the way up), something to vent.
        if (top.taken.empty() || r.rng.chance(0.4f))
            place(r, KitProp::RoofHatch, out);
        const Use use = Use(top.use);
        const bool kitchen = top.shop == ShopKind::Diner || ((use == Use::MixedUse || use == Use::CornerShop) && r.rng.chance(0.3f)) ||
                             (use == Use::Hotel && r.rng.chance(0.7f));
        switch (use) {
        case Use::Office:
        case Use::OfficeTower:
        case Use::Hotel:
        case Use::CornerShop: commercial(r, area, kitchen, out); break;
        case Use::MixedUse:
            commercial(r, area * 0.5f, kitchen, out);
            flats(r, area * 0.4f, true, out);
            break;
        case Use::Warehouse:
        case Use::Loft: industrial(r, area, out); break;
        case Use::Apartments: flats(r, area, false, out); break;
        default: flats(r, area, true, out); break; // walk-ups, greystones, two-flats
        }
    }
}

} // namespace sandbox::props
