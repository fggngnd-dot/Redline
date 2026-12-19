#include "empire/Properties.h"

#include "ShyTown.h"
#include "map/MapPlaces.h"
#include "places/PlaceCatalog.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/glm.hpp>

namespace sandbox::empire {

namespace {

// name, class, price range, a day's profit range, launder fee, a week's rent.
const KindInfo kKinds[kKindCount] = {
    {"Apartment", Class::Home, 55000, 180000, 0, 0, 0.0f, 0},
    {"Condo", Class::Home, 240000, 650000, 0, 0, 0.0f, 0},
    {"Loft", Class::Home, 190000, 420000, 0, 0, 0.0f, 0},
    {"House", Class::Home, 180000, 520000, 0, 0, 0.0f, 0},
    {"Mansion", Class::Home, 1600000, 6500000, 0, 0, 0.0f, 0},
    {"Penthouse", Class::Home, 1200000, 3800000, 0, 0, 0.0f, 0},
    {"Houseboat", Class::Home, 90000, 240000, 0, 0, 0.0f, 0},
    {"Cabin", Class::Home, 70000, 260000, 0, 0, 0.0f, 0},
    {"Safehouse", Class::Home, 28000, 60000, 0, 0, 0.0f, 0},
    {"Garage", Class::Garage, 0, 0, 0, 0, 0.0f, 75},
    {"Tavern", Class::Front, 180000, 320000, 1200, 3500, 0.20f, 0},
    {"Lounge", Class::Front, 260000, 480000, 1800, 4200, 0.18f, 0},
    {"Eatery", Class::Front, 120000, 280000, 900, 2600, 0.22f, 0},
    {"Restaurant", Class::Front, 340000, 750000, 2200, 5200, 0.18f, 0},
    {"Car wash", Class::Front, 240000, 300000, 2000, 4000, 0.15f, 0},
    {"Motel", Class::Front, 300000, 420000, 2500, 5000, 0.17f, 0},
    {"Liquor store", Class::Front, 160000, 300000, 1100, 2800, 0.20f, 0},
    {"Movie theater", Class::Front, 420000, 900000, 2400, 5600, 0.16f, 0},
    {"Bowling alley", Class::Front, 380000, 700000, 2000, 4800, 0.18f, 0},
    {"Barbershop", Class::Front, 90000, 160000, 700, 1600, 0.22f, 0},
    {"Boxing gym", Class::Front, 150000, 260000, 900, 2200, 0.20f, 0},
    {"Car lot", Class::Front, 280000, 520000, 1800, 4400, 0.16f, 0},
    {"Nightclub", Class::Club, 1100000, 1800000, 6000, 14000, 0.12f, 0},
    {"Chop shop", Class::Racket, 220000, 450000, 3000, 9000, 0.0f, 0},
    {"Tow yard", Class::Racket, 260000, 480000, 2000, 6000, 0.0f, 0},
    {"Pawn shop", Class::Racket, 150000, 300000, 1400, 4000, 0.0f, 0},
    {"Still", Class::Racket, 60000, 140000, 1200, 3600, 0.0f, 0},
};

struct TypeRow {
    const char* type;
    Kind kind;
};
const TypeRow kTypes[] = {
    {"Apartment", Kind::Apartment}, {"Condo", Kind::Condo}, {"Loft", Kind::Loft}, {"House", Kind::House},
    {"Mansion", Kind::Mansion}, {"Penthouse", Kind::Penthouse}, {"Houseboat", Kind::Houseboat}, {"Cabin", Kind::Cabin},
    {"Safehouse", Kind::Safehouse}, {"Car storage", Kind::Garage},
    {"Tavern", Kind::Bar}, {"Bar", Kind::Bar}, {"Pub", Kind::Bar}, {"Saloon", Kind::Bar}, {"Darts bar", Kind::Bar},
    {"Pool hall", Kind::Bar}, {"Karaoke", Kind::Bar},
    {"Jazz club", Kind::Lounge}, {"Comedy club", Kind::Lounge},
    {"Diner", Kind::Diner}, {"Cafe", Kind::Diner}, {"Coffee", Kind::Diner}, {"Bakery", Kind::Diner}, {"Donuts", Kind::Diner},
    {"Beef stand", Kind::Diner}, {"Taqueria", Kind::Diner}, {"Pizza", Kind::Diner}, {"BBQ", Kind::Diner},
    {"Fish fry", Kind::Diner}, {"Sandwiches", Kind::Diner}, {"Hot dog stand", Kind::Diner},
    {"Restaurant", Kind::Restaurant}, {"Steakhouse", Kind::Restaurant}, {"Seafood", Kind::Restaurant},
    {"Car wash", Kind::CarWash}, {"Motel", Kind::Motel}, {"Liquor store", Kind::LiquorStore}, {"Movie theater", Kind::Cinema},
    {"Bowling", Kind::Bowling}, {"Arcade", Kind::Bowling}, {"Roller rink", Kind::Bowling},
    {"Barbershop", Kind::Barbershop}, {"Boxing gym", Kind::Gym}, {"Used cars", Kind::CarLot}, {"Tire shop", Kind::CarLot},
    {"Nightclub", Kind::Nightclub}, {"Music venue", Kind::Nightclub},
    {"Chop shop", Kind::ChopShop}, {"Junkyard", Kind::ChopShop}, {"Tow yard", Kind::TowYard}, {"Pawn shop", Kind::Pawn},
    {"Moonshine", Kind::Moonshine},
};

// How dear a district is. Gold Shore and The Mile are the top of the market;
// the Stockyards, Steel Harbor and Garfield Flats the bottom.
struct WealthRow {
    const char* id;
    float wealth;
};
const WealthRow kWealth[] = {
    {"gold", 1.8f},      {"mile", 1.7f},      {"ring", 1.6f},     {"linden", 1.6f},   {"rivermark", 1.5f},
    {"southring", 1.3f}, {"lincolnsq", 1.3f}, {"wicker", 1.25f},  {"ivy", 1.2f},      {"devour", 1.15f},
    {"logan", 1.1f},     {"oakview", 1.1f},   {"westgate", 1.1f}, {"jackson", 1.1f},  {"edgemere", 1.0f},
    {"kesler", 1.0f},    {"upturn", 0.95f},   {"lantern", 0.95f}, {"bridgehill", 0.95f}, {"kowal", 0.9f},
    {"pilsner", 0.9f},   {"bronze", 0.9f},    {"ironwood", 0.9f}, {"cragmore", 0.85f}, {"halloran", 0.85f},
    {"saltmarsh", 0.85f}, {"midway", 0.8f},   {"lark", 0.8f},     {"ashgrove", 0.75f}, {"southfield", 0.75f},
    {"lawnview", 0.75f}, {"villita", 0.75f},  {"carver", 0.75f},  {"cisney", 0.7f},   {"archway", 0.7f},
    {"pullbrook", 0.7f}, {"chatterham", 0.7f}, {"garfield", 0.65f}, {"stockyards", 0.65f}, {"steel", 0.65f},
    {"austen", 0.6f},    {"briar", 0.6f},     {"lake", 1.2f},
};

uint32_t hashOf(const std::string& s, uint32_t salt)
{
    uint32_t h = 2166136261u ^ salt;
    for (unsigned char c : s) {
        h ^= c;
        h *= 16777619u;
    }
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    return h;
}
float roll(const std::string& s, uint32_t salt) { return float(hashOf(s, salt) % 10000u) / 9999.0f; }

// Where in its range a place lands: mostly the district, partly the place itself.
float rangePick(float wealth, float own) { return std::clamp((wealth - 0.6f) / 1.2f * 0.7f + own * 0.3f, 0.0f, 1.0f); }

// Rounded like a real listing: $68,000, $244,900, $1,385,000.
int listingPrice(double raw, bool home)
{
    if (raw < 100000.0)
        return int(std::round(raw / 1000.0)) * 1000;
    if (raw < 1000000.0) {
        const int r = int(std::round(raw / 5000.0)) * 5000;
        return home ? r - 100 : r;
    }
    return int(std::round(raw / 25000.0)) * 25000;
}

int defaultSlots(Kind k)
{
    switch (k) {
    case Kind::Apartment: return 1;
    case Kind::Loft: return 1;
    case Kind::Condo: return 2;
    case Kind::House: return 2;
    case Kind::Cabin: return 2;
    case Kind::Penthouse: return 3;
    case Kind::Mansion: return 6;
    case Kind::Safehouse: return 3;
    case Kind::ChopShop: return 4;
    case Kind::TowYard: return 6;
    case Kind::CarLot: return 4;
    case Kind::CarWash: return 1;
    default: return 0;
    }
}

// The kerb of the street nearest `p` (on p's side) and which way traffic on that side drives.
bool kerbNear(const World& w, glm::vec2 p, glm::vec2& out, float& yaw)
{
    const glm::vec2 o = w.origin();
    const float pitch = w.pitch(), rw = w.roadWidth();
    const int bx = w.blockX(p.x), bz = w.blockZ(p.y);
    const float lane = rw * 0.5f - 1.75f; // the parking lane's middle
    float best = 1e9f;
    bool found = false;
    for (int lineZ : {bz, bz + 1}) { // streets along X
        if (w.roadX(bx, lineZ) != RoadKind::Street)
            continue;
        const float zc = o.y + float(lineZ) * pitch + rw * 0.5f;
        const float d = std::abs(p.y - zc);
        if (d >= best)
            continue;
        const float x0 = o.x + float(bx) * pitch + rw + 10.0f, x1 = o.x + float(bx + 1) * pitch - 10.0f;
        const float side = p.y >= zc ? 1.0f : -1.0f;
        best = d;
        found = true;
        out = {std::clamp(p.x, x0, x1), zc + side * lane};
        const glm::vec2 dir = side > 0.0f ? glm::vec2(1, 0) : glm::vec2(-1, 0);
        yaw = std::atan2(dir.x, dir.y);
    }
    for (int lineX : {bx, bx + 1}) { // streets along Z
        if (w.roadZ(lineX, bz) != RoadKind::Street)
            continue;
        const float xc = o.x + float(lineX) * pitch + rw * 0.5f;
        const float d = std::abs(p.x - xc);
        if (d >= best)
            continue;
        const float z0 = o.y + float(bz) * pitch + rw + 10.0f, z1 = o.y + float(bz + 1) * pitch - 10.0f;
        const float side = p.x >= xc ? 1.0f : -1.0f;
        best = d;
        found = true;
        out = {xc + side * lane, std::clamp(p.y, z0, z1)};
        const glm::vec2 dir = side < 0.0f ? glm::vec2(0, 1) : glm::vec2(0, -1);
        yaw = std::atan2(dir.x, dir.y);
    }
    return found && best < 60.0f;
}

} // namespace

const KindInfo& kindInfo(Kind k) { return kKinds[std::clamp(int(k), 0, kKindCount - 1)]; }
Class classOf(Kind k) { return kindInfo(k).cls; }
bool isHome(Kind k) { return classOf(k) == Class::Home; }
bool earns(Kind k) { return kindInfo(k).revenueMax > 0; }
bool dirtyIncome(Kind k) { return classOf(k) == Class::Racket; }

Kind kindForType(const std::string& type, int category)
{
    // Restaurants and bars under the Rob category are targets, not listings.
    // (Pawn shops are on the map as stick-ups too, but they're for sale.)
    if (category == int(map::PlaceCategory::Rob) && type != "Pawn shop")
        return Kind::Count;
    for (const TypeRow& r : kTypes)
        if (type == r.type)
            return r.kind;
    return Kind::Count;
}

float districtWealth(const std::string& id)
{
    for (const WealthRow& r : kWealth)
        if (id == r.id)
            return r.wealth;
    return 1.0f;
}

std::string money(long long dollars)
{
    const bool neg = dollars < 0;
    std::string digits = std::to_string(neg ? -dollars : dollars);
    for (int i = int(digits.size()) - 3; i > 0; i -= 3)
        digits.insert(size_t(i), ",");
    return (neg ? "-$" : "$") + digits;
}

std::string moneyShort(long long dollars)
{
    const long long a = dollars < 0 ? -dollars : dollars;
    char buf[32];
    if (a >= 1000000)
        std::snprintf(buf, sizeof buf, "%s$%.2fM", dollars < 0 ? "-" : "", double(a) / 1e6);
    else if (a >= 10000)
        std::snprintf(buf, sizeof buf, "%s$%lldk", dollars < 0 ? "-" : "", (a + 500) / 1000);
    else
        return money(dollars);
    return buf;
}

Properties::Properties(const World& world)
{
    const auto& drafts = map::draftPlaces();
    const auto& districts = map::draftDistricts();
    const glm::vec2 origin = world.origin();
    for (size_t i = 0; i < drafts.size(); ++i) {
        const map::DraftPlace& d = drafts[i];
        const Kind kind = kindForType(d.type, int(d.category));
        if (kind == Kind::Count)
            continue;
        if (d.robTier >= 2)
            continue; // a heist target (Club Velvet's cash office, the Pemberton Estate): not on the market
        // The hand-built places (PR 13) are bought in person, at their own doors.
        bool handBuilt = false;
        for (int k = 0; k < kPlaceCount; ++k)
            if (!std::strcmp(placeInfo(PlaceId(k)).name, d.name))
                handBuilt = true;
        if (handBuilt)
            continue;
        const std::string districtId = d.district >= 0 && d.district < int(districts.size()) ? districts[size_t(d.district)].id : "";
        if (districtId == "lake" && kind != Kind::Houseboat)
            continue;

        Property p;
        p.id = int(m_all.size());
        p.draft = int(i);
        p.name = d.name;
        p.type = d.type;
        p.note = d.note;
        p.kind = kind;
        p.area = d.district >= 0 && d.district < int(districts.size()) ? districts[size_t(d.district)].name : "";
        p.position = shytown::toWorld(d.map, origin);
        p.wealth = districtWealth(districtId);
        const KindInfo& k = kindInfo(kind);
        p.carSlots = d.carSlots > 0 ? d.carSlots : defaultSlots(kind);
        if (k.rentWeek > 0) {
            p.rentWeek = int(std::round(float(k.rentWeek * std::max(1, p.carSlots)) * p.wealth / 10.0f)) * 10;
        } else {
            const float f = rangePick(p.wealth, roll(p.name, 0x51u));
            p.price = listingPrice(double(k.priceMin) + double(k.priceMax - k.priceMin) * double(f), isHome(kind));
        }
        if (k.revenueMax > 0) {
            const float f = rangePick(p.wealth, roll(p.name, 0xa7u));
            p.revenue = int(std::round((float(k.revenueMin) + float(k.revenueMax - k.revenueMin) * f) / 50.0f)) * 50;
        }

        // Where you do business with it: the pavement in front, facing it.
        glm::vec2 kerb;
        float kyaw = 0.0f;
        if (kerbNear(world, p.position, kerb, kyaw)) {
            const glm::vec2 toward = glm::normalize(p.position - kerb + glm::vec2(1e-4f));
            // The parking lane's middle to the pavement: 1.75 m to the kerb, then ~2.5 m in.
            glm::vec2 side = std::abs(std::sin(kyaw)) > 0.5f ? glm::vec2(0.0f, toward.y) : glm::vec2(toward.x, 0.0f);
            if (glm::length(side) < 1e-3f)
                side = toward;
            side = glm::normalize(side);
            const glm::vec2 door = kerb + side * 4.25f;
            p.onStreet = true;
            p.door = {door.x, world.groundHeight(door), door.y};
            p.doorYaw = std::atan2(side.x, side.y);
            p.kerb = {kerb.x, world.groundHeight(kerb), kerb.y};
            p.kerbYaw = kyaw;
        } else {
            p.door = {p.position.x, world.groundHeight(p.position), p.position.y};
            p.doorYaw = 0.0f;
            p.kerb = p.door + glm::vec3(4.0f, 0.0f, 0.0f);
            p.kerb.y = world.groundHeight({p.kerb.x, p.kerb.z});
            p.kerbYaw = 0.0f;
        }
        m_all.push_back(std::move(p));
    }
}

const Property* Properties::find(const std::string& name) const
{
    for (const Property& p : m_all)
        if (p.name == name)
            return &p;
    return nullptr;
}

int Properties::count(Class c) const
{
    int n = 0;
    for (const Property& p : m_all)
        if (classOf(p.kind) == c)
            ++n;
    return n;
}

int Properties::openCount() const
{
    int n = 0;
    for (const Property& p : m_all)
        if (p.open)
            ++n;
    return n;
}

int Properties::nearest(const glm::vec3& at, float reach) const
{
    int best = -1;
    float bestD = reach * reach;
    for (const Property& p : m_all) {
        if (!p.open)
            continue;
        const glm::vec2 d(p.door.x - at.x, p.door.z - at.z);
        const float d2 = glm::dot(d, d);
        if (d2 < bestD && std::abs(p.door.y - at.y) < 4.0f) {
            bestD = d2;
            best = p.id;
        }
    }
    return best;
}

} // namespace sandbox::empire
