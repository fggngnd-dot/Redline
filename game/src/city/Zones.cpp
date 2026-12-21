#include "city/Zones.h"

#include "ShyTown.h"
#include "World.h"

#include <cstring>

namespace sandbox {

namespace {

// Wealth by district, 1..7. Our own reading of each part of Shy Town: the
// lakefront and the Mile at the top, the old industrial south and the far
// west side at the bottom, the neighbourhoods in between.
struct WealthEntry {
    const char* id;
    int wealth;
};
constexpr WealthEntry kWealth[] = {
    {"mile", 7},       {"gold", 7},       {"ring", 6},       {"linden", 6},     {"rivermark", 6},  {"ivy", 6},
    {"beverly", 6},    {"westgate", 5},   {"southring", 5},  {"lincolnsq", 5},  {"edgemere", 5},  {"wicker", 5},
    {"logan", 5},      {"midway", 4},     {"kowal", 4},      {"devour", 4},     {"kesler", 4},     {"lantern", 4},
    {"pilsner", 4},    {"bridgehill", 4}, {"bronze", 4},     {"upturn", 3},     {"cragmore", 3},   {"oakview", 3},
    {"villita", 3},    {"cisney", 3},     {"ashgrove", 3},   {"chatterham", 3}, {"jackson", 3},    {"archway", 3},
    {"pullbrook", 3},  {"garfield", 2},   {"lawnview", 2},   {"southfield", 2}, {"stockyards", 2}, {"steel", 2},
    {"austen", 1},
};

PoliceCover coverFor(PopDistrict kind, int wealth)
{
    if (kind == PopDistrict::Downtown || wealth >= 6)
        return PoliceCover::Patrolled;
    if (kind == PopDistrict::Industrial || kind == PopDistrict::Country)
        return PoliceCover::Thin;
    return PoliceCover::Normal;
}

float responseFor(PoliceCover c)
{
    switch (c) {
    case PoliceCover::Patrolled: return 0.75f;
    case PoliceCover::Thin: return 1.6f;
    default: return 1.0f;
    }
}

} // namespace

int districtWealth(const char* id)
{
    if (!id)
        return 0;
    for (const WealthEntry& e : kWealth)
        if (std::strcmp(e.id, id) == 0)
            return e.wealth;
    return 0;
}

const char* policeCoverName(PoliceCover c)
{
    switch (c) {
    case PoliceCover::Thin: return "thin";
    case PoliceCover::Patrolled: return "patrolled";
    default: return "normal";
    }
}

const char* Zone::name() const { return district ? district->name : "Kaskaw County"; }

Zone zoneAt(const World& world, glm::vec2 p)
{
    Zone z;
    z.kind = popDistrict(world, p);
    z.district = world.districtAt(p);
    if (z.district)
        z.wealth = districtWealth(z.district->id) > 0 ? districtWealth(z.district->id) : 3;
    else
        z.wealth = z.kind == PopDistrict::Town ? 4 : 3; // county towns: comfortable main streets; farms and woods: modest
    z.police = coverFor(z.kind, z.wealth);
    z.responseScale = responseFor(z.police);
    return z;
}

} // namespace sandbox
