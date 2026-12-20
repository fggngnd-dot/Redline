#include "crowds/Nightlife.h"

#include "Pedestrians.h"
#include "Random.h"
#include "Streets.h"
#include "World.h"
#include "life/Life.h"
#include "map/MapPlaces.h"
#include "places/PlaceDesign.h"
#include "motion/Activities.h"
#include "motion/Motion.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <glm/geometric.hpp>

namespace sandbox::crowds {

namespace {

using Kind = NightVenue::Kind;
using motion::Activity;

// Door people's pointKey: 0x6 in the top nibble, the venue, then the slot.
constexpr uint32_t kDoorKey = 0x60000000u;
constexpr uint32_t kKeyMask = 0xF0000000u;
uint32_t doorKey(size_t venue, uint32_t slot) { return kDoorKey | (uint32_t(venue & 0xFFFu) << 12) | (slot & 0xFFFu); }

// Illinois' Smoke Free Act: no smoking within 15 feet of an entrance.
constexpr float kSmokeDistance = 4.6f;

float yawOf(glm::vec2 d) { return std::atan2(d.x, d.y); }
glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }

uint32_t mix(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}
float unit(uint32_t x) { return float(mix(x) & 0xFFFFFFu) / float(0x1000000); }

bool contains(const std::string& s, const char* what)
{
    std::string a = s;
    for (char& c : a)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return a.find(what) != std::string::npos;
}

// Which map places are night venues, and what kind.
bool venueKind(const map::MapPlace& p, Kind& kind, bool& sports, bool& outdoor)
{
    const std::string& t = p.type;
    sports = outdoor = false;
    if (t == "Nightclub") {
        kind = Kind::Club;
        return true;
    }
    if (t == "Cocktail bar" || t == "Rooftop bar" || t == "Hotel bar" || contains(p.name, "lounge")) {
        kind = Kind::Lounge;
        return true;
    }
    if (t == "Bar" || t == "Sports bar") {
        kind = contains(p.note, "dive") ? Kind::Dive : Kind::Bar;
        sports = t == "Sports bar";
        return true;
    }
    if (t == "Tavern" || t == "Pub" || t == "Saloon" || t == "Brewpub" || t == "Beer hall" || t == "Lodge" ||
        t == "Pizza pub") {
        kind = Kind::Tavern;
        return true;
    }
    if (t == "Beer garden") {
        kind = Kind::Tavern;
        outdoor = true;
        return true;
    }
    return false;
}

// The bars of a bar strip (the map has one entry for the whole run of them): our own names.
const char* const kStripNames[] = {"The Wobbly Stool", "Last Call Larry's", "Neon Regret", "The Tipsy Turnstile",
                                   "Shotgun Wedding Saloon", "Barstool Prophets"};

// How full a kind of place is at an hour of its night (0..1 before the night's other factors).
// Hours past midnight run on past 24.
float hourCurve(Kind k, float h, bool sports)
{
    auto ramp = [](float x, float a, float b) { return std::clamp((x - a) / (b - a), 0.0f, 1.0f); };
    switch (k) {
    case Kind::Club:
        // Dead at ten, filling after eleven, peak between one and half past two, thinning to close.
        return 0.12f + 0.88f * ramp(h, 22.5f, 25.0f) - 0.7f * ramp(h, 26.6f, 28.5f);
    case Kind::Lounge:
        // After work, dinner drinks, a late crowd.
        return 0.1f + 0.35f * ramp(h, 17.0f, 18.5f) + 0.45f * ramp(h, 20.5f, 23.0f) - 0.5f * ramp(h, 25.0f, 26.5f);
    case Kind::Tavern:
    case Kind::Dive: {
        // The regulars all day, a lunch, after work, the evening, the late ones.
        float c = 0.12f + 0.1f * std::exp(-0.5f * (h - 12.8f) * (h - 12.8f)) + 0.28f * ramp(h, 16.5f, 18.0f) +
                  0.35f * ramp(h, 20.0f, 22.5f) - 0.4f * ramp(h, 25.0f, 26.6f);
        return c;
    }
    case Kind::Bar:
    default: {
        float c = 0.08f + 0.3f * ramp(h, 17.0f, 18.5f) + 0.5f * ramp(h, 21.0f, 23.5f) - 0.55f * ramp(h, 25.3f, 26.8f);
        if (sports)
            c += 0.12f * std::exp(-0.5f * (h - 19.5f) * (h - 19.5f) / 4.0f); // the night game on the TVs
        return c;
    }
    }
}

// The night of the week (the evening's weekday, 0 Monday).
float nightCurve(Kind k, int weekday)
{
    static const float bars[7] = {0.45f, 0.5f, 0.62f, 0.78f, 1.0f, 1.0f, 0.55f};
    static const float clubs[7] = {0.0f, 0.0f, 0.0f, 0.6f, 0.95f, 1.0f, 0.42f};
    return k == Kind::Club ? clubs[weekday % 7] : bars[weekday % 7];
}

} // namespace

const char* nightKindName(NightVenue::Kind k)
{
    switch (k) {
    case Kind::Club: return "club";
    case Kind::Bar: return "bar";
    case Kind::Lounge: return "lounge";
    case Kind::Tavern: return "tavern";
    case Kind::Dive: return "dive";
    }
    return "bar";
}

Nightlife::Nightlife(const World& world, life::LifeSystem* life) : m_world(world), m_life(life) { build(); }

float Nightlife::rand01()
{
    m_seed = mix(m_seed + 0x9E3779B9u);
    return float(m_seed & 0xFFFFFFu) / float(0x1000000);
}

void Nightlife::build()
{
    const map::MapPlaces places(m_world);
    for (const map::MapPlace& p : places.all()) {
        Kind kind;
        bool sports, outdoor;
        if (!venueKind(p, kind, sports, outdoor) && p.type != "Bar strip")
            continue;
        if (p.type == "Bar strip") {
            // A run of bars down one side of the block: four of them, a lot apart.
            for (int i = 0; i < 4; ++i) {
                NightVenue v;
                v.kind = i == 2 ? Kind::Dive : Kind::Bar;
                v.name = kStripNames[(mix(uint32_t(std::hash<std::string>{}(p.name))) + uint32_t(i)) % 6u];
                v.type = i == 2 ? "Dive bar" : "Bar";
                v.lateLicence = i == 0;
                place(v, p.position, (float(i) - 1.5f) * 13.0f);
                m_venues.push_back(v);
            }
            continue;
        }
        NightVenue v;
        v.kind = kind;
        v.name = p.name;
        v.type = p.type;
        v.sports = sports;
        v.outdoor = outdoor;
        v.lateLicence = kind == Kind::Club || (kind == Kind::Dive && unit(uint32_t(std::hash<std::string>{}(p.name))) < 0.5f);
        place(v, p.position, 0.0f);
        m_venues.push_back(v);
    }
    // Two map points on the same lot: the second one a couple of shopfronts along.
    for (size_t i = 0; i < m_venues.size(); ++i)
        for (size_t j = 0; j < i; ++j)
            if (glm::length(flat(m_venues[i].door) - flat(m_venues[j].door)) < 9.0f && m_venues[i].place == PlaceId::None) {
                const glm::vec2 a = flat(m_venues[i].door) + m_venues[i].along * 14.0f;
                m_venues[i].door = {a.x, m_venues[i].door.y, a.y};
                j = size_t(-1); // (and check again from the start)
            }
    for (size_t i = 0; i < m_venues.size(); ++i) {
        NightVenue& v = m_venues[i];
        v.id = uint32_t(i + 1);
        const uint32_t h = mix(uint32_t(std::hash<std::string>{}(v.name)));
        switch (v.kind) {
        case Kind::Club: v.capacity = 380 + int(h % 500u); v.halfSize = {14.0f, 18.0f}; break;
        case Kind::Lounge: v.capacity = 70 + int(h % 80u); v.halfSize = {6.0f, 10.0f}; break;
        case Kind::Tavern: v.capacity = 60 + int(h % 90u); v.halfSize = {5.0f, 10.0f}; break;
        case Kind::Dive: v.capacity = 35 + int(h % 40u); v.halfSize = {4.0f, 9.0f}; break;
        default: v.capacity = 90 + int(h % 110u); v.halfSize = {6.0f, 11.0f}; break;
        }
        if (v.outdoor)
            v.capacity = 400;
        v.floor = v.door - glm::vec3(v.out.x, 0.0f, v.out.y) * (v.halfSize.y + 0.5f);
    }
    m_doors.assign(m_venues.size(), DoorLife{});
    std::printf("[redline] Nightlife: %zu bars, taverns, lounges and clubs\n", m_venues.size());
}

void Nightlife::place(NightVenue& v, glm::vec2 where, float shift)
{
    // The door: on the building line of the lot nearest the map's point, on its street side.
    int bx = m_world.blockX(where.x), bz = m_world.blockZ(where.y);
    if (m_world.blockKind(bx, bz) != BlockKind::Urban) {
        // The map's point is a rough one (on the street, in the park across the road): the nearest
        // block of buildings within a few blocks, and the nearest spot of it.
        float best = 1e30f;
        int nbx = bx, nbz = bz;
        for (int dz = -3; dz <= 3; ++dz)
            for (int dx = -3; dx <= 3; ++dx) {
                if (m_world.blockKind(bx + dx, bz + dz) != BlockKind::Urban)
                    continue;
                const glm::vec2 lo = m_world.blockMin(bx + dx, bz + dz);
                const glm::vec2 hi = lo + glm::vec2(m_world.settings().blockSize);
                const glm::vec2 q = glm::clamp(where, lo, hi);
                const float d = glm::length(q - where);
                if (d < best) {
                    best = d;
                    nbx = bx + dx;
                    nbz = bz + dz;
                }
            }
        if (best < 1e29f) {
            const glm::vec2 lo = m_world.blockMin(nbx, nbz);
            where = glm::clamp(where, lo + 8.0f, lo + glm::vec2(m_world.settings().blockSize) - 8.0f);
            bx = nbx;
            bz = nbz;
        }
    }
    v.bx = bx;
    v.bz = bz;
    // A hand-built place of the same name: its own front door, exactly.
    for (int i = 0; i < int(PlaceId::Count) && shift == 0.0f; ++i) {
        const PlaceSite& site = m_world.placeSite(PlaceId(i));
        if (!site.valid() || v.name != placeInfo(PlaceId(i)).name)
            continue;
        static const glm::vec2 outs[4] = {{0.0f, -1.0f}, {0.0f, 1.0f}, {-1.0f, 0.0f}, {1.0f, 0.0f}};
        const ClubLayout club = clubLayout(m_world, site);
        v.place = PlaceId(i);
        v.bx = site.bx;
        v.bz = site.bz;
        v.out = club.valid ? glm::vec2(club.out.x, club.out.z) : outs[site.facing & 3];
        v.along = {v.out.y, -v.out.x};
        v.street = streets::hasSidewalk(m_world, site.bx, site.bz);
        if (club.valid) {
            v.door = club.door + club.out * 0.05f;
        } else {
            const glm::vec2 c((site.x0 + site.x1) * 0.5f, (site.z0 + site.z1) * 0.5f);
            const glm::vec2 half(std::abs(site.x1 - site.x0) * 0.5f, std::abs(site.z1 - site.z0) * 0.5f);
            const glm::vec2 d = c + v.out * (std::abs(v.out.x) > 0.5f ? half.x : half.y);
            v.door = {d.x, m_world.groundHeight(d) + (v.street ? m_world.settings().kerbHeight : 0.0f), d.y};
        }
        v.yaw = yawOf(v.out);
        return;
    }
    const BlockPlan b = m_world.planBlock(bx, bz);
    glm::vec2 door = where, out{0.0f, -1.0f};
    float best = 1e30f;
    for (const Lot& lot : b.lots) {
        if (lot.utility || lot.house || lot.shop != ShopKind::None || lot.place != PlaceId::None)
            continue; // (someone else's shop or a hand-built place)
        const glm::vec2 c((lot.x0 + lot.x1) * 0.5f, (lot.z0 + lot.z1) * 0.5f);
        const float d = glm::length(c - where);
        if (d >= best)
            continue;
        // Its street side: the side nearest the block's edge.
        const float sides[4] = {lot.z0 - b.z0, b.z1 - lot.z1, lot.x0 - b.x0, b.x1 - lot.x1};
        const int f = int(std::min_element(sides, sides + 4) - sides);
        best = d;
        switch (f) {
        case 0: door = {c.x, lot.z0}; out = {0.0f, -1.0f}; break;
        case 1: door = {c.x, lot.z1}; out = {0.0f, 1.0f}; break;
        case 2: door = {lot.x0, c.y}; out = {-1.0f, 0.0f}; break;
        default: door = {lot.x1, c.y}; out = {1.0f, 0.0f}; break;
        }
    }
    v.out = out;
    v.along = {out.y, -out.x};
    door += v.along * shift;
    // Onto the building line (the back of the sidewalk), whatever the lot's setback.
    v.street = streets::hasSidewalk(m_world, bx, bz);
    if (v.street) {
        const float sw = m_world.settings().sidewalkWidth;
        if (std::abs(out.y) > 0.5f) {
            const float kerb = out.y < 0.0f ? b.z0 : b.z1;
            door.y = kerb + (out.y < 0.0f ? sw : -sw) - out.y * 0.05f;
        } else {
            const float kerb = out.x < 0.0f ? b.x0 : b.x1;
            door.x = kerb + (out.x < 0.0f ? sw : -sw) - out.x * 0.05f;
        }
    }
    v.door = {door.x, m_world.groundHeight(door) + (v.street ? m_world.settings().kerbHeight : 0.0f), door.y};
    v.yaw = yawOf(out);
}

void Nightlife::hoursFor(const NightVenue& v, int day, float& opens, float& closes) const
{
    const int wd = ((day % 7) + 7) % 7;
    const bool saturday = wd == 5;
    // Chicago: a tavern licence until 2 AM, 3 AM Saturday night; a late-hour licence 4 AM, 5 AM Saturday.
    const float close = v.lateLicence ? (saturday ? 29.0f : 28.0f) : (saturday ? 27.0f : 26.0f);
    switch (v.kind) {
    case Kind::Club:
        opens = 22.0f;
        closes = nightCurve(Kind::Club, wd) > 0.0f ? close : opens; // Monday to Wednesday: dark
        break;
    case Kind::Lounge:
        opens = v.type == "Hotel bar" ? 11.0f : 17.0f;
        closes = v.type == "Hotel bar" ? 25.0f : close;
        break;
    case Kind::Dive:
        opens = 7.0f; // the eye-openers
        closes = close;
        break;
    case Kind::Tavern:
        opens = wd == 6 ? 11.0f : (v.type == "Brewpub" || v.type == "Beer hall" || v.type == "Lodge" ? 11.5f : 10.0f);
        closes = v.type == "Lodge" ? 23.0f : (v.type == "Brewpub" || v.type == "Beer hall") ? 24.0f : close;
        if (v.outdoor) {
            opens = 11.0f;
            closes = 23.0f;
            float doy = 172.0f;
            if (m_life)
                doy = m_life->context(day).dayOfYear;
            if (doy < 120.0f || doy > 288.0f) // May 1 to mid-October
                closes = opens;
        }
        break;
    case Kind::Bar:
    default:
        opens = v.sports ? 10.0f : 16.0f; // (the sports bars open early for day games)
        closes = close;
        break;
    }
}

float Nightlife::crowdAt(const NightVenue& v, int day, float hour) const
{
    // Tonight's, or last night's still going (past midnight).
    for (int back = 0; back <= 1; ++back) {
        const int d = day - back;
        float opens, closes;
        hoursFor(v, d, opens, closes);
        const float h = hour + 24.0f * float(back);
        if (closes <= opens || h < opens || h >= closes)
            continue;
        const int wd = ((d % 7) + 7) % 7;
        float c = hourCurve(v.kind, h, v.sports) * nightCurve(v.kind, wd);
        // Last call: the final half hour empties out.
        c *= std::clamp((closes - h) / 0.5f, 0.35f, 1.0f);
        if (m_life) {
            const life::DayContext ctx = m_life->context(d);
            const bool club = v.kind == Kind::Club;
            if (ctx.wet)
                c *= club ? 0.88f : (v.outdoor ? 0.1f : 0.75f);
            if (ctx.tempC < 0.0f)
                c *= club ? 0.94f : 0.8f;
            else if (ctx.tempC > 24.0f)
                c *= v.outdoor ? 1.25f : 1.08f;
            if (v.outdoor && ctx.tempC < 15.0f)
                c *= 0.3f;
            // Game day: the bars round the ballpark before first pitch and after the last out.
            if (ctx.gameStart >= 0.0f && (v.sports || v.kind == Kind::Tavern || v.kind == Kind::Bar)) {
                const float near = std::abs(float(v.bx) - float(ctx.gameBx)) + std::abs(float(v.bz) - float(ctx.gameBz));
                if (near <= 12.0f) {
                    const float before = std::exp(-0.5f * std::pow((h - (ctx.gameStart - 1.2f)) / 0.9f, 2.0f));
                    const float after = std::exp(-0.5f * std::pow((h - (ctx.gameEnd + 0.8f)) / 0.9f, 2.0f));
                    c += (v.sports ? 0.85f : 0.5f) * std::max(before, after) * (1.0f - near / 14.0f);
                }
            }
        }
        // Each night its own: a birthday party, a band, a quiet one.
        c *= 0.88f + 0.24f * unit(v.id * 7919u + uint32_t(d) * 104729u);
        return std::clamp(c, 0.0f, 1.0f);
    }
    return 0.0f;
}

void Nightlife::update(double clockHours)
{
    m_clock = clockHours;
    const int day = int(std::floor(clockHours / 24.0));
    const float hour = float(clockHours - double(day) * 24.0);
    m_stats.open = 0;
    for (NightVenue& v : m_venues) {
        v.crowd = forceCrowd >= 0.0f ? forceCrowd : crowdAt(v, day, hour);
        // Its hours tonight (or last night's, past midnight).
        float o, c;
        hoursFor(v, day, o, c);
        if (hour < 12.0f) {
            float o2, c2;
            hoursFor(v, day - 1, o2, c2);
            if (c2 > o2 && hour + 24.0f < c2) {
                o = o2;
                c = c2;
            }
        }
        v.opens = o;
        v.closes = c;
        v.open = forceCrowd >= 0.0f || v.crowd > 0.0f;
        m_stats.open += v.open ? 1 : 0;
    }
}

void Nightlife::venuesNear(const glm::vec3& at, float radius, std::vector<const NightVenue*>& out) const
{
    for (const NightVenue& v : m_venues) {
        const glm::vec3 d = v.door - at;
        if (d.x * d.x + d.z * d.z <= radius * radius)
            out.push_back(&v);
    }
}

const NightVenue* Nightlife::nearest(const glm::vec3& at, float radius) const
{
    const NightVenue* best = nullptr;
    float bd = radius;
    for (const NightVenue& v : m_venues) {
        const float d = glm::length(flat(v.door) - flat(at));
        if (d < bd) {
            bd = d;
            best = &v;
        }
    }
    return best;
}

// ---- The street outside ----------------------------------------------------------------

Pedestrian* Nightlife::spawnPatron(const World& world, PedestrianSystem& people, glm::vec2 at, float yaw, uint64_t seed,
                                   bool staff)
{
    if (staff) {
        // The doorman: a big look of the street's, stationed at the door.
        const uint32_t id = people.spawnStaff({at.x, people.groundHeight(world, at), at.y}, yaw, int(seed % 6u) * 2);
        return people.find(id);
    }
    int look = -1;
    uint32_t resident = 0;
    if (m_life) {
        // A resident over 21 who isn't already out on the street here.
        std::vector<life::ResidentId> active;
        for (const auto& o : people.people())
            if (o->resident)
                active.push_back(o->resident);
        for (int tries = 0; tries < 4; ++tries) {
            life::Walker w;
            if (!m_life->pickWalker(at, seed + uint64_t(tries) * 7919u, active, w))
                break;
            if (w.who.age >= 21) {
                look = w.who.look;
                resident = w.who.id;
                break;
            }
        }
    }
    Pedestrian& p = people.spawnAt(world, at, yaw, look, seed);
    p.resident = resident;
    return &p;
}

void Nightlife::sendTo(Pedestrian& p, uint32_t key, glm::vec2 at, float yaw, int act, float stay)
{
    p.state = Pedestrian::State::Walking;
    p.stateTime = 0.0f;
    p.toPoint = true;
    p.pointKey = key;
    p.pointAt = at;
    p.pointYaw = yaw;
    p.pointSeat = -1.0f;
    p.pointStay = stay;
    p.pointAct = Activity(act);
}

void Nightlife::releaseAll(PedestrianSystem& people, DoorLife& d, bool remove)
{
    auto drop = [&](std::vector<uint32_t>& ids) {
        for (uint32_t id : ids)
            if (Pedestrian* p = people.find(id)) {
                if (remove && !p->keep) {
                    people.remove(id);
                    continue;
                }
                if ((p->pointKey & kKeyMask) == kDoorKey) {
                    p->pointKey = 0;
                    p->toPoint = false;
                    if (p->state == Pedestrian::State::Idle)
                        p->activityFor = 0.01f;
                }
            }
        ids.clear();
    };
    drop(d.smokers);
    drop(d.talkers);
    drop(d.line);
    for (uint32_t id : d.staff)
        people.removeStaff(id);
    d.staff.clear();
    d.active = false;
}

void Nightlife::clearStreet(PedestrianSystem& people)
{
    for (DoorLife& d : m_doors)
        if (d.active)
            releaseAll(people, d, true);
}

void Nightlife::stepStreet(const World& world, PedestrianSystem& people, const glm::vec3& viewer, float dt)
{
    m_time += dt;
    // The closest open venues with a sidewalk, up to maxActive.
    std::vector<std::pair<float, size_t>> near;
    for (size_t i = 0; i < m_venues.size(); ++i) {
        const NightVenue& v = m_venues[i];
        const float d = glm::length(flat(v.door) - flat(viewer));
        if (enabled && v.street && d < streetRange && (v.open || m_doors[i].spill > 0.5f))
            near.emplace_back(d, i);
    }
    std::sort(near.begin(), near.end());
    if (int(near.size()) > maxActive)
        near.resize(size_t(maxActive));
    std::vector<bool> keepOn(m_venues.size(), false);
    for (const auto& n : near)
        keepOn[n.second] = true;
    m_stats.active = 0;
    m_stats.outside = 0;
    for (size_t i = 0; i < m_venues.size(); ++i) {
        DoorLife& d = m_doors[i];
        // Closing: whoever's still in comes out onto the sidewalk.
        const NightVenue& v = m_venues[i];
        if (v.open)
            d.wasOpenAt = m_time;
        if (!v.open && d.wasOpenAt >= 0.0f && m_time - d.wasOpenAt < 2.0f && d.spill <= 0.0f && keepOn[i] == false &&
            v.street && glm::length(flat(v.door) - flat(viewer)) < streetRange)
            keepOn[i] = true;
        if (!keepOn[i]) {
            if (d.active)
                releaseAll(people, d, glm::length(flat(v.door) - flat(viewer)) > streetRange);
            continue;
        }
        if (!d.active)
            d.fresh = true;
        if (!d.active)
            std::printf("[redline] Nightlife: outside %s (%s), %.0f%% full, open %.1f-%.1f h, now %.2f h day %d\n", v.name.c_str(),
                        nightKindName(v.kind), double(v.crowd * 100.0f), double(v.opens), double(v.closes),
                        std::fmod(m_clock, 24.0), int(std::floor(m_clock / 24.0)));
        d.active = true;
        ++m_stats.active;
        stepDoor(world, people, i, dt);
        m_stats.outside += int(d.smokers.size() + d.talkers.size() + d.line.size() + d.staff.size());
    }
}

void Nightlife::stepDoor(const World& world, PedestrianSystem& people, size_t index, float dt)
{
    NightVenue& v = m_venues[index];
    DoorLife& d = m_doors[index];
    const glm::vec2 door = flat(v.door), out = v.out, along = v.along;
    const float hour = float(std::fmod(m_clock, 24.0));
    const int day = int(std::floor(m_clock / 24.0));
    const int night = ((hour < 12.0f ? day - 1 : day) % 7 + 7) % 7;
    const bool late = hour >= 21.0f || hour < 6.0f;
    const bool weekend = night == 4 || night == 5;
    const bool club = v.kind == Kind::Club;

    // Keep the lists honest: gone, scared off, or wandered away from their spot.
    auto prune = [&](std::vector<uint32_t>& ids) {
        for (size_t k = 0; k < ids.size();) {
            Pedestrian* p = people.find(ids[k]);
            bool ok = p && (p->pointKey & kKeyMask) == kDoorKey && p->fear < 0.3f &&
                      (p->state == Pedestrian::State::Walking || p->state == Pedestrian::State::Idle);
            if (p && p->fear >= 0.3f)
                d.scaredUntil = m_time + 120.0f; // trouble at the door: nobody hangs about for a while
            if (!ok) {
                if (p && (p->pointKey & kKeyMask) == kDoorKey)
                    p->pointKey = 0;
                ids.erase(ids.begin() + std::ptrdiff_t(k));
                continue;
            }
            ++k;
        }
    };
    prune(d.smokers);
    prune(d.talkers);
    prune(d.line);
    for (size_t k = 0; k < d.staff.size();) {
        Pedestrian* p = people.find(d.staff[k]);
        if (!p || p->fear >= 0.3f || p->state != Pedestrian::State::Idle) {
            if (p && p->fear >= 0.3f)
                d.scaredUntil = m_time + 120.0f;
            d.staff.erase(d.staff.begin() + std::ptrdiff_t(k));
            continue;
        }
        ++k;
    }
    const bool calm = m_time >= d.scaredUntil;
    const int budget = maxPeople - m_stats.outside;
    const auto total = [&]() { return int(d.smokers.size() + d.talkers.size() + d.line.size() + d.staff.size()); };
    const uint64_t vseed = uint64_t(v.id) * 0x9E3779B97F4A7C15ull;

    // Closing time: the lights come up and everyone's out on the sidewalk.
    if (!v.open) {
        if (d.wasOpenAt >= 0.0f && d.spill <= 0.0f && m_time - d.wasOpenAt < 2.0f) {
            d.spill = std::min(16.0f, 4.0f + float(v.capacity) * 0.04f);
            d.nextLeave = m_time;
        }
        for (uint32_t id : d.staff)
            people.removeStaff(id); // (the doorman goes back in to clear up)
        d.staff.clear();
        for (uint32_t id : d.line)
            if (Pedestrian* p = people.find(id)) { // turned away: home, or the next place
                p->pointKey = 0;
                p->toPoint = false;
                p->activityFor = 0.01f;
            }
        d.line.clear();
        if (d.spill > 0.0f && m_time >= d.nextLeave && int(people.people().size()) < people.maxPeople + 16) {
            // Out in twos and threes, some steadier than others; a few hang about talking.
            const int group = 1 + int(rand01() * 3.0f);
            for (int g = 0; g < group && d.spill > 0.0f; ++g) {
                const glm::vec2 at = door + out * (0.6f + 0.4f * float(g)) + along * (rand01() - 0.5f) * 1.4f;
                Pedestrian* p = spawnPatron(world, people, at, yawOf(out), vseed ^ uint64_t(m_time * 1000.0f) ^ uint64_t(g), false);
                if (!p)
                    break;
                d.spill -= 1.0f;
                ++m_stats.spilled;
                if (rand01() < 0.45f) {
                    p->style = motion::Gait::Drunk;
                    ++m_stats.drunk;
                }
                if (g > 0 && rand01() < 0.35f && d.talkers.size() < 6) {
                    const glm::vec2 spot = door + out * 2.0f + along * (3.0f + float(d.talkers.size()) * 0.8f);
                    sendTo(*p, doorKey(index, 0x400u + uint32_t(d.talkers.size())), spot, yawOf(-along), int(Activity::Talk),
                           60.0f + 120.0f * rand01());
                    d.talkers.push_back(p->id);
                } else {
                    p->state = Pedestrian::State::Walking;
                }
            }
            d.nextLeave = m_time + 4.0f + 8.0f * rand01();
        }
        return;
    }

    // The doorman: clubs always, the busier bars on weekend nights (checking IDs).
    const int wantStaff = !calm ? 0
                          : club ? (v.crowd > 0.7f ? 2 : 1)
                          : (late && weekend && v.crowd > 0.45f && v.kind != Kind::Dive && v.kind != Kind::Tavern) ? 1
                                                                                                                 : 0;
    while (int(d.staff.size()) < wantStaff && budget > 0) {
        const float side = d.staff.empty() ? 1.0f : -1.0f;
        const glm::vec2 at = door + out * 0.7f + along * (1.0f * side);
        Pedestrian* p = spawnPatron(world, people, at, yawOf(out), vseed ^ (0xB0u + d.staff.size()), true);
        if (!p)
            break;
        p->activity = Activity::Wait;
        p->activityFor = 1e6f;
        d.staff.push_back(p->id);
    }

    // Smokers, 15 feet from the door, along the wall.
    const float smokeRate = v.kind == Kind::Dive ? 0.07f : (club ? 0.012f : 0.035f);
    const int wantSmokers = calm ? std::min(v.kind == Kind::Dive ? 5 : 4, int(v.crowd * float(v.capacity) * smokeRate * (late ? 1.0f : 0.5f))) : 0;
    // (Arriving round the corner, everyone's already there: the first step fills each spot in place.)
    const bool prefill = d.fresh;
    d.fresh = false;
    for (int rep = 0; rep < (prefill ? 8 : 1); ++rep) {
        if (!(int(d.smokers.size()) < wantSmokers && budget > 0 && (prefill || m_time >= d.nextArrive)))
            break;
        const size_t k = d.smokers.size();
        const float side = (club ? -1.0f : 1.0f);
        const glm::vec2 spot = door + along * side * (kSmokeDistance + 0.7f * float(k)) + out * (0.35f + 0.25f * float(k % 2));
        const glm::vec2 from = prefill ? spot : door + out * 0.6f;
        Pedestrian* p = spawnPatron(world, people, from, yawOf(out), vseed ^ uint64_t(m_time * 977.0f) ^ k, false);
        if (p) {
            const float face = yawOf(out * 0.8f + along * side * (k % 2 ? -0.4f : 0.3f));
            sendTo(*p, doorKey(index, 0x100u + uint32_t(k)), spot, face, int(Activity::Smoke), 150.0f + 200.0f * rand01());
            d.smokers.push_back(p->id);
        }
        d.nextArrive = m_time + 2.0f + 3.0f * rand01();
    }

    // Friends talking on the sidewalk (a group of two or three, facing in).
    const int wantTalkers = calm && v.crowd > 0.35f && !club ? (v.crowd > 0.7f && late ? 3 : 2) : 0;
    if (int(d.talkers.size()) < wantTalkers && budget > 1 && (prefill || m_time >= d.nextArrive)) {
        const glm::vec2 centre = door + out * 2.1f - along * (club ? 7.0f : 3.2f);
        const int n = wantTalkers;
        for (int k = int(d.talkers.size()); k < n; ++k) {
            const float a = 6.2832f * float(k) / float(n) + 0.4f;
            const glm::vec2 spot = centre + glm::vec2(std::sin(a), std::cos(a)) * 0.55f;
            Pedestrian* p = spawnPatron(world, people, prefill ? spot : door + out * 0.6f, yawOf(out),
                                        vseed ^ uint64_t(m_time * 631.0f) ^ uint64_t(k), false);
            if (!p)
                break;
            const Activity act = k == 0 ? Activity::Talk : (rand01() < 0.5f ? Activity::Listen : Activity::Laugh);
            sendTo(*p, doorKey(index, 0x200u + uint32_t(k)), spot, yawOf(centre - spot), int(act), 90.0f + 150.0f * rand01());
            d.talkers.push_back(p->id);
        }
        d.nextArrive = m_time + 3.0f;
    }

    // The club line: down the wall from the door, as long as the night is busy.
    if (club && calm) {
        const bool lineHours = hour >= 22.5f || hour < 2.5f;
        const int wantLine = lineHours ? std::min(22, int(std::pow(v.crowd, 1.5f) * 24.0f)) : 0;
        auto spotFor = [&](size_t k) { return door + along * (2.2f + 0.78f * float(k)) + out * 0.45f; };
        for (int rep = 0; rep < (prefill ? 30 : 1); ++rep) {
            if (!(int(d.line.size()) < wantLine && total() < budget && (prefill || m_time >= d.nextArrive)))
                break;
            // Joining the back of the line, walking up the sidewalk.
            const size_t k = d.line.size();
            const glm::vec2 from = prefill ? spotFor(k) : spotFor(k) + along * 9.0f + out * 1.4f;
            Pedestrian* p = spawnPatron(world, people, from, yawOf(-along), vseed ^ uint64_t(m_time * 313.0f) ^ k, false);
            if (p) {
                sendTo(*p, doorKey(index, 0x300u + uint32_t(k)), spotFor(k), yawOf(-along),
                       int(rand01() < 0.45f ? Activity::PhoneText : Activity::Wait), 1e5f);
                d.line.push_back(p->id);
            }
            d.nextArrive = m_time + 1.5f + 2.5f * rand01();
        }
        // The bouncer lets one in every so often; the rest shuffle up.
        if (!d.line.empty() && !d.staff.empty() && m_time >= d.nextAdmit) {
            if (Pedestrian* p = people.find(d.line.front()); p && !p->toPoint) {
                p->pointKey = 0;
                p->toPoint = false;
                p->activity = Activity::None;
                p->activityFor = 0.0f;
                p->state = Pedestrian::State::Walking;
                p->hasDest = true;
                p->goingIn = true;
                p->dest = door - out * 0.3f;
                d.line.erase(d.line.begin());
                ++m_stats.admitted;
                for (size_t k = 0; k < d.line.size(); ++k)
                    if (Pedestrian* q = people.find(d.line[k])) {
                        q->pointKey = doorKey(index, 0x300u + uint32_t(k));
                        q->toPoint = true;
                        q->state = Pedestrian::State::Walking;
                        q->pointAt = spotFor(k);
                    }
            }
            d.nextAdmit = m_time + 6.0f + 14.0f * rand01() * (1.2f - v.crowd);
        }
    }

    // Comings and goings: someone walking by turns in; someone comes out and heads off.
    if (calm && m_time >= d.nextLeave && int(people.people().size()) < people.maxPeople + 8) {
        const float perMinute = v.crowd * float(v.capacity) * (club ? 0.02f : 0.035f);
        if (perMinute > 0.05f) {
            const glm::vec2 at = door + out * 0.7f;
            Pedestrian* p = spawnPatron(world, people, at, yawOf(out), vseed ^ uint64_t(m_time * 211.0f), false);
            if (p) {
                p->state = Pedestrian::State::Walking;
                const bool drunk = late && (hour >= 23.0f || hour < 6.0f) && rand01() < 0.2f + 0.3f * v.crowd;
                if (drunk) {
                    p->style = motion::Gait::Drunk;
                    ++m_stats.drunk;
                }
                ++m_stats.left;
            }
            d.nextLeave = m_time + std::max(6.0f, 60.0f / perMinute) * (0.6f + 0.8f * rand01());
        } else {
            d.nextLeave = m_time + 30.0f;
        }
    }
    if (calm && !club && v.crowd > 0.15f) {
        // A passer-by close to the door, walking this way, goes in (an adult, not on an errand).
        for (auto& pp : people.people()) {
            Pedestrian& p = *pp;
            if (p.state != Pedestrian::State::Walking || p.toPoint || p.pointKey || p.hasDest || p.follow || p.dog ||
                p.jogger || p.keep || p.stationed || p.role != Pedestrian::Role::Civilian || p.fear > 0.1f)
                continue;
            const glm::vec2 pos = flat(p.position);
            const float dist = glm::length(pos - door);
            if (dist > 7.0f || dist < 1.0f)
                continue;
            // Each person decides once per venue.
            const uint32_t h = mix(uint32_t(p.id) * 2654435761u ^ v.id);
            if (unit(h) > v.crowd * 0.35f)
                continue;
            p.hasDest = true;
            p.goingIn = true;
            p.dest = door - out * 0.3f;
            ++m_stats.arrived;
            break;
        }
    }
}

} // namespace sandbox::crowds
