#include "Places.h"

#include "../World.h"

#include <array>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::services {

namespace {

// East-west streets (roads along X), north to south.
constexpr std::array<const char*, 40> kEastWest = {
    "Ninety-Fifth Fumble",  "Eighty-Seventh Heaven", "Seventy-Ninth Heaven", "Seventy-First Worst", "Sixty-Third Thirst",
    "Marquette-ing Road",   "Fifty-Fifth Strait",    "Garfield Cat Boulevard", "Pershing-It Road", "Thirty-Fifth-ish Street",
    "Sermack Road",         "Ruse-evelt Road",       "Tailor Street",        "Poke Street",          "Harass-on Street",
    "Con-gress Parkway",    "Van Burnin' Street",    "Jacked-son Boulevard", "Addems Street",        "Moanroe Street",
    "Madcap Street",        "Randy Street",          "Lake Street",          "Wacky Drive",          "Kinzy Street",
    "Grandiose Avenue",     "O-Hi-Yo Street",        "Eerie Street",         "Hurin' Street",        "Inferior Street",
    "Shy Town Avenue",      "Derision Street",       "Nought Avenue",        "Armitaged Avenue",     "Fullofit Avenue",
    "Diverted Parkway",     "Bellmouth Avenue",      "Irking Park Road",     "Lawless Avenue",       "Foster Kid Avenue",
};
// North-south streets (roads along Z), east to west... well, in grid order.
constexpr std::array<const char*, 36> kNorthSouth = {
    "Narragansett Bay Avenue", "Harlem Shuffle Avenue", "Oak Not-Park Avenue", "Austin Powers Boulevard", "Central-ish Avenue",
    "Laramie-ish Avenue",      "Sicko Avenue",          "Kostner-ish Avenue",  "Pull-a-ski Road",         "Kedzie-Wedzie Avenue",
    "California Dreamin' Avenue", "Westerned Avenue",   "Damned Avenue",       "Wood You Street",         "Ashlame Avenue",
    "Lame-Flin Street",        "Racing Avenue",         "More-gun Street",     "Halfsted Street",         "Desplain-ed Street",
    "Jefferson Airplane Street", "Clinton-ish Street",  "Canal-ized Street",   "Franklin Mint Street",    "Wells Street",
    "La Sale Street",          "Dearbored Street",      "Stake Street",        "Wabash-ed Avenue",        "Michigain Avenue",
    "Columbussed Drive",       "Lake Shore Thrive",     "Fairbanks Account Court", "Rush-Hour Street",    "Clunk Street",
    "Broadway-ish",
};

} // namespace

std::string streetAlongX(int lineZ)
{
    const int n = int(kEastWest.size());
    return kEastWest[size_t(((lineZ % n) + n) % n)];
}

std::string streetAlongZ(int lineX)
{
    const int n = int(kNorthSouth.size());
    return kNorthSouth[size_t(((lineX % n) + n) % n)];
}

std::string radioPlace(const World& w, glm::vec3 where)
{
    const glm::vec2 p{where.x, where.z};
    const Settlement* town = w.settlementAt(p);
    if (!town) {
        // Out of town: the nearest town to go by.
        const Settlement* best = nullptr;
        float bestD = 1e30f;
        for (const Settlement& s : w.settlements()) {
            const float d = glm::length(s.centre - p) - s.radius;
            if (d < bestD) {
                bestD = d;
                best = &s;
            }
        }
        if (best)
            return bestD < 1500.0f ? "the county road outside " + best->name : "the back roads of " + w.counties()[size_t(w.countyAt(p))].name;
        return "the countryside";
    }
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = p - w.origin();
    const int lineX = int(std::floor((rel.x - rw * 0.5f) / pitch + 0.5f));
    const int lineZ = int(std::floor((rel.y - rw * 0.5f) / pitch + 0.5f));
    const float dx = std::abs(rel.x - (float(lineX) * pitch + rw * 0.5f)); // to the north-south street
    const float dz = std::abs(rel.y - (float(lineZ) * pitch + rw * 0.5f)); // to the east-west street
    const std::string ns = streetAlongZ(lineX), ew = streetAlongX(lineZ);
    std::string place;
    if (dx < 22.0f && dz < 22.0f)
        place = ns + " and " + ew;
    else if (dx < dz)
        place = ns + " near " + ew;
    else
        place = ew + " near " + ns;
    if (const District* d = w.districtAt(p))
        place += std::string(", ") + d->name;
    else
        place += ", " + town->name;
    return place;
}

} // namespace sandbox::services
