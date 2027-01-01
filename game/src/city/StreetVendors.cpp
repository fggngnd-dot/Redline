// Street vendors (city/CityServices.h).
//
// Modelled on Chicago's street food and its sellers:
//  - Paleteros push a white freezer cart with a row of handlebar bells through
//    the Mexican and Central American neighbourhoods (Pilsen, Little Village,
//    Back of the Yards in the real city) on warm afternoons, ringing as they go
//    and stopping wherever someone waves: paletas (fruit popsicles; mango con
//    chile is the favourite) and ice cream bars, a few dollars each.
//  - Eloteros set up a cart with an umbrella on a corner from the afternoon
//    into the evening: elote on a stick or esquites in a foam cup with mayo,
//    cotija, lime and chile.
//  - The tamale man (after the city's famous late-night tamale sellers) walks
//    the bars and diners at night with a red cooler of hot tamales, a dozen or
//    half a dozen at a time, any weather.
//  - Downtown hot dog carts work the lunch hour on weekdays: a Vienna-style dog
//    "dragged through the garden" (mustard, onion, relish, tomato, pickle, sport
//    peppers, celery salt), never ketchup.
//  - StreetWiser vendors (after Chicago's StreetWise street paper, sold by
//    people getting back on their feet, badge on) hold the week's issue up on
//    busy downtown corners from early morning.
//  - Ice cream trucks cruise the house blocks on hot days playing their tune;
//    each driver keeps to their own territory (WBEZ, 2019).
// A city permit lets a mobile vendor stop only to serve; the carts here stand
// on the sidewalk, never in a crosswalk. People walk over and buy. You can too:
// walk up to the cart (or the truck's window) and press E; N picks another
// thing on the menu.

#include "CityServices.h"

#include "../Random.h"
#include "../ShyTown.h"
#include "../body/Consumables.h"
#include "../timetravel/Era.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <glm/geometric.hpp>

namespace sandbox::city {

namespace {

constexpr uint32_t kCityUnitBase = 0x20000000u; // as CityServices.cpp
constexpr uint32_t kCustomerKey = 0x40000000u;  // pedestrians' pointKey while in a vendor's line
constexpr float kPi = 3.14159265f;
constexpr int kMaxVendors = 4;       // out at once near the player
constexpr size_t kMaxQueue = 3;      // waiting at one cart
constexpr float kCustomerReach = 28.0f;
constexpr float kQueueGiveUp = 40.0f; // a customer who can't get there in this long goes on their way
constexpr float kPlayerReach = 2.6f;

glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }
glm::vec2 forwardOf(float yaw) { return {std::sin(yaw), std::cos(yaw)}; }
float yawOf(glm::vec2 d) { return std::atan2(d.x, d.y); }

void goTo(Pedestrian& p, glm::vec2 goal, float speed, float within = 0.35f)
{
    p.orders.goal = goal;
    p.orders.hasGoal = true;
    p.orders.speed = speed;
    p.orders.arriveWithin = within;
}

void faceTo(Pedestrian& p, glm::vec2 at)
{
    p.orders.face = glm::vec3(at.x, p.position.y + 0.3f, at.y);
    p.orders.hasFace = true;
}

void doing(Pedestrian& p, Pedestrian::Action a, motion::Activity act = motion::Activity::None)
{
    if (p.activity != act) {
        p.activity = act;
        p.activityTime = 0.0f;
        p.activityBlend = 0.0f;
    }
    p.orders.action = a;
}

bool working(const Pedestrian* p) { return p && p->state == Pedestrian::State::Responding && !p->hidden; }

bool walker(VendorKind k) { return k == VendorKind::Paletero || k == VendorKind::TamaleMan; }
bool hasCart(VendorKind k) { return k != VendorKind::StreetWiser && k != VendorKind::IceCream; }

// The neighbourhoods where each vendor works, and how likely one is there.
bool latinoDistrict(const District* d)
{
    return d && (!std::strcmp(d->id, "pilsner") || !std::strcmp(d->id, "villita") || !std::strcmp(d->id, "cisney"));
}

float districtWeight(VendorKind k, const District* d)
{
    if (!d)
        return 0.0f;
    const bool latino = latinoDistrict(d);
    switch (k) {
    case VendorKind::Paletero:
        if (d->kind != DistrictKind::Neighbour && d->kind != DistrictKind::Bungalow)
            return 0.0f;
        return latino ? 1.0f : 0.35f;
    case VendorKind::Elotero:
        if (d->kind == DistrictKind::Industrial)
            return 0.0f;
        return latino ? 1.0f : d->kind == DistrictKind::Downtown ? 0.1f : 0.35f;
    case VendorKind::TamaleMan:
        return (d->kind == DistrictKind::Neighbour || d->kind == DistrictKind::Midrise) ? (latino ? 1.0f : 0.6f) : 0.0f;
    case VendorKind::HotDog:
        return d->kind == DistrictKind::Downtown ? 1.0f : d->kind == DistrictKind::Midrise ? 0.5f : 0.0f;
    case VendorKind::StreetWiser:
        return d->kind == DistrictKind::Downtown ? 1.0f : d->kind == DistrictKind::Midrise ? 0.4f : 0.0f;
    case VendorKind::IceCream:
        return (d->kind == DistrictKind::Neighbour || d->kind == DistrictKind::Bungalow) ? 1.0f : 0.0f;
    default: return 0.0f;
    }
}

// What a customer walks off with (an activity in hand, or a bag).
motion::Activity eatingFor(VendorKind k, int item)
{
    switch (k) {
    case VendorKind::Paletero: return item == int(body::ItemId::IceCreamBar) ? motion::Activity::EatIceCream : motion::Activity::EatPaleta;
    case VendorKind::Elotero: return motion::Activity::EatElote;
    case VendorKind::HotDog: return motion::Activity::EatHotDog;
    case VendorKind::IceCream: return motion::Activity::EatIceCream;
    default: return motion::Activity::None;
    }
}

ResponderLook vendorLook(VendorKind k, uint32_t id)
{
    switch (k) {
    case VendorKind::Paletero: return id & 1 ? ResponderLook::Paletero2 : ResponderLook::Paletero;
    case VendorKind::Elotero: return id & 1 ? ResponderLook::Elotera : ResponderLook::Paletero2;
    case VendorKind::TamaleMan: return ResponderLook::TamaleMan;
    case VendorKind::HotDog: return ResponderLook::HotDogVendor;
    case VendorKind::StreetWiser: return id & 1 ? ResponderLook::StreetWiserVendor2 : ResponderLook::StreetWiserVendor;
    case VendorKind::IceCream: return ResponderLook::IceCreamDriver;
    default: return ResponderLook::Paletero;
    }
}

// Inside the block's kerbs (on its sidewalk or lots, not out on the road)?
bool onBlock(const World& w, int bx, int bz, glm::vec2 p)
{
    const glm::vec2 lo = w.blockMin(bx, bz), hi = lo + glm::vec2(w.settings().blockSize);
    return p.x > lo.x + 0.3f && p.y > lo.y + 0.3f && p.x < hi.x - 0.3f && p.y < hi.y - 0.3f;
}

// Walker vendor stages (Crew::Job::stage).
enum VendorStage { Arriving = 200, Walking, Selling, Packing, Going };

} // namespace

const char* vendorName(VendorKind k)
{
    switch (k) {
    case VendorKind::Paletero: return "paletero";
    case VendorKind::Elotero: return "elotero";
    case VendorKind::TamaleMan: return "tamale man";
    case VendorKind::HotDog: return "hot dog cart";
    case VendorKind::StreetWiser: return "StreetWiser vendor";
    case VendorKind::IceCream: return "Mister Melty ice cream truck";
    default: return "street vendor";
    }
}

bool CityServices::vendorOut(VendorKind kind, float hour, int weekday, float temperature, float rain)
{
    switch (kind) {
    case VendorKind::Paletero: return hour >= 11.0f && hour < 19.5f && temperature >= 16.0f && rain < 0.2f;
    case VendorKind::Elotero: return hour >= 12.0f && hour < 21.0f && temperature >= 12.0f && rain < 1.0f;
    case VendorKind::TamaleMan: return (hour >= 19.5f || hour < 2.0f) && rain < 4.0f; // (hot tamales: any cold)
    case VendorKind::HotDog: return weekday < 5 && hour >= 10.5f && hour < 15.5f && temperature >= -5.0f && rain < 2.0f;
    case VendorKind::StreetWiser: return hour >= 7.0f && hour < 19.0f && rain < 3.0f;
    case VendorKind::IceCream: return hour >= 13.0f && hour < 20.5f && temperature >= 20.0f && rain < 0.2f;
    default: return false;
    }
}

bool CityServices::vendorInYear(VendorKind kind, int year)
{
    switch (kind) {
    case VendorKind::HotDog: return true;                    // (a cart at lunch is as old as the frankfurter)
    case VendorKind::IceCream: return era::since(year, 1956); // the soft-serve truck with a tune
    case VendorKind::StreetWiser: return era::since(year, 1992);
    default: return era::since(year, 1990);                  // paletas, elotes and tamales, this far from the border
    }
}

std::vector<CityServices::VendorItem> CityServices::vendorMenu(VendorKind kind, int year)
{
    using body::ItemId;
    auto row = [year](ItemId id, const char* label) {
        VendorItem v;
        v.item = int(id);
        v.label = label;
        v.price = era::price(body::itemInfo(id).price, year);
        return v;
    };
    switch (kind) {
    case VendorKind::Paletero: return {row(ItemId::Paleta, "a paleta de mango con chile"), row(ItemId::IceCreamBar, "a Choco Tako")};
    case VendorKind::Elotero: return {row(ItemId::Elote, "an elote"), row(ItemId::Esquites, "a cup of esquites"), row(ItemId::ChampurradoCup, "a champurrado")};
    case VendorKind::TamaleMan: return {row(ItemId::Tamales, "half a dozen tamales")};
    case VendorKind::HotDog: return {row(ItemId::ChicagoDog, "a hot dog dragged through the garden")};
    case VendorKind::StreetWiser: return {row(ItemId::StreetWiser, "this week's StreetWiser")};
    case VendorKind::IceCream: return {row(ItemId::IceCreamBar, "a Choco Tako"), row(ItemId::SnoCone, "a rainbow sno-cone"), row(ItemId::Paleta, "a paleta")};
    default: return {};
    }
}

// ---- Who's out, and where -------------------------------------------------------------

void CityServices::vendorDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people)
{
    int out[int(VendorKind::Count)] = {};
    int total = 0;
    for (const auto& c : m_crews)
        if (c->kind == CrewKind::Vendor && c->phase != Crew::Phase::Leaving) {
            ++out[int(c->vendor)];
            ++total;
        }
    // Out of hours (or the weather's turned): they pack up.
    for (auto& c : m_crews)
        if (c->kind == CrewKind::Vendor && c->phase != Crew::Phase::Leaving && c->closeAt <= 0.0f &&
            !vendorOut(c->vendor, m_hour, weekday(m_clock), in.temperature, in.rain))
            c->closeAt = 1.0f;
    if (!in.onFoot && !in.playerCar)
        return;
    const glm::vec2 me = flat(in.player);
    for (int k = 0; k < int(VendorKind::Count); ++k) {
        m_vendorCooldown[k] -= 1.0f; // (once a second)
        const VendorKind kind = VendorKind(k);
        if (total >= kMaxVendors || out[k] > 0 || m_vendorCooldown[k] > 0.0f ||
            !vendorInYear(kind, w.settings().year) || !vendorOut(kind, m_hour, weekday(m_clock), in.temperature, in.rain))
            continue;
        m_vendorCooldown[k] = 30.0f;
        // Is this a street they work, today? (Not every block has its paletero.)
        Random rng(hashOf(w.settings().seed, 0x7E4D, k, dayIndex(m_clock), int(m_hour * 2.0f), w.blockX(me.x), w.blockZ(me.y)));
        const float weight = districtWeight(kind, w.districtAt(me));
        if (!rng.chance(weight * 0.8f))
            continue;
        if (sendVendor(w, traffic, people, kind, me)) {
            m_vendorCooldown[k] = 90.0f;
            ++total;
        }
    }
}

bool CityServices::sendVendor(const World& w, TrafficSystem& traffic, PedestrianSystem& people, VendorKind kind, glm::vec2 nearTo)
{
    const float sidewalk = w.settings().sidewalkWidth;
    Random rng(hashOf(w.settings().seed, 0x7E4E, int(kind), m_nextCrew, int(nearTo.x), int(nearTo.y)));
    const glm::vec2 me = flat(m_player);

    if (kind == VendorKind::IceCream) {
        // Up to four stops in the kerb lane of the nearest house blocks, nearest first.
        if (m_iceCreamModel < 0)
            return false;
        std::vector<std::pair<float, std::pair<glm::vec2, glm::vec2>>> found;
        const int cbx = w.blockX(nearTo.x), cbz = w.blockZ(nearTo.y);
        for (int dz = -2; dz <= 2; ++dz)
            for (int dx = -2; dx <= 2; ++dx) {
                const int bx = cbx + dx, bz = cbz + dz;
                if (!cityPickup(w, bx, bz))
                    continue;
                for (int side = 0; side < 4; ++side) {
                    const FaceGeometry g = faceGeometry(w, {bx, bz, side});
                    if (!g.street || g.length() < 30.0f)
                        continue;
                    const glm::vec2 at = g.lane(g.length() * 0.5f);
                    found.push_back({glm::length(at - nearTo) + rng.range(0.0f, 25.0f), {at, g.drive}});
                }
            }
        std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        Crew& c = newCrew(CrewKind::Vendor);
        c.vendor = kind;
        for (const auto& f : found) {
            bool close = false;
            for (const glm::vec2& s : c.busStops)
                close = close || glm::length(s - f.second.first) < 40.0f;
            if (close)
                continue;
            c.busStops.push_back(f.second.first);
            c.busFacing.push_back(f.second.second);
            if (c.busStops.size() >= 4)
                break;
        }
        if (c.busStops.empty()) {
            m_crews.pop_back();
            return false;
        }
        const glm::vec2 first = c.busStops.front();
        TrafficAgent* a = traffic.spawnService(w, m_iceCreamModel, 0, first - c.busFacing.front() * 160.0f, first, kCityUnitBase | c.id);
        if (!a) {
            m_crews.pop_back();
            return false;
        }
        c.agent = a->id;
        a->orders.speedCap = 7.0f; // (crawling round the blocks, tune playing)
        a->orders.pullOver = 1.2f;
        a->orders.stopShort = 0.0f;
        traffic.setDestination(w, *a, first, true);
        c.tune = true;
        // The server inside, at the window (hidden while driving).
        if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(vendorLook(kind, c.id)),
                                                  a->position, a->yaw, kCityUnitBase | c.id)) {
            p->hidden = true;
            p->riding = true;
            c.people.push_back(p->id);
            c.jobs.push_back({});
        }
        std::printf("[city] %s %u: %zu stops round the blocks\n", vendorName(kind), c.id, c.busStops.size());
        return true;
    }

    // On foot: a block near the player with streets all round (the walkers' loop), or a corner
    // with a street (the carts and the StreetWiser seller).
    const int cbx = w.blockX(nearTo.x), cbz = w.blockZ(nearTo.y);
    struct Pick {
        int bx, bz, side;
        float score;
    };
    std::vector<Pick> picks;
    for (int dz = -2; dz <= 2; ++dz)
        for (int dx = -2; dx <= 2; ++dx) {
            const int bx = cbx + dx, bz = cbz + dz;
            const glm::vec2 mid = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
            if (districtWeight(kind, w.districtAt(mid)) <= 0.0f && glm::length(mid - nearTo) > 30.0f)
                continue;
            int streets = 0;
            for (int side = 0; side < 4; ++side)
                streets += faceGeometry(w, {bx, bz, side}).street ? 1 : 0;
            if (walker(kind)) {
                if (streets < 4)
                    continue;
                picks.push_back({bx, bz, -1, glm::length(mid - nearTo) + rng.range(0.0f, 30.0f)});
                continue;
            }
            for (int side = 0; side < 4; ++side) {
                const FaceGeometry g = faceGeometry(w, {bx, bz, side});
                if (!g.street || g.length() < 24.0f)
                    continue;
                const glm::vec2 corner = g.kerb(g.length() - 7.0f, 1.3f);
                const float d = glm::length(corner - nearTo);
                // In sight but not right on top of the player (they set up while you watch).
                if (d < 8.0f)
                    continue;
                picks.push_back({bx, bz, side, d + rng.range(0.0f, 20.0f)});
            }
        }
    if (picks.empty())
        return false;
    // Not on a corner another vendor already has.
    std::sort(picks.begin(), picks.end(), [](const Pick& a, const Pick& b) { return a.score < b.score; });
    const Pick* pick = nullptr;
    for (const Pick& pk : picks) {
        bool taken = false;
        for (const auto& o : m_crews)
            if (o->kind == CrewKind::Vendor && o->bx == pk.bx && o->bz == pk.bz && (walker(kind) || o->face.side == pk.side))
                taken = true;
        if (!taken) {
            pick = &pk;
            break;
        }
    }
    if (!pick)
        return false;

    Crew& c = newCrew(CrewKind::Vendor);
    c.vendor = kind;
    c.bx = pick->bx;
    c.bz = pick->bz;
    glm::vec2 start, startDir;
    if (walker(kind)) {
        // The sidewalk loop round the block (by angle from its middle: corner to corner).
        const glm::vec2 mid = w.blockMin(c.bx, c.bz) + glm::vec2(w.settings().blockSize * 0.5f);
        const float inset = std::min(1.6f, sidewalk * 0.4f);
        std::vector<std::pair<float, glm::vec2>> pts;
        for (int side = 0; side < 4; ++side) {
            const FaceGeometry g = faceGeometry(w, {c.bx, c.bz, side});
            for (float along : {2.5f, g.length() - 2.5f}) {
                const glm::vec2 p = g.kerb(along, inset);
                pts.push_back({std::atan2(p.x - mid.x, p.y - mid.y), p});
            }
        }
        std::sort(pts.begin(), pts.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        // Start at the corner furthest from the player (they come round into view).
        size_t first = 0;
        float far = -1.0f;
        for (size_t i = 0; i < pts.size(); ++i)
            if (const float d = glm::length(pts[i].second - me); d > far) {
                far = d;
                first = i;
            }
        for (size_t i = 0; i < pts.size(); ++i)
            c.route.push_back(pts[(first + i) % pts.size()].second);
        c.routeAt = 1;
        start = c.route.front();
        startDir = glm::normalize(c.route[1] - c.route[0] + glm::vec2(1e-4f, 0.0f));
        c.cartAt = start + startDir * 1.05f;
        c.cartYaw = yawOf(startDir);
        c.pause = rng.range(20.0f, 32.0f); // metres to the first stop
        c.nextCustomer = rng.range(2.0f, 6.0f);
    } else {
        c.face = {c.bx, c.bz, pick->side};
        const FaceGeometry g = faceGeometry(w, c.face);
        // Near the corner it faces up to, a few metres back from the crosswalk.
        const float along = g.length() - 7.0f;
        const float cartIn = kind == VendorKind::StreetWiser ? 1.0f : 1.3f;
        c.cartAt = g.kerb(along, cartIn);
        c.cartYaw = yawOf(g.drive);
        // The vendor works on the kerb side of the cart, customers come up on the sidewalk side.
        c.servePoint = g.kerb(along, std::min(cartIn + (kind == VendorKind::StreetWiser ? 0.9f : 1.1f), sidewalk - 0.5f));
        c.serveFacing = g.out;
        // Wheeled in from up the street.
        start = g.kerb(std::max(2.0f, along - 26.0f), cartIn - 0.05f);
        startDir = g.drive;
        if (kind != VendorKind::StreetWiser)
            c.cartAt = start + startDir * 1.05f; // (pushed ahead of them up to the corner)
    }
    const float yaw = yawOf(startDir);
    Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(vendorLook(kind, c.id)),
                                          glm::vec3(start.x, people.groundHeight(w, start), start.y), yaw, kCityUnitBase | c.id);
    if (!p) {
        m_crews.pop_back();
        return false;
    }
    c.people.push_back(p->id);
    c.jobs.push_back({});
    c.jobs.back().stage = walker(kind) ? Walking : Arriving;
    c.phase = walker(kind) ? Crew::Phase::Working : Crew::Phase::Driving;
    if (walker(kind))
        ++m_bellRings;
    std::printf("[city] %s %u on block %d,%d%s\n", vendorName(kind), c.id, c.bx, c.bz, walker(kind) ? " (walking the block)" : "");
    return true;
}

// ---- Selling --------------------------------------------------------------------------

void CityServices::stepVendor(const World& w, const CityInput& in, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    if (c.vendor == VendorKind::IceCream) {
        stepIceCream(w, c, traffic, people, dt);
        return;
    }
    c.phaseTime += dt;
    const size_t onJob = c.people.empty() ? 0 : tendCrew(c, people, c.cartAt);
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.people.empty() || c.lostCrew > 60.0f) {
        // Scared off for good: the cart's left where it stood (and goes when you've gone).
        if (c.phase != Crew::Phase::Leaving)
            std::printf("[city] %s %u: the vendor ran off\n", vendorName(c.vendor), c.id);
        c.selling = false;
        c.phase = Crew::Phase::Leaving;
        if (!c.people.empty() && c.lostCrew > 60.0f) {
            if (Pedestrian* p = people.find(c.people.front()))
                p->keep = false;
            c.people.clear();
            c.jobs.clear();
        }
        return;
    }
    Pedestrian* p = people.find(c.people.front());
    Crew::Job& j = c.jobs.front();
    c.cartInHand = false; // (until they're pushing it again, below)
    if (!working(p)) {
        c.selling = false; // (running, or down: the line breaks up)
        return;
    }
    j.time += dt;
    const glm::vec2 pos = flat(p->position);
    const bool pushing = hasCart(c.vendor) && c.vendor != VendorKind::TamaleMan;
    // The cart (or cooler) goes ahead of whoever's pushing it.
    // It goes the way they're walking: their body turns a beat behind their feet (a sidestep, a
    // shove from the crowd, the turn at a corner), and the cart mustn't swing out sideways or
    // end up behind them while it does.
    auto pushCart = [&](float reach) {
        const glm::vec2 v = p->velocity;
        const float yaw = glm::length(v) > 0.3f ? std::atan2(v.x, v.y) : p->yaw;
        c.cartAt = pos + forwardOf(yaw) * reach;
        c.cartYaw = yaw;
        c.cartInHand = true;
    };
    auto walkTo = [&](glm::vec2 goal, float speed) {
        // Knocked off it (a scare, a shove, a car): back to the handle before going on, the
        // cart left standing where it stopped.
        const float reach = c.vendor == VendorKind::TamaleMan ? 0.42f : 1.05f;
        const glm::vec2 handle = c.cartAt - forwardOf(c.cartYaw) * reach;
        if (glm::length(handle - pos) > 1.2f) {
            c.cartInHand = false;
            goTo(*p, handle, std::min(speed, 1.2f), 0.3f);
            p->orders.hasFace = false;
            doing(*p, Pedestrian::Action::None);
            return;
        }
        goTo(*p, goal, speed, 0.4f);
        p->orders.hasFace = false;
        doing(*p, pushing || c.vendor == VendorKind::TamaleMan ? Pedestrian::Action::Carry : Pedestrian::Action::None);
        pushCart(c.vendor == VendorKind::TamaleMan ? 0.42f : 1.05f);
    };
    const bool closing = c.closeAt > 0.0f;

    if (c.phase == Crew::Phase::Leaving) {
        c.selling = false;
        // Off down the street with the cart, round the corner and away.
        if (j.stage != Going) {
            j.stage = Going;
            j.time = 0.0f;
            const glm::vec2 away = glm::length(pos - flat(m_player)) > 0.5f ? glm::normalize(pos - flat(m_player)) : glm::vec2(1.0f, 0.0f);
            c.servePoint = pos + away * 250.0f;
            if (!c.route.empty()) {
                // (Walkers carry on round their loop, the way they were going.)
                c.servePoint = c.route[c.routeAt % c.route.size()];
            }
        }
        if (!c.route.empty() && glm::length(pos - c.servePoint) < 0.8f) {
            c.routeAt = (c.routeAt + 1) % c.route.size();
            c.servePoint = c.route[c.routeAt];
        }
        walkTo(c.servePoint, c.vendor == VendorKind::TamaleMan ? 1.25f : 1.0f);
        if (j.time > 70.0f && glm::length(pos - flat(m_player)) > 35.0f) {
            people.remove(p->id);
            c.people.clear();
            c.jobs.clear();
        }
        return;
    }

    if (walker(c.vendor)) {
        // Round the block, stopping every so often (or when someone waves them down).
        if (j.stage == Walking) {
            c.selling = false;
            const glm::vec2 goal = c.route[c.routeAt % c.route.size()];
            // Back onto their line a few steps ahead once they've stepped round a bench or a
            // tree, not drifting along the kerb (and round the next trunk out in the road).
            glm::vec2 aim = goal;
            const glm::vec2 from = c.route[(c.routeAt + c.route.size() - 1) % c.route.size()];
            if (const float len = glm::length(goal - from); len > 1.0f) {
                const glm::vec2 dir = (goal - from) / len;
                const float t = std::clamp(glm::dot(pos - from, dir), 0.0f, len) + 3.0f;
                aim = t < len ? from + dir * t : goal;
            }
            walkTo(aim, c.vendor == VendorKind::TamaleMan ? 1.2f : 0.95f);
            c.pause -= glm::length(p->velocity) * dt; // (metres to the next stop)
            if (glm::length(pos - goal) < 0.6f) {
                c.routeAt = (c.routeAt + 1) % c.route.size();
                if (c.routeAt == 1)
                    ++j.count; // (once round)
            }
            // The paletero's bells, every few steps.
            if (c.vendor == VendorKind::Paletero) {
                j.held -= dt; // (seconds to the next ring)
                if (j.held <= 0.0f) {
                    ++m_bellRings;
                    j.held = 4.0f + float((c.id + uint32_t(c.phaseTime)) % 5u);
                }
            }
            const bool waved = in.onFoot && glm::length(flat(in.player) - c.cartAt) < 4.5f;
            if (c.pause <= 0.0f || waved) {
                j.stage = Selling;
                j.time = 0.0f;
                c.pause = waved ? 25.0f : 16.0f + float(c.id % 9u);
                c.selling = true;
                // Customers come up on the building side of the cart.
                const glm::vec2 f = forwardOf(c.cartYaw), right{-f.y, f.x};
                const glm::vec2 mid = w.blockMin(c.bx, c.bz) + glm::vec2(w.settings().blockSize * 0.5f);
                const glm::vec2 inward = glm::dot(right, mid - c.cartAt) > 0.0f ? right : -right;
                c.servePoint = c.cartAt + inward * 1.0f;
                c.serveFacing = -inward;
                if (c.vendor == VendorKind::TamaleMan) {
                    // The cooler down on the sidewalk in front of him.
                    c.cartAt = pos + forwardOf(p->yaw) * 0.55f;
                    c.servePoint = c.cartAt + forwardOf(p->yaw) * 0.85f;
                    c.serveFacing = -forwardOf(p->yaw);
                }
                if (c.vendor == VendorKind::Paletero)
                    m_bellRings += 2;
            }
            if (j.count >= 2 || closing) {
                c.phase = Crew::Phase::Leaving;
                std::printf("[city] %s %u: done for the day, %d sold\n", vendorName(c.vendor), c.id, c.sold);
            }
            return;
        }
        // Stopped: selling (longer while anyone's waiting, or you're standing at the cart).
        p->orders.hasGoal = false;
        faceTo(*p, c.servePoint);
        if (c.serving <= 0.0f)
            doing(*p, Pedestrian::Action::None);
        const bool youHere = in.onFoot && glm::length(flat(in.player) - c.servePoint) < kPlayerReach + 1.0f;
        if (!c.queue.empty() || youHere)
            c.pause = std::max(c.pause, j.time + 3.0f);
        if (j.time > c.pause || j.time > 75.0f || closing) {
            if (!c.queue.empty() && !closing && j.time <= 75.0f)
                return;
            j.stage = Walking;
            j.time = 0.0f;
            c.selling = false;
            c.pause = 22.0f + float((c.id * 7u + uint32_t(c.sold)) % 14u);
            if (c.vendor == VendorKind::Paletero)
                ++m_bellRings;
        }
        return;
    }

    // Standing vendors: wheel the cart in, set up, sell till closing.
    const FaceGeometry g = faceGeometry(w, c.face);
    const float along = g.length() - 7.0f;
    const float cartIn = c.vendor == VendorKind::StreetWiser ? 1.0f : 1.3f;
    const glm::vec2 spot = g.kerb(along, cartIn);
    const glm::vec2 stand = c.vendor == VendorKind::StreetWiser ? g.kerb(along, cartIn) : g.kerb(along, std::max(0.35f, cartIn - 0.85f));
    if (c.phase == Crew::Phase::Driving) {
        if (c.vendor == VendorKind::StreetWiser) {
            goTo(*p, stand, 1.3f, 0.3f);
            p->orders.hasFace = false;
            doing(*p, Pedestrian::Action::None);
            c.cartAt = pos;
        } else {
            // Pushing it along the sidewalk, then round to the kerb side of it.
            if (glm::length(c.cartAt - spot) > 0.25f && j.stage == Arriving) {
                walkTo(spot - g.drive * 1.05f, 0.9f);
                if (glm::length(pos - (spot - g.drive * 1.05f)) < 0.7f || (j.time > 50.0f && glm::length(pos - spot) < 3.0f)) {
                    c.cartAt = spot;
                    c.cartYaw = yawOf(g.drive);
                    j.stage = Packing; // (setting up: the umbrella goes up)
                    j.time = 0.0f;
                }
            } else {
                c.cartAt = spot;
                c.cartYaw = yawOf(g.drive);
                goTo(*p, stand, 1.1f, 0.3f);
                faceTo(*p, c.servePoint);
                doing(*p, Pedestrian::Action::Work, motion::Activity::WashWindow);
            }
        }
        const bool set = c.vendor == VendorKind::StreetWiser ? glm::length(pos - stand) < 0.5f || j.time > 40.0f
                                                             : j.stage == Packing && j.time > 6.0f;
        if (set || c.phaseTime > 90.0f) {
            c.phase = Crew::Phase::Working;
            c.phaseTime = 0.0f;
            c.cartAt = c.vendor == VendorKind::StreetWiser ? stand : spot;
            c.cartYaw = yawOf(g.drive);
            c.selling = true;
            c.nextCustomer = 3.0f;
            j.stage = Selling;
            j.time = 0.0f;
        }
        return;
    }
    // Selling.
    c.selling = !closing;
    goTo(*p, stand, 1.0f, 0.3f);
    faceTo(*p, c.servePoint);
    if (c.serving <= 0.0f) {
        if (c.vendor == VendorKind::StreetWiser)
            doing(*p, Pedestrian::Action::Work, motion::Activity::SellMagazine); // the issue held up
        else
            doing(*p, Pedestrian::Action::None);
    }
    if (closing && c.queue.empty()) {
        c.closeAt += dt;
        if (c.closeAt > 8.0f) { // (umbrella down, lid shut)
            c.phase = Crew::Phase::Leaving;
            std::printf("[city] %s %u: closing up, %d sold\n", vendorName(c.vendor), c.id, c.sold);
        }
    }
}

void CityServices::stepIceCream(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    Pedestrian* server = c.people.empty() ? nullptr : people.find(c.people.front());
    if (!a) {
        c.tune = false;
        c.selling = false;
        if (server)
            people.remove(server->id);
        c.people.clear();
        c.jobs.clear();
        c.phase = Crew::Phase::Leaving;
        return;
    }
    const glm::vec2 f = forwardOf(a->yaw), left{f.y, -f.x}; // (+X is a vehicle's left; the window's on the kerb side, -left)
    const float windowZ = a->halfLength - 3.975f;
    const glm::vec2 inside = flat(a->position) + f * windowZ - left * (a->halfWidth - 0.45f);
    auto placeServer = [&](bool shown) {
        if (!server)
            return;
        server->state = Pedestrian::State::Responding;
        server->keep = true;
        server->riding = true;
        server->hidden = !shown;
        server->orders.hasGoal = false;
        server->velocity = glm::vec2(0.0f);
        const float floor = 0.72f;
        server->position = {inside.x, people.groundHeight(w, inside) + floor, inside.y};
        server->raised = floor;
        server->yaw = yawOf(-left);
        faceTo(*server, flat(server->position) - left * 3.0f);
        if (c.serving <= 0.0f)
            doing(*server, Pedestrian::Action::None);
    };
    if (c.phase == Crew::Phase::Leaving) {
        c.tune = false;
        c.selling = false;
        placeServer(false);
        a->hold = false;
        a->orders.active = false;
        return;
    }
    if (c.busAt >= c.busStops.size()) {
        c.phase = Crew::Phase::Leaving;
        return;
    }
    const glm::vec2 stop = c.busStops[c.busAt];
    if (c.phase == Crew::Phase::Driving) {
        c.phaseTime += dt;
        c.selling = false;
        c.tune = true;
        placeServer(false);
        const bool stuck = c.phaseTime > 90.0f && a->speed < 0.5f && glm::length(flat(a->position) - stop) < 40.0f;
        if (!a->arrived && !stuck) {
            if (c.phaseTime > 240.0f) {
                ++c.busAt;
                c.phaseTime = 0.0f;
                if (c.busAt < c.busStops.size())
                    traffic.setDestination(w, *a, c.busStops[c.busAt], true);
            }
            return;
        }
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        c.selling = !(c.closeAt > 0.0f);
        c.nextCustomer = 2.0f;
        return;
    }
    // Parked at the kerb, window open: the tune a little longer (so they hear it's here), then selling.
    c.phaseTime += dt;
    c.tune = c.phaseTime < 20.0f;
    placeServer(true);
    c.servePoint = flat(a->position) + f * windowZ - left * (a->halfWidth + 0.75f);
    c.serveFacing = left;
    c.cartAt = flat(a->position);
    c.cartYaw = a->yaw;
    WorkZone z; // (traffic goes round it)
    z.centre = flat(a->position);
    z.forward = f;
    z.halfLength = a->halfLength + 1.0f;
    z.halfWidth = a->halfWidth + 0.2f;
    m_workZones.push_back(z);
    const float dwell = 75.0f;
    const bool youHere = glm::length(flat(m_player) - c.servePoint) < kPlayerReach + 1.0f;
    if ((c.phaseTime < dwell || !c.queue.empty() || youHere) && c.phaseTime < 150.0f && !(c.closeAt > 0.0f && c.queue.empty()))
        return;
    c.selling = false;
    a->hold = false;
    ++c.busAt;
    c.phaseTime = 0.0f;
    if (c.busAt >= c.busStops.size() || c.closeAt > 0.0f) {
        c.phase = Crew::Phase::Leaving;
        std::printf("[city] %s %u: done round here, %d sold\n", vendorName(c.vendor), c.id, c.sold);
        return;
    }
    c.phase = Crew::Phase::Driving;
    traffic.setDestination(w, *a, c.busStops[c.busAt], true);
}

// ---- Teo's own truck (gigs J6) ----------------------------------------------------------

void CityServices::playerIceCreamStep(const World& w, const CityInput& in, PedestrianSystem* people, float dt)
{
    const Car* car = in.onFoot ? nullptr : in.playerCar;
    const bool truck = car && car->model >= 0 && size_t(car->model) < carCatalogue().size() &&
                       carCatalogue()[size_t(car->model)].livery == Livery::IceCream;
    if (!truck) {
        if (m_iceCream) { // out of the truck: the window shuts, the line breaks up
            m_iceCream->selling = false;
            m_iceCream->tune = false;
            if (people)
                vendorCustomers(w, *m_iceCream, *people, dt);
            if (m_iceCream->queue.empty())
                m_iceCream.reset();
        }
        return;
    }
    if (!m_iceCream) {
        m_iceCream = std::make_unique<Crew>();
        m_iceCream->id = 0xFFF1u;
        m_iceCream->kind = CrewKind::Vendor;
        m_iceCream->vendor = VendorKind::IceCream;
        m_iceCream->phase = Crew::Phase::Driving;
    }
    Crew& c = *m_iceCream;
    const glm::vec3 f3 = car->current.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec2 f = glm::length(glm::vec2(f3.x, f3.z)) > 0.1f ? glm::normalize(glm::vec2(f3.x, f3.z)) : glm::vec2(0.0f, 1.0f);
    const glm::vec2 left{f.y, -f.x}; // (+X is a vehicle's left; the window's on the kerb side, -left)
    const glm::vec3 he = m_models[size_t(car->model)].halfExtents;
    const glm::vec2 pos(car->current.position.x, car->current.position.z);
    const float speed = dt > 0.0f ? glm::length(car->current.position - car->previous.position) / dt : 0.0f;
    // Parked at a kerb: the window side against the sidewalk.
    Face face;
    const bool atKerb = faceAt(w, pos - left * (he.x + 1.2f), face, w.roadWidth() * 0.5f + 0.5f);
    const bool parked = speed < 0.3f && atKerb;
    if (!parked) {
        if (c.phase == Crew::Phase::Working) {
            c.phase = Crew::Phase::Driving;
            c.phaseTime = 0.0f;
        }
        c.phaseTime += dt;
        c.selling = false;
        c.tune = speed < 11.0f; // cruising the block (~25 mph); flat out on the expressway it's off
    } else {
        if (c.phase != Crew::Phase::Working) {
            c.phase = Crew::Phase::Working;
            c.phaseTime = 0.0f;
            c.nextCustomer = 2.0f;
        }
        c.phaseTime += dt;
        c.tune = c.phaseTime < 20.0f; // a little longer so they hear it's here
        c.selling = true;
        const float windowZ = he.z - 3.975f;
        c.servePoint = pos + f * windowZ - left * (he.x + 0.75f);
        c.serveFacing = left;
        c.cartAt = pos;
        c.cartYaw = std::atan2(f.x, f.y);
        WorkZone z; // (traffic goes round it)
        z.centre = pos;
        z.forward = f;
        z.halfLength = he.z + 1.0f;
        z.halfWidth = he.x + 0.2f;
        m_workZones.push_back(z);
    }
    if (!people)
        return;
    const int before = c.sold;
    vendorCustomers(w, c, *people, dt);
    if (c.sold > before) {
        // What they bought: a Choco Tako $5, a rainbow sno-cone $4, a paleta $3 (2026 truck prices).
        const auto menu = vendorMenu(c.vendor);
        const int item = menu.empty() ? 0 : int((c.sold - 1) % int(menu.size()));
        m_iceCreamSold += c.sold - before;
        m_iceCreamTakings += item == 0 ? 5 : item == 1 ? 4 : 3;
    }
}

// ---- Customers ------------------------------------------------------------------------

void CityServices::vendorCustomers(const World& w, Crew& c, PedestrianSystem& people, float dt)
{
    auto spotFor = [&](size_t i) {
        // A line along the sidewalk from the serve point.
        glm::vec2 side{c.serveFacing.y, -c.serveFacing.x};
        if (c.vendor == VendorKind::IceCream)
            side = -forwardOf(c.cartYaw); // (back along the truck)
        return c.servePoint + side * (0.85f * float(i)) - c.serveFacing * (0.15f * float(i));
    };
    auto send = [&](Pedestrian& p, size_t slot) {
        p.state = Pedestrian::State::Walking;
        p.stateTime = 0.0f;
        p.toPoint = true;
        p.pointKey = kCustomerKey | ((c.id & 0xFFFFu) << 8) | uint32_t(p.id & 0xFFu);
        p.pointAt = spotFor(slot);
        p.pointYaw = yawOf(slot == 0 ? c.serveFacing : c.servePoint - p.pointAt);
        p.pointSeat = -1.0f;
        p.pointStay = 90.0f;
        p.pointAct = slot == 0 ? motion::Activity::Talk : motion::Activity::Wait;
    };
    auto release = [&](Pedestrian* p) {
        if (!p)
            return;
        if ((p->pointKey & 0xC0000000u) == kCustomerKey) {
            p->pointKey = 0;
            p->toPoint = false;
            if (p->state == Pedestrian::State::Idle)
                p->activityFor = 0.01f;
        }
    };
    // Walked off, scared off or lost: out of the line; the rest move up.
    bool moved = false;
    for (size_t i = 0; i < c.queue.size();) {
        Pedestrian* p = people.find(c.queue[i]);
        c.queueTime[i] += dt;
        const bool inLine = p && (p->pointKey & 0xC0000000u) == kCustomerKey &&
                            (p->state == Pedestrian::State::Walking || p->state == Pedestrian::State::Idle);
        const bool late = p && p->toPoint && c.queueTime[i] > kQueueGiveUp;
        if (!inLine || late || !c.selling) {
            release(p);
            c.queue.erase(c.queue.begin() + std::ptrdiff_t(i));
            c.queueTime.erase(c.queueTime.begin() + std::ptrdiff_t(i));
            if (i == 0)
                c.serving = 0.0f;
            moved = true;
            continue;
        }
        ++i;
    }
    if (moved)
        for (size_t i = 0; i < c.queue.size(); ++i)
            if (Pedestrian* p = people.find(c.queue[i]); p && glm::length(p->pointAt - spotFor(i)) > 0.2f)
                send(*p, i);
    if (!c.selling)
        return;
    // Serving the one at the front.
    Pedestrian* vendor = c.people.empty() ? nullptr : people.find(c.people.front());
    if (!c.queue.empty()) {
        Pedestrian* p = people.find(c.queue.front());
        if (p && p->state == Pedestrian::State::Idle && !p->toPoint) {
            if (c.serving <= 0.0f)
                c.serving = 0.01f;
            c.serving += dt;
            if (vendor && working(vendor)) {
                faceTo(*vendor, flat(p->position));
                doing(*vendor, Pedestrian::Action::Talk);
            }
            const float takes = c.vendor == VendorKind::Elotero ? 8.0f : c.vendor == VendorKind::StreetWiser ? 4.0f : 5.5f;
            if (c.serving > takes) {
                // Handed over and paid: off they go with it.
                const auto menu = vendorMenu(c.vendor);
                const int item = menu.empty() ? 0 : menu[(p->id + uint32_t(c.sold)) % menu.size()].item;
                const motion::Activity eat = eatingFor(c.vendor, item);
                p->pointKey = 0;
                p->toPoint = false;
                p->facePoint = false;
                p->state = Pedestrian::State::Walking;
                p->stateTime = 0.0f;
                p->activityFor = 0.0f;
                p->activity = eat;
                p->activityTime = 0.0f;
                p->activityBlend = 0.0f;
                if (c.vendor == VendorKind::TamaleMan && p->carry == motion::Prop::None)
                    p->carry = motion::Prop::ShoppingBag; // (a dozen, warm, in a bag)
                ++c.sold;
                ++m_vendorSales;
                c.serving = 0.0f;
                c.queue.erase(c.queue.begin());
                c.queueTime.erase(c.queueTime.begin());
                for (size_t i = 0; i < c.queue.size(); ++i)
                    if (Pedestrian* q = people.find(c.queue[i]))
                        send(*q, i);
                if (vendor && working(vendor))
                    doing(*vendor, Pedestrian::Action::None);
            }
        }
    }
    // Someone walking by comes over now and then.
    c.nextCustomer -= dt;
    if (c.nextCustomer > 0.0f || c.queue.size() >= kMaxQueue)
        return;
    Random rng(hashOf(uint64_t(c.id), uint64_t(c.sold), uint64_t(m_clock * 360.0), 0xC057));
    c.nextCustomer = rng.range(4.0f, 11.0f);
    const float busy = c.vendor == VendorKind::IceCream ? 0.75f : c.vendor == VendorKind::StreetWiser ? 0.3f : 0.5f;
    Pedestrian* best = nullptr;
    float bestD = kCustomerReach;
    const int bx = w.blockX(c.servePoint.x), bz = w.blockZ(c.servePoint.y);
    for (const auto& pp : people.people()) {
        Pedestrian& p = *pp;
        if (p.role != Pedestrian::Role::Civilian || p.state != Pedestrian::State::Walking || p.unit || p.keep || p.pointKey ||
            p.follow || p.dog || p.jogger || p.scene || p.hidden || p.stationed || p.fear > 0.2f || p.injury > 0.1f ||
            p.inFight || p.carry == motion::Prop::Suitcase)
            continue;
        const glm::vec2 pos = flat(p.position);
        const float d = glm::length(pos - c.servePoint);
        // On this side of the street (no one walks out through traffic for a paleta).
        if (d >= bestD || (c.vendor != VendorKind::IceCream && !onBlock(w, bx, bz, pos)))
            continue;
        if (c.vendor == VendorKind::IceCream && glm::dot(pos - c.servePoint, c.serveFacing) > 1.5f)
            continue; // (the far side of the truck: out in the road)
        bool already = false;
        for (uint32_t id : c.queue)
            already = already || id == p.id;
        if (already)
            continue;
        best = &p;
        bestD = d;
    }
    if (!best || !rng.chance(busy))
        return;
    c.queue.push_back(best->id);
    c.queueTime.push_back(0.0f);
    send(*best, c.queue.size() - 1);
}

// ---- You, at the cart -----------------------------------------------------------------

void CityServices::vendorPlayer(const CityInput& in)
{
    if (!m_prompt.empty() || !in.onFoot)
        return;
    const Crew* best = nullptr;
    float bestD = kPlayerReach;
    for (const auto& c : m_crews) {
        if (c->kind != CrewKind::Vendor || !c->selling)
            continue;
        const float d = std::min(glm::length(flat(in.player) - c->servePoint),
                                 c->vendor == VendorKind::IceCream ? 1e30f : glm::length(flat(in.player) - c->cartAt) + 0.6f);
        if (d < bestD) {
            bestD = d;
            best = c.get();
        }
    }
    if (!best)
        return;
    const auto menu = vendorMenu(best->vendor, m_world ? m_world->settings().year : 0);
    if (menu.empty())
        return;
    if (best->id != m_vendorPickCrew) {
        m_vendorPickCrew = best->id; // (a new cart: its menu from the top)
        m_vendorPick = 0;
    }
    if (in.browse)
        ++m_vendorPick;
    const VendorItem& v = menu[size_t(m_vendorPick) % menu.size()];
    std::string name = vendorName(best->vendor);
    name[0] = char(std::toupper(static_cast<unsigned char>(name[0])));
    const std::string more = menu.size() > 1 ? "   N: something else" : "";
    if (in.cash < v.price) {
        m_prompt = name + ": " + v.label + " $" + std::to_string(v.price) + " (not enough cash)" + more;
        return;
    }
    m_prompt = "E: buy " + std::string(v.label) + " ($" + std::to_string(v.price) + ")" + more;
    if (!in.interact)
        return;
    CityEvent e;
    e.kind = CityEvent::Kind::Bought;
    e.amount = v.price;
    e.item = v.item;
    e.position = in.player;
    e.text = std::string("Bought ") + v.label + " from the " + vendorName(best->vendor);
    m_events.push_back(e);
    ++m_playerPurchases;
    m_prompt.clear();
}

} // namespace sandbox::city
