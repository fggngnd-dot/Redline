#pragma once
// The hand-built places of Kaskaw: businesses and homes with their own
// detailed, furnished interiors (instead of the generic shop rooms). Each
// one comes from the Shy Town map draft (vvslov's ~714 places): its name,
// its district, what it costs, how many cars it keeps and how it can be
// robbed. This file is pure data, so the world layout (World.cpp) can find
// a plot for each place without knowing how it is built.
//
// More places are added here one at a time: give it an id, a row in
// placeCatalog() and a design in PlaceDesigns.cpp.

#include <cstdint>
#include <glm/vec2.hpp>

namespace sandbox {

enum class PlaceId : int8_t {
    None = -1,
    PortlysBeef,    // Portly's Italian Beef, Rivermark: a classic beef stand (register stick-up)
    SevenElevated,  // 7-Elevated #3, Rivermark: corner store (register and back-office safe)
    ChasedBankHQ,   // Union Lake Bank HQ, The Ring: marble banking hall, tellers and the vault
    MillAveTwoFlat, // Mill Ave Two-Flat, 2nd floor, Kowal Park: starter apartment (1 car)
    LorranceBungalow, // Lorrance Ave Bungalow, Kowal Park: brick bungalow, 2-car garage on the drive
    PoliceHQ,       // Shy Town P.D. 1st District, The Ring: the station, and the city's 911 dispatch room
    PackersTavern,  // Packers Tavern, Stockyards: a corner tap with a pool table and a dart board (gigs J7)
    KessickYard,    // Kessick Yard Beer Garden, Stockyards: an open-air garden with bags lanes (gigs J8)
    SweetSpot,      // Sweet Spot Batting Cages, Gold Shore: five cages, 40 to 75 mph (gigs J8)
    BogeyBay,       // Bogey Bay Mini Golf, Gold Shore: nine holes of lakefront adventure golf (gigs J8)
    CheckPoint,     // Check Point Chess Pavilion, Gold Shore: stone chess tables by the lake and their hustlers (gigs J8)
    LeadFoot,       // Lead Foot Raceway, Stockyards: an outdoor rental kart track filling a whole block (gigs J8)
    Grindhouse,     // Grindhouse Skate Plaza, Wicker Row: a concrete street plaza and Wheel Bite's rental window (gigs J8)
    Count
};
constexpr int kPlaceCount = int(PlaceId::Count);

enum class PlaceKind { Business, Home };

struct PlaceInfo {
    PlaceId id;
    const char* name;     // as on the map draft
    const char* district; // Shy Town district id (ShyTown.cpp)
    PlaceKind kind;
    glm::vec2 map;        // where the map draft puts it (map units); the nearest plot that fits is used
    // The plot it needs (metres): width along the street, depth back from it.
    float minWidth, maxWidth, minDepth, maxDepth;
    int robTier = 0;      // 0 none, 1 stick-up, 2 crew job, 3 big score, 4 heist
    int price = 0;        // homes: dollars to buy
    int carSlots = 0;     // homes: cars kept (apartment 1, house 2, mansion 6)
};

const PlaceInfo& placeInfo(PlaceId id);
const PlaceInfo* placeCatalog(); // kPlaceCount entries, in PlaceId order

} // namespace sandbox
