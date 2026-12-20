// ComEdy Electric's line crews, and the Bureau of Rodent Relations
// (city/CityServices.h).
//
// Line crews work the overhead lines on the wooden poles that run along the
// streets of the industrial and bungalow districts (PowerLines.h): each pole
// has line work booked now and then (a cracked crossarm, an insulator, a
// transformer drum to check), on the 7 AM - 3:30 PM shift. A bucket truck
// parks in the lane beside the pole, puts its outriggers down and the
// groundman cones it off; the lineman climbs into the bucket and the booms
// lift him up beside the crossarm, where he works a while before coming
// down. ComEdy's substation crews (power/PowerGrid.cpp) drive the same truck.
//
// Rats: Norway rats live in burrows in the yards beside the garbage carts,
// some blocks far more than others. At night they come out and forage round
// the carts, and run for their holes when anyone comes near; by day you see
// the odd one. When a block's rats get bad enough someone calls 311, and the
// Bureau of Rodent Relations sends a baiter: he goes from burrow to burrow,
// kneels and pours bait down each one and stamps the hole shut. The block's
// rats die off over the next days, and come back weeks later.

#include "CityServices.h"

#include "../Random.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::city {

namespace {

constexpr uint32_t kCityUnitBase = 0x20000000u; // as CityServices.cpp
constexpr float kPi = 3.14159265f;

glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }
glm::vec2 forwardOf(float yaw) { return {std::sin(yaw), std::cos(yaw)}; }

void goTo(Pedestrian& p, glm::vec2 goal, float speed, float within = 0.35f)
{
    p.orders.goal = goal;
    p.orders.hasGoal = true;
    p.orders.speed = speed;
    p.orders.arriveWithin = within;
}

void faceTo(Pedestrian& p, glm::vec3 at)
{
    p.orders.face = at;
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

// The truck's pose: its body when it has one (what's drawn), else the traffic agent.
void truckPose(const TrafficAgent& a, glm::vec3& pos, glm::quat& rot)
{
    pos = a.position;
    rot = glm::angleAxis(a.yaw, glm::vec3(0, 1, 0));
    if (a.car) {
        pos = a.car->current.position;
        rot = a.car->current.rotation;
    }
}

// Stages of a line crew's jobs.
enum LineStage {
    // The groundman: cones out, watch the lineman (and the street), cones in, back in the cab.
    GroundCones = 40, GroundWatch, GroundPickUp, GroundBoard, GroundDone,
    // The lineman: round to the bucket, up, the work, down, out, back in the cab.
    LineToBucket = 50, LineUp, LineWork, LineDown, LineOut, LineBoard, LineDone,
};
// ... and the rat baiter's.
enum BaitStage { BaitWalk = 60, BaitPour, BaitStamp, BaitBack, BaitDone };

constexpr int kPoleCycle = 28;      // days between a pole's checks
constexpr float kLineShiftStart = 7.0f, kLineShiftEnd = 15.5f;

} // namespace

// ---- Poles and their line work -------------------------------------------------------------

const std::vector<PoleSite>& CityServices::poles(const World& w, int bx, int bz) const
{
    const uint64_t key = blockKey(bx, bz);
    auto it = m_poleCache.find(key);
    if (it != m_poleCache.end())
        return it->second;
    if (m_poleCache.size() > 4000)
        m_poleCache.clear();
    std::vector<PoleSite> all, list;
    polesForBlock(w, bx, bz, all);
    for (const PoleSite& p : all)
        if (p.street)
            list.push_back(p);
    return m_poleCache.emplace(key, std::move(list)).first->second;
}

bool CityServices::poleJobToday(const PoleSite& p, float* hour) const
{
    // About one pole in twelve has work booked in each four-week cycle, on one weekday.
    const uint64_t h = hashOf(p.id, 0x11e);
    const int day = dayIndex(m_clock);
    if (h % 12u != 0u || weekday(m_clock) >= 5)
        return false;
    if (int((h >> 8) % uint64_t(kPoleCycle)) != day % kPoleCycle)
        return false;
    if (hour)
        *hour = kLineShiftStart + 0.5f + float((h >> 20) % 12u) * 0.5f;
    return true;
}

bool CityServices::poleJobDone(const PoleSite& p) const { return m_poleJobsDone.count(hashOf(p.id, dayIndex(m_clock))) != 0; }

void CityServices::lineDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem&)
{
    if (m_hour < kLineShiftStart || m_hour >= kLineShiftEnd || crewsOut(CrewKind::LineCrew) > 0 || m_lineModel < 0)
        return;
    const glm::vec2 me = flat(in.player);
    const PoleSite* best = nullptr;
    float bestD = 1e30f;
    for (int bz = w.blockZ(me.y - noticeRange); bz <= w.blockZ(me.y + noticeRange); ++bz)
        for (int bx = w.blockX(me.x - noticeRange); bx <= w.blockX(me.x + noticeRange); ++bx)
            for (const PoleSite& p : poles(w, bx, bz)) {
                float hour = 0.0f;
                if (!poleJobToday(p, &hour) || m_hour < hour || poleJobDone(p) || m_poleJobsClaimed.count(p.id))
                    continue;
                const float d = glm::length(flat(p.base) - me);
                if (d < noticeRange && d < bestD) {
                    bestD = d;
                    best = &p;
                }
            }
    if (best) {
        const PoleSite pole = *best;
        startLineCrew(w, traffic, pole);
    }
}

bool CityServices::sendLineCrew(const World& w, TrafficSystem& traffic, PedestrianSystem&, glm::vec2 at)
{
    std::vector<PoleSite> near;
    const float r = 200.0f;
    for (int bz = w.blockZ(at.y - r); bz <= w.blockZ(at.y + r); ++bz)
        for (int bx = w.blockX(at.x - r); bx <= w.blockX(at.x + r); ++bx)
            for (const PoleSite& p : poles(w, bx, bz))
                if (!m_poleJobsClaimed.count(p.id) && glm::length(flat(p.base) - at) < r)
                    near.push_back(p);
    std::sort(near.begin(), near.end(), [&](const PoleSite& a, const PoleSite& b) {
        return glm::length(flat(a.base) - at) < glm::length(flat(b.base) - at);
    });
    for (const PoleSite& p : near)
        if (startLineCrew(w, traffic, p))
            return true;
    return false;
}

bool CityServices::startLineCrew(const World& w, TrafficSystem& traffic, const PoleSite& pole)
{
    if (m_lineModel < 0)
        return false;
    // The lane beside the pole.
    Face f;
    if (!faceAt(w, flat(pole.base) + pole.toRoad * 2.6f, f, 5.5f))
        return false;
    const FaceGeometry g = faceGeometry(w, f);
    if (!g.street)
        return false;
    const float len = g.length();
    const float truckHalf = 4.35f;
    const float along = glm::dot(flat(pole.base) - g.from, g.drive);
    // The turret (3 m behind the truck's middle) level with the pole, a metre short of it.
    const float centre = along - 1.0f + 3.05f;
    if (centre < truckHalf + 1.0f || centre > len - truckHalf - 1.0f)
        return false; // too close to the corner to park there
    const glm::vec2 target = g.lane(centre);
    if (glm::length(target - flat(pole.base)) > 9.0f)
        return false;
    Crew& c = newCrew(CrewKind::LineCrew);
    TrafficAgent* a = traffic.spawnService(w, m_lineModel, 0, target - g.drive * 170.0f, target, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    c.pole = pole;
    c.poleJobKey = hashOf(pole.id, dayIndex(m_clock));
    c.face = f;
    c.along = centre;
    // The bucket beside the crossarm, on the truck's side of the pole: the lineman's chest at the arm.
    const glm::vec3 arm = pole.top - glm::vec3(0.0f, 0.75f, 0.0f);
    const glm::vec2 back = -g.drive * 0.95f + pole.toRoad * 0.55f;
    c.bucketAt = arm + glm::vec3(back.x, -1.3f, back.y);
    // Cones: a taper behind the truck out to the lane line, one off the front bumper.
    const float rear = centre - truckHalf, laneOut = g.kerbToLane + 1.5f;
    for (int k = 0; k < 3; ++k) {
        const float a2 = rear - 12.0f + float(k) * 5.0f;
        const float lateral = g.kerbToLane - 0.8f + (laneOut - (g.kerbToLane - 0.8f)) * float(k + 1) / 3.0f;
        c.coneSpots.push_back(g.from + g.drive * std::max(0.5f, a2) + g.out * lateral);
    }
    c.coneSpots.push_back(g.from + g.drive * (centre + truckHalf + 1.5f) + g.out * laneOut);
    m_poleJobsClaimed.insert(pole.id);
    a->lightsOn = true;
    a->orders.speedCap = 11.0f;
    a->orders.pullOver = 0.0f;
    traffic.setDestination(w, *a, target, true);
    return true;
}

void CityServices::stepLine(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    if (c.stormJob) { // (after a storm: city/StormCrews.cpp)
        stepStormLine(w, c, traffic, people, dt);
        return;
    }
    TrafficAgent* a = truckOf(traffic, c);
    auto leave = [&] {
        for (uint32_t id : c.people)
            if (Pedestrian* p = people.find(id)) {
                p->keep = false;
                p->riding = false;
                p->raised = 0.0f;
                if (p->state == Pedestrian::State::Responding) {
                    p->state = Pedestrian::State::Walking;
                    p->orders = {};
                    p->activity = motion::Activity::None;
                }
            }
        c.people.clear();
        c.jobs.clear();
        c.conesOut = 0;
        c.lift = 0.0f;
        c.outriggers = 0.0f;
        c.boom = boomStowed();
        m_poleJobsClaimed.erase(c.pole.id);
        c.phase = Crew::Phase::Leaving;
    };
    if (!a) {
        if (c.phase != Crew::Phase::Leaving)
            leave();
        return;
    }
    if (c.phase == Crew::Phase::Leaving) {
        a->hold = false;
        a->orders.active = false;
        a->lightsOn = false;
        return;
    }
    const FaceGeometry g = faceGeometry(w, c.face);
    glm::vec3 tPos;
    glm::quat tRot;
    truckPose(*a, tPos, tRot);
    const glm::vec2 fwd = forwardOf(a->yaw);
    if (c.phase == Crew::Phase::Driving) {
        c.phaseTime += dt;
        if (!a->arrived && !(c.phaseTime > 150.0f && a->speed < 0.5f && glm::length(flat(a->position) - flat(c.pole.base)) < 30.0f))
            return;
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        // Out of the cab, kerb side: the lineman, then the groundman.
        for (int k = 0; k < 2; ++k) {
            const glm::vec2 at = flat(a->position) + fwd * (2.2f - float(k) * 0.8f) - g.out * (a->halfWidth + 0.5f);
            if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(ResponderLook::Lineworker),
                                                      glm::vec3(at.x, 0.0f, at.y), a->yaw, kCityUnitBase | c.id)) {
                c.people.push_back(p->id);
                Crew::Job j;
                j.stage = k == 0 ? int(LineToBucket) : int(GroundCones);
                c.jobs.push_back(j);
            }
        }
        if (c.people.empty())
            leave();
        return;
    }

    c.phaseTime += dt;
    {
        // Where the booms have to go, from where the truck actually is: worked out every
        // step, so the operator keeps the bucket on the crossarm if the truck settles or
        // creeps after parking (it can roll a metre or so on its springs and the camber).
        const glm::vec3 local = glm::inverse(tRot) * (c.bucketAt - tPos);
        c.boomUp = boomReach(BoomShape{}, local);
        c.boomSet = true;
    }
    const size_t onJob = tendCrew(c, people, flat(a->position));
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.lostCrew > 45.0f || c.people.empty()) {
        leave();
        return;
    }
    // Outriggers down first (the boom never lifts without them), up last.
    bool lineDone = false, anyUp = false;
    for (size_t i = 0; i < c.jobs.size(); ++i) {
        if (c.jobs[i].stage >= LineOut && c.jobs[i].stage <= LineDone)
            lineDone = true;
        if (c.jobs[i].stage >= LineToBucket && c.jobs[i].stage <= LineDown)
            anyUp = true;
    }
    if (!anyUp && !lineDone)
        lineDone = true; // (the lineman's gone off: nothing to wait for)

    const BoomShape shape;
    auto bucketWorld = [&] { return tPos + tRot * boomBucketFloor(shape, c.boom); };
    const glm::vec2 rearDoor = flat(tPos) - fwd * (a->halfLength - 0.4f) - g.out * (a->halfWidth + 0.45f);
    const glm::vec2 cabDoor = flat(a->position) + fwd * (a->halfLength - 1.4f) - g.out * (a->halfWidth + 0.5f);
    const glm::vec2 watchSpot = flat(c.pole.base) - c.pole.toRoad * 1.2f + g.drive * 2.0f;

    // Someone on the cones and able to work?
    bool coneWorker = false;
    for (size_t i = 0; i < c.people.size(); ++i)
        if (c.jobs[i].stage >= GroundCones && c.jobs[i].stage <= GroundPickUp && working(people.find(c.people[i])))
            coneWorker = true;

    bool allAboard = true;
    for (size_t i = 0; i < c.people.size(); ++i) {
        Pedestrian* p = people.find(c.people[i]);
        Crew::Job& j = c.jobs[i];
        if (p && (j.stage == GroundDone || j.stage == LineDone)) {
            p->hidden = true;
            continue;
        }
        if (!working(p)) {
            // Scared out of the bucket (or knocked down): back on the ground.
            if (p) {
                p->riding = false;
                p->raised = 0.0f;
            }
            allAboard = false;
            continue;
        }
        j.time += dt;
        switch (j.stage) {
        // ---- The groundman ----
        case GroundCones: {
            if (c.conesOut >= int(c.coneSpots.size())) {
                j.stage = GroundWatch;
                j.time = 0.0f;
                break;
            }
            const glm::vec2 spot = c.coneSpots[size_t(c.conesOut)];
            goTo(*p, spot, 1.6f, 0.6f);
            p->orders.hasFace = false;
            doing(*p, Pedestrian::Action::None);
            if (near(*p, spot, 0.7f) || (j.time > 15.0f && near(*p, spot, 3.0f)) || j.time > 40.0f) {
                ++c.conesOut;
                j.time = 0.0f;
            }
            break;
        }
        case GroundWatch:
            // At the foot of the pole, looking up at the work (and ready with the hand line).
            goTo(*p, watchSpot, 1.4f, 0.5f);
            faceTo(*p, c.pole.top);
            doing(*p, Pedestrian::Action::None);
            if (lineDone) {
                j.stage = GroundPickUp;
                j.time = 0.0f;
            }
            break;
        case GroundPickUp: {
            doing(*p, Pedestrian::Action::None);
            p->orders.hasFace = false;
            if (c.conesOut <= 0) {
                j.stage = GroundBoard;
                j.time = 0.0f;
                break;
            }
            const glm::vec2 spot = c.coneSpots[size_t(c.conesOut - 1)];
            goTo(*p, spot, 1.6f, 0.6f);
            if (near(*p, spot, 0.7f) || (j.time > 15.0f && near(*p, spot, 3.0f)) || j.time > 40.0f) {
                --c.conesOut;
                j.time = 0.0f;
            }
            break;
        }
        case GroundBoard:
            goTo(*p, cabDoor, 1.6f, 0.5f);
            if (near(*p, cabDoor, 0.7f) || j.time > 40.0f) {
                p->hidden = true;
                j.stage = GroundDone;
            }
            break;

        // ---- The lineman ----
        case LineToBucket:
            goTo(*p, rearDoor, 1.5f, 0.45f);
            p->orders.hasFace = false;
            doing(*p, Pedestrian::Action::None);
            if (near(*p, rearDoor, 0.6f) || (j.time > 20.0f && near(*p, rearDoor, 3.0f)) || j.time > 45.0f) {
                j.stage = LineUp;
                j.time = 0.0f;
            }
            break;
        case LineUp:
        case LineWork:
        case LineDown: {
            // In the bucket: carried wherever it goes.
            const glm::vec3 floor = bucketWorld();
            p->riding = true;
            p->orders.hasGoal = false;
            p->velocity = glm::vec2(0.0f);
            p->position.x = floor.x;
            p->position.z = floor.z;
            p->raised = std::max(0.0f, floor.y - people.groundHeight(w, flat(floor)));
            p->position.y = floor.y;
            faceTo(*p, c.pole.top - glm::vec3(0.0f, 0.75f, 0.0f));
            if (j.stage == LineUp) {
                doing(*p, Pedestrian::Action::None);
                if (c.outriggers >= 1.0f)
                    c.lift = std::min(1.0f, c.lift + dt / 24.0f);
                if (c.lift >= 1.0f) {
                    j.stage = LineWork;
                    j.time = 0.0f;
                }
            } else if (j.stage == LineWork) {
                // A new crossarm insulator, a transformer's connections: spanner and hammer work.
                doing(*p, Pedestrian::Action::Work, motion::Activity::Hammer);
                if (j.time > 45.0f + float(c.pole.id % 25u)) {
                    if (!m_poleJobsDone.count(c.poleJobKey)) {
                        m_poleJobsDone.insert(c.poleJobKey);
                        ++m_lineJobsDone;
                    }
                    j.stage = LineDown;
                    j.time = 0.0f;
                }
            } else {
                doing(*p, Pedestrian::Action::None);
                c.lift = std::max(0.0f, c.lift - dt / 20.0f);
                if (c.lift <= 0.0f) {
                    j.stage = LineOut;
                    j.time = 0.0f;
                    p->riding = false;
                    p->raised = 0.0f;
                    p->position = {rearDoor.x, people.groundHeight(w, rearDoor), rearDoor.y};
                }
            }
            break;
        }
        case LineOut:
            // Stows the tools while the groundman gets the cones.
            goTo(*p, rearDoor, 1.2f, 0.5f);
            doing(*p, Pedestrian::Action::None);
            if (j.time > 6.0f) {
                j.stage = LineBoard;
                j.time = 0.0f;
            }
            break;
        case LineBoard:
            goTo(*p, cabDoor, 1.5f, 0.5f);
            p->orders.hasFace = false;
            if (near(*p, cabDoor, 0.7f) || j.time > 40.0f) {
                p->hidden = true;
                j.stage = LineDone;
            }
            break;
        default: break;
        }
        if (j.stage != GroundDone && j.stage != LineDone)
            allAboard = false;
    }
    // Nobody left on the cones and the work's done: whoever's about picks them up.
    if (c.conesOut > 0 && !coneWorker && lineDone)
        for (size_t i = 0; i < c.people.size(); ++i) {
            Crew::Job& j = c.jobs[i];
            Pedestrian* p = people.find(c.people[i]);
            if (p && (j.stage == LineBoard || j.stage == LineDone || j.stage == GroundDone)) {
                p->hidden = false;
                j.stage = GroundPickUp;
                j.time = 0.0f;
                allAboard = false;
                break;
            }
        }

    // The outriggers: down once the crew's out, up again once the boom is stowed.
    const bool stowed = c.lift <= 0.0f && lineDone;
    if (!stowed)
        c.outriggers = std::min(1.0f, c.outriggers + dt / 4.0f);
    else
        c.outriggers = std::max(0.0f, c.outriggers - dt / 4.0f);
    c.boom = boomBetween(boomStowed(), c.boomUp, c.lift);

    if (allAboard && c.outriggers <= 0.0f) {
        for (uint32_t id : c.people)
            people.remove(id);
        c.people.clear();
        c.jobs.clear();
        m_poleJobsClaimed.erase(c.pole.id);
        c.phase = Crew::Phase::Leaving;
        a->hold = false;
        return;
    }
    // The lane's coned off round the truck while they're there.
    const float a0 = std::min(glm::dot(c.coneSpots.front() - g.from, g.drive), c.along - 5.0f) - 1.0f;
    const float a1 = std::max(glm::dot(c.coneSpots.back() - g.from, g.drive), c.along + 5.0f) + 0.5f;
    WorkZone z;
    z.forward = g.drive;
    z.centre = g.lane(0.5f * (a0 + a1));
    z.halfLength = 0.5f * (a1 - a0);
    z.halfWidth = 1.5f;
    m_workZones.push_back(z);
}

// ---- Rats ----------------------------------------------------------------------------------

const std::vector<glm::vec2>& CityServices::ratBurrows(const World& w, int bx, int bz) const
{
    const uint64_t key = blockKey(bx, bz);
    auto it = m_burrowCache.find(key);
    if (it != m_burrowCache.end())
        return it->second;
    if (m_burrowCache.size() > 4000)
        m_burrowCache.clear();
    std::vector<glm::vec2> list;
    if (rattiness(w, bx, bz) > 0.12f)
        for (const CartSpot& c : carts(w, bx, bz)) {
            // In the dirt beside the cart's spot by the house: about one cart in three.
            Random rng(hashOf(c.id, 0x4a7));
            if (!rng.chance(0.38f) || list.size() >= 5)
                continue;
            const float a = rng.range(0.0f, 2.0f * kPi), r = rng.range(0.7f, 1.4f);
            list.push_back(c.home + glm::vec2(std::cos(a), std::sin(a)) * r);
        }
    return m_burrowCache.emplace(key, std::move(list)).first->second;
}

float CityServices::rattiness(const World& w, int bx, int bz) const
{
    if (w.blockKind(bx, bz) != BlockKind::Urban || !cityPickup(w, bx, bz))
        return 0.0f;
    Random rng(hashOf(w.settings().seed, 0x2a75, legacyBlock(bx), legacyBlock(bz)));
    const float u = rng.range(0.0f, 1.0f);
    return u * u; // most blocks have a few; some are bad
}

bool CityServices::blockBaited(int bx, int bz) const
{
    auto it = m_blockBaited.find(blockKey(bx, bz));
    return it != m_blockBaited.end() && dayIndex(m_clock) - it->second < 21;
}

void CityServices::stepRats(const World& w, const CityInput& in, const PedestrianSystem* people, const TrafficSystem* traffic, float dt)
{
    const glm::vec2 me = flat(in.player);
    // How many are out: mostly at night.
    const float h = m_hour;
    const float night = (h >= 20.0f || h < 5.0f) ? 1.0f : (h >= 18.5f || h < 6.5f) ? 0.5f : 0.12f;
    // Who wants each block's rats (by key).
    struct Want {
        int n = 0, bx = 0, bz = 0;
    };
    std::unordered_map<uint64_t, Want> want;
    const float r = ratRange;
    for (int bz = w.blockZ(me.y - r); bz <= w.blockZ(me.y + r); ++bz)
        for (int bx = w.blockX(me.x - r); bx <= w.blockX(me.x + r); ++bx) {
            const auto& holes = ratBurrows(w, bx, bz);
            if (holes.empty())
                continue;
            float bait = 1.0f;
            if (auto it = m_blockBaited.find(blockKey(bx, bz)); it != m_blockBaited.end()) {
                const int since = dayIndex(m_clock) - it->second;
                bait = since < 1 ? 0.6f : since < 4 ? 0.25f : since < 21 ? 0.05f : 1.0f;
            }
            const int n = int(std::round(rattiness(w, bx, bz) * 7.0f * night * bait));
            if (n > 0)
                want[blockKey(bx, bz)] = {n, bx, bz};
        }
    // Too many on a block, or too far off: they go to ground for good.
    for (size_t i = 0; i < m_rats.size();) {
        Rat& rt = m_rats[i];
        auto it = want.find(rt.block);
        const bool keep = it != want.end() && it->second.n > 0 && glm::length(rt.position - me) < r + 20.0f;
        if (!keep && (rt.state == Rat::State::Hidden || glm::length(rt.position - me) > r + 20.0f)) {
            m_rats.erase(m_rats.begin() + std::ptrdiff_t(i));
            continue;
        }
        if (keep)
            --it->second.n;
        else if (rt.state != Rat::State::Run) {
            rt.state = Rat::State::Run; // home for the night (or the day)
            rt.goal = rt.burrow;
        }
        ++i;
    }
    // New ones come up out of their holes.
    for (auto& [key, wb] : want) {
        const auto& holes = ratBurrows(w, wb.bx, wb.bz);
        for (int k = 0; k < wb.n && m_rats.size() < 60; ++k) {
            Rat rt;
            rt.id = m_nextRat++;
            rt.block = key;
            rt.bx = wb.bx;
            rt.bz = wb.bz;
            Random rng(hashOf(rt.id, 0x7a7));
            rt.burrow = holes[size_t(rng.range(0, int(holes.size()) - 1))];
            rt.position = rt.burrow;
            rt.goal = rt.burrow;
            rt.yaw = rng.range(0.0f, 2.0f * kPi);
            rt.state = Rat::State::Pause;
            rt.timer = rng.range(0.5f, 6.0f);
            m_rats.push_back(rt);
        }
    }
    // What frightens them: people walking about, the player, cars going by.
    std::vector<glm::vec2> threats;
    threats.push_back(me);
    if (people)
        for (const auto& p : people->people())
            if (!p->hidden && !p->riding && glm::length(flat(p->position) - me) < r + 25.0f)
                threats.push_back(flat(p->position));
    std::vector<glm::vec2> carsNear;
    if (traffic)
        for (const auto& a : traffic->agents())
            if (glm::length(flat(a->position) - me) < r + 25.0f && a->speed > 2.0f)
                carsNear.push_back(flat(a->position));
    for (Rat& rt : m_rats) {
        Random rng(hashOf(rt.id, uint64_t(m_clock * 3600.0 * 2.0)));
        bool scared = false;
        for (const glm::vec2& t : threats)
            if (glm::length(t - rt.position) < 4.5f)
                scared = true;
        for (const glm::vec2& t : carsNear)
            if (glm::length(t - rt.position) < 6.0f)
                scared = true;
        if (scared && rt.state != Rat::State::Run && rt.state != Rat::State::Hidden) {
            rt.state = Rat::State::Run;
            rt.goal = rt.burrow;
            if (rng.chance(0.5f) || glm::length(rt.position - me) < 8.0f) { // (always, when it's you that made it bolt)
                m_squeakAt[m_ratSqueaks % kSqueakRing] = rt.position;
                ++m_ratSqueaks;
            }
        }
        rt.timer -= dt;
        switch (rt.state) {
        case Rat::State::Hidden:
            if (rt.timer <= 0.0f && !scared) {
                rt.state = Rat::State::Pause; // a nose out of the hole first
                rt.position = rt.burrow;
                rt.timer = rng.range(1.0f, 3.0f);
            }
            break;
        case Rat::State::Pause:
            rt.speed = 0.0f;
            if (rt.timer <= 0.0f) {
                // Off to somewhere near: along the house, to the carts, the alley.
                const auto& holes = ratBurrows(w, rt.bx, rt.bz);
                glm::vec2 to = rt.burrow;
                if (!holes.empty())
                    to = holes[size_t(rng.range(0, int(holes.size()) - 1))];
                const float a = rng.range(0.0f, 2.0f * kPi);
                rt.goal = to + glm::vec2(std::cos(a), std::sin(a)) * rng.range(0.5f, 3.5f);
                rt.state = Rat::State::Forage;
                rt.timer = rng.range(0.4f, 1.2f);
            }
            break;
        case Rat::State::Forage:
        case Rat::State::Run: {
            const bool run = rt.state == Rat::State::Run;
            const glm::vec2 d = rt.goal - rt.position;
            const float dist = glm::length(d);
            const float want = run ? 3.2f : 1.3f; // a scurry, and a dash
            rt.speed += (want - rt.speed) * std::min(1.0f, dt * 10.0f);
            if (dist < 0.15f) {
                if (run) {
                    rt.state = Rat::State::Hidden;
                    rt.timer = rng.range(10.0f, 25.0f);
                } else {
                    rt.state = Rat::State::Pause; // sniffing about
                    rt.timer = rng.range(0.6f, 3.5f);
                }
                rt.speed = 0.0f;
                break;
            }
            const glm::vec2 dir = d / dist;
            rt.position += dir * std::min(dist, rt.speed * dt);
            rt.yaw = std::atan2(dir.x, dir.y);
            rt.stride += rt.speed * dt * 9.0f;
            if (!run && rt.timer <= 0.0f) {
                // Stop-start: rats move in short bursts along cover.
                rt.state = Rat::State::Pause;
                rt.timer = rng.range(0.3f, 1.8f);
                rt.speed = 0.0f;
            }
            break;
        }
        }
    }
}

// ---- The Bureau of Rodent Relations --------------------------------------------------------

void CityServices::rodentDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem&)
{
    if (m_hour < 9.0f || m_hour >= 15.0f || weekday(m_clock) >= 5 || crewsOut(CrewKind::Rodent) > 0)
        return;
    // A ratty block that hasn't been baited lately: someone's called 311 about it (one day in nine).
    const glm::vec2 me = flat(in.player);
    const int day = dayIndex(m_clock);
    for (int bz = w.blockZ(me.y - noticeRange); bz <= w.blockZ(me.y + noticeRange); ++bz)
        for (int bx = w.blockX(me.x - noticeRange); bx <= w.blockX(me.x + noticeRange); ++bx) {
            if (rattiness(w, bx, bz) < 0.5f || blockBaited(bx, bz) || ratBurrows(w, bx, bz).empty())
                continue;
            const uint64_t h = hashOf(blockKey(bx, bz), 0x311, day);
            if (h % 9u != 0u || m_hour < 9.0f + float((h >> 8) % 5u))
                continue;
            if (startRodentCrew(w, traffic, bx, bz))
                return;
        }
}

bool CityServices::sendRodentCrew(const World& w, TrafficSystem& traffic, PedestrianSystem&, glm::vec2 at)
{
    const float r = 200.0f;
    int bestX = 0, bestZ = 0;
    float best = -1.0f;
    for (int bz = w.blockZ(at.y - r); bz <= w.blockZ(at.y + r); ++bz)
        for (int bx = w.blockX(at.x - r); bx <= w.blockX(at.x + r); ++bx) {
            if (ratBurrows(w, bx, bz).empty() || m_ratBlocksClaimed.count(blockKey(bx, bz)))
                continue;
            const glm::vec2 mid = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
            const float d = glm::length(mid - at);
            if (d > r)
                continue;
            const float score = rattiness(w, bx, bz) - d / (r * 4.0f);
            if (score > best) {
                best = score;
                bestX = bx;
                bestZ = bz;
            }
        }
    return best >= 0.0f && startRodentCrew(w, traffic, bestX, bestZ);
}

bool CityServices::startRodentCrew(const World& w, TrafficSystem& traffic, int bx, int bz)
{
    if (m_pickupModel < 0)
        return false;
    const auto& holes = ratBurrows(w, bx, bz);
    if (holes.empty())
        return false;
    // Park on the face of the block nearest the first burrow.
    Face best;
    float bestD = 1e30f;
    float bestAlong = 0.0f;
    for (int side = 0; side < 4; ++side) {
        const Face f{bx, bz, side};
        const FaceGeometry g = faceGeometry(w, f);
        if (!g.street)
            continue;
        const float len = g.length();
        const float along = std::clamp(glm::dot(holes.front() - g.from, g.drive), 6.0f, len - 6.0f);
        const float d = glm::length(g.kerb(along) - holes.front());
        if (d < bestD) {
            bestD = d;
            best = f;
            bestAlong = along;
        }
    }
    if (bestD > 1e29f)
        return false;
    const FaceGeometry g = faceGeometry(w, best);
    // In the parking lane, by the kerb.
    const glm::vec2 target = g.from + g.drive * bestAlong + g.out * std::max(1.2f, g.kerbToLane - 2.0f);
    Crew& c = newCrew(CrewKind::Rodent);
    TrafficAgent* a = traffic.spawnService(w, m_pickupModel, 0x00f0f0f0u, target - g.drive * 160.0f, target, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    c.bx = bx;
    c.bz = bz;
    c.face = best;
    c.along = bestAlong;
    c.burrows = holes;
    m_ratBlocksClaimed.insert(blockKey(bx, bz));
    a->lightsOn = false;
    a->orders.speedCap = 12.0f;
    traffic.setDestination(w, *a, target, true);
    return true;
}

void CityServices::stepRodent(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    auto leave = [&] {
        for (uint32_t id : c.people)
            if (Pedestrian* p = people.find(id)) {
                p->keep = false;
                if (p->state == Pedestrian::State::Responding) {
                    p->state = Pedestrian::State::Walking;
                    p->orders = {};
                }
            }
        c.people.clear();
        c.jobs.clear();
        m_ratBlocksClaimed.erase(blockKey(c.bx, c.bz));
        c.phase = Crew::Phase::Leaving;
    };
    if (!a) {
        if (c.phase != Crew::Phase::Leaving)
            leave();
        return;
    }
    if (c.phase == Crew::Phase::Leaving) {
        a->hold = false;
        a->orders.active = false;
        return;
    }
    const FaceGeometry g = faceGeometry(w, c.face);
    if (c.phase == Crew::Phase::Driving) {
        c.phaseTime += dt;
        if (!a->arrived && !(c.phaseTime > 120.0f && a->speed < 0.5f && glm::length(flat(a->position) - c.burrows.front()) < 60.0f))
            return;
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        const glm::vec2 at = flat(a->position) - g.out * (a->halfWidth + 0.5f);
        if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(ResponderLook::PestControl),
                                                  glm::vec3(at.x, 0.0f, at.y), a->yaw, kCityUnitBase | c.id)) {
            c.people.push_back(p->id);
            c.jobs.push_back({});
            c.jobs.back().stage = BaitWalk;
        } else {
            leave();
        }
        return;
    }
    c.phaseTime += dt;
    const size_t onJob = tendCrew(c, people, flat(a->position));
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.people.empty() || c.lostCrew > 45.0f) {
        leave();
        return;
    }
    const glm::vec2 door = flat(a->position) - g.out * (a->halfWidth + 0.5f);
    Pedestrian* p = people.find(c.people.front());
    Crew::Job& j = c.jobs.front();
    if (!working(p))
        return;
    j.time += dt;
    const glm::vec2 hole = c.burrowsDone < int(c.burrows.size()) ? c.burrows[size_t(c.burrowsDone)] : door;
    switch (j.stage) {
    case BaitWalk:
        if (c.burrowsDone >= int(c.burrows.size())) {
            j.stage = BaitBack;
            j.time = 0.0f;
            break;
        }
        // (Stands just off the hole, the bait bucket in hand.)
        goTo(*p, hole + glm::normalize(door - hole + glm::vec2(1e-3f)) * 0.45f, 1.3f, 0.4f);
        p->orders.hasFace = false;
        doing(*p, Pedestrian::Action::None);
        if (p->atGoal() || (j.time > 25.0f && near(*p, hole, 3.0f)) || j.time > 60.0f) {
            j.stage = BaitPour;
            j.time = 0.0f;
        }
        break;
    case BaitPour:
        // Down on one knee: a scoop of bait pellets poured down the hole.
        faceTo(*p, glm::vec3(hole.x, p->position.y, hole.y));
        p->orders.hasGoal = false;
        doing(*p, Pedestrian::Action::Kneel);
        if (j.time > 4.0f) {
            j.stage = BaitStamp;
            j.time = 0.0f;
        }
        break;
    case BaitStamp:
        // Up, and the hole stamped shut (an open hole the next day means rats still live there).
        doing(*p, Pedestrian::Action::None);
        if (j.time > 1.5f) {
            m_burrowsBaited.insert(burrowKey(hole));
            ++m_burrowsBaitedTotal;
            ++c.burrowsDone;
            j.stage = BaitWalk;
            j.time = 0.0f;
        }
        break;
    case BaitBack:
        goTo(*p, door, 1.4f, 0.5f);
        p->orders.hasFace = false;
        if (near(*p, door, 0.7f) || j.time > 45.0f) {
            m_blockBaited[blockKey(c.bx, c.bz)] = dayIndex(m_clock);
            m_events.push_back({CityEvent::Kind::Message, 0, p->position, "Bureau of Rodent Relations baited the rat burrows on this block"});
            people.remove(p->id);
            c.people.clear();
            c.jobs.clear();
            m_ratBlocksClaimed.erase(blockKey(c.bx, c.bz));
            c.phase = Crew::Phase::Leaving;
            a->hold = false;
        }
        break;
    default: break;
    }
}

} // namespace sandbox::city
