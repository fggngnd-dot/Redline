#include "buildings/Catalog.h"

#include "IndustrialYards.h"
#include "Random.h"
#include "WorldMeshes.h"
#include "springfield/Square.h"

#include <algorithm>

namespace sandbox::buildings {

namespace {

constexpr float kSidewalk = 4.5f; // as WorldMeshes' building(): a side within this of the block edge faces a street

Facade brick(Random& rng, bool plaster)
{
    const float b = rng.unit();
    if (plaster && b > 0.86f)
        return Facade::Plaster;
    return b < 0.42f ? Facade::RedBrick : b < 0.66f ? Facade::DarkBrick : b < 0.8f ? Facade::YellowBrick : Facade::FactoryBrick;
}

} // namespace

BuildingInfo catalogEntry(const BlockPlan& block, const Lot& lot)
{
    BuildingInfo info;
    info.plan = hashOf(lot.seed, 0xB3);
    if (lot.place != PlaceId::None) {
        info.use = Use::Place;
        info.access = Access::Interior;
        return info;
    }
    if (lot.utility || lot.fuel || isYardLot(block, lot)) {
        info.use = Use::Yard;
        return info;
    }

    const bool street[4] = {lot.z0 < block.z0 + kSidewalk + 0.5f || (lot.open & 1), lot.z1 > block.z1 - kSidewalk - 0.5f || (lot.open & 2),
                            lot.x0 < block.x0 + kSidewalk + 0.5f || (lot.open & 4), lot.x1 > block.x1 - kSidewalk - 0.5f || (lot.open & 8)};
    int sides = 0, first = -1;
    for (int i = 0; i < 4; ++i)
        if (street[i]) {
            ++sides;
            if (first < 0)
                first = i;
            else if (info.sideStreet < 0)
                info.sideStreet = i;
        }
    info.corner = sides >= 2;
    const bool edge = sides >= 1;

    Random rng(hashOf(lot.seed, 0xCA7));
    if (lot.house) {
        info.use = Use::House;
        info.floors = 2;
        info.facade = Facade::Plaster;
        // A garage off the side street, or at the back of the yard.
        info.access = rng.chance(0.4f) ? Access::BackGarage : Access::Exterior;
        return info;
    }

    const LotShape shape = lotShape(lot, block.density);
    info.floors = shape.floors;
    info.glass = shape.glass;
    const DistrictKind d = block.style;

    if (lot.front != Front::None) { // the square's own buildings
        info.use = info.floors >= 5 ? Use::Office : Use::MixedUse;
        info.room = Room::Office;
        info.facade = springfield::frontLook(lot).facade;
        return info;
    }

    if (lot.shop != ShopKind::None) {
        info.use = Use::CornerShop;
        info.room = Room::Shop;
        info.facade = brick(rng, true);
        info.access = Access::Interior; // walk in (World's shops)
        return info;
    }

    if (info.glass) {
        info.use = Use::OfficeTower;
        info.facade = Facade::Glass;
        info.room = Room::Office;
    } else if (d == DistrictKind::Industrial) {
        // Old mills: the taller ones mostly turned into lofts.
        info.use = info.floors >= 4 && rng.chance(0.6f) ? Use::Loft : Use::Warehouse;
        info.room = info.use == Use::Loft ? Room::Loft : Room::Warehouse;
        info.facade = rng.chance(0.75f) ? Facade::FactoryBrick : rng.chance(0.5f) ? Facade::RedBrick : Facade::Concrete;
    } else if (info.floors >= 10) {
        const float r = rng.unit();
        const float office = d == DistrictKind::Downtown ? 0.62f : 0.35f;
        if (r < office) {
            info.use = Use::Office;
            info.room = Room::Office;
            info.facade = rng.chance(0.55f) ? Facade::Limestone : Facade::Concrete;
        } else if (r < office + 0.14f) {
            info.use = Use::Hotel;
            info.room = Room::Hotel;
            info.facade = rng.chance(0.6f) ? Facade::Limestone : Facade::YellowBrick;
        } else {
            info.use = Use::Apartments;
            info.room = Room::Flat;
            const float f = rng.unit();
            info.facade = f < 0.4f ? Facade::YellowBrick : f < 0.75f ? Facade::Concrete : Facade::Limestone;
        }
    } else if (info.floors >= 5) {
        const float r = rng.unit();
        if (d == DistrictKind::Downtown && r < 0.45f) {
            info.use = Use::Office;
            info.room = Room::Office;
            info.facade = rng.chance(0.6f) ? Facade::Limestone : brick(rng, false);
        } else if (edge && r < 0.7f) {
            info.use = Use::MixedUse;
            info.facade = brick(rng, true);
        } else {
            info.use = Use::Walkup;
            info.facade = brick(rng, true);
        }
    } else {
        // Two to four floors: the neighbourhood's flats.
        const float r = rng.unit();
        if (r < 0.28f) {
            info.use = Use::Greystone;
            info.facade = Facade::Limestone;
        } else if (r < 0.75f || !edge) {
            info.use = Use::TwoFlat;
            info.facade = brick(rng, false);
        } else {
            info.use = Use::MixedUse;
            info.facade = brick(rng, true);
        }
    }

    // How far in you get. Garages need a street to drive in from; hemmed-in
    // lots in the middle of a block wait for the alleys.
    const float a = rng.unit();
    const bool warehouseish = info.use == Use::Warehouse || info.use == Use::Loft;
    if (edge && warehouseish && a < 0.5f)
        info.access = Access::BackGarage; // a loading bay
    else if (info.corner && !info.glass && info.floors <= 9 && a < 0.3f)
        info.access = Access::BackGarage; // a garage door on the side street
    else if (edge && !info.glass && a > 0.82f)
        info.access = Access::Interior;   // a full interior (generated, B8)
    else if (info.floors >= 3 && a > 0.58f)
        info.access = Access::RoofOnly;   // up the fire escape or the roof door
    return info;
}

const char* useName(Use use)
{
    static const char* names[] = {"house",  "two-flat",     "greystone", "walk-up", "flats over shops", "shop",  "apartments",
                                  "offices", "office tower", "hotel",     "lofts",   "warehouse",        "place", "yard"};
    static_assert(sizeof(names) / sizeof(names[0]) == size_t(Use::Count));
    return names[size_t(use)];
}

const char* accessName(Access access)
{
    static const char* names[] = {"exterior", "roof only", "back garage", "interior"};
    static_assert(sizeof(names) / sizeof(names[0]) == size_t(Access::Count));
    return names[size_t(access)];
}

} // namespace sandbox::buildings
