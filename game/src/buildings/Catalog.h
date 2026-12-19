#pragma once
// The building catalog: what every city lot's building is, decided once from
// the lot and its district, the same every run.
//
//   use     what the building is for (two-flat, greystone, loft, offices...).
//           It picks the facade, and the rooms you see behind the windows.
//   access  how far in you can get (the BUILDING ACCESS TIERS): plain
//           exterior, roof only, back garage only, or a full interior.
//   style   the facade material.
//   plan    a seed for the floor plan its interior (B8) is generated from.
//
// Shy Town's own mix, district by district: brick two-flats and greystones in
// the neighbourhoods, walk-ups over shops on the midrise streets, stone office
// blocks and hotels downtown, lofts and warehouses in the industrial belt.

#include "World.h"

#include <cstdint>

namespace sandbox::buildings {

enum class Use : uint8_t {
    House,       // a suburban house (World's house lots)
    TwoFlat,     // two or three flats stacked, brick, the neighbourhood staple
    Greystone,   // limestone-fronted flats, bay windows
    Walkup,      // a brick walk-up of flats, 4-9 floors
    MixedUse,    // flats over shops
    CornerShop,  // a walk-in shop (World's shop lots)
    Apartments,  // a high-rise of flats
    Office,      // a stone or concrete office block
    OfficeTower, // a glass tower
    Hotel,
    Loft,        // an old factory turned into lofts and studios
    Warehouse,
    Place,       // a hand-built place (places/): its own building and interior
    Yard,        // a substation, gas station or industrial yard: no building of the city's
    Count
};

enum class Access : uint8_t {
    Exterior,   // the outside only
    RoofOnly,   // you can get up onto the roof (fire escape, roof door)
    BackGarage, // a garage or loading bay at the back or side you can drive into
    Interior,   // a full interior of its own
    Count
};

enum class Facade : uint8_t { RedBrick, DarkBrick, FactoryBrick, YellowBrick, Limestone, Plaster, Concrete, Glass, Count };

// The rooms the window shader draws behind the glass (Material::Window: the
// vertex colour's red channel carries room kind + seed, see roomCode()).
enum class Room : uint8_t { Flat = 0, Office = 1, Shop = 2, Warehouse = 3, Hotel = 4, Loft = 5, Count };

struct BuildingInfo {
    Use use = Use::Yard;
    Access access = Access::Exterior;
    Facade facade = Facade::RedBrick;
    Room room = Room::Flat;
    int floors = 0;
    bool glass = false;
    bool corner = false;   // faces two streets
    int sideStreet = -1;   // the second street side (0 -Z, 1 +Z, 2 -X, 3 +X): where a side garage door goes
    uint64_t plan = 0;     // floor-plan seed
};

BuildingInfo catalogEntry(const BlockPlan& block, const Lot& lot);

const char* useName(Use use);
const char* accessName(Access access);

// The Window material's red channel: room kind in the whole part, a 0..1 seed
// in the fraction (kind 0 = the plain flat every older window still asks for).
inline float roomCode(Room room, float seed) { return float(int(room)) + 0.02f + 0.96f * seed; }

} // namespace sandbox::buildings
