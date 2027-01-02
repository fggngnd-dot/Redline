// Boats through the year (water/BoatSeasons.h): the berths, the winter yards, boats carried on their
// trailers, and Teo's boats hauled out of the ice. Simulation's, split out of Simulation.cpp.
#include "Simulation.h"

#include "CarModels.h"
#include "Cars.h"
#include "Random.h"
#include "map/MapPlaces.h"
#include "roads/RoadNetwork.h"
#include "water/BoatMeshes.h"
#include "weather/LakeIce.h"

#include <redline/Log.h>
#include <redline/physics/CollisionStreamer.h>
#include <redline/physics/Vehicle.h>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <unordered_map>

namespace sandbox {

using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {

// The Tollgate Slipway 24 (vvslov's city2 set): a tandem bunk trailer for 24 ft hulls. Its bunks carry a hull
// at the chines 0.80 m up and on keel rollers 0.59 m up; the bow roller on the winch post is 1.53 m ahead of
// the middle of the trailer (car frame: nose +Z, ground at 0).
constexpr const char* kTrailerSlug = "tollgate-slipway-24";
constexpr float kKeelRoller = 0.59f;
constexpr float kBowRollerZ = 1.528f;
constexpr float kStemPastRoller = 0.25f; // the stem's top stands a little ahead of the roller, the bow eye under it
// The longest and widest hull a 24 ft trailer takes (a RIB's collar overhangs its bunks).
constexpr float kLongestOnTrailer = 8.7f, kWidestOnTrailer = 2.95f;
// Yards: a trailer's place in the rows (side by side with room to walk between, nose to tail with an aisle).
constexpr float kSpotWide = 3.8f, kSpotLong = 10.5f;
constexpr float kYardReach = 460.0f; // m from the harbour's shore at most
// Out of sight: further than this from the player, a boat comes and goes without anyone seeing it.
constexpr float kUnseen = 260.0f;
// Trailers stand in the world only near the player, where the collision is there to hold them up.
constexpr float kStoredIn = 150.0f, kStoredOut = 200.0f;

float dayGap(float a, float b)
{
    float d = std::fmod(std::abs(a - b), 365.0f);
    return std::min(d, 365.0f - d);
}

glm::vec2 xz(const glm::vec3& p) { return {p.x, p.z}; }

} // namespace

int Simulation::boatTrailerModel() const
{
    if (boatTrailerOverride != -2)
        return boatTrailerOverride;
    static int cached = -2;
    if (cached == -2) {
        cached = -1;
        const auto& list = carCatalogue();
        for (size_t i = 0; i < list.size(); ++i)
            if (carSlug(list[i]) == kTrailerSlug && !list[i].hidden && list[i].physics.trailer)
                cached = int(i);
        redline::log::info(cached >= 0 ? "Boat seasons: the yards use the " + list[size_t(cached)].make + " " + list[size_t(cached)].model +
                                             " trailer (" + std::to_string(cached) + ")"
                                       : std::string("Boat seasons: no boat trailer pack here; trailerable boats are laid up away"));
    }
    return cached;
}

void Simulation::layBerth(int model, const glm::vec3& at, float yaw, int group, std::vector<water::Boat*>& list)
{
    Berth b;
    b.model = model;
    b.at = at;
    b.yaw = yaw;
    b.group = group;
    b.seed = hashOf(uint64_t(int64_t(std::floor(at.x * 4.0f))), uint64_t(int64_t(std::floor(at.z * 4.0f))), uint64_t(model));
    b.calendar = water::boatCalendar(b.seed);
    b.boat = m_boats->spawnMoored(model, at, yaw);
    if (std::getenv("REDLINE_LOG_BERTHS")) // (where each boat lies, for framing pictures)
        redline::log::info("Berth: " + water::boatCatalogue()[size_t(model)].name + " at " + std::to_string(at.x) + " " + std::to_string(at.y) +
                           " " + std::to_string(at.z) + " yaw " + std::to_string(yaw));
    list.push_back(b.boat);
    m_berths.push_back(b);
}

water::Boat* Simulation::berthBoat(Berth& b, std::vector<water::Boat*>& list)
{
    b.boat = m_boats->spawnMoored(b.model, b.at, b.yaw);
    list.push_back(b.boat);
    return b.boat;
}

void Simulation::findBoatYards()
{
    m_yards.clear();
    const World& w = *m_world;
    const Island& isl = w.island();
    const int trailer = boatTrailerModel();
    // Each trailerable berth's shore: the nearest dry land to its slip. Berths whose shores lie close together
    // share one yard.
    std::vector<int> need;
    for (size_t i = 0; i < m_berths.size(); ++i) {
        Berth& b = m_berths[i];
        b.yard = -1;
        if (trailer < 0 || water::winterKind(b.model) != water::WinterKind::Trailer)
            continue;
        const water::BoatDesign& d = water::boatCatalogue()[size_t(b.model)];
        if (d.hull.length > kLongestOnTrailer || water::overallBeam(d.hull) > kWidestOnTrailer)
            continue;
        const glm::vec3 land = w.nearestDryLand(xz(b.at));
        int best = -1;
        for (size_t y = 0; y < m_yards.size(); ++y)
            if (glm::length(m_yards[y].centre - xz(land)) < 350.0f)
                best = int(y);
        if (best < 0) {
            BoatYard yard;
            yard.centre = xz(land);
            // Named for what it's by.
            const map::MapPlaces places(w);
            float nearest = 1e9f;
            for (const map::MapPlace& pl : places.all()) {
                const float dd = glm::length(pl.position - yard.centre);
                if (dd < nearest) {
                    nearest = dd;
                    yard.name = pl.name;
                }
            }
            if (b.group == 0)
                yard.name = "Navel Pier";
            yard.name += " winter yard";
            m_yards.push_back(yard);
            need.push_back(0);
            best = int(m_yards.size()) - 1;
        }
        b.yard = best;
        ++need[size_t(best)];
    }
    // Rows of trailers on open, level ground near each: parkland, the lakefront, fields (never a street, a lot
    // with a building, a landmark's ground or the airport), noses north, filled nearest first.
    std::unordered_map<int64_t, BlockKind> kinds;
    auto kindAt = [&](glm::vec2 p) {
        const int bx = w.blockX(p.x), bz = w.blockZ(p.y);
        const int64_t key = (int64_t(bx) << 32) ^ int64_t(uint32_t(bz));
        auto it = kinds.find(key);
        if (it == kinds.end())
            it = kinds.emplace(key, w.blockKind(bx, bz)).first;
        return it->second;
    };
    auto inLandmark = [&](glm::vec2 p) {
        for (const LandmarkPlacement& l : w.landmarks())
            if (p.x > l.min.x - 4.0f && p.x < l.max.x + 4.0f && p.y > l.min.y - 4.0f && p.y < l.max.y + 4.0f)
                return true;
        return false;
    };
    auto fits = [&](glm::vec2 c) {
        float lo = 1e9f, hi = -1e9f;
        for (int i = -1; i <= 1; ++i)
            for (int j = -2; j <= 2; ++j) {
                const glm::vec2 p = c + glm::vec2(float(i) * 1.7f, float(j) * 2.4f);
                const float h = isl.heightAt(p);
                if (h < kWaterLevel + 0.8f || groundKindAt(p) != 2 || w.roads().onCorridor(p, 3.0f) || World::airportAt(p, 10.0f) ||
                    inLandmark(p) || w.dugNear(p, 2.0f))
                    return false;
                const BlockKind k = kindAt(p);
                if (k != BlockKind::Park && k != BlockKind::Shore && k != BlockKind::Rural && k != BlockKind::River)
                    return false;
                lo = std::min(lo, h);
                hi = std::max(hi, h);
            }
        return hi - lo < 0.45f;
    };
    for (size_t y = 0; y < m_yards.size(); ++y) {
        BoatYard& yard = m_yards[y];
        const int want = need[y] + need[y] / 5 + 2; // room for Teo's and a few more
        struct Cell {
            glm::vec2 c;
            float d;
        };
        std::vector<Cell> cells;
        const glm::vec2 o = glm::floor(yard.centre / glm::vec2(kSpotWide, kSpotLong)) * glm::vec2(kSpotWide, kSpotLong);
        const int ni = int(kYardReach / kSpotWide), nj = int(kYardReach / kSpotLong);
        for (int i = -ni; i <= ni; ++i)
            for (int j = -nj; j <= nj; ++j) {
                const glm::vec2 c = o + glm::vec2(float(i) * kSpotWide, float(j) * kSpotLong);
                const float d = glm::length(c - yard.centre);
                if (d < kYardReach)
                    cells.push_back({c, d});
            }
        std::sort(cells.begin(), cells.end(), [](const Cell& a, const Cell& b) { return a.d < b.d; });
        for (const Cell& cell : cells) {
            if (int(yard.spots.size()) >= want)
                break;
            if (!fits(cell.c))
                continue;
            BoatYard::Spot s;
            s.at = glm::vec3(cell.c.x, isl.heightAt(cell.c), cell.c.y);
            s.yaw = 0.0f;
            yard.spots.push_back(s);
        }
        if (!yard.spots.empty())
            yard.centre = xz(yard.spots.front().at);
        redline::log::info("Boat seasons: " + yard.name + ", " + std::to_string(yard.spots.size()) + " trailer spots for " +
                           std::to_string(need[y]) + " boats, at " + std::to_string(int(yard.centre.x)) + " " + std::to_string(int(yard.centre.y)));
    }
    // A berth whose yard found no room lays its boat up away instead.
    for (Berth& b : m_berths)
        if (b.yard >= 0 && m_yards[size_t(b.yard)].spots.empty())
            b.yard = -1;
}

int Simulation::freeYardSpot(glm::vec2 near, int& spot) const
{
    int best = -1;
    float bestD = 1e30f;
    for (size_t y = 0; y < m_yards.size(); ++y) {
        const float d = glm::length(m_yards[y].centre - near);
        if (d >= bestD)
            continue;
        for (size_t s = 0; s < m_yards[y].spots.size(); ++s)
            if (m_yards[y].spots[s].taken < 0) {
                best = int(y);
                bestD = d;
                spot = int(s);
                break;
            }
    }
    return best;
}

int Simulation::storeBoat(int model, int berth, int yard, int spot)
{
    size_t i = 0;
    while (i < m_stored.size() && m_stored[i].model >= 0)
        ++i;
    if (i == m_stored.size())
        m_stored.emplace_back();
    StoredBoat& s = m_stored[i];
    s = StoredBoat{};
    s.model = model;
    s.berth = berth;
    s.yard = yard;
    s.spot = spot;
    if (yard >= 0 && spot >= 0) {
        BoatYard::Spot& sp = m_yards[size_t(yard)].spots[size_t(spot)];
        sp.taken = int(i);
        s.at = sp.at;
        s.yaw = sp.yaw;
    }
    if (berth >= 0)
        m_berths[size_t(berth)].stored = int(i);
    return int(i);
}

void Simulation::dropStored(int index)
{
    StoredBoat& s = m_stored[size_t(index)];
    if (Car* car = s.trailer ? m_cars->byId(s.trailer) : nullptr) {
        s.at = car->current.position;
        const glm::vec3 f = car->current.rotation * glm::vec3(0, 0, 1);
        s.yaw = std::atan2(f.x, f.z);
        if (m_playerCar != car)
            m_cars->remove(car);
    }
    s.trailer = 0;
    if (s.boat) {
        if (s.boat->owned)
            s.flood = m_boats->floodShare(*s.boat);
        if (m_playerBoat == s.boat)
            m_playerBoat = nullptr;
        m_boats->remove(s.boat);
        s.boat = nullptr;
    }
}

void Simulation::releaseStored(int index)
{
    dropStored(index);
    StoredBoat& s = m_stored[size_t(index)];
    if (s.yard >= 0 && s.spot >= 0)
        m_yards[size_t(s.yard)].spots[size_t(s.spot)].taken = -1;
    if (s.berth >= 0 && m_berths[size_t(s.berth)].stored == index)
        m_berths[size_t(s.berth)].stored = -1;
    s = StoredBoat{};
    s.model = -1;
}

void Simulation::haulOwnedBoat(water::Boat& b, const char* why)
{
    int spot = -1;
    const int yard = boatTrailerModel() >= 0 ? freeYardSpot(xz(b.current.position), spot) : -1;
    const int i = storeBoat(b.model, -1, yard, spot);
    StoredBoat& s = m_stored[size_t(i)];
    s.uid = b.uid;
    s.flood = m_boats->floodShare(b);
    s.home = b.home;
    s.homeYaw = b.homeYaw;
    s.haveHome = std::find(m_marina.begin(), m_marina.end(), &b) != m_marina.end() ||
                 std::find(m_harbour.begin(), m_harbour.end(), &b) != m_harbour.end();
    if (yard < 0) {
        s.at = b.home;
        s.yaw = b.homeYaw;
    }
    const std::string name = m_boats->design(b).name;
    m_marina.erase(std::remove(m_marina.begin(), m_marina.end(), &b), m_marina.end());
    m_harbour.erase(std::remove(m_harbour.begin(), m_harbour.end(), &b), m_harbour.end());
    for (Berth& berth : m_berths)
        if (berth.boat == &b)
            berth.boat = nullptr;
    if (m_deckBoatId == b.id)
        m_deckBoatId = 0;
    if (m_playerBoat == &b)
        m_playerBoat = nullptr;
    m_boats->remove(&b);
    m_messages.push_back(yard >= 0 ? std::string(why) + " The harbour hauled your " + name + " out onto a trailer: she's in the " +
                                         m_yards[size_t(yard)].name + "."
                                   : std::string(why) + " The harbour hauled your " + name + " out and laid her up for the winter.");
    redline::log::info("Boat seasons: Teo's " + name + " hauled out (" + (yard >= 0 ? m_yards[size_t(yard)].name : std::string("laid up")) + ")");
}

void Simulation::stepBoatSeasons(glm::vec3 me, bool snap)
{
    const glm::vec2 here = xz(me);
    const float day = m_weather->dayOfYear();
    m_seasonSettle = std::max(m_seasonSettle - kStep, 0.0f);
    m_seasonTimer -= kStep;
    const bool decide = snap || m_seasonTimer <= 0.0f;
    if (decide && boatSeasonsEnabled) {
        m_seasonTimer = 2.0f;
        snap = snap || m_seasonSettle > 0.0f || dayGap(day, m_seasonDay) > 2.0f;
        m_seasonDay = day;
        const int trailer = boatTrailerModel();
        int out = 0, in = 0;
        for (size_t i = 0; i < m_berths.size(); ++i) {
            Berth& b = m_berths[i];
            if (b.ownedBy)
                continue;
            if (b.boat && b.boat->owned) {
                b.ownedBy = b.boat->uid; // he took it: his from now on
                b.boat = nullptr;
                continue;
            }
            const glm::vec2 at = xz(b.at);
            const bool want = water::inSeason(b.model, b.calendar, day, m_ice->coverAt(at), m_ice->waterTemperature(at));
            const bool unseen = snap || (glm::length(at - here) > kUnseen &&
                                         (b.stored < 0 || glm::length(xz(m_stored[size_t(b.stored)].at) - here) > kUnseen));
            if (!unseen)
                continue;
            std::vector<water::Boat*>& list = b.group == 1 ? m_harbour : m_marina;
            if (want && !b.boat) {
                if (b.stored >= 0)
                    releaseStored(b.stored);
                berthBoat(b, list);
                ++in;
            } else if (!want && b.boat) {
                water::Boat* boat = b.boat;
                if (boat == m_playerBoat || boat->id == m_deckBoatId || boat->id == m_climbBoatId || boat->driven)
                    continue;
                list.erase(std::remove(list.begin(), list.end(), boat), list.end());
                m_boatTraffic.erase(std::remove_if(m_boatTraffic.begin(), m_boatTraffic.end(),
                                                   [&](const BoatTraffic& t) { return t.boat == boat; }),
                                    m_boatTraffic.end());
                m_boats->remove(boat);
                b.boat = nullptr;
                if (trailer >= 0 && b.yard >= 0 && b.stored < 0) {
                    BoatYard& yard = m_yards[size_t(b.yard)];
                    for (size_t s = 0; s < yard.spots.size(); ++s)
                        if (yard.spots[s].taken < 0) {
                            storeBoat(b.model, int(i), b.yard, int(s));
                            break;
                        }
                }
                ++out;
            }
        }
        if (in + out > 0)
            redline::log::info("Boat seasons (day " + std::to_string(int(day)) + (snap ? ", all at once" : "") + "): " + std::to_string(out) +
                               " out of the water, " + std::to_string(in) + " back in");
        // Teo's own boats left in the water: out before the ice holds them (while he's off elsewhere).
        std::vector<water::Boat*> haul;
        for (const auto& bp : m_boats->boats()) {
            water::Boat& b = *bp;
            if (!b.owned || b.carrier || b.sunk || &b == m_playerBoat || b.id == m_deckBoatId || b.id == m_climbBoatId)
                continue;
            if (water::winterKind(b.model) == water::WinterKind::YearRound)
                continue;
            const glm::vec2 at = xz(b.current.position);
            if (m_ice->coverAt(at) > 0.05f && (snap || glm::length(at - here) > 120.0f))
                haul.push_back(&b);
        }
        for (water::Boat* b : haul)
            haulOwnedBoat(*b, "The ice came in.");
        // His hauled-out boats go back in with everyone's in spring, at their own slip (the yard's crew does it).
        for (size_t i = 0; i < m_stored.size(); ++i) {
            StoredBoat& s = m_stored[i];
            if (s.model < 0 || !s.uid || !s.haveHome)
                continue;
            const glm::vec2 home = xz(s.home);
            water::BoatCalendar cal;
            cal.launch = water::kHarbourOpen;
            const bool open = water::inSeason(s.model, cal, day, m_ice->coverAt(home), m_ice->waterTemperature(home));
            if (!open || !(snap || (glm::length(home - here) > kUnseen && glm::length(xz(s.at) - here) > kUnseen)))
                continue;
            if (s.trailer) {
                Car* car = m_cars->byId(s.trailer);
                if (car && (car == m_playerCar || m_cars->coupledTo(*car)))
                    continue; // he's towing it about himself
            }
            const uint32_t uid = s.uid;
            const float flood = s.flood;
            const glm::vec3 at = s.home;
            const float yaw = s.homeYaw;
            const int model = s.model;
            releaseStored(int(i));
            water::Boat* b = m_boats->spawnMoored(model, at, yaw);
            b->owned = true;
            b->uid = uid;
            b->home = at;
            b->homeYaw = yaw;
            if (flood > 0.0f)
                b->flood = flood * std::max(b->capacity, 0.5f);
            m_marina.push_back(b);
            m_messages.push_back("The harbour put your " + m_boats->design(*b).name + " back in the water for the season.");
        }
    }
    // Frozen in with him at the helm: the harbour comes out for him (never left stuck in the ice).
    if (m_playerBoat && !m_playerBoat->carrier && boatSeasonsEnabled) {
        water::Boat& b = *m_playerBoat;
        const water::BoatDesign& d = m_boats->design(b);
        const glm::vec3 bow = b.current.position + b.current.rotation * glm::vec3(0.0f, 0.0f, d.hull.length * 0.5f);
        const bool held = std::abs(b.controls.throttle) > 0.35f && m_boats->speed(b) < 0.5f && m_ice->coverAt(xz(bow)) > 0.3f &&
                          water::winterKind(b.model) != water::WinterKind::YearRound;
        m_frozenIn = held ? m_frozenIn + kStep : std::max(m_frozenIn - kStep * 2.0f, 0.0f);
        if (m_frozenIn > 12.0f && b.owned) {
            m_frozenIn = 0.0f;
            const uint32_t uid = b.uid;
            haulOwnedBoat(b, "Frozen in.");
            // Ashore beside her, in the yard (or at the nearest dry land if she was laid up away).
            glm::vec3 to = m_world->nearestDryLand(xz(me));
            for (const StoredBoat& s : m_stored)
                if (s.model >= 0 && s.uid == uid && s.yard >= 0)
                    to = s.at + glm::vec3(std::cos(s.yaw) * 2.6f, 0.0f, -std::sin(s.yaw) * 2.6f);
            m_collision->preload(to, 60.0f);
            const redline::physics::RayHit hit = m_physics->castRay(to + glm::vec3(0, 40.0f, 0), to - glm::vec3(0, 10.0f, 0));
            spawnPlayer({to.x, (hit.hit ? hit.point.y : to.y) + 0.05f, to.z}, m_player->yaw());
        } else if (m_frozenIn > 12.0f) {
            m_frozenIn = 0.0f;
            m_messages.push_back("Frozen in: the " + d.name + " won't go anywhere until the ice goes. Climb out onto it, if it holds.");
        }
    }
    // The trailers out in the world near the player, packed away further off.
    for (size_t i = 0; i < m_stored.size(); ++i) {
        StoredBoat& s = m_stored[i];
        if (s.model < 0)
            continue;
        if (s.trailer) {
            Car* car = m_cars->byId(s.trailer);
            if (!car) {
                // The trailer's gone (blown up, tidied): the boat lies where it fell off.
                if (s.boat)
                    m_boats->carry(*s.boat, 0, glm::vec3(0.0f));
                s.boat = nullptr;
                s.trailer = 0;
                if (s.yard >= 0 && s.spot >= 0)
                    m_yards[size_t(s.yard)].spots[size_t(s.spot)].taken = -1;
                if (s.berth >= 0)
                    m_berths[size_t(s.berth)].stored = -1;
                s = StoredBoat{};
                s.model = -1;
                continue;
            }
            s.at = car->current.position;
            const glm::vec3 f = car->current.rotation * glm::vec3(0, 0, 1);
            s.yaw = std::atan2(f.x, f.z);
            // Towed off its spot: the spot's free for another.
            if (s.yard >= 0 && s.spot >= 0 && glm::length(xz(s.at - m_yards[size_t(s.yard)].spots[size_t(s.spot)].at)) > 6.0f) {
                m_yards[size_t(s.yard)].spots[size_t(s.spot)].taken = -1;
                s.spot = -1;
            }
            if (glm::length(xz(s.at) - here) > kStoredOut && car != m_playerCar && !m_cars->coupledTo(*car))
                dropStored(int(i));
            continue;
        }
        const int trailer = boatTrailerModel();
        if (trailer < 0 || (s.yard < 0 && s.spot < 0 && s.uid == 0) || glm::length(xz(s.at) - here) > kStoredIn)
            continue;
        if (s.yard < 0 && s.spot < 0 && glm::length(s.at - s.home) < 0.5f)
            continue; // laid up away: nowhere in the world to see
        if (!m_collision->isLoaded(s.at))
            continue;
        // Standing room: nothing (a tree, a bench, a wall) in the trailer's way.
        const glm::quat rot = glm::angleAxis(s.yaw, glm::vec3(0, 1, 0));
        bool clear = true;
        float ground = -1e9f;
        for (float u : {-1.2f, 0.0f, 1.2f})
            for (float v : {-4.2f, -2.0f, 0.0f, 2.0f, 3.6f}) {
                const glm::vec3 p = s.at + rot * glm::vec3(u, 0.0f, v);
                const redline::physics::RayHit hit = m_physics->castRay(p + glm::vec3(0, 6.0f, 0), p - glm::vec3(0, 3.0f, 0), false);
                if (!hit.hit || hit.point.y > s.at.y + 0.5f)
                    clear = false;
                else
                    ground = std::max(ground, hit.point.y);
            }
        if (!clear) {
            if (s.uid == 0)
                continue; // an owner's: stored somewhere else in the yard that we don't see
            // Teo's: the next free spot, or just beside.
        }
        const glm::vec3 at(s.at.x, ground > -1e8f ? ground : s.at.y, s.at.z);
        Car* car = m_cars->spawn(trailer, uint32_t(hashOf(uint64_t(i), 0x7A1E)), at + glm::vec3(0.0f, 0.02f, 0.0f), s.yaw);
        if (!car)
            continue;
        car->keep = true;
        s.trailer = car->id;
        const water::BoatDesign& d = water::boatCatalogue()[size_t(s.model)];
        const glm::vec3 on(0.0f, kKeelRoller + 0.02f, kBowRollerZ + kStemPastRoller - d.hull.length * 0.5f);
        water::Boat* b = m_boats->spawn(s.model, car->current.position + rot * on, s.yaw);
        b->moored = false;
        if (s.uid) {
            b->owned = true;
            b->uid = s.uid;
            b->home = s.home;
            b->homeYaw = s.homeYaw;
            if (s.flood > 0.0f)
                b->flood = s.flood * std::max(b->capacity, 0.5f);
        }
        m_boats->carry(*b, car->id, on);
        car->vehicle->ignoreForWheels(b->body);
        s.boat = b;
    }
    stepCarriedBoats();
}

void Simulation::stepCarriedBoats()
{
    JPH::BodyInterface& bi = m_physics->bodies();
    const glm::vec3 g = m_physics->gravity();
    m_carryPairs.clear();
    for (StoredBoat& s : m_stored) {
        if (s.model < 0 || !s.boat || !s.trailer)
            continue;
        water::Boat& b = *s.boat;
        Car* car = m_cars->byId(s.trailer);
        if (!car || !b.carrier)
            continue;
        const glm::quat rot = car->current.rotation;
        const glm::vec3 at = car->current.position + rot * b.carriedAt;
        const glm::vec3 v = car->vehicle->state().velocity;
        // Backed down into the water far enough that she floats: off the bunks (launching from a beach or ramp).
        const float draft = water::boatRestWaterline(b.model);
        if (at.y < kWaterLevel - draft * 0.85f && m_world->groundHeight(xz(at)) < kWaterLevel) {
            m_boats->carry(b, 0, glm::vec3(0.0f));
            if (b.owned)
                m_messages.push_back("She floats off the trailer.");
            s.boat = nullptr;
            const uint32_t keepTrailer = s.trailer;
            s.trailer = 0;
            // The empty trailer stays with whoever is towing it; the entry goes.
            (void)keepTrailer;
            if (s.yard >= 0 && s.spot >= 0)
                m_yards[size_t(s.yard)].spots[size_t(s.spot)].taken = -1;
            if (s.berth >= 0)
                m_berths[size_t(s.berth)].stored = -1;
            if (b.owned)
                m_marina.push_back(&b);
            s = StoredBoat{};
            s.model = -1;
            continue;
        }
        m_carryPairs.push_back({b.body.GetIndexAndSequenceNumber(), car->vehicle->body().GetIndexAndSequenceNumber()});
        if (Car* tow = m_cars->coupledTo(*car))
            m_carryPairs.push_back({b.body.GetIndexAndSequenceNumber(), tow->vehicle->body().GetIndexAndSequenceNumber()});
        bi.SetPositionAndRotation(b.body, toJolt(at), toJolt(rot), JPH::EActivation::Activate);
        bi.SetLinearAndAngularVelocity(b.body, toJolt(v), bi.GetAngularVelocity(car->vehicle->body()));
        // Her weight on the trailer's bunks (and so on its axles and the tow ball).
        const water::BoatDesign& d = m_boats->design(b);
        const glm::vec3 cg = car->current.position + rot * (b.carriedAt + d.centreOfMass);
        bi.AddForce(car->vehicle->body(), toJolt(g * d.mass), toJolt(cg));
    }
}

} // namespace sandbox
