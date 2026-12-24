// The Dept. of Transportation's pothole crews and Animal Care & Control
// (city/CityServices.h). Split from CityServices.cpp to keep that file to the
// Streets & Sanitation side of things.
//
// Pothole crew, as Chicago's CDOT runs them: a hot-patch truck parks just
// short of the hole, amber beacons and the arrow board on; one worker sets a
// taper of cones behind it to close the lane and then flags the traffic
// squeezing past; the other shovels hot asphalt from the hot box at the back
// of the truck, carries it to the hole, rakes it in (three loads) and sweeps
// it down. Then the cones come back up and they drive off. Out of sight the
// city fixes potholes on the clock, three to six days after they open.
//
// Animal control: a dog whose owner is dead or lying hurt for a while gets a
// kennel van. The officer walks up, crouches to calm it, slips the catch pole
// on and walks it back to the van.

#include "CityServices.h"

#include "../Random.h"

#include <cstdio>
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::city {

namespace {

constexpr uint32_t kCityUnitBase = 0x20000000u; // as CityServices.cpp

glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }
glm::vec2 forwardOf(float yaw) { return {std::sin(yaw), std::cos(yaw)}; }

void goTo(Pedestrian& p, glm::vec2 goal, float speed, float within = 0.35f)
{
    p.orders.goal = goal;
    p.orders.hasGoal = true;
    p.orders.speed = speed;
    p.orders.arriveWithin = within;
}

void faceTo(Pedestrian& p, glm::vec2 at)
{
    p.orders.face = {at.x, p.position.y + 1.0f, at.y};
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

bool near(const Pedestrian& p, glm::vec2 at, float within) { return glm::length(flat(p.position) - at) < within; }

// Stages of a pothole worker's job.
enum ConeStage { SetCones, Flag, PickUp, ConeBoard, ConeDone };
enum PatchStage { WaitCones = 10, ToHotBox, Load, Carry, Rake, Tamp, PatchBoard, PatchDone };
// ... and the animal control officer's.
enum DogStage { ToDog = 20, Calm, Lead, Load2, DogBoard, DogDone };
// ... and when it's roadkill they've come for (wildlife W6).
enum CarcassStage { ToCarcass = 30, Gloves, DragIt, LoadIt, CarcassBoard };

} // namespace

// ---- Potholes ------------------------------------------------------------------------------

const std::vector<Pothole>& CityServices::potholes(const World& w, int bx, int bz) const
{
    const uint64_t key = blockKey(bx, bz);
    auto it = m_potholeCache.find(key);
    if (it != m_potholeCache.end())
        return it->second;
    if (m_potholeCache.size() > 4000)
        m_potholeCache.clear();
    std::vector<Pothole> list;
    potholesForBlock(w, bx, bz, list);
    return m_potholeCache.emplace(key, std::move(list)).first->second;
}

bool CityServices::potholeOpen(const World&, const Pothole& p) const
{
    if (p.frost > m_potholeSeason)
        return false; // spring S9: still sound (or not pothole season)
    const PotholeTimes t = potholeTimes(p.id, m_clock);
    const int day = dayIndex(m_clock);
    if (day < t.openDay)
        return false; // last cycle's patch
    const uint64_t key = potholeKey(p.id, t.cycle);
    if (m_potholesFixed.count(key))
        return false;
    const bool due = day > t.fixDay || (day == t.fixDay && m_hour >= t.fixHour);
    if (!due)
        return true;
    // Due: out of sight a crew came on time; in sight it waits for a real one.
    return m_potholesWatched.count(key) != 0 || m_potholesClaimed.count(key) != 0;
}

bool CityServices::potholeUnder(const World& w, glm::vec2 at, float& depth) const
{
    if (!enabled)
        return false;
    const int bx = w.blockX(at.x), bz = w.blockZ(at.y);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            for (const Pothole& p : potholes(w, bx + dx, bz + dz)) {
                const float d = glm::length(p.at - at);
                if (d > p.radius || !potholeOpen(w, p))
                    continue;
                // A crew's patch fills it as they go.
                float fill = 0.0f;
                for (const auto& c : m_crews)
                    if (c->kind == CrewKind::Pothole && c->pothole == p.id)
                        fill = c->patch;
                depth = p.depth * (1.0f - fill) * (1.0f - 0.5f * d / p.radius);
                return depth > 0.005f;
            }
    return false;
}

void CityServices::watchPotholes(const World& w, const CityInput& in)
{
    const glm::vec2 me = flat(in.player);
    const float r = noticeRange;
    std::unordered_set<uint64_t> seen;
    const int day = dayIndex(m_clock);
    for (int bz = w.blockZ(me.y - r); bz <= w.blockZ(me.y + r); ++bz)
        for (int bx = w.blockX(me.x - r); bx <= w.blockX(me.x + r); ++bx)
            for (const Pothole& p : potholes(w, bx, bz)) {
                if (glm::length(p.at - me) > r)
                    continue;
                const PotholeTimes t = potholeTimes(p.id, m_clock);
                if (day < t.openDay)
                    continue;
                const uint64_t key = potholeKey(p.id, t.cycle);
                const bool due = day > t.fixDay || (day == t.fixDay && m_hour >= t.fixHour);
                // Just come into view after its crew was due: they came while you were away.
                if (due && !m_potholesWatched.count(key) && !m_potholesClaimed.count(key))
                    m_potholesFixed.insert(key);
                seen.insert(key);
            }
    m_potholesWatched.swap(seen);
}

void CityServices::roadDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people)
{
    if (m_hour < kRoadShiftStart || m_hour >= kRoadShiftEnd || crewsOut(CrewKind::Pothole) > 0)
        return;
    const glm::vec2 me = flat(in.player);
    const int day = dayIndex(m_clock);
    const Pothole* best = nullptr;
    float bestD = 1e30f;
    for (int bz = w.blockZ(me.y - noticeRange); bz <= w.blockZ(me.y + noticeRange); ++bz)
        for (int bx = w.blockX(me.x - noticeRange); bx <= w.blockX(me.x + noticeRange); ++bx)
            for (const Pothole& p : potholes(w, bx, bz)) {
                const PotholeTimes t = potholeTimes(p.id, m_clock);
                const uint64_t key = potholeKey(p.id, t.cycle);
                if (!m_potholesWatched.count(key) || m_potholesFixed.count(key) || m_potholesClaimed.count(key))
                    continue;
                if (day < t.fixDay || (day == t.fixDay && m_hour < t.fixHour))
                    continue;
                const float d = glm::length(p.at - me);
                if (d < bestD) {
                    bestD = d;
                    best = &p;
                }
            }
    if (best) {
        const Pothole hole = *best; // (the cache may move while the crew is set up)
        startPotholeCrew(w, traffic, people, hole);
    }
}

bool CityServices::sendPotholeCrew(const World& w, TrafficSystem& traffic, PedestrianSystem& people, glm::vec2 at)
{
    const Pothole* best = nullptr;
    float bestD = 1e30f;
    const float r = 200.0f;
    for (int bz = w.blockZ(at.y - r); bz <= w.blockZ(at.y + r); ++bz)
        for (int bx = w.blockX(at.x - r); bx <= w.blockX(at.x + r); ++bx)
            for (const Pothole& p : potholes(w, bx, bz)) {
                const PotholeTimes t = potholeTimes(p.id, m_clock);
                const uint64_t key = potholeKey(p.id, t.cycle);
                if (m_potholesClaimed.count(key) || !potholeOpen(w, p))
                    continue;
                const float d = glm::length(p.at - at);
                if (d < bestD) {
                    bestD = d;
                    best = &p;
                }
            }
    if (!best) {
        // None open near here: the nearest one at all breaks open now (dev menu, tests).
        for (int bz = w.blockZ(at.y - r); bz <= w.blockZ(at.y + r); ++bz)
            for (int bx = w.blockX(at.x - r); bx <= w.blockX(at.x + r); ++bx)
                for (const Pothole& p : potholes(w, bx, bz)) {
                    const PotholeTimes t = potholeTimes(p.id, m_clock);
                    if (m_potholesClaimed.count(potholeKey(p.id, t.cycle)))
                        continue;
                    const float d = glm::length(p.at - at);
                    if (d < bestD) {
                        bestD = d;
                        best = &p;
                    }
                }
    }
    if (!best)
        return false;
    const Pothole hole = *best;
    return startPotholeCrew(w, traffic, people, hole);
}

bool CityServices::startPotholeCrew(const World& w, TrafficSystem& traffic, PedestrianSystem&, const Pothole& hole)
{
    if (m_roadModel < 0)
        return false;
    const PotholeTimes t = potholeTimes(hole.id, m_clock);
    const uint64_t key = potholeKey(hole.id, t.cycle);
    m_potholesFixed.erase(key); // (sent by hand to one already filled: it's broken open again)
    const FaceGeometry g = faceGeometry(w, hole.face);
    const float truckHalf = 4.35f; // (the WP Patcher is 8.7 m)
    // The truck stops a couple of metres short of the hole, in the lane.
    const float stopAlong = std::max(truckHalf + 1.0f, hole.along - 2.5f - truckHalf);
    const glm::vec2 target = g.lane(stopAlong);
    glm::vec2 away = -g.drive;
    const glm::vec2 from = target + away * 170.0f;
    Crew& c = newCrew(CrewKind::Pothole);
    TrafficAgent* a = traffic.spawnService(w, m_roadModel, 0, from, target, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    c.pothole = hole.id;
    c.potholeKey = key;
    c.holeAt = hole.at;
    c.holeRadius = hole.radius;
    c.face = hole.face;
    c.along = stopAlong;
    // The cones: a taper behind the truck from the kerb side out to the lane line, two by the hole.
    const float rear = stopAlong - truckHalf;
    const float laneOut = g.kerbToLane + 1.5f;
    for (int k = 0; k < 4; ++k) {
        const float along = rear - 18.0f + float(k) * 5.0f;
        const float lateral = g.kerbToLane - 1.0f + (laneOut - (g.kerbToLane - 1.0f)) * float(k + 1) / 4.0f;
        c.coneSpots.push_back(g.from + g.drive * std::max(0.5f, along) + g.out * lateral);
    }
    c.coneSpots.push_back(g.from + g.drive * (hole.along + 1.6f) + g.out * laneOut);
    c.coneSpots.push_back(g.from + g.drive * (hole.along + 3.0f) + g.out * (g.kerbToLane + 0.4f));
    // The flagger stands on the lane line at the start of the taper, facing oncoming traffic.
    c.flagSpot = g.from + g.drive * std::max(0.5f, rear - 20.0f) + g.out * (laneOut + 0.6f);
    c.flagFace = c.flagSpot - g.drive * 10.0f;
    m_potholesClaimed.insert(key);
    a->lightsOn = true;
    a->orders.speedCap = 10.0f;
    a->orders.pullOver = 0.0f;
    traffic.setDestination(w, *a, target, true);
    return true;
}

size_t CityServices::tendCrew(Crew& c, PedestrianSystem& people, glm::vec2 base)
{
    size_t onJob = 0;
    for (size_t i = 0; i < c.people.size();) {
        Pedestrian* p = people.find(c.people[i]);
        // (Knocked down isn't gone: they get up, calm down and come back to the job.)
        const bool gone = !p || p->wounds.dead || p->state == Pedestrian::State::Carried || (p->state == Pedestrian::State::Down && p->injury > 0.5f) ||
                          glm::length(flat(p->position) - base) > 150.0f;
        if (gone) {
            std::printf("[city] %s %u lost a worker: %s\n", crewName(c.kind), c.id,
                        !p ? "gone" : p->wounds.dead ? "dead" : p->state == Pedestrian::State::Carried ? "carried off" : p->state == Pedestrian::State::Down ? "badly hurt" : "too far off");
            if (p)
                p->keep = false, p->riding = false;
            c.people.erase(c.people.begin() + std::ptrdiff_t(i));
            c.jobs.erase(c.jobs.begin() + std::ptrdiff_t(i));
            continue;
        }
        if (!working(p)) {
            p->activity = motion::Activity::None;
            const bool calm = (p->state == Pedestrian::State::Walking || p->state == Pedestrian::State::Idle ||
                               p->state == Pedestrian::State::WaitingToCross || p->state == Pedestrian::State::Crossing) &&
                              p->sinceScare > 6.0f;
            if (calm && c.phase != Crew::Phase::Leaving) {
                p->state = Pedestrian::State::Responding;
                p->orders = {};
                p->keep = true;
            }
        }
        onJob += working(p) ? 1 : 0;
        ++i;
    }
    return onJob;
}

void CityServices::stepPothole(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    if (!a) {
        for (uint32_t id : c.people)
            if (Pedestrian* p = people.find(id); p && p->state == Pedestrian::State::Responding) {
                p->keep = false;
                p->state = Pedestrian::State::Walking;
                p->orders = {};
                p->activity = motion::Activity::None;
            }
        c.people.clear();
        c.conesOut = 0;
        if (c.phase != Crew::Phase::Leaving)
            m_potholesClaimed.erase(c.potholeKey);
        c.phase = Crew::Phase::Leaving;
        return;
    }
    if (c.phase == Crew::Phase::Leaving) {
        a->hold = false;
        a->orders.active = false;
        a->lightsOn = false;
        return;
    }
    const FaceGeometry g = faceGeometry(w, c.face);
    if (c.phase == Crew::Phase::Driving) {
        // (Boxed in near the spot, or shunted in a crash on the way: they get out where they are.)
        c.phaseTime += dt;
        if (!a->arrived && !(c.phaseTime > 150.0f && a->speed < 0.5f && glm::length(flat(a->position) - c.holeAt) < 40.0f))
            return;
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        // Out of the cab on the kerb side.
        const ResponderLook looks[2] = {ResponderLook::RoadCrew, ResponderLook::RoadCrewFemale};
        const glm::vec2 f = forwardOf(a->yaw), toKerb = -g.out;
        for (int k = 0; k < 2; ++k) {
            const glm::vec2 at = flat(a->position) + f * (a->halfLength - 1.2f - float(k) * 0.8f) + toKerb * (a->halfWidth + 0.5f);
            if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(looks[(c.id + uint32_t(k)) % 2]),
                                                      glm::vec3(at.x, 0.0f, at.y), a->yaw, kCityUnitBase | c.id)) {
                c.people.push_back(p->id);
                Crew::Job j;
                j.stage = k == 0 ? int(SetCones) : int(WaitCones);
                c.jobs.push_back(j);
            }
        }
        if (c.people.empty()) {
            m_potholesClaimed.erase(c.potholeKey);
            c.phase = Crew::Phase::Leaving;
        }
        return;
    }

    c.phaseTime += dt;
    const size_t onJob = tendCrew(c, people, flat(a->position));
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.lostCrew > 45.0f || c.people.empty()) {
        // Nobody left to finish: the hole waits for another crew (the cones stay till then... no: they're collected).
        c.conesOut = 0;
        m_potholesClaimed.erase(c.potholeKey);
        c.phase = Crew::Phase::Leaving;
        for (uint32_t id : c.people)
            if (Pedestrian* p = people.find(id))
                p->keep = false;
        return;
    }
    const glm::vec2 fwd = forwardOf(a->yaw);
    const glm::vec2 hotBox = flat(a->position) - fwd * (a->halfLength + 0.7f);
    const glm::vec2 door = flat(a->position) + fwd * (a->halfLength - 1.4f) - g.out * (a->halfWidth + 0.5f);
    const glm::vec2 holeSide = c.holeAt - fwd * (c.holeRadius + 0.6f);
    bool patchDone = false;
    for (size_t i = 0; i < c.people.size(); ++i)
        if (c.jobs[i].stage == PatchBoard || c.jobs[i].stage == PatchDone)
            patchDone = true;
    // Someone's on the cones (setting them, flagging or picking them up) and able to work.
    bool coneWorker = false;
    for (size_t i = 0; i < c.people.size(); ++i)
        if ((c.jobs[i].stage == SetCones || c.jobs[i].stage == Flag || c.jobs[i].stage == PickUp) && working(people.find(c.people[i])))
            coneWorker = true;
    // The flagger at their post, slowing traffic past the taper.
    bool flagReady = false;
    for (size_t i = 0; i < c.people.size(); ++i)
        if (c.jobs[i].stage == Flag)
            if (const Pedestrian* f = people.find(c.people[i]); f && working(f) && (glm::length(flat(f->position) - c.flagSpot) < 3.0f || c.jobs[i].time > 30.0f))
                flagReady = true;
    bool allAboard = true;
    for (size_t i = 0; i < c.people.size(); ++i) {
        Pedestrian* p = people.find(c.people[i]);
        Crew::Job& j = c.jobs[i];
        if (p && j.stage == PatchDone && c.conesOut > 0 && !coneWorker) {
            // Back in the cab, but the cones are still out and their partner's gone: out again.
            p->hidden = false;
            j.stage = PickUp;
            j.time = 0.0f;
        }
        if (p && (j.stage == ConeDone || j.stage == PatchDone)) {
            p->hidden = true; // in the cab
            continue;
        }
        if (!working(p)) {
            allAboard = false;
            continue;
        }
        j.time += dt;
        switch (j.stage) {
        // ---- The cone setter, then flagger ----
        case SetCones: {
            if (c.conesOut >= int(c.coneSpots.size())) {
                j.stage = Flag;
                j.time = 0.0f;
                break;
            }
            const glm::vec2 spot = c.coneSpots[size_t(c.conesOut)];
            goTo(*p, spot, 1.6f, 0.6f);
            p->orders.hasFace = false;
            doing(*p, Pedestrian::Action::None);
            // (A spot they can't quite get to, a parked car or a hydrant in the way: set it down
            // close by after a while; they don't stand there for ever.)
            if (near(*p, spot, 0.7f) || (j.time > 15.0f && near(*p, spot, 3.0f)) || j.time > 40.0f) {
                ++c.conesOut;
                j.time = 0.0f;
            }
            break;
        }
        case Flag:
            goTo(*p, c.flagSpot, 1.5f, 0.4f);
            faceTo(*p, c.flagFace);
            {
                // (Boxed in on the way, a car stuck beside the truck: they flag from where they are.)
                const bool there = near(*p, c.flagSpot, 0.6f) || (j.time > 20.0f && near(*p, c.flagSpot, 3.0f)) || j.time > 30.0f;
                doing(*p, there ? Pedestrian::Action::Work : Pedestrian::Action::None,
                      there ? motion::Activity::DirectTraffic : motion::Activity::None);
            }
            if (patchDone) {
                j.stage = PickUp;
                j.time = 0.0f;
            }
            break;
        case PickUp: {
            doing(*p, Pedestrian::Action::None);
            p->orders.hasFace = false;
            if (c.conesOut <= 0) {
                j.stage = ConeBoard;
                j.time = 0.0f;
                break;
            }
            // Last down, first up: from the hole back along the taper.
            const glm::vec2 spot = c.coneSpots[size_t(c.conesOut - 1)];
            goTo(*p, spot, 1.6f, 0.6f);
            if (near(*p, spot, 0.7f) || (j.time > 15.0f && near(*p, spot, 3.0f)) || j.time > 40.0f) {
                --c.conesOut;
                j.time = 0.0f;
            }
            break;
        }
        case ConeBoard:
            goTo(*p, door, 1.6f, 0.5f);
            if (near(*p, door, 0.7f) || j.time > 40.0f) {
                p->hidden = true;
                j.stage = ConeDone;
            }
            break;
        case ConeDone: p->hidden = true; break;

        // ---- The patcher ----
        case WaitCones:
            goTo(*p, hotBox - g.out * 1.0f, 1.4f, 0.5f);
            faceTo(*p, c.holeAt);
            doing(*p, Pedestrian::Action::None);
            // Nobody works in the lane until it's coned off and traffic is being flagged past
            // (or the flagger can't get there: not for ever).
            if ((c.conesOut >= int(c.coneSpots.size()) && flagReady) || j.time > 60.0f || (j.time > 30.0f && !coneWorker)) {
                j.stage = ToHotBox;
                j.time = 0.0f;
            }
            break;
        case ToHotBox:
            goTo(*p, hotBox, 1.5f, 0.45f);
            p->orders.hasFace = false;
            doing(*p, Pedestrian::Action::None);
            // (A car parked tight behind the truck: shovel from as close as they can get,
            // the way the cone worker sets a cone down near a spot they can't reach.)
            if (near(*p, hotBox, 0.6f) || (j.time > 15.0f && near(*p, hotBox, 3.5f))) {
                j.stage = Load;
                j.time = 0.0f;
            }
            break;
        case Load:
            // Shovelling hot patch out of the box's back door.
            faceTo(*p, flat(a->position));
            p->orders.hasGoal = false;
            doing(*p, Pedestrian::Action::Work, motion::Activity::Rake);
            if (j.time > 3.0f) {
                j.stage = Carry;
                j.time = 0.0f;
            }
            break;
        case Carry:
            goTo(*p, holeSide, 1.2f, 0.4f);
            p->orders.hasFace = false;
            doing(*p, Pedestrian::Action::Carry);
            // (Something in the way of the exact spot, a wreck or a parked car: tip the
            // shovelful in from as close as they can get, as at the hot box.)
            if (near(*p, holeSide, 0.55f) || (j.time > 12.0f && near(*p, holeSide, 2.2f)) || j.time > 30.0f) {
                j.stage = Rake;
                j.time = 0.0f;
            }
            break;
        case Rake:
            p->orders.hasGoal = false;
            faceTo(*p, c.holeAt);
            doing(*p, Pedestrian::Action::Work, motion::Activity::Rake);
            c.patch = std::min(0.85f, c.patch + dt / 18.0f);
            if (j.time > 6.0f) {
                ++j.count;
                j.time = 0.0f;
                j.stage = j.count >= 3 ? Tamp : ToHotBox;
            }
            break;
        case Tamp:
            // Swept and stamped down: no roller for a pothole, the truck's tyre does the rest.
            p->orders.hasGoal = false;
            faceTo(*p, c.holeAt);
            doing(*p, Pedestrian::Action::Work, motion::Activity::Sweep);
            c.patch = std::min(1.0f, c.patch + dt / 8.0f);
            if (j.time > 8.0f) {
                c.patch = 1.0f;
                if (!m_potholesFixed.count(c.potholeKey)) {
                    m_potholesFixed.insert(c.potholeKey);
                    ++m_potholesFilled;
                }
                j.stage = PatchBoard;
                j.time = 0.0f;
            }
            break;
        case PatchBoard:
            if (c.conesOut > 0 && !coneWorker) {
                // Their partner's not on the job (knocked down, run off): they pick the cones up.
                j.stage = PickUp;
                j.time = 0.0f;
                break;
            }
            doing(*p, Pedestrian::Action::None);
            p->orders.hasFace = false;
            goTo(*p, door, 1.5f, 0.5f);
            if (near(*p, door, 0.7f)) {
                p->hidden = true;
                j.stage = PatchDone;
            }
            break;
        case PatchDone: p->hidden = true; break;
        default: break;
        }
        if (j.stage != ConeDone && j.stage != PatchDone)
            allAboard = false;
    }
    if (allAboard) {
        for (uint32_t id : c.people)
            people.remove(id);
        c.people.clear();
        c.jobs.clear();
        m_potholesClaimed.erase(c.potholeKey);
        c.phase = Crew::Phase::Leaving;
        a->hold = false;
    }
    // The lane's closed from the flagger to just past the hole, from the moment the crew's out
    // of the cab (they walk the taper in the lane setting cones).
    if (c.phase == Crew::Phase::Working && !c.people.empty()) {
        const glm::vec2 last = c.holeAt + g.drive * 2.0f;
        WorkZone z;
        const float a0 = std::min(glm::dot(c.coneSpots.front() - g.from, g.drive), glm::dot(c.flagSpot - g.from, g.drive)) - 1.0f;
        const float a1 = glm::dot(last - g.from, g.drive);
        z.forward = g.drive;
        z.centre = g.lane(0.5f * (a0 + a1));
        z.halfLength = 0.5f * std::max(2.0f, a1 - a0);
        z.halfWidth = 1.5f;
        m_workZones.push_back(z);
    }
}

// ---- Animal control --------------------------------------------------------------------------

void CityServices::animalDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people)
{
    // A dog's been on its own a while (its owner dead, or down and nobody's come): someone calls 311.
    const glm::vec2 me = flat(in.player);
    std::unordered_map<uint32_t, float> alone;
    for (const auto& pp : people.people()) {
        const Pedestrian* p = pp.get();
        const uint32_t id = p->id;
        if (!p->dog || p->dogHandler || m_dogsClaimed.count(id))
            continue;
        const bool lost = p->wounds.dead || p->state == Pedestrian::State::Down || p->state == Pedestrian::State::Carried;
        if (!lost || glm::length(flat(p->position) - me) > crewRange)
            continue;
        auto it = m_dogAlone.find(id);
        alone[id] = (it == m_dogAlone.end() ? 0.0f : it->second) + 1.0f; // (once a second)
    }
    m_dogAlone.swap(alone);
    // Roadkill (wildlife W6): something dead lying in the road a while, someone calls it in.
    std::unordered_map<uint32_t, float> seen;
    for (const CarcassLead& l : in.carcasses) {
        if (m_carcassesClaimed.count(l.id) || glm::length(flat(l.position) - me) > crewRange)
            continue;
        auto it = m_carcassSeen.find(l.id);
        seen[l.id] = (it == m_carcassSeen.end() ? 0.0f : it->second) + 1.0f;
    }
    m_carcassSeen.swap(seen);
    // One van at a time, but a van heading home without the dog (its officer hurt, or scared
    // off) doesn't stop the next call: the dog's still sitting there.
    for (const auto& c : m_crews)
        if (c->kind == CrewKind::AnimalControl && c->phase != Crew::Phase::Leaving)
            return;
    for (const auto& [id, secs] : m_dogAlone)
        if (secs > 40.0f) {
            sendAnimalControl(w, traffic, people, id);
            return;
        }
    // Dead animal pickup runs by day (and the expressways' crews too: the night's kills
    // are found in the morning).
    const double hour = std::fmod(in.clock, 24.0);
    if (hour < 6.0 || hour > 21.0)
        return;
    for (const CarcassLead& l : in.carcasses)
        if (auto it = m_carcassSeen.find(l.id); it != m_carcassSeen.end() && it->second > carcassWait) {
            if (sendCarcassPickup(w, traffic, l))
                return;
            m_carcassesClaimed.insert(l.id); // can't be reached by the van: leave it to the crows
        }
}

bool CityServices::sendCarcassPickup(const World& w, TrafficSystem& traffic, const CarcassLead& lead)
{
    if (m_animalModel < 0 || m_carcassesClaimed.count(lead.id))
        return false;
    const glm::vec2 at = flat(lead.position);
    Face f;
    glm::vec2 target = at;
    if (!faceAt(w, at, f, 30.0f))
        return false; // (the van works the grid's roads)
    const FaceGeometry g = faceGeometry(w, f);
    // Pull up a few metres short of it, so the officer drags it back to the van's tail.
    target = g.lane(std::clamp(glm::dot(at - g.from, g.drive) + 7.0f, 6.0f, g.length() - 6.0f));
    glm::vec2 away = target - flat(m_player);
    if (glm::length(away) < 1.0f)
        away = {1.0f, 0.0f};
    const glm::vec2 from = target + glm::normalize(away) * 160.0f;
    Crew& c = newCrew(CrewKind::AnimalControl);
    TrafficAgent* a = traffic.spawnService(w, m_animalModel, 0, from, target, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    c.carcass = lead.id;
    c.carcassAt = lead.position;
    c.carcassKg = lead.kg;
    m_carcassesClaimed.insert(lead.id);
    a->lightsOn = true;
    a->orders.speedCap = 13.0f;
    a->orders.pullOver = 1.2f;
    a->orders.stopShort = 2.0f;
    traffic.setDestination(w, *a, target, true);
    return true;
}

std::vector<CarcassMove> CityServices::takeCarcassMoves()
{
    std::vector<CarcassMove> out;
    out.swap(m_carcassMoves);
    return out;
}

void CityServices::stepCarcassPickup(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    auto leave = [&]() {
        for (uint32_t id : c.people)
            people.remove(id);
        c.people.clear();
        c.jobs.clear();
        c.phase = Crew::Phase::Leaving;
    };
    if (!a) {
        for (uint32_t id : c.people)
            if (Pedestrian* p = people.find(id); p && p->state == Pedestrian::State::Responding) {
                p->keep = false;
                p->state = Pedestrian::State::Walking;
                p->orders = {};
            }
        c.people.clear();
        c.phase = Crew::Phase::Leaving;
        return;
    }
    if (c.phase == Crew::Phase::Leaving) {
        a->hold = false;
        a->orders.active = false;
        a->lightsOn = false;
        return;
    }
    if (c.phase == Crew::Phase::Driving) {
        c.phaseTime += dt;
        if (!a->arrived && !(c.phaseTime > 120.0f && a->speed < 0.5f && glm::length(flat(a->position) - flat(c.carcassAt)) < 50.0f))
            return;
        if (c.phaseTime > 300.0f && glm::length(flat(a->position) - flat(c.carcassAt)) > 50.0f) {
            c.phase = Crew::Phase::Leaving;
            return;
        }
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        const glm::vec2 f = forwardOf(a->yaw), right{f.y, -f.x};
        const glm::vec2 at = flat(a->position) + f * (a->halfLength - 1.3f) + right * (a->halfWidth + 0.5f);
        if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(ResponderLook::AnimalControl),
                                                  glm::vec3(at.x, 0.0f, at.y), a->yaw, kCityUnitBase | c.id)) {
            c.people.push_back(p->id);
            c.jobs.push_back({});
            c.jobs.back().stage = ToCarcass;
        } else {
            c.phase = Crew::Phase::Leaving;
        }
        return;
    }
    c.phaseTime += dt;
    const size_t onJob = tendCrew(c, people, flat(a->position));
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.people.empty() || c.lostCrew > 45.0f || c.phaseTime > 240.0f) {
        leave();
        return;
    }
    Pedestrian* p = people.find(c.people.front());
    Crew::Job& j = c.jobs.front();
    if (!working(p))
        return; // scared off for now: the carcass isn't going anywhere
    j.time += dt;
    const glm::vec2 f = forwardOf(a->yaw), right{f.y, -f.x};
    const glm::vec2 tail = flat(a->position) - f * (a->halfLength + 1.0f);
    const glm::vec2 door = flat(a->position) + f * (a->halfLength - 1.3f) + right * (a->halfWidth + 0.5f);
    const glm::vec2 body = flat(c.carcassAt);
    switch (j.stage) {
    case ToCarcass: {
        // Round the back of the van, then over to it.
        const glm::vec2 stand = body + glm::normalize(tail - body + glm::vec2(0.001f, 0.0f)) * 0.9f;
        goTo(*p, stand, 1.4f, 0.5f);
        faceTo(*p, body);
        doing(*p, Pedestrian::Action::None);
        if (near(*p, stand, 0.7f) || (j.time > 60.0f && near(*p, body, 3.0f))) {
            j.stage = Gloves;
            j.time = 0.0f;
        }
        break;
    }
    case Gloves:
        // A look at it, gloves on, a hand on the legs.
        p->orders.hasGoal = false;
        faceTo(*p, body);
        doing(*p, Pedestrian::Action::Kneel);
        if (j.time > 4.0f) {
            j.stage = DragIt;
            j.time = 0.0f;
        }
        break;
    case DragIt: {
        // Backwards to the van's tail, the carcass sliding along behind by its legs.
        const float slow = c.carcassKg > 40.0f ? 0.6f : c.carcassKg > 12.0f ? 0.9f : 1.2f;
        goTo(*p, tail, slow, 0.5f);
        faceTo(*p, body);
        doing(*p, Pedestrian::Action::Drag);
        const glm::vec2 me = flat(p->position);
        const glm::vec2 toBody = body - me;
        const float d = glm::length(toBody);
        if (d > 1.0f) {
            const glm::vec2 to = me + toBody / d * 1.0f;
            c.carcassAt = glm::vec3(to.x, c.carcassAt.y, to.y);
            m_carcassMoves.push_back({c.carcass, c.carcassAt, false});
        }
        if (near(*p, tail, 0.7f) || (j.time > 60.0f && near(*p, tail, 4.0f))) {
            j.stage = LoadIt;
            j.time = 0.0f;
        }
        break;
    }
    case LoadIt:
        // Up into the bed of the van (a deer's a heave).
        p->orders.hasGoal = false;
        faceTo(*p, flat(a->position));
        doing(*p, Pedestrian::Action::Kneel);
        if (j.time > (c.carcassKg > 40.0f ? 4.0f : 2.0f)) {
            m_carcassMoves.push_back({c.carcass, c.carcassAt, true});
            ++m_carcassesTaken;
            CityEvent e;
            e.kind = CityEvent::Kind::Message;
            e.position = a->position;
            e.text = "Animal Scare & Control picked up a dead animal off the road";
            m_events.push_back(e);
            j.stage = CarcassBoard;
            j.time = 0.0f;
        }
        break;
    case CarcassBoard:
        doing(*p, Pedestrian::Action::None);
        p->orders.hasFace = false;
        goTo(*p, door, 1.4f, 0.5f);
        if (near(*p, door, 0.7f) || j.time > 30.0f)
            leave();
        break;
    default: break;
    }
}

bool CityServices::sendAnimalControl(const World& w, TrafficSystem& traffic, PedestrianSystem& people, uint32_t ownerId)
{
    const Pedestrian* owner = people.find(ownerId);
    if (!owner || !owner->dog || m_animalModel < 0 || m_dogsClaimed.count(ownerId))
        return false;
    const glm::vec2 dog = flat(owner->dogPos);
    Face f;
    glm::vec2 target = dog;
    if (faceAt(w, dog, f, 30.0f)) {
        const FaceGeometry g = faceGeometry(w, f);
        target = g.lane(std::clamp(glm::dot(dog - g.from, g.drive), 6.0f, g.length() - 6.0f));
    }
    glm::vec2 away = target - flat(m_player);
    if (glm::length(away) < 1.0f)
        away = {1.0f, 0.0f};
    const glm::vec2 from = target + glm::normalize(away) * 160.0f;
    Crew& c = newCrew(CrewKind::AnimalControl);
    TrafficAgent* a = traffic.spawnService(w, m_animalModel, 0, from, target, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    c.dogOwner = ownerId;
    m_dogsClaimed.insert(ownerId);
    a->lightsOn = true;
    a->orders.speedCap = 12.0f;
    a->orders.pullOver = 1.2f;
    a->orders.stopShort = 2.0f;
    traffic.setDestination(w, *a, target, true);
    return true;
}

void CityServices::stepAnimal(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    if (c.carcass) {
        stepCarcassPickup(w, c, traffic, people, dt);
        return;
    }
    TrafficAgent* a = truckOf(traffic, c);
    Pedestrian* owner = people.find(c.dogOwner);
    auto letGo = [&]() {
        if (owner && owner->dogHandler)
            owner->dogHandler = 0;
    };
    if (!a) {
        letGo();
        for (uint32_t id : c.people)
            if (Pedestrian* p = people.find(id); p && p->state == Pedestrian::State::Responding) {
                p->keep = false;
                p->state = Pedestrian::State::Walking;
                p->orders = {};
            }
        c.people.clear();
        c.phase = Crew::Phase::Leaving;
        return;
    }
    if (c.phase == Crew::Phase::Leaving) {
        a->hold = false;
        a->orders.active = false;
        a->lightsOn = false;
        return;
    }
    if (!owner || !owner->dog) {
        // The dog's gone (taken off with its owner's body, or it was never there): nothing to do.
        if (!c.dogAboard) {
            letGo();
            for (uint32_t id : c.people)
                people.remove(id);
            c.people.clear();
            c.phase = Crew::Phase::Leaving;
            return;
        }
    }
    if (c.phase == Crew::Phase::Driving) {
        // (As the pothole crew: stuck close by for a long while, the officer walks from there.
        // Sat in a jam a short walk off, they don't wait it out: the van's left in the lane with
        // its lights going and they walk the rest.)
        c.phaseTime += dt;
        // Close by but going round and round (one-way streets, a turn it can't make, a closed
        // lane) counts the same as sitting in a jam: a minute's walk off, they walk it.
        const float ownerOff = owner ? glm::length(flat(a->position) - flat(owner->position)) : 1e9f;
        c.jammed = a->speed < 1.5f || ownerOff < 60.0f ? c.jammed + dt : std::max(0.0f, c.jammed - dt * 0.5f); // (stop-and-go counts)
        const bool jam = c.jammed > 40.0f && ownerOff < 60.0f;
        if (!a->arrived && !(c.phaseTime > 120.0f && a->speed < 0.5f && ownerOff < 50.0f) && !jam)
            return;
        std::printf("[city] %s %u: parked %.0f m from the dog after %.0f s (%s)\n", crewName(c.kind), c.id, double(ownerOff), double(c.phaseTime),
                    a->arrived ? "there" : jam ? "close by but not getting there: walking it" : "stuck: walking it");
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        const glm::vec2 f = forwardOf(a->yaw), right{f.y, -f.x};
        const glm::vec2 at = flat(a->position) + f * (a->halfLength - 1.3f) + right * (a->halfWidth + 0.5f);
        if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(ResponderLook::AnimalControl),
                                                  glm::vec3(at.x, 0.0f, at.y), a->yaw, kCityUnitBase | c.id)) {
            c.people.push_back(p->id);
            c.jobs.push_back({});
            c.jobs.back().stage = ToDog;
        } else {
            c.phase = Crew::Phase::Leaving;
        }
        return;
    }
    c.phaseTime += dt;
    const size_t onJob = tendCrew(c, people, flat(a->position));
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.people.empty() || c.lostCrew > 45.0f) {
        letGo();
        m_dogsClaimed.erase(c.dogOwner);
        c.phase = Crew::Phase::Leaving;
        return;
    }
    Pedestrian* p = people.find(c.people.front());
    Crew::Job& j = c.jobs.front();
    if (!working(p)) {
        letGo(); // scared off: drops the pole
        if (j.stage == Lead)
            j.stage = ToDog;
        return;
    }
    j.time += dt;
    const glm::vec2 f = forwardOf(a->yaw), right{f.y, -f.x};
    const glm::vec2 kennel = flat(a->position) - f * (a->halfLength + 0.8f) + right * 0.6f;
    const glm::vec2 door = flat(a->position) + f * (a->halfLength - 1.3f) + right * (a->halfWidth + 0.5f);
    switch (j.stage) {
    case ToDog: {
        const glm::vec2 dog = flat(owner->dogPos);
        // Slowly, the last few metres, so it doesn't bolt.
        const float d = glm::length(flat(p->position) - dog);
        goTo(*p, dog, d > 6.0f ? 1.5f : 0.8f, 1.2f);
        faceTo(*p, dog);
        doing(*p, Pedestrian::Action::None);
        if (d < 1.4f) {
            j.stage = Calm;
            j.time = 0.0f;
        }
        break;
    }
    case Calm:
        // Crouched, a hand out, talking to it; then the catch pole goes on.
        p->orders.hasGoal = false;
        faceTo(*p, flat(owner->dogPos));
        doing(*p, Pedestrian::Action::Kneel);
        if (j.time > 5.0f) {
            owner->dogHandler = p->id;
            j.stage = Lead;
            j.time = 0.0f;
        }
        break;
    case Lead:
        goTo(*p, kennel, 1.1f, 0.4f);
        p->orders.hasFace = false;
        doing(*p, Pedestrian::Action::None);
        // (Hemmed in by the van and the dog a step or two short of the back door: load from there.)
        if (near(*p, kennel, 0.6f) || (j.time > 40.0f && near(*p, kennel, 6.0f))) {
            if (!near(*p, kennel, 0.6f))
                std::printf("[city] %s %u: couldn't get right up to the kennel, loading from %.1f m\n", crewName(c.kind), c.id,
                            double(glm::length(flat(p->position) - kennel)));
            j.stage = Load2;
            j.time = 0.0f;
        }
        break;
    case Load2:
        // Into a kennel at the back of the van.
        p->orders.hasGoal = false;
        faceTo(*p, flat(a->position));
        doing(*p, Pedestrian::Action::Kneel);
        if (j.time > 2.5f) {
            owner->dogHandler = 0;
            owner->dog = false;
            c.dogAboard = true;
            ++m_dogsTaken;
            CityEvent e;
            e.kind = CityEvent::Kind::Message;
            e.position = a->position;
            e.text = "Animal Care & Control took the dog to the shelter";
            m_events.push_back(e);
            j.stage = DogBoard;
            j.time = 0.0f;
        }
        break;
    case DogBoard:
        doing(*p, Pedestrian::Action::None);
        p->orders.hasFace = false;
        goTo(*p, door, 1.4f, 0.5f);
        if (near(*p, door, 0.7f) || j.time > 30.0f) {
            for (uint32_t id : c.people)
                people.remove(id);
            c.people.clear();
            c.jobs.clear();
            c.phase = Crew::Phase::Leaving;
        }
        break;
    default: break;
    }
}

} // namespace sandbox::city
