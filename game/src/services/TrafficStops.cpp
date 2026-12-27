// Traffic enforcement: patrol cars on the streets, the offences their
// officers see, and the traffic stop itself (Midnight Club LA style: pull
// over and take the ticket, or floor it and turn it into a pursuit).
//
// The stop follows real procedure (four phases: the car in motion and the
// plate check, contact at the window from behind the B-pillar, the
// investigation, then a warning, a ticket or an arrest; a stolen car or a
// warrant is a high-risk stop with guns out behind the doors and commands
// over the PA). Everything is reported by the dispatcher, the only voice on
// the scanner. See TrafficLaw.h for the law and the record.

#include "Services.h"

#include "Places.h"
#include "../CarModels.h"
#include "../Random.h"
#include "../Streets.h"
#include "../timetravel/Era.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using namespace redline::physics;
using Task = EmergencyServices::CrewState::Task;
using SP = TrafficStop::Phase;

namespace {

constexpr uint32_t kPatrolIncident = 0xFFFFFF00u; // patrol units' "incident": not a call, not the manhunt

glm::vec2 xz(const glm::vec3& v) { return {v.x, v.z}; }
float flatDistance(const glm::vec3& a, const glm::vec3& b) { return glm::length(xz(a) - xz(b)); }

bool canSee(const PhysicsWorld& physics, const glm::vec3& eye, const glm::vec3& target)
{
    const RayHit hit = physics.castRay(eye, target);
    if (!hit.hit)
        return true;
    return hit.fraction * glm::length(target - eye) > glm::length(target - eye) - 2.6f; // the car itself is in the way at the end
}

// Where a speed trap sits: by the corner just past a junction, in the strip
// where cars park further along (it's kept clear here, and it's the police).
glm::vec2 trapSpot(const World& w, const pursuit::BlockPoint& p)
{
    return p.centre + p.travel * 1.0f + rightOf(p.travel) * (w.roadWidth() * 0.5f - 1.25f);
}

std::string capital(std::string s)
{
    if (!s.empty())
        s[0] = char(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

} // namespace

// ---- Crimes and the record ----------------------------------------------------------

void EmergencyServices::crime(int stars, const glm::vec3& where, float time, const SuspectDescription& description, bool seenByOfficer)
{
    m_wanted.notoriety = m_record.notoriety(time);
    m_wanted.crime(stars, where, time, description, seenByOfficer);
    m_record.crime(stars, time);
}

std::string EmergencyServices::stopCarText(const PlayerStatus& player, float time) const
{
    const SuspectDescription& d = player.description;
    std::string car = d.get(Trait::VehicleColour);
    if (d.knows(Trait::Vehicle))
        car += (car.empty() ? "" : " ") + d.get(Trait::Vehicle);
    if (car.empty())
        car = "vehicle";
    (void)time;
    return car;
}

// ---- Patrols -----------------------------------------------------------------------

ServiceUnit* EmergencyServices::spawnPatrol(const World& w, TrafficSystem& traffic, const PlayerStatus& player, float time)
{
    // A car from the nearest station with one to spare (patrols come out of the same finite rosters).
    if (policeOnFoot())
        return nullptr; // the gaslight city's patrolmen walk their beats
    const auto& all = services::stations(w);
    int best = -1;
    float bestD = 1e30f;
    for (size_t i = 0; i < all.size(); ++i) {
        const int cap = roster(all[i], UnitKind::Police);
        if (cap == 0)
            continue;
        int out = 0;
        for (const auto& u : m_units)
            if (u->station == int(i) && u->kind == UnitKind::Police && !u->k9)
                ++out;
        // Keep one car at home for calls.
        if (out >= cap - 1)
            continue;
        const float d = glm::length(all[i].bay - xz(player.feet));
        if (d < bestD) {
            bestD = d;
            best = int(i);
        }
    }
    if (best < 0)
        return nullptr;
    // On a road out of sight, a couple of hundred metres off, heading somewhere near the player.
    Random rng(hashOf(uint64_t(m_nextUnit), uint64_t(time * 10.0f), 9311));
    for (int attempt = 0; attempt < 8; ++attempt) {
        const float ang = rng.range(0.0f, 6.2831853f);
        const float r = rng.range(190.0f, 320.0f);
        const glm::vec2 at = xz(player.feet) + glm::vec2(std::cos(ang), std::sin(ang)) * r;
        if (law::limitAt(w, at) <= 0.0f && attempt < 6)
            continue;
        const float ang2 = rng.range(0.0f, 6.2831853f);
        const glm::vec2 toward = xz(player.feet) + glm::vec2(std::cos(ang2), std::sin(ang2)) * rng.range(30.0f, 160.0f);
        auto fresh = std::make_unique<ServiceUnit>();
        fresh->id = m_nextUnit++;
        fresh->kind = UnitKind::Police;
        fresh->patrol = true;
        fresh->incident = kPatrolIncident;
        fresh->station = best;
        fresh->home = all[size_t(best)].bay;
        fresh->homeName = all[size_t(best)].name;
        fresh->spawnAt = at;
        fresh->scene = toward;
        fresh->siren = false;
        fresh->lights = false;
        TrafficAgent* a = traffic.spawnService(w, m_policeModel, fresh->id * 31u, at, toward, fresh->id);
        if (!a)
            continue;
        if (flatDistance(a->position, player.feet) < 150.0f) {
            traffic.removeAgent(a->id); // right in front of him: not a patrol "arriving", a car appearing
            continue;
        }
        fresh->agent = a->id;
        a->orders.siren = false;
        a->lightsOn = false;
        a->orders.stopShort = 4.0f;
        traffic.setDestination(w, *a, toward);
        fresh->phase = ServiceUnit::Phase::Driving;
        fresh->phaseTime = 0.0f;
        m_units.push_back(std::move(fresh));
        return m_units.back().get();
    }
    return nullptr;
}

void EmergencyServices::joinManhunt(const World& w, TrafficSystem& traffic, ServiceUnit& u, float time)
{
    u.patrol = u.trap = false;
    u.incident = 0;
    u.siren = true;
    u.lights = true;
    u.phaseTime = 0.0f;
    u.radioAt = time;
    if (TrafficAgent* a = traffic.findAgent(u.agent)) {
        a->hold = false;
        a->orders.parkAcross = false;
        a->orders.chase = false;
        if (!u.crewOut) {
            traffic.setDestination(w, *a, xz(m_wanted.lastKnown()));
            u.phase = ServiceUnit::Phase::Driving;
        } else {
            u.phase = ServiceUnit::Phase::OnScene;
        }
    }
}

void EmergencyServices::patrolUnit(const World& w, TrafficSystem& traffic, PedestrianSystem& people, const PlayerStatus& player,
                                   ServiceUnit& u, float time, float dt, ServiceEvents& out)
{
    if (m_stop.active() && m_stop.unit == u.id) {
        if (u.trap) {
            // Got one: out of the parking spot and after them.
            u.trap = false;
            if (TrafficAgent* a = traffic.findAgent(u.agent)) {
                a->orders.parkAcross = false;
                a->hold = false;
            }
        }
        stopUnit(w, traffic, people, player, u, time, dt, out);
        return;
    }
    TrafficAgent* a = traffic.findAgent(u.agent);
    if (!a)
        return;
    // Back in the car after a stop.
    if (u.crewOut) {
        a->hold = true;
        if (!crewAboard(traffic, people, u, false))
            return;
        a->hold = false;
        u.phaseTime = 100.0f; // pick somewhere new to go
    }
    u.siren = false;
    u.lights = false;
    a->orders.chase = false;
    a->hold = false;
    if (u.phase != ServiceUnit::Phase::Driving) {
        u.phase = ServiceUnit::Phase::Driving;
        u.phaseTime = 100.0f;
    }
    const glm::vec3 pos = a->car ? a->car->current.position : a->position;
    // Drifted far from the player (out of sight, a ghost): patrolling somewhere else now.
    if (!a->car && flatDistance(pos, player.feet) > 650.0f) {
        traffic.removeAgent(u.agent);
        u.agent = 0;
        u.phase = ServiceUnit::Phase::Returning;
        return;
    }
    // A speed trap: tucked in by a corner where nobody's allowed to park, radar on.
    if (u.trap) {
        const float off = glm::length(xz(pos) - u.trapAt);
        a->orders.parkAcross = off < 22.0f;
        a->orders.parkAt = u.trapAt;
        a->orders.parkYaw = u.trapYaw;
        if (a->orders.parkAcross) {
            u.trapFor -= dt;
            a->hold = off < 1.6f;
        }
        if (u.trapFor > 0.0f && (a->orders.parkAcross || u.phaseTime < 90.0f))
            return;
        u.trap = false;
        a->orders.parkAcross = false;
        a->hold = false;
        u.phaseTime = 100.0f;
    }
    // Wander: somewhere a few blocks from the player, then somewhere else.
    if (a->arrived || u.phaseTime > 75.0f || glm::length(xz(pos) - u.scene) < 18.0f) {
        Random rng(hashOf(uint64_t(u.id), uint64_t(time * 7.0f), 404));
        const float ang = rng.range(0.0f, 6.2831853f);
        u.scene = xz(player.feet) + glm::vec2(std::cos(ang), std::sin(ang)) * rng.range(60.0f, 320.0f);
        // Now and then, to sit and wait for somebody in a hurry (one car at a time).
        bool trapped = false;
        for (const auto& other : m_units)
            trapped |= other->trap;
        if (!trapped && rng.chance(0.4f)) {
            const glm::vec2 way = glm::normalize(u.scene - xz(player.feet) + glm::vec2(1e-3f));
            const pursuit::BlockPoint p = pursuit::blockPoint(w, xz(player.feet), way * 10.0f, 2);
            if (p.found) {
                u.trap = true;
                u.trapFor = rng.range(80.0f, 160.0f);
                u.trapAt = trapSpot(w, p);
                u.trapYaw = std::atan2(p.travel.x, p.travel.y);
                u.scene = u.trapAt;
            }
        }
        a->arrived = false;
        traffic.setDestination(w, *a, u.scene);
        u.phaseTime = 0.0f;
    }
}

// Dev menu, flags and checks: a speed trap already sitting there.
void EmergencyServices::stageSpeedTrap(const World& w, TrafficSystem& traffic, const PlayerStatus& player, int blocks)
{
    const glm::vec3 f = player.car ? player.car->current.rotation * glm::vec3(0, 0, 1) : player.aimDirection;
    const pursuit::BlockPoint p = pursuit::blockPoint(w, xz(player.feet), glm::vec2(f.x, f.z) * 10.0f, blocks);
    if (!p.found || !hasRadarInYear())
        return;
    auto u = std::make_unique<ServiceUnit>();
    u->id = m_nextUnit++;
    u->kind = UnitKind::Police;
    u->patrol = u->trap = true;
    u->incident = kPatrolIncident;
    u->trapAt = u->scene = u->spawnAt = trapSpot(w, p);
    u->trapYaw = std::atan2(p.travel.x, p.travel.y);
    u->trapFor = 300.0f;
    const Station* home = services::nearest(w, StationKind::Police, u->trapAt);
    u->home = home ? home->bay : u->trapAt;
    u->homeName = home ? home->name : "the station";
    TrafficAgent* a = traffic.spawnService(w, m_policeModel, u->id * 31u, u->trapAt, u->trapAt, u->id);
    if (!a)
        return;
    u->agent = a->id;
    u->phase = ServiceUnit::Phase::Driving;
    a->orders.parkAcross = true;
    a->orders.parkAt = u->trapAt;
    a->orders.parkYaw = u->trapYaw;
    a->position = a->previousPosition = {u->trapAt.x, streets::roadHeight(w, u->trapAt), u->trapAt.y};
    a->yaw = a->previousYaw = u->trapYaw;
    a->speed = 0.0f;
    a->hold = true;
    a->lightsOn = false;
    m_units.push_back(std::move(u));
}

// ---- Seeing offences ---------------------------------------------------------------

void EmergencyServices::enforceTraffic(const World& w, TrafficSystem& traffic, PedestrianSystem& people, const PhysicsWorld& physics,
                                       const PlayerStatus& player, float time, float dt, ServiceEvents& out)
{
    (void)dt;
    if (m_trapRequest > 0) {
        stageSpeedTrap(w, traffic, player, m_trapRequest);
        m_trapRequest = 0;
    }
    // Wanted: the patrols drop everything and join the manhunt. A stop that turned into
    // something worse (shots, an officer hit) is over too.
    if (m_wanted.active()) {
        if (m_stop.active()) {
            // Driving off from it when the worse thing happened (someone in the road, flooring it): that's
            // fleeing the stop too, on the record and the plate on the hot sheet.
            const bool drivingOff = player.car && player.car->id == m_stop.carId && !m_fledActive &&
                                    glm::length(glm::vec2(player.velocity.x, player.velocity.z)) > 2.0f;
            if (drivingOff) {
                m_record.fled(time);
                m_record.wantCar(m_stop.carId);
                m_fledActive = true;
            }
            for (auto& u : m_units)
                if (u->id == m_stop.unit && u->patrol)
                    joinManhunt(w, traffic, *u, time);
            endStop(nullptr, time);
        }
        int joined = 0;
        for (auto& u : m_units) {
            if (!u->patrol || u->phase == ServiceUnit::Phase::Returning)
                continue;
            const TrafficAgent* a = traffic.findAgent(u->agent);
            if (!a || flatDistance(a->position, m_wanted.lastKnown()) > 900.0f)
                continue;
            joinManhunt(w, traffic, *u, time);
            if (joined++ == 0)
                unitSays(time + 1.5f, *u, callsign(*u) + radio::pick(m_radioSeed++, {", I'm close. Show me responding.", ", I'm a few blocks away, en route."}));
        }
        return;
    }

    // Asked for a stop (dev menu, checks): a patrol car behind the player, lights on.
    if (m_stopRequest && player.car && !m_stop.active()) {
        const bool felony = m_stopRequest == 2;
        m_stopRequest = 0;
        const glm::vec3 fwd = player.car->current.rotation * glm::vec3(0, 0, 1);
        const glm::vec2 behind = xz(player.feet - fwd * 12.0f);
        auto fresh = std::make_unique<ServiceUnit>();
        fresh->id = m_nextUnit++;
        fresh->kind = UnitKind::Police;
        fresh->patrol = true;
        fresh->incident = kPatrolIncident;
        const Station* home = services::nearest(w, StationKind::Police, xz(player.feet));
        const auto& all = services::stations(w);
        for (size_t i = 0; i < all.size(); ++i)
            if (home && &all[i] == home)
                fresh->station = int(i);
        fresh->home = home ? home->bay : xz(player.feet);
        fresh->homeName = home ? home->name : "the station";
        fresh->spawnAt = behind;
        if (TrafficAgent* a = traffic.spawnService(w, m_policeModel, fresh->id * 31u, behind, xz(player.feet), fresh->id)) {
            fresh->agent = a->id;
            fresh->phase = ServiceUnit::Phase::Driving;
            m_units.push_back(std::move(fresh));
            if (felony)
                m_record.reportStolen(player.car->id, 0.0f);
            law::Seen why;
            why.what = law::Offence::Speeding;
            why.time = time;
            why.where = player.feet;
            why.mphOver = std::max(12, int(std::lround((glm::length(xz(player.velocity)) - law::limitAt(w, xz(player.feet))) * 2.237f)));
            why.limitMph = 28;
            startStop(w, *m_units.back(), player, felony ? nullptr : &why, felony, time);
        }
    }

    // Enough patrol cars about (fewer out in the country).
    if (patrolCars > 0 && m_mode != DispatchMode::Down) {
        int patrolling = 0;
        for (const auto& u : m_units)
            patrolling += u->patrol && u->phase != ServiceUnit::Phase::Returning ? 1 : 0;
        const int want = streets::trafficDensity(w, xz(player.feet)) > 0.2f ? patrolCars : std::min(patrolCars, 1);
        if (patrolling < want && time >= m_nextPatrolAt) {
            spawnPatrol(w, traffic, player, time);
            m_nextPatrolAt = time + 12.0f;
        }
    }

    // The officers' eyes: patrol cars (or the officers standing by them).
    struct Eye {
        glm::vec3 at;
        glm::vec2 facing;
        ServiceUnit* unit;
        bool inCar;
    };
    std::vector<Eye> eyes;
    for (auto& u : m_units) {
        if (!u->patrol || u->phase == ServiceUnit::Phase::Returning || u->phase == ServiceUnit::Phase::Dispatched)
            continue;
        bool onFoot = false;
        if (u->crewOut)
            for (uint32_t id : u->crew)
                if (const Pedestrian* p = people.find(id); p && !p->hidden && !onFoot) {
                    eyes.push_back({p->position + glm::vec3(0.0f, 1.65f, 0.0f), {std::sin(p->yaw), std::cos(p->yaw)}, u.get(), false});
                    onFoot = true;
                }
        if (!onFoot) {
            glm::vec3 pos;
            glm::quat rot;
            if (vehiclePose(traffic, *u, pos, rot)) {
                const glm::vec3 f = rot * glm::vec3(0, 0, 1);
                eyes.push_back({pos + glm::vec3(0.0f, 1.3f, 0.0f), glm::normalize(glm::vec2(f.x, f.z) + glm::vec2(1e-5f)), u.get(), true});
            }
        }
    }
    if (eyes.empty() || !player.car)
        return;

    // Does this officer see the car? In front of them (or dead ahead / behind on the radar), with nothing in between.
    auto sees = [&](const Eye& e, bool radar) {
        const glm::vec3 to = player.chest - e.at;
        const float d = glm::length(to);
        const float range = player.darkCar ? 25.0f : 70.0f;
        const glm::vec2 dir = glm::normalize(xz(to) + glm::vec2(1e-4f));
        const float facing = glm::dot(dir, e.facing);
        if (e.unit->trap && radar) // parked, with the radar on the road both ways: headlights or not
            return d < 170.0f && std::abs(facing) > 0.9f && canSee(physics, e.at, player.chest + glm::vec3(0.0f, 0.4f, 0.0f));
        const bool inReach = d < 10.0f || (d < range && facing > -0.3f) ||
                             (radar && e.inCar && !player.darkCar && d < 140.0f && std::abs(facing) > 0.85f);
        return inReach && canSee(physics, e.at, player.chest + glm::vec3(0.0f, 0.4f, 0.0f));
    };

    for (const law::Happened& h : player.offences) {
        if (h.what == law::Offence::RamPolice) {
            // Assault on an officer with a car: no ticket for that.
            crime(3, player.feet, time, player.description, true);
            say(out, "You rammed a police car: 3 stars");
            continue;
        }
        const bool radar = h.what == law::Offence::Speeding || h.what == law::Offence::Reckless;
        for (const Eye& e : eyes) {
            if (!sees(e, radar))
                continue;
            law::Seen s;
            s.what = h.what;
            s.time = time;
            s.where = player.feet;
            s.mphOver = h.mphOver;
            s.limitMph = h.limitMph;
            if (m_stop.active()) {
                // More for the ticket (the officer behind you sees all of it).
                bool have = false;
                for (law::Seen& o : m_stop.seen)
                    if (o.what == s.what) {
                        o.mphOver = std::max(o.mphOver, s.mphOver);
                        have = true;
                    }
                if (!have)
                    m_stop.seen.push_back(s);
            } else if (e.unit->phase == ServiceUnit::Phase::Driving && !e.unit->crewOut) {
                if (e.unit->trap)
                    say(out, "Speed trap! Clocked at " + std::to_string(s.limitMph + s.mphOver) + " in a " + std::to_string(s.limitMph));
                startStop(w, *e.unit, player, &s, false, time);
            }
            break;
        }
    }

    // Running plates: a patrol car right behind a stolen car (or one on the hot sheet,
    // or Teo's own car while he has a warrant) lights it up with no offence needed.
    if (!m_stop.active()) {
        const uint32_t car = player.car->id;
        const bool hot = m_record.stolen(car, time) || m_record.carWanted(car) || (m_record.warrant() && player.carOwned);
        auto it = m_plateChecked.find(car);
        if (hot && (it == m_plateChecked.end() || time - it->second > 20.0f)) {
            for (const Eye& e : eyes) {
                if (!e.inCar || e.unit->phase != ServiceUnit::Phase::Driving)
                    continue;
                const glm::vec3 to = player.chest - e.at;
                if (glm::length(to) > 32.0f || glm::dot(glm::normalize(xz(to) + glm::vec2(1e-4f)), e.facing) < 0.6f)
                    continue;
                if (!canSee(physics, e.at, player.chest))
                    continue;
                m_plateChecked[car] = time;
                startStop(w, *e.unit, player, nullptr, true, time);
                break;
            }
        }
    }
}

// ---- The stop ------------------------------------------------------------------------

void EmergencyServices::startStop(const World& w, ServiceUnit& u, const PlayerStatus& player, const law::Seen* why, bool plateHit,
                                  float time)
{
    m_stop = {};
    m_stop.phase = SP::Lights;
    m_stop.since = time;
    m_stop.unit = u.id;
    m_stop.carId = player.car ? player.car->id : 0;
    m_stop.plate = plateOf(m_stop.carId);
    m_stop.carModel = player.car ? player.car->model : 0;
    if (player.car) {
        m_stop.carAt = player.car->current.position;
        m_stop.carRot = player.car->current.rotation;
    }
    if (why)
        m_stop.seen.push_back(*why);
    m_stop.speedWhenLit = glm::length(xz(player.velocity));
    m_stop.prompt = "PULL OVER";
    m_stop.sirenOn = time; // a chirp of the siren to get his attention
    u.lights = true;
    u.siren = true;
    u.phase = ServiceUnit::Phase::Pursuit;
    u.phaseTime = 0.0f;
    u.radioAt = time;

    // On the radio: the stop, the car, the plate, where (she puts it out for the unit).
    const uint32_t seed = m_radioSeed++;
    const services::StreetTravel st = services::streetTravel(w, player.feet, player.velocity);
    std::string where;
    if (glm::length(xz(player.velocity)) > 2.0f)
        where = std::string(compassName(player.velocity.x, player.velocity.z)) + "bound";
    if (!st.street.empty())
        where += (where.empty() ? "on " : " on ") + st.street + (st.toward.empty() ? "" : " at " + st.toward);
    if (where.empty())
        where = services::radioPlace(w, player.feet);
    const std::string car = stopCarText(player, time);
    std::string line = callsign(u) + radio::pick(seed, {" is out on a traffic stop. ", " is making a traffic stop. "}) + capital(car) +
                       ", Kaskaw plate " + radio::phoneticPlate(m_stop.plate) + ". " + capital(where) + ".";
    if (plateHit)
        line = callsign(u) + " is running a plate on a " + car + ", Kaskaw plate " + radio::phoneticPlate(m_stop.plate) + ", " + where +
               ". Stand by.";
    dispatchSays(time + 0.6f, line);
    std::string why2 = why ? law::info(why->what).name : std::string("a plate check");
    if (why && why->what == law::Offence::Speeding)
        why2 += " (" + std::to_string(why->mphOver) + " mph over)";
    m_pendingMessages.push_back({time, "Police lights behind you: " + why2 + ". Pull over, or floor it"});
}

void EmergencyServices::endStop(ServiceUnit* u, float time)
{
    (void)time;
    if (m_stop.phase != SP::None)
        m_stop.phase = SP::Done;
    m_stop.prompt.clear();
    if (u) {
        u->siren = false;
        u->lights = false;
        u->phaseTime = 0.0f;
    }
}

void EmergencyServices::fleeStop(const World& w, ServiceUnit& u, const PlayerStatus& player, float time, ServiceEvents& out,
                                 const char* how)
{
    // Fleeing and eluding: stars at once, and the plate goes on the hot sheet.
    const int stars = (m_stop.highRisk || m_record.fledStops() > 0) ? 2 : 1;
    m_record.fled(time);
    if (m_stop.carId)
        m_record.wantCar(m_stop.carId);
    m_fledActive = true;
    crime(stars, player.feet, time, player.description, true);
    say(out, std::string("You ") + how + ": failure to yield, " + std::to_string(m_wanted.stars()) + (m_wanted.stars() == 1 ? " star" : " stars"));
    const uint32_t seed = m_radioSeed++;
    const services::StreetTravel st = services::streetTravel(w, player.feet, player.velocity);
    std::string where;
    if (glm::length(xz(player.velocity)) > 2.0f)
        where = std::string(compassName(player.velocity.x, player.velocity.z)) + "bound";
    if (!st.street.empty())
        where += (where.empty() ? "on " : " on ") + st.street + (st.toward.empty() ? "" : " toward " + st.toward);
    if (where.empty())
        where = services::radioPlace(w, player.feet);
    const bool onFoot = !player.car;
    std::string line = callsign(u) +
                       (onFoot ? std::string(radio::pick(seed, {" reports the driver bailed out and is running. Foot pursuit, ",
                                                                " advises the driver fled on foot, "}))
                               : std::string(radio::pick(seed, {" advises the vehicle is failing to yield. Now in pursuit, ",
                                                                " reports the driver took off from the stop. In pursuit, "}))) +
                       where + ". " +
                       (onFoot ? std::string("Units in the area, respond to assist.")
                               : "All units, " + stopCarText(player, time) + ", Kaskaw plate " + radio::phoneticPlate(m_stop.plate) +
                                     ". Respond to assist.");
    dispatchSays(time + 0.4f, line, true);
    m_stop.seen.push_back({law::Offence::FailToYield, time, player.feet, 0, 0});
    endStop(nullptr, time);
    joinManhunt(w, *m_traffic, u, time);
    if (!onFoot && !u.crewOut)
        u.phase = ServiceUnit::Phase::Pursuit; // already right behind him
}

void EmergencyServices::stopUnit(const World& w, TrafficSystem& traffic, PedestrianSystem& people, const PlayerStatus& player,
                                 ServiceUnit& u, float time, float dt, ServiceEvents& out)
{
    TrafficAgent* a = traffic.findAgent(u.agent);
    if (!a) {
        endStop(&u, time);
        return;
    }
    TrafficStop& st = m_stop;
    st.phaseTime += dt;
    const glm::vec3 me = a->car ? a->car->current.position : a->position;
    const glm::quat myRot = a->car ? a->car->current.rotation : glm::angleAxis(a->yaw, glm::vec3(0, 1, 0));
    const bool inCar = player.car != nullptr && player.car->id == st.carId;
    if (inCar) {
        st.carAt = player.car->current.position;
        st.carRot = player.car->current.rotation;
    }
    const float speed = glm::length(xz(player.velocity));
    const glm::vec3 carFwd = st.carRot * glm::vec3(0, 0, 1);
    auto command = [&](const std::string& c) {
        st.command = c;
        st.commandAt = time;
        say(out, "Officer: \"" + c + "\"");
    };
    auto go = [&](SP p) {
        st.phase = p;
        st.phaseTime = 0.0f;
    };

    // The plate check comes back a few seconds in.
    if (!st.plateBack && time - st.since > 3.5f) {
        st.plateBack = true;
        st.stolen = m_record.stolen(st.carId, time);
        st.warrant = m_record.carWanted(st.carId) || (m_record.warrant() && player.carOwned);
        st.highRisk = st.stolen || st.warrant;
        const uint32_t seed = m_radioSeed++;
        const CarDesign& cd = carCatalogue()[size_t(std::clamp(st.carModel, 0, int(carCatalogue().size()) - 1))];
        const std::string model = cd.make + " " + cd.model;
        std::string line = callsign(u) + ", your plate, " + radio::phoneticPlate(st.plate) + ", comes back to a " + model;
        if (st.stolen)
            line += radio::pick(seed, {". It's reported stolen. Use caution, possible felony stop.", ", reported stolen out of Crook County. Use caution."});
        else if (m_record.carWanted(st.carId))
            line += ". That vehicle fled a traffic stop. Use caution, possible felony stop.";
        else if (st.warrant)
            line += ". Registered owner has an outstanding warrant, " + m_record.warrantFor() + ". Use caution.";
        else
            line += radio::pick(seed, {". Clear and valid, no wants, no warrants.", ", current registration, no wants."});
        dispatchSays(time, line, st.highRisk);
        if (st.highRisk)
            st.prompt = "FELONY STOP";
    }
    // The chirp of the siren when the lights go on; the full siren if he doesn't stop.
    const bool fullSiren = st.sirenOn < -1.5f;
    u.siren = st.phase == SP::Lights && (fullSiren || time - st.sirenOn < 1.0f);
    u.lights = true;
    a->lightsOn = true;

    // Leaving: drove off from a stopped stop, or walked off.
    if (st.phase != SP::Lights && st.phase != SP::Done) {
        if (inCar && speed > 4.0f && flatDistance(st.carAt, me) > 16.0f) {
            fleeStop(w, u, player, time, out, "drove off from the traffic stop");
            return;
        }
        if (!player.car && player.onFoot && flatDistance(player.feet, st.carAt) > 14.0f && speed > 2.5f) {
            fleeStop(w, u, player, time, out, "ran from the traffic stop");
            return;
        }
        if (player.car && player.car->id != st.carId) {
            fleeStop(w, u, player, time, out, "took another car from the traffic stop");
            return;
        }
        if (player.weaponOut) {
            // A gun at a traffic stop: that's not a traffic stop any more.
            crime(3, player.feet, time, player.description, true);
            command("Gun! Drop the gun! Drop it now!");
            return; // enforceTraffic hands the stop over to the manhunt next step
        }
    }

    // The two officers once they're out: contact (to the window) and cover (by the cruiser).
    Pedestrian* contact = u.crewOut && !u.crew.empty() ? people.find(u.crew[0]) : nullptr;
    Pedestrian* cover = u.crewOut && u.crew.size() > 1 ? people.find(u.crew[1]) : nullptr;
    const CarModelData& pm = m_models[size_t(m_policeModel)];
    const CarModelData& cm = m_models[size_t(std::clamp(st.carModel, 0, int(m_models.size()) - 1))];
    {
        // Behind the driver's door, a step out from it (the B-pillar).
        glm::vec3 local = cm.driverDoor;
        local.x += local.x >= 0.0f ? 0.35f : -0.35f;
        local.z -= 0.6f;
        st.window = st.carAt + st.carRot * local;
    }
    const glm::vec3 myDoor = me + myRot * pm.driverDoor;
    const glm::vec3 coverSpot = me + myRot * glm::vec3(-pm.driverDoor.x - 0.4f, 0.0f, pm.driverDoor.z);
    auto walk = [&](Pedestrian* p, const glm::vec3& to, float pace, Pedestrian::Action act, bool face) {
        if (!p || p->state != Pedestrian::State::Responding)
            return false;
        p->orders.hasGoal = flatDistance(p->position, to) > 0.5f;
        p->orders.goal = xz(to);
        p->orders.speed = pace;
        p->orders.arriveWithin = 0.4f;
        p->orders.action = act;
        p->orders.hasFace = face;
        p->orders.face = player.chest;
        return flatDistance(p->position, to) < 0.8f;
    };
    auto officersDown = [&]() {
        return (!contact || contact->state != Pedestrian::State::Responding) && (!cover || cover->state != Pedestrian::State::Responding);
    };
    if (u.crewOut && officersDown()) {
        endStop(&u, time); // knocked down, hurt: the fight code and the manhunt take it from here
        return;
    }
    // Cuffing (an arrest at the window or the end of a felony stop): Teo has to be out, near, and not running.
    auto cuff = [&](float within) {
        // The contact officer makes the arrest; if he's been knocked down (a car shoved
        // into him, a fight), his partner on cover steps in and does it.
        Pedestrian* arrester = contact && contact->state == Pedestrian::State::Responding ? contact
                             : cover && cover->state == Pedestrian::State::Responding   ? cover
                                                                                        : contact;
        if (!arrester || player.car || flatDistance(arrester->position, player.feet) > within)
            return false;
        // To his side, not into him (a person can't walk into the spot he's standing on, or
        // through the car he just got out of: they'd circle).
        // Next to the stopped car he's just out of: from behind him (the open door is ahead of him).
        const bool byCar = flatDistance(player.feet, st.carAt) < 4.0f;
        const glm::vec3 away = arrester->position - player.feet;
        const float awayLen = glm::length(glm::vec2(away.x, away.z));
        const glm::vec3 beside = byCar ? player.feet - carFwd * 0.9f
                                       : player.feet + (awayLen > 0.01f ? away * (0.8f / awayLen) : glm::vec3(0.8f, 0.0f, 0.0f));
        walk(arrester, beside, 2.4f, Pedestrian::Action::Cuff, true);
        // Held off a little (the car, a wreck, a pole in the way of the spot beside him):
        // after a few seconds of trying, an arm's length further does it.
        st.cuffTrying += dt;
        const float reach = 2.0f + std::clamp((st.cuffTrying - 6.0f) * 0.15f, 0.0f, 1.3f);
        if (flatDistance(arrester->position, player.feet) < reach && speed < 2.0f)
            st.cuffing += dt;
        else
            st.cuffing = std::max(0.0f, st.cuffing - dt);
        if (st.cuffing < 2.5f || !arrests)
            return false;
        // Booked: the warrant's served, the fines fold into the bail.
        out.busted = true;
        out.bail = m_record.booked(st.verdict.kind == law::Verdict::Kind::Arrest ? st.verdict.fine : 0, era::price(500, (m_world ? m_world->settings().year : 0)));
        m_lastVerdict = st.verdict;
        if (m_lastVerdict.kind != law::Verdict::Kind::Arrest) {
            m_lastVerdict.kind = law::Verdict::Kind::Arrest;
            m_lastVerdict.reason = st.stolen ? law::info(law::Offence::StolenCar).name : law::info(law::Offence::Warrant).name;
            m_lastVerdict.lines = {m_lastVerdict.reason};
        }
        m_lastVerdictAt = time;
        say(out, "Busted: " + m_lastVerdict.reason + ". Taken to " + u.homeName);
        dispatchSays(time, callsign(u) + radio::pick(m_radioSeed++, {" has one in custody from the traffic stop. Code four.",
                                                                            " advises one in custody, code four. Transporting."}));
        standDown();
        return true;
    };

    switch (st.phase) {
    case SP::Lights: {
        st.prompt = st.highRisk ? "FELONY STOP: pull over" : "PULL OVER";
        a->hold = false;
        a->orders.active = true;
        a->orders.chase = true;
        a->orders.destination = xz(st.carAt - carFwd * 5.0f);
        a->orders.targetVelocity = xz(player.velocity);
        if (time - a->lastReplan > 3.0f) {
            traffic.setDestination(w, *a, a->orders.destination);
            a->orders.chase = true;
            a->lastReplan = time;
        }
        if (!inCar) {
            // Out of the car already: the officers get out too.
            go(st.highRisk ? SP::HighRisk : SP::Stopped);
            break;
        }
        st.stillFor = speed < 1.2f ? st.stillFor + dt : 0.0f;
        if (st.stillFor > 1.2f) {
            go(SP::Stopped);
            break;
        }
        // Not slowing: the full siren.
        if (st.phaseTime > 7.0f && !fullSiren && speed > 0.6f * std::max(st.speedWhenLit, 6.0f)) {
            st.sirenOn = -2.0f;
            command("Pull the vehicle over! Pull over now!");
        }
        // Flooring it: much faster than when lit up, getting well away, or ignoring it for too long.
        const float away = flatDistance(me, st.carAt);
        if ((st.phaseTime > 2.0f && speed > std::max(st.speedWhenLit * 1.3f, 20.0f)) || away > 150.0f || (st.phaseTime > 25.0f && speed > 3.0f)) {
            fleeStop(w, u, player, time, out, "floored it");
            return;
        }
        break;
    }
    case SP::Stopped: {
        st.prompt = st.highRisk ? "FELONY STOP" : "Pulled over: wait for the officer (or floor it)";
        a->orders.chase = true;
        a->orders.destination = xz(st.carAt - carFwd * 5.0f);
        a->orders.targetVelocity = {0.0f, 0.0f};
        if ((st.plateBack && a->speed < 0.8f && st.phaseTime > 1.0f && flatDistance(me, st.carAt) < 16.0f) || st.phaseTime > 10.0f) {
            a->hold = true;
            a->orders.chase = false;
            u.phase = ServiceUnit::Phase::OnScene;
            crewOut(w, traffic, people, u);
            if (st.highRisk) {
                go(SP::HighRisk);
                st.commands = 1;
                command("Driver! Turn off the engine!");
            } else {
                go(SP::Approach);
            }
        }
        break;
    }
    case SP::Approach: {
        st.prompt = "Officer approaching";
        walk(cover, coverSpot, 1.4f, Pedestrian::Action::None, true);
        if (walk(contact, st.window, 1.5f, Pedestrian::Action::None, flatDistance(contact ? contact->position : me, st.window) < 3.0f) ||
            st.phaseTime > 25.0f) {
            go(SP::Window);
            command(radio::pick(m_radioSeed++, {"Licence and registration, please.", "Evening. Do you know why I stopped you? Licence and registration.",
                                                "Driver's licence and proof of insurance, please."}));
        }
        if (!player.car && contact && flatDistance(player.feet, contact->position) > 4.0f && st.phaseTime > 2.0f && st.commandAt < time - 4.0f)
            command("Get back in the vehicle!");
        break;
    }
    case SP::Window: {
        st.prompt = "Officer at your window";
        walk(cover, coverSpot, 1.4f, Pedestrian::Action::None, true);
        walk(contact, st.window, 1.2f, Pedestrian::Action::Talk, true);
        if (!st.decided && st.phaseTime > 1.5f) {
            // A look inside: what the officer finds.
            st.found.clear();
            if (st.stolen)
                st.found.push_back(law::Offence::StolenCar);
            if (st.warrant || m_record.warrant())
                st.found.push_back(law::Offence::Warrant);
            if (player.intoxication >= 0.35f)
                st.found.push_back(law::Offence::DUI);
            // Probable cause to search: impaired, or the smell of it, or a long record.
            const bool search = player.intoxication >= 0.15f || m_record.priors(time) >= 2.0f;
            if (search && player.drugs)
                st.found.push_back(law::Offence::Drugs);
            if (player.gunInCar)
                st.found.push_back(law::Offence::Weapon);
            st.verdict = law::decide(st.seen, st.found, m_record, time);
            if (st.verdict.fine > 0)
                st.verdict.fine = era::price(st.verdict.fine, (m_world ? m_world->settings().year : 0));
            st.decided = true;
            if (search && st.verdict.kind != law::Verdict::Kind::Arrest)
                command("I'm going to have a look in the car. Keep your hands on the wheel.");
        }
        if (st.decided && st.phaseTime > 4.0f) {
            if (st.verdict.kind == law::Verdict::Kind::Arrest) {
                go(SP::StepOut);
                command("Step out of the vehicle for me. Keep your hands where I can see them.");
                dispatchSays(time + 0.5f, callsign(u) + " is requesting a transport unit, one under arrest. " + st.verdict.reason + ".");
            } else {
                go(SP::Writing);
                command(st.verdict.kind == law::Verdict::Kind::Ticket ? "Wait here." : "Sit tight, I'll be right back.");
            }
        }
        break;
    }
    case SP::Writing: {
        st.prompt = "The officer is writing you up (or floor it)";
        walk(cover, coverSpot, 1.4f, Pedestrian::Action::None, true);
        if (walk(contact, myDoor, 1.5f, Pedestrian::Action::Notepad, false)) {
            if (contact)
                contact->orders.action = Pedestrian::Action::Notepad;
            if (st.phaseTime > 9.0f)
                go(SP::Return);
        } else if (st.phaseTime > 30.0f) {
            go(SP::Return);
        }
        break;
    }
    case SP::Return: {
        st.prompt = "Officer coming back";
        walk(cover, coverSpot, 1.4f, Pedestrian::Action::None, true);
        if (walk(contact, st.window, 1.5f, Pedestrian::Action::None, false) || st.phaseTime > 25.0f) {
            go(SP::Handing);
            command(st.verdict.kind == law::Verdict::Kind::Ticket
                        ? radio::pick(m_radioSeed++, {"Here's your citation. Slow it down out there.", "Sign here. Your court date's on the back. Drive safe."})
                        : radio::pick(m_radioSeed++, {"I'm letting you go with a warning this time. Get that fixed.",
                                                      "Consider this a warning. Have a good one."}));
        }
        break;
    }
    case SP::Handing: {
        st.prompt = st.verdict.kind == law::Verdict::Kind::Ticket ? "Taking the ticket" : "A warning";
        walk(contact, st.window, 1.2f, Pedestrian::Action::Talk, true);
        if (st.phaseTime > 2.5f) {
            if (st.verdict.kind == law::Verdict::Kind::Ticket) {
                out.ticket = st.verdict.fine;
                m_record.ticket(st.verdict.fine, time);
                m_record.crime(0, time);
                say(out, "Ticket: $" + std::to_string(st.verdict.fine));
            } else {
                say(out, "Let off with a warning");
            }
            m_lastVerdict = st.verdict;
            m_lastVerdictAt = time;
            dispatchSays(time + 0.5f, callsign(u) + radio::pick(m_radioSeed++, {" is clear from the traffic stop, ", " is back in service from the stop, "}) +
                                          (st.verdict.kind == law::Verdict::Kind::Ticket ? "one citation issued." : "verbal warning."));
            endStop(&u, time);
            u.phase = ServiceUnit::Phase::OnScene; // patrolUnit walks them back to the car
        }
        break;
    }
    case SP::StepOut: {
        st.prompt = "Step out of the car (F), or floor it";
        walk(cover, coverSpot + glm::vec3(0.0f), 1.4f, Pedestrian::Action::PistolLow, true);
        if (inCar) {
            walk(contact, st.window, 1.2f, Pedestrian::Action::None, true);
            if (st.phaseTime > 10.0f && st.commands == 0) {
                st.commands = 1;
                command("Out of the car. Now!");
            }
            if (st.phaseTime > 20.0f && arrests) {
                // Pulled out of the car.
                st.cuffing = 3.0f;
                out.busted = true;
                out.bail = m_record.booked(st.verdict.fine, era::price(500, (m_world ? m_world->settings().year : 0)));
                m_lastVerdict = st.verdict;
                m_lastVerdictAt = time;
                say(out, "Busted: " + st.verdict.reason + ". Taken to " + u.homeName);
                dispatchSays(time, callsign(u) + " has one in custody. Code four.");
                standDown();
                return;
            }
        } else if (cuff(18.0f)) { // (out of the car: the contact officer comes to him, wherever the stop left them)
            return;
        }
        break;
    }
    case SP::HighRisk: {
        st.prompt = "FELONY STOP: get out with your hands up (F), or floor it";
        // Behind their doors, guns on the car.
        walk(contact, myDoor + myRot * glm::vec3(0.4f, 0.0f, 0.3f), 2.0f, Pedestrian::Action::AimPistol, true);
        walk(cover, coverSpot + myRot * glm::vec3(-0.2f, 0.0f, 0.3f), 2.0f, Pedestrian::Action::AimPistol, true);
        static const char* kCommands[] = {"Driver! Turn off the engine!", "Driver! Show me your hands out the window!",
                                          "Driver! Step out of the vehicle, slowly!", "Walk backwards toward my voice!",
                                          "Get down on your knees!"};
        const int due = std::min(3, 1 + int(st.phaseTime / 3.5f));
        if (inCar && due > st.commands) {
            st.commands = due;
            command(kCommands[due - 1]);
        }
        if (!inCar) {
            if (st.commands < 4 && st.commandAt < time - 3.0f) {
                st.commands = 4;  // (once he's out)
                command(kCommands[flatDistance(player.feet, me) > 9.0f ? 3 : 4]);
            }
            // Standing still out of the car (or coming back to them): they go up and cuff him.
            if (speed < 1.0f || flatDistance(player.feet, me) < 8.0f) {
                if (cuff(30.0f))
                    return;
            }
        } else if (st.phaseTime > 40.0f && arrests) {
            command("Last warning! Out of the car!");
            st.phaseTime = 20.0f;
        }
        break;
    }
    default:
        break;
    }
}

} // namespace sandbox
