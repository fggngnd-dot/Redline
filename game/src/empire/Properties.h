#pragma once
// Every piece of Shy Town (and the counties) that Teo can own: homes,
// safehouses, garages, fronts, nightclubs and rackets. The list is built from
// the map draft's ~895 places (map/MapPlaceData.cpp): each place whose type
// is something you could buy becomes a property, with a price, a nightly
// take and a spot on the pavement where you do business with it.
//
// Pure data, worked out the same every time from the world (no save state:
// that's Holdings). Plan: the "Redline property empires and heists" doc.
//
// Prices follow the plan's economy table: a starter apartment $55k-180k, a
// house $180k-520k, a mansion $1.6M-6.5M, a tavern $180k-320k, a nightclub
// $1.1M-1.8M. Where in the range comes from the district (Gold Shore costs
// more than Stockyards) and a fixed roll per place, rounded the way a real
// listing is.

#include "World.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace sandbox::empire {

// What sort of place it is (decides price, income and what owning it does).
enum class Kind : uint8_t {
    // Homes
    Apartment, Condo, Loft, House, Mansion, Penthouse, Houseboat, Cabin, Safehouse,
    // Car storage
    Garage,
    // Fronts: legal, earn clean money, launder dirty money
    Bar,        // taverns, pubs, saloons, darts bars, pool halls, karaoke
    Lounge,     // jazz and comedy clubs
    Diner,      // diners, cafes, bakeries, beef stands, taquerias, pizza, BBQ...
    Restaurant, // sit-down restaurants and steakhouses
    CarWash,
    Motel,
    LiquorStore,
    Cinema,
    Bowling,    // bowling alleys, arcades, roller rinks
    Barbershop,
    Gym,        // boxing gyms
    CarLot,     // used cars, tire shops
    // Clubs: the biggest fronts
    Nightclub,  // nightclubs and music venues
    // Rackets: dirty money
    ChopShop,   // chop shops and junkyards
    TowYard,
    Pawn,       // pawn shops (a fence out the back)
    Moonshine,  // a still in the woods
    Count
};
constexpr int kKindCount = int(Kind::Count);

enum class Class : uint8_t { Home, Garage, Front, Club, Racket };

struct KindInfo {
    const char* name;     // "Tavern", for the listing
    Class cls;
    int priceMin, priceMax;     // dollars
    int revenueMin, revenueMax; // dollars of profit a game day (0: none)
    float launderFee;           // the cut a front keeps when it washes dirty money (0: can't)
    int rentWeek;               // garages: a week's rent instead of a price (0: bought)
};
const KindInfo& kindInfo(Kind k);
Class classOf(Kind k);
bool isHome(Kind k);
bool earns(Kind k);      // has a safe that fills every day
bool dirtyIncome(Kind k); // its money is dirty (a racket)

struct Property {
    int id = 0;                 // index in properties()
    std::string name, type, note, area;
    Kind kind = Kind::Apartment;
    glm::vec2 position{0.0f};   // where the map has it (world x, z)
    glm::vec3 door{0.0f};       // on the pavement in front of it, where you do business
    float doorYaw = 0.0f;       // facing the building (0 = +Z)
    glm::vec3 kerb{0.0f};       // the parking lane in front: kept cars stand here, one after another
    float kerbYaw = 0.0f;       // the way traffic on that side drives
    bool onStreet = false;      // false: out in the country (no kerb: cars stand by the door)
    int price = 0;              // dollars (garages: 0, they're rented)
    int rentWeek = 0;           // garages: dollars a week
    int revenue = 0;            // a normal day's profit (0: none)
    int carSlots = 0;           // cars kept here
    float wealth = 1.0f;        // the district's price level (0.6 Stockyards .. 1.8 Gold Shore)
    int draft = -1;             // index in map::draftPlaces()
    // On the market at all. A property only goes up for sale once its building
    // has a real interior, items and a floor plan (vvslov, 12-19: "properties
    // should be put down later once we have buildings that actually have
    // interiors"). Until the buildings thread's generated interiors land, none
    // is open; --empire-open-all opens them for testing.
    bool open = false;
};

class Properties {
public:
    explicit Properties(const World& world);
    const std::vector<Property>& all() const { return m_all; }
    const Property* find(const std::string& name) const;
    int count(Class c) const;
    // Opens (or closes) a property for sale: its building's interior is ready.
    void setOpen(int id, bool open) { m_all[size_t(id)].open = open; }
    void openAll(bool open = true)
    {
        for (Property& p : m_all)
            p.open = open;
    }
    int openCount() const;
    // The nearest property within `reach` metres of `p` (by its door), or -1.
    int nearest(const glm::vec3& p, float reach) const;

private:
    std::vector<Property> m_all;
};

// Which kind of property a map place type is ("Tavern" -> Bar), or Count if
// it isn't one you can buy.
Kind kindForType(const std::string& type, int category);
// "$245,000" / "$1.4M".
std::string money(long long dollars);
std::string moneyShort(long long dollars);
// The district's price level (by the map draft's district id).
float districtWealth(const std::string& districtId);

} // namespace sandbox::empire
