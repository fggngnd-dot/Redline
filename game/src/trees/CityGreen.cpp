#include "trees/CityGreen.h"

#include "GroundMeshes.h"
#include "Island.h"
#include "Random.h"
#include "StreetProps.h"
#include "WorldMeshes.h"
#include "buildings/Catalog.h"
#include "buildings/Collection.h"
#include "roads/RoadNetwork.h"
#include "trees/CityPlants.h"
#include "trees/Coast.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::trees {

namespace {

constexpr float kTau = 6.2831853f;
constexpr float kParkway = 1.7f; // grass strip from the kerb in
// Trees stand near the kerb, clear of the walking line (people and carts keep
// ~1.6 m in from the kerb, StreetVendors' loop and the crowds' lanes).
constexpr float kPitInGrate = 0.7f, kPitInParkway = 0.55f;
// A street tree's trunk stays this slim (radius, m), so it never reaches the walking line.
constexpr float kStreetTrunk = 0.36f;
constexpr float kClearOfFurniture = 4.0f; // along the kerb, from a bench's (or rack's) middle

// A block side as the street props walk it: from `start` along `dir`, with
// `out` pointing at the road.
struct Edge {
    glm::vec2 start, dir, out;
    float length;
    glm::vec2 at(float t, float in) const { return start + dir * t - out * in; }
};

std::array<Edge, 4> edgesOf(const BlockPlan& b)
{
    return {{{{b.x0, b.z0}, {1, 0}, {0, -1}, b.x1 - b.x0},
             {{b.x1, b.z1}, {-1, 0}, {0, 1}, b.x1 - b.x0},
             {{b.x0, b.z1}, {0, -1}, {-1, 0}, b.z1 - b.z0},
             {{b.x1, b.z0}, {0, 1}, {1, 0}, b.z1 - b.z0}}};
}

// Where a lot sits along an edge (t from..to), if it fronts it (within `reach` of the block side).
bool lotAlong(const BlockPlan& b, const Lot& lot, int edge, float reach, float& t0, float& t1)
{
    switch (edge) {
    case 0: t0 = lot.x0 - b.x0; t1 = lot.x1 - b.x0; return lot.z0 - b.z0 < reach;
    case 1: t0 = b.x1 - lot.x1; t1 = b.x1 - lot.x0; return b.z1 - lot.z1 < reach;
    case 2: t0 = b.z1 - lot.z1; t1 = b.z1 - lot.z0; return lot.x0 - b.x0 < reach;
    default: t0 = lot.z0 - b.z0; t1 = lot.z1 - b.z0; return b.x1 - lot.x1 < reach;
    }
}

// The lot side nearest the block's edge: where a house faces.
int frontSide(const BlockPlan& b, const Lot& lot)
{
    const float d[4] = {lot.z0 - b.z0, b.z1 - lot.z1, lot.x0 - b.x0, b.x1 - lot.x1};
    int best = 0;
    for (int i = 1; i < 4; ++i)
        if (d[i] < d[best])
            best = i;
    return best;
}
glm::vec2 outward(int side)
{
    switch (side) {
    case 0: return {0, -1};
    case 1: return {0, 1};
    case 2: return {-1, 0};
    default: return {1, 0};
    }
}
int opposite(int side) { return side ^ 1; }

bool residential(const BlockPlan& b)
{
    if (b.coastTown != CoastTown::None)
        return false;
    if (b.kind == BlockKind::Park)
        return true;
    return (b.style == DistrictKind::Bungalow || b.style == DistrictKind::Neighbour) && b.density < 0.6f;
}

Species pickFrom(float pick, std::initializer_list<std::pair<Species, float>> table)
{
    float total = 0.0f;
    for (const auto& e : table)
        total += e.second;
    float x = pick * total;
    for (const auto& e : table) {
        if (x < e.second)
            return e.first;
        x -= e.second;
    }
    return table.begin()->first;
}

Species streetSpecies(const BlockPlan& b, float pick)
{
    if (b.kind == BlockKind::Park)
        return pickFrom(pick, {{Species::AmericanElm, 0.3f}, {Species::Linden, 0.2f}, {Species::LondonPlane, 0.2f}, {Species::HoneyLocust, 0.15f},
                               {Species::NorwayMaple, 0.15f}});
    switch (b.style) {
    case DistrictKind::Downtown:
        return pickFrom(pick, {{Species::HoneyLocust, 0.55f}, {Species::Linden, 0.22f}, {Species::LondonPlane, 0.12f}, {Species::CalleryPear, 0.11f}});
    case DistrictKind::Midrise:
        return pickFrom(pick, {{Species::HoneyLocust, 0.32f}, {Species::Linden, 0.22f}, {Species::LondonPlane, 0.15f}, {Species::AmericanElm, 0.1f},
                               {Species::CalleryPear, 0.11f}, {Species::NorwayMaple, 0.1f}});
    case DistrictKind::Industrial:
        return pickFrom(pick, {{Species::HoneyLocust, 0.4f}, {Species::TreeOfHeaven, 0.3f}, {Species::Cottonwood, 0.15f}, {Species::SilverMaple, 0.15f}});
    case DistrictKind::Bungalow:
        return pickFrom(pick, {{Species::NorwayMaple, 0.2f}, {Species::AmericanElm, 0.18f}, {Species::Linden, 0.15f}, {Species::SilverMaple, 0.14f},
                               {Species::HoneyLocust, 0.1f}, {Species::CalleryPear, 0.08f}, {Species::SugarMaple, 0.1f}, {Species::RedOak, 0.05f}});
    default:
        if (b.district < 0) // a country town's main streets: old maples and oaks
            return pickFrom(pick, {{Species::SugarMaple, 0.3f}, {Species::NorwayMaple, 0.2f}, {Species::AmericanElm, 0.15f}, {Species::RedOak, 0.1f},
                                   {Species::Linden, 0.15f}, {Species::HoneyLocust, 0.1f}});
        return pickFrom(pick, {{Species::AmericanElm, 0.2f}, {Species::NorwayMaple, 0.2f}, {Species::Linden, 0.2f}, {Species::HoneyLocust, 0.15f},
                               {Species::SilverMaple, 0.1f}, {Species::LondonPlane, 0.1f}, {Species::CalleryPear, 0.05f}});
    }
}

TreeSpot makeTree(Species sp, glm::vec3 base, float relative, float yaw, int index, uint64_t seed)
{
    TreeSpot s;
    s.species = sp;
    s.variant = uint8_t(seed % uint64_t(kVariants));
    s.yaw = yaw;
    const SpeciesLook form = speciesLook(sp, Season::Summer);
    s.base = base - glm::vec3(0, form.conifer ? 0.15f : 0.08f, 0);
    s.scale = relative;
    s.height = form.height * relative;
    s.trunkRadius = (form.conifer ? 0.08f + form.height * 0.012f : 0.10f + 0.016f * form.height) * form.trunkGirth * relative;
    s.index = index;
    return s;
}

// The lot side's wall line and the yard depth in front of it (house lots).
struct Yard {
    glm::vec2 lo, hi;   // the walls
    int front = 0;
    float depth[4] = {0, 0, 0, 0}; // open ground from each wall to the lot's edge (plus half the gap)
};

Yard yardOf(const BlockPlan& b, const Lot& lot)
{
    Yard y;
    if (b.coastTown != CoastTown::None) {
        y.lo = {lot.x0 + 1.4f, lot.z0 + 1.4f};
        y.hi = {lot.x1 - 1.4f, lot.z1 - 1.4f};
    } else {
        houseFootprint(lot, y.lo, y.hi);
    }
    y.front = frontSide(b, lot);
    y.depth[0] = y.lo.y - lot.z0 + 1.25f;
    y.depth[1] = lot.z1 - y.hi.y + 1.25f;
    y.depth[2] = y.lo.x - lot.x0 + 1.25f;
    y.depth[3] = lot.x1 - y.hi.x + 1.25f;
    return y;
}

// A point `d` out from the house's side `side`, `u` (0..1) along it.
glm::vec2 offWall(const Yard& y, int side, float u, float d)
{
    switch (side) {
    case 0: return {glm::mix(y.lo.x, y.hi.x, u), y.lo.y - d};
    case 1: return {glm::mix(y.lo.x, y.hi.x, u), y.hi.y + d};
    case 2: return {y.lo.x - d, glm::mix(y.lo.y, y.hi.y, u)};
    default: return {y.hi.x + d, glm::mix(y.lo.y, y.hi.y, u)};
    }
}
float wallLength(const Yard& y, int side) { return side < 2 ? y.hi.x - y.lo.x : y.hi.y - y.lo.y; }

// The yaw that turns a plant's local +z to face out of the house's side.
float yawFacing(glm::vec2 out)
{
    // plantFrame's x is (cos yaw, 0, -sin yaw) and its +z cross(x, up) = (-x.z, 0, x.x):
    // for +z = out, x = (out.y, -out.x).
    return std::atan2(out.x, out.y);
}

} // namespace

void blockGreen(const World& w, const BlockPlan& b, BlockGreen& out)
{
    out.pits.clear();
    out.planters.clear();
    out.parkways.clear();
    if ((b.kind != BlockKind::Urban && b.kind != BlockKind::Park) || b.coastTown != CoastTown::None)
        return;
    const auto edges = edgesOf(b);
    const float sw = w.settings().sidewalkWidth;
    const bool homes = residential(b);
    const bool busy = !homes && (b.style == DistrictKind::Downtown || b.style == DistrictKind::Midrise) && b.density > 0.55f;
    // The furniture out on the walking line (benches, bike racks, news boxes, mailboxes):
    // a trunk just past one leaves no room to step round it on the kerb side, so
    // people (and a vendor's cart) would go round both out in the road.
    std::vector<StreetProp> props;
    streetPropsForBlock(w, b.bx, b.bz, props);
    for (int e = 0; e < 4; ++e) {
        const Edge& E = edges[size_t(e)];
        // Paved frontages: shops, hand-built places, gas stations and yards;
        // a walk across the parkway to each house's front.
        std::vector<std::pair<float, float>> paved, walks;
        for (const Lot& lot : b.lots) {
            float t0 = 0, t1 = 0;
            if (!lotAlong(b, lot, e, sw + 3.5f, t0, t1))
                continue;
            if ((lot.shop != ShopKind::None && lot.facing == e) || lot.place != PlaceId::None || lot.utility || lot.fuel)
                paved.push_back({t0 - 0.6f, t1 + 0.6f});
            else if (lot.house && frontSide(b, lot) == e)
                walks.push_back({(t0 + t1) * 0.5f - 0.65f, (t0 + t1) * 0.5f + 0.65f});
            else if (!lot.house && lot.shop == ShopKind::None && b.style == DistrictKind::Neighbour)
                walks.push_back({(t0 + t1) * 0.5f - 0.75f, (t0 + t1) * 0.5f + 0.75f}); // a walk-up's front steps
        }
        auto inAny = [](const std::vector<std::pair<float, float>>& v, float t, float pad) {
            for (const auto& r : v)
                if (t > r.first - pad && t < r.second + pad)
                    return true;
            return false;
        };
        // Parkway grass, broken by the paved stretches and the walks.
        if (homes) {
            std::vector<std::pair<float, float>> cuts = paved;
            cuts.insert(cuts.end(), walks.begin(), walks.end());
            std::sort(cuts.begin(), cuts.end());
            float t = 2.5f;
            auto strip = [&](float a, float z) {
                if (z - a < 1.0f)
                    return;
                const glm::vec2 p0 = E.at(a, 0.0f), p1 = E.at(z, kParkway);
                out.parkways.push_back({std::min(p0.x, p1.x), std::min(p0.y, p1.y), std::max(p0.x, p1.x), std::max(p0.y, p1.y)});
            };
            for (const auto& c : cuts) {
                if (c.second <= t)
                    continue;
                strip(t, std::min(c.first, E.length - 2.5f));
                t = std::max(t, c.second);
            }
            strip(t, E.length - 2.5f);
        }
        // The trees: a parkway tree every ~8.5 m clear of the lamps and the
        // benches; two grates on a downtown block face (kerb side, clear of the meters).
        Random rng(hashOf(b.seed, 0x517E, e));
        const float homeT[] = {15.0f, 23.0f, 40.0f, 48.0f};
        const float cityT[] = {22.25f, 41.75f}; // between the parking meters
        const float* ts = homes ? homeT : cityT;
        const int n = homes ? 4 : 2;
        const float keep = homes ? 0.92f : b.style == DistrictKind::Industrial ? 0.45f : 0.8f;
        for (int k = 0; k < n; ++k) {
            float t = ts[k];
            if (t > E.length - 8.0f)
                continue;
            if (inAny(walks, t, 0.9f))
                t += 1.9f;
            {
                const glm::vec2 o = E.at(0.0f, 0.0f), along = E.at(1.0f, 0.0f) - o, in = E.at(0.0f, 1.0f) - o;
                bool blocked = false;
                for (int pass = 0; pass < 2 && !blocked; ++pass)
                    for (const StreetProp& sp : props) {
                        if (sp.kind != StreetPropKind::Bench && sp.kind != StreetPropKind::BikeRack && sp.kind != StreetPropKind::Newsboxes &&
                            sp.kind != StreetPropKind::Mailbox)
                            continue;
                        const glm::vec2 d = glm::vec2(sp.position.x, sp.position.z) - o;
                        const float pt = glm::dot(d, along), pin = glm::dot(d, in);
                        if (pin < 0.5f || pin > 2.5f || std::abs(t - pt) >= kClearOfFurniture)
                            continue;
                        if (pass == 1) {
                            blocked = true; // moved, and still in the way: no tree here
                            break;
                        }
                        t = t < pt ? pt - kClearOfFurniture : pt + kClearOfFurniture;
                        const float lamp = std::fmod(t - 9.0f + 220.0f, 22.0f); // the lamps every 22 m (StreetProps.cpp)
                        if (t < 3.0f || t > E.length - 8.0f || inAny(walks, t, 0.9f) || lamp < 1.6f || lamp > 20.4f)
                            blocked = true;
                        break;
                    }
                if (blocked)
                    continue;
            }
            StreetPit pit;
            pit.edge = e;
            pit.index = e * 8 + k;
            const bool onPaving = !homes || inAny(paved, t, 0.0f);
            if (onPaving && homes && b.density < 0.3f)
                continue; // a gas station's driveway in the suburbs: no tree
            pit.grate = onPaving && (b.density > 0.35f || !homes);
            pit.at = E.at(t, onPaving ? kPitInGrate : kPitInParkway);
            pit.planted = rng.chance(keep);
            out.pits.push_back(pit);
        }
        // Raised planters on the busy shopping streets.
        if (busy) {
            // Between the parking meters (every 6.5 m from 12.5 m), kerb-side of the walking line.
            for (const float t : {15.75f, 48.25f}) {
                if (t > E.length - 9.0f || !rng.chance(0.6f))
                    continue;
                const glm::vec2 a = E.at(t - 1.1f, 0.45f), z = E.at(t + 1.1f, 1.2f);
                if (buildings::collectionKeepsClear(w, (a + z) * 0.5f, 1.2f, false))
                    continue; // a collection car's way out of its garage to the street
                out.planters.push_back({glm::min(a, z), glm::max(a, z)});
            }
        }
    }
}

void cityTreeSpots(const World& w, const BlockPlan& b, std::vector<TreeSpot>& out)
{
    const float k = w.settings().kerbHeight;
    auto keep = [&](const TreeSpot& s) {
        if (s.base.y + s.height > airportApproachSurface(s.base.x, s.base.z))
            return; // cleared under a runway's approach
        if (buildings::collectionKeepsClear(w, {s.base.x, s.base.z}, s.trunkRadius + 0.4f, false))
            return; // a collection car's way out of its garage or yard to the street
        if (!isFelled(b.bx, b.bz, s.index))
            out.push_back(s);
    };
    // Street trees: one species down most of a block face, the odd replacement.
    BlockGreen g;
    blockGreen(w, b, g);
    for (const StreetPit& pit : g.pits) {
        if (!pit.planted)
            continue;
        Random face(hashOf(b.seed, 0x5EED, pit.edge));
        const Species main = streetSpecies(b, face.unit());
        Random r(hashOf(b.seed, 0x7EE5, pit.index));
        const Species sp = r.chance(0.8f) ? main : streetSpecies(b, r.unit());
        // Mostly grown, a few young replacements; downtown trees stay smaller (grates, shade, salt).
        float rel = r.chance(0.12f) ? r.range(0.3f, 0.45f) : r.range(0.6f, 1.05f);
        if (pit.grate)
            rel *= 0.8f;
        const SpeciesLook form = speciesLook(sp, Season::Summer);
        const float trunkAtOne = (form.conifer ? 0.08f + form.height * 0.012f : 0.10f + 0.016f * form.height) * form.trunkGirth;
        rel = std::min(rel, kStreetTrunk / trunkAtOne);
        keep(makeTree(sp, {pit.at.x, k, pit.at.y}, rel, r.range(0.0f, kTau), pit.index, r.next()));
    }
    // Parks: shade trees, a few evergreens, flowering trees in little groves.
    if (b.kind == BlockKind::Park) {
        const float sw = w.settings().sidewalkWidth;
        const float ix0 = b.x0 + sw, iz0 = b.z0 + sw, ix1 = b.x1 - sw, iz1 = b.z1 - sw;
        const float cx = (ix0 + ix1) * 0.5f, cz = (iz0 + iz1) * 0.5f;
        Random r(hashOf(b.seed, 0x9A4C));
        std::vector<glm::vec2> placed;
        for (int i = 0; i < 30; ++i) {
            const glm::vec2 p{r.range(ix0 + 3.0f, ix1 - 3.0f), r.range(iz0 + 3.0f, iz1 - 3.0f)};
            const float pick = r.unit(), rel = r.range(0.7f, 1.15f), yaw = r.range(0.0f, kTau);
            const uint64_t seed = r.next();
            if (std::abs(p.x - cx) < 4.0f || std::abs(p.y - cz) < 4.0f)
                continue; // the paths
            bool crowded = false;
            for (const glm::vec2& q : placed)
                crowded = crowded || glm::length(q - p) < 6.5f;
            if (crowded)
                continue;
            if (b.coastTown != CoastTown::None) {
                // An island town's green: the island's own trees, none on the sand.
                const CoastHere c = coastAt(w, p, groundAt(w, p), false);
                if (c.zone == CoastZone::Beach || c.zone == CoastZone::Foredune || c.zone == CoastZone::Marsh || c.zone == CoastZone::KeyFringe)
                    continue;
                Species sp = coastSpecies(w, {p.x, k, p.y}, pick);
                if (sp == Species::Count || sp == Species::RedMangrove)
                    sp = pickFrom(pick, {{Species::PitchPine, 0.4f}, {Species::SaltCedar, 0.3f}, {Species::Crabapple, 0.15f},
                                         {Species::NorwayMaple, 0.15f}});
                placed.push_back(p);
                const float yawHere = isSaltPruned(sp) ? leeYaw(seawardAt(w, p)) + (yaw - 3.1415927f) * 0.12f : yaw;
                keep(makeTree(sp, {p.x, k + 0.03f, p.y}, rel * 0.8f, yawHere, 1000 + i, seed));
                continue;
            }
            placed.push_back(p);
            const Species sp = pickFrom(pick, {{Species::AmericanElm, 0.14f}, {Species::LondonPlane, 0.12f}, {Species::Linden, 0.08f},
                                               {Species::HoneyLocust, 0.08f}, {Species::BurOak, 0.1f}, {Species::WhiteOak, 0.06f},
                                               {Species::RedOak, 0.06f}, {Species::SugarMaple, 0.08f}, {Species::SilverMaple, 0.05f},
                                               {Species::NorwayMaple, 0.05f}, {Species::BlueSpruce, 0.05f}, {Species::WhitePine, 0.04f},
                                               {Species::Crabapple, 0.06f}, {Species::CalleryPear, 0.03f}});
            keep(makeTree(sp, {p.x, k + 0.03f, p.y}, sp == Species::Crabapple ? r.range(0.85f, 1.1f) : rel, yaw, 1000 + i, seed));
        }
    }
    // The lakefront: the same spots the shore has always had its trees on.
    if (b.kind == BlockKind::Shore) {
        Random rng(b.seed);
        for (int i = 0; i < 9; ++i) {
            const glm::vec2 p{rng.range(b.x0 + 3.0f, b.x1 - 3.0f), rng.range(b.z0 + 3.0f, b.z1 - 3.0f)};
            const float h = groundAt(w, p);
            if (h < 1.2f || w.island().shoreDistance(p) < 25.0f || w.roads().onCorridor(p, 6.0f))
                continue;
            Random r(hashOf(b.seed, 50, i));
            const Species sp = pickFrom(r.unit(), {{Species::Cottonwood, 0.25f}, {Species::HoneyLocust, 0.15f}, {Species::AmericanElm, 0.15f},
                                                    {Species::BurOak, 0.15f}, {Species::LondonPlane, 0.1f}, {Species::Linden, 0.1f},
                                                    {Species::SilverMaple, 0.1f}});
            keep(makeTree(sp, {p.x, h, p.y}, r.range(0.7f, 1.1f), r.range(0.0f, kTau), 4000 + i, r.next()));
        }
        return;
    }
    // Yards.
    for (size_t li = 0; li < b.lots.size(); ++li) {
        const Lot& lot = b.lots[li];
        if (!lot.house || lot.shop != ShopKind::None)
            continue;
        const Yard y = yardOf(b, lot);
        Random r(hashOf(lot.seed, 0x7A2D));
        const int base = 2000 + int(li) * 16;
        if (b.coastTown != CoastTown::None) {
            // The island towns: a salt-tolerant tree or two in a quarter of the yards.
            if (!r.chance(b.coastTown == CoastTown::KittySquawk ? 0.25f : 0.45f))
                continue;
            const int side = r.chance(0.5f) ? opposite(y.front) : (y.front < 2 ? 2 + int(r.next() % 2u) : int(r.next() % 2u));
            if (y.depth[side] < 2.4f)
                continue;
            const glm::vec2 p = offWall(y, side, r.range(0.2f, 0.8f), std::min(y.depth[side] * 0.5f, 2.2f));
            const float pick = r.unit();
            const CoastZone zone = coastAt(w, p, groundAt(w, p), false).zone;
            if (zone == CoastZone::Beach || zone == CoastZone::Foredune || zone == CoastZone::Marsh || zone == CoastZone::KeyFringe)
                continue; // a beach house on the sand: dune grass and bayberry only
            const Species sp = b.coastTown == CoastTown::Deadbolt ? pickFrom(pick, {{Species::Buttonwood, 0.5f}, {Species::SaltCedar, 0.3f}, {Species::Crabapple, 0.2f}})
                               : b.coastTown == CoastTown::KittySquawk ? pickFrom(pick, {{Species::PitchPine, 0.6f}, {Species::SaltCedar, 0.4f}})
                                                                       : pickFrom(pick, {{Species::SaltCedar, 0.4f}, {Species::PitchPine, 0.3f}, {Species::Crabapple, 0.3f}});
            float yaw = r.range(0.0f, kTau);
            if (isSaltPruned(sp))
                yaw = leeYaw(seawardAt(w, p)) + (yaw - 3.1415927f) * 0.12f;
            keep(makeTree(sp, {p.x, k + 0.02f, p.y}, r.range(0.6f, 0.95f), yaw, base, r.next()));
            continue;
        }
        if (y.depth[y.front] >= 4.0f && r.chance(0.4f)) { // the front-yard tree
            const glm::vec2 p = offWall(y, y.front, r.chance(0.5f) ? r.range(0.12f, 0.3f) : r.range(0.7f, 0.88f), y.depth[y.front] * 0.55f);
            const Species sp = pickFrom(r.unit(), {{Species::NorwayMaple, 0.2f}, {Species::Crabapple, 0.18f}, {Species::CalleryPear, 0.12f},
                                                   {Species::BlueSpruce, 0.12f}, {Species::Linden, 0.1f}, {Species::SugarMaple, 0.1f},
                                                   {Species::HoneyLocust, 0.08f}, {Species::RedOak, 0.05f}, {Species::PaperBirch, 0.05f}});
            const float rel = sp == Species::Crabapple ? r.range(0.75f, 1.05f) : r.range(0.5f, 0.95f);
            keep(makeTree(sp, {p.x, k + 0.02f, p.y}, rel, r.range(0.0f, kTau), base, r.next()));
        }
        const int back = opposite(y.front);
        if (y.depth[back] >= 3.5f && r.chance(0.55f)) { // a shade tree out back
            const glm::vec2 p = offWall(y, back, r.range(0.15f, 0.85f), std::max(2.0f, y.depth[back] * 0.55f));
            const Species sp = pickFrom(r.unit(), {{Species::SilverMaple, 0.25f}, {Species::NorwayMaple, 0.2f}, {Species::AmericanElm, 0.12f},
                                                   {Species::WhiteOak, 0.08f}, {Species::SugarMaple, 0.1f}, {Species::Cottonwood, 0.05f},
                                                   {Species::TreeOfHeaven, 0.05f}, {Species::BlueSpruce, 0.05f}, {Species::WhitePine, 0.05f},
                                                   {Species::Crabapple, 0.05f}});
            keep(makeTree(sp, {p.x, k + 0.02f, p.y}, r.range(0.55f, 1.05f), r.range(0.0f, kTau), base + 1, r.next()));
        }
        if (r.chance(0.18f)) { // a screen of arborvitae down one side
            const int side = y.front < 2 ? 2 + int(r.next() % 2u) : int(r.next() % 2u);
            const float d = std::max(0.9f, y.depth[side] - 0.8f);
            const float len = wallLength(y, side);
            const int count = std::min(10, int(len * 0.65f / 0.95f));
            // From the back toward the front, stopping short of it.
            const bool fromHi = (side < 2 ? (y.front == 3) : (y.front == 1)) == false;
            for (int i = 0; i < count; ++i) {
                float u = (float(i) * 0.95f + 0.5f) / len;
                if (!fromHi)
                    u = 1.0f - u;
                const glm::vec2 p = offWall(y, side, std::clamp(u, 0.0f, 1.0f), d);
                keep(makeTree(Species::Arborvitae, {p.x, k + 0.02f, p.y}, r.range(0.7f, 0.95f), r.range(0.0f, kTau), base + 2 + i, r.next()));
            }
        }
    }
    // Empty lots: self-sown volunteers, mostly along the edges.
    for (size_t vi = 0; vi < b.vacant.size(); ++vi) {
        const Lot& lot = b.vacant[vi];
        Random r(hashOf(lot.seed, 0xA11A));
        const int n = r.range(1, 3);
        for (int i = 0; i < n; ++i) {
            const bool edgeX = r.chance(0.5f);
            glm::vec2 p{r.range(lot.x0 + 1.2f, lot.x1 - 1.2f), r.range(lot.z0 + 1.2f, lot.z1 - 1.2f)};
            if (edgeX)
                p.x = r.chance(0.5f) ? lot.x0 + 1.0f : lot.x1 - 1.0f;
            else
                p.y = r.chance(0.5f) ? lot.z0 + 1.0f : lot.z1 - 1.0f;
            const Species sp = pickFrom(r.unit(), {{Species::TreeOfHeaven, 0.5f}, {Species::Cottonwood, 0.2f}, {Species::SilverMaple, 0.15f},
                                                   {Species::AmericanElm, 0.15f}});
            keep(makeTree(sp, {p.x, k + 0.02f, p.y}, r.range(0.35f, 0.9f), r.range(0.0f, kTau), 3000 + int(vi) * 8 + i, r.next()));
        }
    }
}

void cityPlantSpots(const World& w, const BlockPlan& b, const std::vector<TreeSpot>& trees, std::vector<PlantSpot>& out)
{
    const float k = w.settings().kerbHeight;
    const float sw = w.settings().sidewalkWidth;
    Random rng(hashOf(b.seed, 0xC17E));
    auto add = [&](Plant plant, glm::vec2 p, float y, float scale, float yaw, int variant = -1) {
        PlantSpot s;
        s.plant = plant;
        s.base = {p.x, y, p.y};
        s.variant = uint8_t(variant >= 0 ? variant : int(rng.next() % uint32_t(kPlantVariants)));
        s.yaw = yaw;
        s.scale = scale;
        out.push_back(s);
    };
    auto clearOfTrunks = [&](glm::vec2 p, float r) {
        for (const TreeSpot& t : trees)
            if (std::abs(t.base.x - p.x) < r + t.trunkRadius && std::abs(t.base.z - p.y) < r + t.trunkRadius &&
                glm::length(glm::vec2(t.base.x, t.base.z) - p) < r + t.trunkRadius)
                return false;
        return true;
    };
    if (b.kind == BlockKind::Shore)
        return; // the lakefront keeps its wild undergrowth look (natural ground)
    const auto edges = edgesOf(b);
    // ---- Cracks: the kerb line, the sidewalk joints, the foot of the walls.
    int kerbWeeds = 2, wallWeeds = 0;
    switch (b.style) {
    case DistrictKind::Industrial: kerbWeeds = 14; wallWeeds = 10; break;
    case DistrictKind::Neighbour: kerbWeeds = 6; wallWeeds = 5; break;
    case DistrictKind::Midrise: kerbWeeds = 3; wallWeeds = 2; break;
    case DistrictKind::Downtown: kerbWeeds = 1; wallWeeds = 0; break;
    default: kerbWeeds = 3; wallWeeds = 0; break;
    }
    if (b.kind == BlockKind::Park)
        kerbWeeds = 2, wallWeeds = 0;
    const bool homes = residential(b);
    for (const Edge& E : edges) {
        for (int i = 0; i < kerbWeeds; ++i) {
            const float t = rng.range(1.0f, E.length - 1.0f);
            const glm::vec2 p = E.at(t, homes ? rng.range(kParkway + 0.05f, kParkway + 0.2f) : rng.range(0.12f, 0.3f));
            add(Plant::CrackWeed, p, k + 0.005f, rng.range(0.8f, 1.4f), rng.range(0.0f, kTau));
        }
        for (int i = 0; i < wallWeeds; ++i) {
            const float t = rng.range(1.0f, E.length - 1.0f);
            const glm::vec2 p = E.at(t, sw - rng.range(-0.02f, 0.15f));
            add(Plant::CrackWeed, p, k + 0.005f, rng.range(0.9f, 1.6f), rng.range(0.0f, kTau));
        }
        if (homes) // dandelions in the parkway grass
            for (int i = 0; i < 4; ++i)
                add(Plant::CrackWeed, E.at(rng.range(3.0f, E.length - 3.0f), rng.range(0.25f, kParkway - 0.25f)), k + 0.015f, rng.range(0.9f, 1.3f),
                    rng.range(0.0f, kTau), 0);
    }
    // ---- Tree pits and planters.
    BlockGreen g;
    blockGreen(w, b, g);
    for (const StreetPit& pit : g.pits) {
        const Edge& E = edges[size_t(pit.edge)];
        const float along = std::atan2(-E.dir.y, E.dir.x);
        if (pit.grate) {
            if (rng.chance(0.3f))
                add(Plant::CrackWeed, pit.at + E.dir * rng.range(-0.5f, 0.5f) + E.out * 0.5f, k + 0.01f, rng.range(0.8f, 1.2f), rng.range(0.0f, kTau), 3);
        } else if (homes && rng.chance(0.22f)) { // someone keeps a little bed round the tree
            add(Plant::Flowers, pit.at + E.dir * 0.9f, k + 0.012f, 0.8f, along);
        } else if (!pit.planted) {
            add(Plant::CrackWeed, pit.at, k + 0.01f, 1.4f, rng.range(0.0f, kTau), 3);
        }
    }
    for (const Planter& pl : g.planters) {
        const glm::vec2 c = (pl.lo + pl.hi) * 0.5f, half = (pl.hi - pl.lo) * 0.5f;
        const bool alongX = half.x > half.y;
        const glm::vec2 ax = alongX ? glm::vec2(1, 0) : glm::vec2(0, 1);
        const float yaw = alongX ? 0.0f : -1.5707963f;
        const float top = k + kPlanterHeight - 0.02f;
        const int v = int(rng.next() % 4u);
        add(Plant::Flowers, c - ax * 0.58f, top, 0.95f, yaw, v);
        add(Plant::Flowers, c + ax * 0.58f, top, 0.95f, yaw, v);
        if (rng.chance(0.5f))
            add(Plant::Perennial, c, top, 0.8f, rng.range(0.0f, kTau), 3);
    }
    // ---- Yards.
    for (const Lot& lot : b.lots) {
        if (lot.place != PlaceId::None || lot.utility || lot.shop != ShopKind::None)
            continue;
        Random r(hashOf(lot.seed, 0x6A2D));
        const float lawn = k + 0.03f;
        if (lot.house) {
            const Yard y = yardOf(b, lot);
            const glm::vec2 fo = outward(y.front);
            const float faceYaw = yawFacing(fo);
            const float len = wallLength(y, y.front);
            if (b.coastTown != CoastTown::None) {
                // Island yards: salt-hardy shrubs and roses, a hydrangea by the steps, dune grass on the sand.
                const int n = r.range(2, 5);
                for (int i = 0; i < n; ++i) {
                    const int side = int(r.next() % 4u);
                    if (side == y.front && b.coastTown == CoastTown::Deadbolt)
                        continue; // the porch
                    const glm::vec2 p = offWall(y, side, r.range(0.1f, 0.9f), std::min(0.7f, y.depth[side] * 0.5f));
                    const float roll = r.unit();
                    Plant plant = Plant::Bayberry;
                    if (b.coastTown == CoastTown::KittySquawk)
                        plant = roll < 0.5f ? Plant::DuneGrass : roll < 0.8f ? Plant::Bayberry : Plant::RugosaRose;
                    else if (b.coastTown == CoastTown::Deadbolt)
                        plant = roll < 0.45f ? Plant::Hydrangea : roll < 0.7f ? Plant::RugosaRose : roll < 0.85f ? Plant::Bayberry : Plant::Perennial;
                    else
                        plant = roll < 0.4f ? Plant::RugosaRose : roll < 0.65f ? Plant::Hydrangea : roll < 0.85f ? Plant::Perennial : Plant::Flowers;
                    const int v = plant == Plant::Hydrangea ? 1 + int(r.next() % 2u) : plant == Plant::Perennial ? 1 : -1;
                    if (clearOfTrunks(p, 0.6f))
                        add(plant, p, lawn, r.range(0.75f, 1.1f), r.range(0.0f, kTau), v);
                }
                continue;
            }
            // Foundation planting along the front: one kind mostly, a door gap in the middle.
            const int kind = r.chance(0.7f) ? int(r.next() % 4u) : -1;
            const float step = 1.3f;
            const int n = int(len / step);
            for (int i = 0; i < n; ++i) {
                const float u = (float(i) + 0.5f) / float(n);
                if (std::abs(u - 0.5f) * len < 0.9f)
                    continue; // the front door and walk
                const bool corner = i == 0 || i == n - 1;
                const glm::vec2 p = offWall(y, y.front, u, 0.6f);
                if (!clearOfTrunks(p, 0.5f))
                    continue;
                if (corner && r.chance(0.5f))
                    add(Plant::Hydrangea, p, lawn, r.range(0.85f, 1.1f), r.range(0.0f, kTau));
                else
                    add(Plant::Foundation, p, lawn, r.range(0.8f, 1.1f), r.range(0.0f, kTau), kind >= 0 ? kind : int(r.next() % 4u));
            }
            if (y.depth[y.front] > 2.6f && r.chance(0.4f)) // annuals in front of the shrubs
                for (int i = 0; i < n; ++i) {
                    const float u = (float(i) + 0.5f) / float(n);
                    if (std::abs(u - 0.5f) * len < 1.0f || !r.chance(0.7f))
                        continue;
                    add(Plant::Flowers, offWall(y, y.front, u, 1.45f), lawn, 1.0f, faceYaw);
                }
            // Hostas and lilies down the sides, in the shade.
            for (int side = 0; side < 4; ++side) {
                if (side == y.front || y.depth[side] < 1.6f || !r.chance(0.45f))
                    continue;
                const int v = side == opposite(y.front) ? int(r.next() % 4u) : 0;
                for (int i = r.range(2, 4); i > 0; --i) {
                    const glm::vec2 p = offWall(y, side, r.range(0.1f, 0.9f), 0.55f);
                    if (clearOfTrunks(p, 0.4f))
                        add(Plant::Perennial, p, lawn, r.range(0.85f, 1.15f), r.range(0.0f, kTau), v);
                }
            }
            // A clipped hedge along the front lot line, open at the walk.
            if (r.chance(0.25f)) {
                const int v = int(r.next() % 4u);
                const float d = y.depth[y.front] - 1.25f - 0.45f; // just inside the lot
                const float hedgeYaw = yawFacing(fo);
                const float full = len + 2.0f * 1.0f;
                const int segs = int(full / (kHedgeSegment * 0.92f));
                for (int i = 0; i < segs; ++i) {
                    const float u = ((float(i) + 0.5f) / float(segs) * full - 1.0f) / len;
                    if (std::abs(u - 0.5f) * len < 0.75f)
                        continue;
                    const glm::vec2 p = offWall(y, y.front, u, d);
                    if (clearOfTrunks(p, 0.5f))
                        add(Plant::Hedge, p, lawn, 1.0f, hedgeYaw, v);
                }
            }
            // A little Boston ivy up a corner of the house now and then.
            if (r.chance(0.05f)) {
                const int side = int(r.next() % 4u);
                add(Plant::Ivy, offWall(y, side, r.chance(0.5f) ? 0.08f : 0.92f, 0.02f), lawn, r.range(0.45f, 0.75f), yawFacing(outward(side)),
                    r.chance(0.3f) ? 3 : 2);
            }
            continue;
        }
        // Walk-ups and warehouses: ivy up old brick facing a street.
        if (b.style == DistrictKind::Downtown || b.density > 0.8f)
            continue;
        std::vector<BuildingBox> boxes;
        buildingShape(lot, b.density, boxes);
        if (boxes.empty())
            continue;
        const buildings::BuildingInfo info = buildings::catalogEntry(b, lot);
        const bool brick = info.facade == buildings::Facade::RedBrick || info.facade == buildings::Facade::DarkBrick ||
                           info.facade == buildings::Facade::FactoryBrick || info.facade == buildings::Facade::YellowBrick;
        if (!brick)
            continue;
        const BuildingBox& bb = boxes.front();
        const float wallH = bb.y1 - bb.y0;
        for (int side = 0; side < 4; ++side) {
            float t0 = 0, t1 = 0;
            if (!lotAlong(b, lot, side, sw + 1.0f, t0, t1))
                continue; // ivy where it gets the light: the street sides
            const bool sideStreet = info.sideStreet == side;
            if (!r.chance(sideStreet ? 0.22f : b.style == DistrictKind::Industrial ? 0.07f : 0.09f))
                continue;
            const glm::vec2 lo = bb.min, hi = bb.max;
            const glm::vec2 o = outward(side);
            const float len = side < 2 ? hi.x - lo.x : hi.y - lo.y;
            const int patches = len > 12.0f ? r.range(1, 3) : 1;
            for (int i = 0; i < patches; ++i) {
                const int v = r.chance(0.15f) ? 3 : int(r.next() % 3u);
                float pw = 0, ph = 0;
                ivyReach(v, pw, ph);
                const float scale = std::clamp(wallH * r.range(0.55f, 0.95f) / ph, 0.45f, 1.4f);
                const float u = r.range(0.15f, 0.85f);
                glm::vec2 p = side < 2 ? glm::vec2(glm::mix(lo.x, hi.x, u), side == 0 ? lo.y : hi.y)
                                       : glm::vec2(side == 2 ? lo.x : hi.x, glm::mix(lo.y, hi.y, u));
                p += o * 0.03f;
                add(Plant::Ivy, p, k + 0.01f, scale, yawFacing(o), v);
            }
        }
    }
    // ---- Parks: beds round the crossing, shrubs at the path ends.
    if (b.kind == BlockKind::Park) {
        const float ix0 = b.x0 + sw, iz0 = b.z0 + sw, ix1 = b.x1 - sw, iz1 = b.z1 - sw;
        const glm::vec2 c{(ix0 + ix1) * 0.5f, (iz0 + iz1) * 0.5f};
        const float lawn = k + 0.04f;
        const int bedKind = int(rng.next() % 4u);
        for (int q = 0; q < 4; ++q) {
            const glm::vec2 d{q & 1 ? 1.0f : -1.0f, q & 2 ? 1.0f : -1.0f};
            for (int i = 0; i < 3; ++i) {
                const glm::vec2 p = c + d * glm::vec2(2.6f + 1.25f * float(i), 2.6f) ;
                add(Plant::Flowers, p, lawn, 1.0f, 0.0f, bedKind);
                add(Plant::Flowers, c + d * glm::vec2(2.6f, 2.6f + 1.25f * float(i + 1)), lawn, 1.0f, 1.5707963f, bedKind);
            }
            add(Plant::Perennial, c + d * 5.6f, lawn, 1.1f, rng.range(0.0f, kTau), 3);
        }
        const glm::vec2 ends[4] = {{c.x, iz0}, {c.x, iz1}, {ix0, c.y}, {ix1, c.y}};
        for (int e = 0; e < 4; ++e) {
            const glm::vec2 across = e < 2 ? glm::vec2(1, 0) : glm::vec2(0, 1);
            const glm::vec2 in = e < 2 ? glm::vec2(0, e == 0 ? 1.0f : -1.0f) : glm::vec2(e == 2 ? 1.0f : -1.0f, 0);
            for (float s : {-1.0f, 1.0f})
                for (int i = 0; i < 3; ++i) {
                    const glm::vec2 p = ends[e] + across * s * (2.8f + 0.2f * float(i)) + in * (1.0f + 1.3f * float(i));
                    if (clearOfTrunks(p, 0.7f))
                        add(i == 0 ? Plant::Hydrangea : Plant::Foundation, p, lawn, rng.range(0.9f, 1.2f), rng.range(0.0f, kTau), i == 0 ? 0 : 2);
                }
        }
    }
    // ---- Vacant lots: weeds over everything, sumac and saplings, the slab cracking.
    for (const Lot& lot : b.vacant) {
        Random r(hashOf(lot.seed, 0xA12B));
        const bool slab = r.chance(0.5f);
        const glm::vec2 slo{glm::mix(lot.x0, lot.x1, 0.2f), glm::mix(lot.z0, lot.z1, 0.2f)}, shi{glm::mix(lot.x0, lot.x1, 0.8f),
                                                                                                 glm::mix(lot.z0, lot.z1, 0.8f)};
        const float y = k + 0.02f;
        const float phase = r.range(0.0f, 100.0f);
        for (float x = lot.x0 + 0.7f; x < lot.x1 - 0.5f; x += 1.15f)
            for (float z = lot.z0 + 0.7f; z < lot.z1 - 0.5f; z += 1.15f) {
                const glm::vec2 p{x + r.range(-0.45f, 0.45f), z + r.range(-0.45f, 0.45f)};
                const bool onSlab = slab && p.x > slo.x && p.x < shi.x && p.y > slo.y && p.y < shi.y;
                const float patch = 0.5f + 0.5f * std::sin(p.x * 0.35f + phase) * std::cos(p.y * 0.29f - phase * 0.7f);
                const float roll = r.unit();
                if (onSlab) {
                    if (roll < 0.35f)
                        add(Plant::CrackWeed, p, y, r.range(1.0f, 1.8f), r.range(0.0f, kTau));
                    else if (roll < 0.42f)
                        add(Plant::TallWeeds, p, y, r.range(0.6f, 0.9f), r.range(0.0f, kTau), 0);
                    continue;
                }
                if (!clearOfTrunks(p, 0.5f))
                    continue;
                // Drifts of weeds in a rough of grass: reed in the wet hollows,
                // goldenrod in sweeps, lace and thistle scattered through.
                if (roll < 0.08f + 0.42f * patch * patch) {
                    const int v = patch > 0.8f && r.chance(0.6f) ? 3 : r.chance(0.5f) ? 0 : r.chance(0.6f) ? 1 : 2;
                    add(Plant::TallWeeds, p, y, r.range(0.7f, 1.2f), r.range(0.0f, kTau), v);
                } else if (roll < 0.85f) {
                    add(Plant::Tuft, p, y, r.range(1.0f, 1.6f), r.range(0.0f, kTau));
                } else if (roll < 0.93f) {
                    add(Plant::CrackWeed, p, y, r.range(1.6f, 2.4f), r.range(0.0f, kTau), r.chance(0.5f) ? 2 : 0); // chicory, dandelion
                }
            }
        // Sumac thickets and saplings, mostly round the edges.
        for (int i = r.range(3, 7); i > 0; --i) {
            glm::vec2 p{r.range(lot.x0 + 0.8f, lot.x1 - 0.8f), r.range(lot.z0 + 0.8f, lot.z1 - 0.8f)};
            if (r.chance(0.6f))
                p.x = r.chance(0.5f) ? lot.x0 + 0.9f : lot.x1 - 0.9f;
            if (clearOfTrunks(p, 0.7f))
                add(Plant::Shrub, p, y, r.range(1.0f, 1.7f), r.range(0.0f, kTau), 0);
        }
        for (int i = r.range(2, 5); i > 0; --i) {
            const glm::vec2 p{r.range(lot.x0 + 0.8f, lot.x1 - 0.8f), r.range(lot.z0 + 0.8f, lot.z1 - 0.8f)};
            if (!clearOfTrunks(p, 1.0f))
                continue;
            add(Plant::Sapling, p, y, r.range(0.15f, 0.3f), r.range(0.0f, kTau));
            out.back().species = r.chance(0.6f) ? Species::TreeOfHeaven : Species::Cottonwood;
        }
    }
}

} // namespace sandbox::trees
