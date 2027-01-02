#include "Random.h"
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
    // Named by the line's number in the 15 km world (Random.h legacyBlock),
    // so the streets kept their names when the world grew.
    const int n = int(kEastWest.size());
    const int k = int(legacyBlock(lineZ));
    return kEastWest[size_t(((k % n) + n) % n)];
}

std::string streetAlongZ(int lineX)
{
    const int n = int(kNorthSouth.size());
    const int k = int(legacyBlock(lineX));
    return kNorthSouth[size_t(((k % n) + n) % n)];
}

int streetNumberAlongX(int lineZ)
{
    const int n = int(kEastWest.size());
    const int k = int(legacyBlock(lineZ));
    return ((k % n) + n) % n;
}

int streetNumberAlongZ(int lineX)
{
    const int n = int(kNorthSouth.size());
    const int k = int(legacyBlock(lineX));
    return int(kEastWest.size()) + ((k % n) + n) % n;
}

static_assert(kEastWest.size() + kNorthSouth.size() == size_t(kStreetNames), "the street name sheet has a cell for each");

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
    const std::string ns = w.streetNameZ(lineX, w.blockZ(p.y)), ew = w.streetNameX(lineZ, w.blockX(p.x));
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

StreetTravel streetTravel(const World& w, glm::vec3 where, glm::vec3 v)
{
    StreetTravel out;
    const glm::vec2 p{where.x, where.z};
    if (!w.settlementAt(p))
        return out;
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = p - w.origin();
    const float fx = (rel.x - rw * 0.5f) / pitch, fz = (rel.y - rw * 0.5f) / pitch;
    const int lineX = int(std::floor(fx + 0.5f)), lineZ = int(std::floor(fz + 0.5f));
    const float dx = std::abs(rel.x - (float(lineX) * pitch + rw * 0.5f));
    const float dz = std::abs(rel.y - (float(lineZ) * pitch + rw * 0.5f));
    const bool moving = glm::length(glm::vec2(v.x, v.z)) > 1.0f;
    // Along X (east-west) if moving that way, or nearer an east-west street when still.
    const bool alongX = moving ? std::abs(v.x) > std::abs(v.z) : dz < dx;
    if (alongX) {
        out.street = w.streetNameX(lineZ, w.blockX(p.x));
        if (moving)
            out.toward = w.streetNameZ(v.x > 0.0f ? int(std::floor(fx)) + 1 : int(std::ceil(fx)) - 1, w.blockZ(p.y));
    } else {
        out.street = w.streetNameZ(lineX, w.blockZ(p.y));
        if (moving)
            out.toward = w.streetNameX(v.z > 0.0f ? int(std::floor(fz)) + 1 : int(std::ceil(fz)) - 1, w.blockX(p.x));
    }
    return out;
}

} // namespace sandbox::services
