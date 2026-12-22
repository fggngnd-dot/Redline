// Snow Command (city/CityServices.h; winter S4).
//
// Modelled on how a big lakeside city fights snow: a fleet of orange
// plow-spreaders (a front blade and a salt box with a spinner at the back),
// out round the clock from the first flakes. Salt goes down first, as soon
// as it starts to stick (rock salt, often wetted with beet-juice brine so it
// works a few degrees colder and doesn't bounce off the road); once about an
// inch of snow is on the lane the blade comes down and the truck works its
// route at 15-20 mph, the blade angled to throw the snow to the kerb. Main
// streets first, side streets after. Salt works down to about 15 F (-9.4 C);
// below that it barely melts anything.
//
// Near the player it's acted out by real trucks: the blade scrapes its lane
// down to wet asphalt (a Plowed band in SnowTracks, every print and rut
// under it gone), the spinner fans salt behind (a Salt band), the snow piles
// up along the kerb (CityView's ridges), and the lane the truck has done
// stays clearer than the rest of the tile (winterRoad: the cars' grip reads
// it) until new snow builds up again. Away from the player the tile's own
// abstract crews (WeatherSystem::stepSnow) do the same on the clock.

#include "CityServices.h"

#include "../Streets.h"
#include "../weather/SnowTracks.h"
#include "../weather/WeatherSystem.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::city {

namespace {

constexpr uint32_t kCityUnitBase = 0x20000000u; // as CityServices.cpp
constexpr uint32_t kPlowMarkKey = 0xC0000000u;  // SnowTracks ribbon keys (crew id * 2, + 1 for the salt)
glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }
glm::vec2 forwardOf(float yaw) { return {std::sin(yaw), std::cos(yaw)}; }
float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

constexpr float kPlowAfter = 2.5f;   // mm of water on the lane (~an inch of snow) and the blade comes down
constexpr float kSaltEvery = 3.0f;   // hours between salt runs on a face while it's snowing
constexpr float kWorkSpeed = 8.0f;   // m/s (~18 mph) working the route, blade down
constexpr float kBladeWidth = 3.1f;  // m swept (a 11 ft blade, angled ~28 degrees)
constexpr float kLaneHalf = 1.75f;   // m either side of the lane's middle the blade clears
constexpr float kSaltHalf = 2.6f;    // ... the spinner throws salt over
constexpr float kSaltLasts = 30.0f;  // hours a salting keeps working (washed off, tracked away)
constexpr float kBermShare = kBladeWidth / 7.0f; // the tile's berm counts ~7 m of road per kerb

// One step of `v` toward `to` at `rate` per second.
float approach(float v, float to, float rate, float dt)
{
    return v < to ? std::min(to, v + rate * dt) : std::max(to, v - rate * dt);
}

glm::vec3 faceMid3(const FaceGeometry& g) { const glm::vec2 m = (g.from + g.to) * 0.5f; return {m.x, 0.0f, m.y}; }

// Where along the face a sweeper or plow should aim first (a little way in from the corner).
float entryAlong(const FaceGeometry& g) { return std::min(12.0f, g.length() * 0.3f); }

} // namespace

const FaceWinter* CityServices::faceWinter(const Face& f) const
{
    auto it = m_faceWinter.find(faceKey(f));
    return it == m_faceWinter.end() ? nullptr : &it->second;
}

void CityServices::winterRoad(const World& w, glm::vec2 p, weather::GroundWater& g) const
{
    if (!m_weather || m_faceWinter.empty())
        return;
    Face f;
    if (!faceAt(w, p, f, w.roadWidth() * 0.5f + 0.3f))
        return;
    auto it = m_faceWinter.find(faceKey(f));
    if (it == m_faceWinter.end())
        return;
    const FaceWinter& fw = it->second;
    const FaceGeometry geo = faceGeometry(w, f);
    const float along = glm::dot(p - geo.from, geo.drive);
    const float fromLane = std::abs(glm::dot(p - geo.from, geo.out) - geo.kerbToLane);
    // The face's tile is the one that keeps count of how much has fallen.
    const weather::GroundWater& tile = m_weather->groundAt(faceMid3(geo));
    // Plowed: only what's come down since the blade went by (a thin packed film stays).
    if (fw.plowedFallen >= 0.0f && fromLane < kLaneHalf) {
        const float since = std::max(0.0f, tile.fallen - fw.plowedFallen);
        const float left = since * 0.85f + 0.1f;
        if (along <= fw.plowedTo + 1.0f && left < g.roadSnow)
            g.roadSnow = left;
    }
    g.berm += fw.berm; // what the blade's pushed onto this kerb
    // Salted: brine eats into the snow and stops ice forming (working a while
    // after it lands; nothing much below about 15 F).
    const double hours = m_clock - fw.saltedAt;
    if (hours >= 0.0 && hours < kSaltLasts && fromLane < kSaltHalf && along <= fw.saltedTo + 1.0f) {
        const float s = 1.0f - float(hours) / kSaltLasts;
        g.salt = std::max(g.salt, s);
        const float works = s * smooth(0.0f, 0.4f, float(hours)) * smooth(-12.0f, -6.0f, g.air);
        const float melted = g.roadSnow * works * 0.8f;
        g.roadSnow -= melted;
        g.slush += melted;
        g.ice *= 1.0f - works;
    }
}

bool CityServices::faceNeedsPlow(const World& w, const Face& f, bool* salt) const
{
    if (!m_weather)
        return false;
    const FaceGeometry geo = faceGeometry(w, f);
    const glm::vec3 mid = faceMid3(geo);
    weather::GroundWater g = m_weather->groundAt(mid);
    const auto it = m_faceWinter.find(faceKey(f));
    float laneSnow = g.roadSnow;
    double saltedAt = -1e9;
    if (it != m_faceWinter.end()) {
        if (it->second.plowedFallen >= 0.0f)
            laneSnow = std::min(laneSnow, std::max(0.0f, g.fallen - it->second.plowedFallen) * 0.85f);
        saltedAt = it->second.saltedAt;
    }
    const float snowing = m_weather->at(mid).snowRate;
    const bool wantsSalt = ((snowing > 0.1f && g.air < 1.0f) || g.ice > 0.1f || (g.slush > 0.5f && g.air < 0.0f) || laneSnow > 0.5f) &&
                           m_clock - saltedAt > double(kSaltEvery);
    if (salt)
        *salt = wantsSalt;
    return laneSnow > kPlowAfter || wantsSalt;
}

bool CityServices::sendSnowPlow(const World& w, TrafficSystem& traffic, glm::vec2 near, bool force)
{
    if (m_plowModel < 0)
        return false;
    std::vector<std::pair<float, Face>> todo;
    for (int bz = w.blockZ(near.y) - 3; bz <= w.blockZ(near.y) + 3; ++bz)
        for (int bx = w.blockX(near.x) - 3; bx <= w.blockX(near.x) + 3; ++bx)
            for (int side = 0; side < 4; ++side) {
                const Face f{bx, bz, side};
                if (m_plowClaimed.count(faceKey(f)))
                    continue;
                const FaceGeometry g = faceGeometry(w, f);
                if (!g.street)
                    continue;
                if (!force && !faceNeedsPlow(w, f, nullptr))
                    continue;
                todo.push_back({glm::length((g.from + g.to) * 0.5f - near), f});
            }
    if (todo.empty())
        return false;
    std::sort(todo.begin(), todo.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    Crew& c = newCrew(CrewKind::SnowPlow);
    c.face = todo.front().second;
    for (size_t i = 1; i < todo.size() && c.faces.size() < 7; ++i)
        c.faces.push_back(todo[i].second);
    // Sent from the dev menu or a test: plow and salt whatever's there.
    c.marked = force;
    const FaceGeometry g = faceGeometry(w, c.face);
    const glm::vec2 from = g.lane(0.0f) - g.drive * (w.pitch() * 1.1f);
    TrafficAgent* a = traffic.spawnService(w, m_plowModel, 0, from, g.lane(entryAlong(g)), kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    a->lightsOn = true; // amber beacons, on the whole time it's out
    m_plowClaimed.insert(faceKey(c.face));
    for (const Face& f : c.faces)
        m_plowClaimed.insert(faceKey(f));
    traffic.setDestination(w, *a, g.lane(entryAlong(g)), true);
    return true;
}

void CityServices::finishPlowFace(const World& w, Crew& c, const Face& f, bool sawIt)
{
    const FaceGeometry geo = faceGeometry(w, f);
    const weather::GroundWater tile = m_weather ? m_weather->groundAt(faceMid3(geo)) : weather::GroundWater{};
    // This truck's pass on its face, or (out of sight, the rest of its route) a whole face at once.
    const bool thisPass = c.passStarted && f == c.face;
    bool plow = c.plowing, salt = c.salting;
    if (!thisPass && !(f == c.face && c.phase == Crew::Phase::Working)) {
        bool wantsSalt = false;
        const bool any = faceNeedsPlow(w, f, &wantsSalt);
        plow = c.marked || any;
        salt = c.marked || wantsSalt;
    }
    FaceWinter& fw = m_faceWinter[faceKey(f)];
    if (plow) {
        if (thisPass) {
            fw.berm += c.scraped * kBermShare;
        } else {
            float lane = tile.roadSnow;
            if (fw.plowedFallen >= 0.0f)
                lane = std::min(lane, std::max(0.0f, tile.fallen - fw.plowedFallen) * 0.85f);
            if (lane > kPlowAfter * 0.6f || c.marked) {
                fw.berm += lane * kBermShare;
                fw.plowedFallen = tile.fallen;
            } else {
                plow = false;
            }
        }
        if (plow) {
            fw.plowedTo = geo.length();
            fw.plowedAt = m_clock;
            if (sawIt)
                ++m_plowPasses;
        }
    }
    if (salt) {
        if (!thisPass)
            fw.saltedAt = m_clock;
        fw.saltedTo = geo.length();
        if (sawIt)
            ++m_saltPasses;
    }
    m_plowClaimed.erase(faceKey(f));
}

void CityServices::stepSnowPlow(const World& w, const CityInput& in, Crew& c, TrafficSystem& traffic, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    const uint32_t markKey = kPlowMarkKey | (c.id * 2u);
    if (!a) {
        c.phase = Crew::Phase::Leaving;
        return;
    }
    c.phaseTime += dt;
    auto liftAll = [&] {
        if (in.tracks) {
            in.tracks->tyreLifted(markKey);
            in.tracks->tyreLifted(markKey + 1u);
        }
    };
    if (c.phase == Crew::Phase::Leaving) {
        // Back to the salt dome: blade up, spinner off, beacons still turning.
        a->orders.active = false;
        a->orders.speedCap = 0.0f;
        c.blade = approach(c.blade, 0.0f, 0.8f, dt);
        c.spread = approach(c.spread, 0.0f, 1.5f, dt);
        liftAll();
        return;
    }
    const FaceGeometry g = faceGeometry(w, c.face);
    const glm::vec2 pos = flat(a->position);
    const glm::vec2 fwd = forwardOf(a->yaw);
    const float at = glm::dot(pos - g.from, g.drive);
    const float across = glm::dot(pos - g.from, g.out);
    const bool onFace = at > -4.0f && at < g.length() + 2.0f && across > 0.0f && across < g.kerbToLane + 1.6f &&
                        glm::dot(fwd, g.drive) > 0.6f;
    auto nextFace = [&](bool sawIt) {
        finishPlowFace(w, c, c.face, sawIt);
        c.passStarted = false;
        c.scraped = 0.0f;
        liftAll();
        // Anything left to do on the rest of the route?
        while (!c.faces.empty()) {
            size_t best = 0;
            float bestD = 1e30f;
            for (size_t i = 0; i < c.faces.size(); ++i) {
                const FaceGeometry gi = faceGeometry(w, c.faces[i]);
                // Faces running the way the truck already faces come first (no U-turns with a blade on).
                const float d = glm::length(gi.from - pos) + (glm::dot(gi.drive, fwd) < 0.0f ? 90.0f : 0.0f);
                if (d < bestD) {
                    bestD = d;
                    best = i;
                }
            }
            const Face f = c.faces[best];
            c.faces.erase(c.faces.begin() + std::ptrdiff_t(best));
            if (!c.marked && !faceNeedsPlow(w, f, nullptr)) {
                m_plowClaimed.erase(faceKey(f)); // (the other truck, or the thaw, got there first)
                continue;
            }
            c.face = f;
            c.phase = Crew::Phase::Driving;
            c.phaseTime = 0.0f;
            c.along = 0.0f;
            const FaceGeometry gn = faceGeometry(w, f);
            traffic.setDestination(w, *a, gn.lane(entryAlong(gn)), true);
            return;
        }
        c.phase = Crew::Phase::Leaving;
    };
    if (c.phase == Crew::Phase::Driving) {
        // Between faces: blade up, a bit quicker, but plows never hurry.
        a->orders.speedCap = 11.0f;
        a->orders.pullOver = 0.0f;
        c.blade = approach(c.blade, 0.0f, 0.8f, dt);
        c.spread = approach(c.spread, 0.0f, 1.5f, dt);
        liftAll();
        if (onFace && at < g.length() * 0.6f) {
            c.phase = Crew::Phase::Working;
            c.phaseTime = 0.0f;
            // What this face wants: the blade, salt, or both.
            bool salt = false;
            const bool any = faceNeedsPlow(w, c.face, &salt);
            const weather::GroundWater tile = m_weather ? m_weather->groundAt(faceMid3(g)) : weather::GroundWater{};
            float lane = tile.roadSnow;
            if (const FaceWinter* fw = faceWinter(c.face); fw && fw->plowedFallen >= 0.0f)
                lane = std::min(lane, std::max(0.0f, tile.fallen - fw->plowedFallen) * 0.85f);
            c.plowing = c.marked || (any && lane > kPlowAfter * 0.6f);
            c.salting = c.marked || salt;
            c.scraped = lane;
        } else if (c.phaseTime > 150.0f) {
            nextFace(false); // can't get there: count it done out of sight
            return;
        }
    }
    if (c.phase != Crew::Phase::Working)
        return;
    // Working the face: in the middle of the lane, steady.
    a->orders.speedCap = kWorkSpeed;
    a->orders.pullOver = 0.0f;
    a->orders.stopShort = 0.0f;
    c.along = std::max(c.along, at);
    traffic.setDestination(w, *a, g.lane(std::min(c.along + 22.0f, g.length() + 4.0f)), true);
    // The blade's hydraulics take a second or so; the spinner spins up quicker.
    c.blade = approach(c.blade, c.plowing ? 1.0f : 0.0f, 0.8f, dt);
    c.spread = approach(c.spread, c.salting ? 1.0f : 0.0f, 1.5f, dt);
    FaceWinter& fw = m_faceWinter[faceKey(c.face)];
    if (!c.passStarted && (c.blade > 0.9f || c.spread > 0.9f)) {
        c.passStarted = true;
        if (c.plowing && m_weather) {
            fw.plowedFallen = m_weather->groundAt(faceMid3(g)).fallen;
            fw.plowedTo = std::max(0.0f, at);
        }
        if (c.salting) {
            fw.saltedAt = m_clock;
            fw.saltedTo = std::max(0.0f, at);
        }
    }
    const float along = std::clamp(at, 0.0f, g.length());
    if (c.passStarted && c.plowing && c.blade > 0.9f)
        fw.plowedTo = std::max(fw.plowedTo, along);
    if (c.passStarted && c.salting && c.spread > 0.9f)
        fw.saltedTo = std::max(fw.saltedTo, along);
    if (c.blade > 0.9f)
        m_plowMetres += a->speed * dt;
    // The marks on the road: the blade's scraped band ahead, the salt fanned out behind.
    if (in.tracks && a->model >= 0 && a->speed > 0.3f) {
        const CarDesign& d = carCatalogue()[size_t(a->model)];
        const glm::vec3 fwd3(fwd.x, 0.0f, fwd.y);
        weather::TrackGround ground;
        ground.snow = true;
        if (m_weather) {
            const weather::GroundWater& gw = m_weather->groundAt(a->position);
            ground.slush = gw.slush > 0.5f;
            ground.fresh = gw.fresh;
        }
        auto onRoad = [&](glm::vec2 p) { return glm::vec3(p.x, streets::roadHeight(w, p), p.y); };
        if (c.blade > 0.9f)
            in.tracks->strip(markKey, onRoad(pos + fwd * (d.length * 0.5f + 1.05f)), glm::vec3(0, 1, 0), fwd3, kBladeWidth,
                             weather::TrackKind::Plowed, ground, in.time);
        else
            in.tracks->tyreLifted(markKey);
        if (c.spread > 0.9f)
            in.tracks->strip(markKey + 1u, onRoad(pos - fwd * (d.length * 0.5f + 2.2f)), glm::vec3(0, 1, 0), fwd3, kSaltHalf * 2.0f,
                             weather::TrackKind::Salt, ground, in.time);
        else
            in.tracks->tyreLifted(markKey + 1u);
    }
    if (at >= g.length() - 3.0f || c.phaseTime > 120.0f)
        nextFace(true);
}

void CityServices::playerPlow(const World& w, const CityInput& in, float dt)
{
    m_playerBlade = false;
    const Car* car = in.onFoot ? nullptr : in.playerCar;
    if (!car || !m_weather || car->model < 0 || size_t(car->model) >= carCatalogue().size() ||
        carCatalogue()[size_t(car->model)].livery != Livery::SnowPlow) {
        m_playerFace = 0;
        return;
    }
    const CarDesign& d = carCatalogue()[size_t(car->model)];
    const glm::vec3 f3 = car->current.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
    glm::vec2 fwd(f3.x, f3.z);
    if (glm::length(fwd) < 0.1f)
        return;
    fwd = glm::normalize(fwd);
    const glm::vec2 pos(car->current.position.x, car->current.position.z);
    const glm::vec2 bladeAt = pos + fwd * (d.length * 0.5f + 1.05f);
    const float speed = dt > 0.0f ? glm::length(car->current.position - car->previous.position) / dt : 0.0f;
    Face f;
    if (speed < 0.5f || !faceAt(w, bladeAt, f, w.roadWidth() * 0.5f + 0.3f)) {
        m_playerFace = 0;
        if (in.tracks)
            in.tracks->tyreLifted(0xB1ADE000u);
        return;
    }
    const FaceGeometry geo = faceGeometry(w, f);
    // Only driving with the traffic down the face: backing up or across it the blade's up.
    if (glm::dot(fwd, geo.drive) < 0.6f) {
        m_playerFace = 0;
        return;
    }
    const weather::GroundWater& tile = m_weather->groundAt(faceMid3(geo));
    FaceWinter& fw = m_faceWinter[faceKey(f)];
    float lane = tile.roadSnow;
    if (fw.plowedFallen >= 0.0f)
        lane = std::min(lane, std::max(0.0f, tile.fallen - fw.plowedFallen) * 0.85f);
    const float along = std::clamp(glm::dot(bladeAt - geo.from, geo.drive), 0.0f, geo.length());
    const uint64_t key = faceKey(f);
    if (key != m_playerFace) { // a new face: the blade comes down at the corner
        m_playerFace = key;
        m_playerFaceFrom = m_playerFaceTo = along;
        if (lane > 0.3f) {
            fw.berm += lane * kBermShare;
            fw.plowedFallen = tile.fallen;
            fw.plowedTo = std::max(0.0f, along);
            fw.plowedAt = m_clock;
        }
        fw.saltedAt = m_clock;
        fw.saltedTo = std::max(0.0f, along);
    }
    m_playerBlade = fw.plowedFallen >= 0.0f;
    const float before = m_playerFaceTo - m_playerFaceFrom;
    m_playerFaceTo = std::max(m_playerFaceTo, along);
    fw.plowedTo = std::max(fw.plowedTo, along);
    fw.saltedTo = std::max(fw.saltedTo, along);
    if (m_playerBlade)
        m_playerPlowMetres += speed * dt;
    const float done = m_playerFaceTo - m_playerFaceFrom;
    if (before < geo.length() * 0.6f && done >= geo.length() * 0.6f)
        ++m_playerFaces;
    if (in.tracks) {
        weather::TrackGround ground;
        ground.snow = true;
        const weather::GroundWater& gw = m_weather->groundAt(car->current.position);
        ground.slush = gw.slush > 0.5f;
        ground.fresh = gw.fresh;
        const glm::vec3 fwd3(fwd.x, 0.0f, fwd.y);
        auto onRoad = [&](glm::vec2 p) { return glm::vec3(p.x, streets::roadHeight(w, p), p.y); };
        in.tracks->strip(0xB1ADE000u, onRoad(bladeAt), glm::vec3(0, 1, 0), fwd3, kBladeWidth, weather::TrackKind::Plowed,
                         ground, in.time);
        in.tracks->strip(0xB1ADE001u, onRoad(pos - fwd * (d.length * 0.5f + 2.2f)), glm::vec3(0, 1, 0), fwd3,
                         kSaltHalf * 2.0f, weather::TrackKind::Salt, ground, in.time);
    }
}

void CityServices::snowDirector(const World& w, const CityInput& in, TrafficSystem& traffic)
{
    if (!in.weather || m_plowModel < 0)
        return;
    m_plowCooldown -= 1.0f; // (once a second)
    if (m_plowCooldown > 0.0f || crewsOut(CrewKind::SnowPlow) >= 2)
        return;
    const glm::vec2 me = flat(in.player);
    const weather::GroundWater& g = in.weather->groundAt(in.player);
    const float snowing = in.weather->at(in.player).snowRate;
    // Nothing on the roads and nothing coming down: the trucks stay at the salt domes.
    if (g.roadSnow < 0.5f && g.ice < 0.1f && !(snowing > 0.1f && g.air < 1.0f) && !(g.slush > 0.5f && g.air < 0.0f))
        return;
    // The second truck starts a little way off (the next route over), so they don't nose to tail.
    glm::vec2 near = me;
    if (crewsOut(CrewKind::SnowPlow) == 1)
        near += glm::vec2(std::sin(float(m_nextCrew) * 2.4f), std::cos(float(m_nextCrew) * 2.4f)) * w.pitch() * 1.5f;
    m_plowCooldown = sendSnowPlow(w, traffic, near, false) ? 45.0f : 20.0f;
}

} // namespace sandbox::city
