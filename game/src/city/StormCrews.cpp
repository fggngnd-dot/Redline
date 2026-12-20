// After a storm: the city's crews on the jobs weather::StormDamage lists
// (city/CityServices.h).
//
// The order real utilities and cities work a storm in: live wires on the
// ground first (ComEdy's line crew opens the line at the pole and cuts the
// fallen conductor clear, then the street is safe to work), then whatever
// blocks a road, then the rest. Nobody goes up in a bucket or starts a saw
// while it's still blowing a gale: crews wait the wind out.
//
//   - Line work: the same bucket truck that does the everyday pole work.
//     Making safe is a short job up at a standing pole; restringing a span
//     whose pole snapped means standing a new pole first (the truck's jib
//     winch takes it up by its upper third while the groundman guides the
//     butt into the hole), then the lineman goes up and strings it. A blown
//     transformer gets a new can hung and the streets it fed come back on.
//   - The Bureau of Forgetry: a chip truck towing a brush chipper. Two
//     sawyers limb the tree from the crown back while the feeder drags the
//     brush to the chipper (it chews a load in seconds and blows the chips
//     into the truck's box); then they buck the trunk into rounds and roll
//     them to the parkway for the log loader, rake up and go. Chicago's
//     forestry crews work just this way after a big blow.
//   - Water Mismanagement: a pump truck lays a hard suction hose into the
//     standing water and a lay-flat discharge to the nearest sewer inlet and
//     runs its trash pump until the street is clear (the flood sim drains it
//     while the job is crewed). A sewer worker with a lid hook drags thrown
//     manhole lids back over their holes.
//
// A job a crew can't finish because the player drove off is finished out of
// sight, as every other crew's is; one nobody comes for clears itself (the
// storm's own timers).

#include "CityServices.h"

#include "../Random.h"
#include "../weather/Floods.h"
#include "../weather/StormDamage.h"
#include "../weather/WeatherSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::city {

namespace {

constexpr uint32_t kCityUnitBase = 0x20000000u; // as CityServices.cpp
using weather::StormJob;
using JK = weather::StormJob::Kind;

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

void truckPose(const TrafficAgent& a, glm::vec3& pos, glm::quat& rot)
{
    pos = a.position;
    rot = glm::angleAxis(a.yaw, glm::vec3(0, 1, 0));
    if (a.car) {
        pos = a.car->current.position;
        rot = a.car->current.rotation;
    }
}

// Stages (Crew::Job::stage) of each crew's people.
enum ForestStage {
    // Sawyers: out to the cut with the saw, limbing then bucking, then the saws back in the truck.
    SawTo = 70, Saw, SawStow, SawBoard, SawDone,
    // The feeder: drags brush to the chipper, then rolls the rounds to the parkway, then rakes up.
    FeedTo = 80, FeedGrab, FeedDrag, FeedPush, FeedRound, FeedRoll, FeedRake, FeedBoard, FeedDone,
};
enum StormLineStage {
    // Groundman: cones, watch (and guide the pole's butt, pull the line), cones in.
    SLGround = 90, SLWatch, SLPickUp, SLBoard, SLGroundDone,
    // Lineman: round to the bucket, up, raise the pole if it's down, the work, down, out.
    SLToBucket = 100, SLUp, SLRaise, SLWork, SLDown, SLOut, SLBoard2, SLDone,
};
enum WaterStage {
    // Pump crew: one lays the suction hose, one the discharge; both mind the pump; both reel in.
    PumpLay = 110, PumpWatch, PumpReel, PumpBoard, PumpDone,
    // Sewer worker: cones round the hole, hook the lid, drag it home, seat it, cones in.
    SewCones = 120, SewHook, SewDrag, SewSeat, SewPickUp, SewBoard, SewDone,
};

// The kerb lane nearest any of `pts` among the blocks round them: its face and how far along.
// Max distance from the lane line `maxD`. Out: the face, and the distance.
bool nearestLane(const World& w, const std::vector<glm::vec2>& pts, Face& face, float maxD)
{
    if (pts.empty())
        return false;
    glm::vec2 mid(0.0f);
    for (glm::vec2 p : pts)
        mid += p;
    mid /= float(pts.size());
    float best = maxD;
    bool found = false;
    const int bx0 = w.blockX(mid.x), bz0 = w.blockZ(mid.y);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            for (int side = 0; side < 4; ++side) {
                const Face f{bx0 + dx, bz0 + dz, side};
                const FaceGeometry g = faceGeometry(w, f);
                if (!g.street)
                    continue;
                const float len = g.length();
                for (glm::vec2 p : pts) {
                    const float a = std::clamp(glm::dot(p - g.from, g.drive), 0.0f, len);
                    const float d = glm::length(g.lane(a) - p);
                    if (d < best) {
                        best = d;
                        face = f;
                        found = true;
                    }
                }
            }
    return found;
}

// Where a manhole's lid lies, thrown (weather/FloodView.cpp draws it there).
glm::vec2 thrownLid(glm::vec2 hole, uint32_t key)
{
    const float a = float(key & 1023u) / 1023.0f * 6.2831853f;
    return hole + glm::vec2(std::cos(a), std::sin(a)) * 0.75f;
}

const weather::DownedSpan* spanById(const weather::StormDamage& s, uint64_t id)
{
    for (const weather::DownedSpan& sp : s.spans())
        if (sp.id == id)
            return &sp;
    return nullptr;
}

const weather::Downed* poleDownAt(const weather::StormDamage& s, const glm::vec3& base)
{
    for (const weather::Downed& d : s.downed())
        if (d.kind == weather::DownKind::Pole && glm::length(flat(d.base) - flat(base)) < 0.6f)
            return &d;
    return nullptr;
}

bool liveWiresNear(const weather::StormDamage& s, glm::vec3 at, float r)
{
    for (const weather::DownedSpan& sp : s.spans())
        if (sp.live && (glm::length(flat(sp.ground) - flat(at)) < r || glm::length(flat(sp.a + sp.b) * 0.5f - flat(at)) < r))
            return true;
    return false;
}

// A lineman's work position for a pole whose top is at `top`, seen from the truck at `truck`:
// chest level with the crossarm, a metre out on the truck's side.
glm::vec3 bucketBeside(glm::vec3 top, glm::vec2 truck)
{
    glm::vec2 toward = truck - flat(top);
    toward = glm::length(toward) > 0.1f ? glm::normalize(toward) : glm::vec2(1.0f, 0.0f);
    return top + glm::vec3(toward.x * 1.05f, -2.05f, toward.y * 1.05f);
}

// A pole lying as it fell: where the winch line goes on (its upper third), now.
glm::vec3 hookPoint(const weather::Downed& d)
{
    const glm::vec3 axis(d.dir.x * std::sin(d.angle), std::cos(d.angle), d.dir.y * std::sin(d.angle));
    return d.foot() + axis * (std::max(d.height - d.pivot, 1.0f) * 0.62f);
}

} // namespace

glm::vec3 CityServices::chipperInfeed(const glm::vec3& truckPos, const glm::quat& truckRot, float halfLength)
{
    return truckPos + truckRot * glm::vec3(0.0f, 0.95f, -halfLength - 4.45f);
}

int CityServices::forestryTool(const Crew& c, size_t i, bool* running)
{
    if (running)
        *running = false;
    if (c.kind != CrewKind::Forestry || i >= c.jobs.size())
        return 0;
    const int s = c.jobs[i].stage;
    if (s >= SawTo && s <= SawStow) {
        if (running)
            *running = s == Saw && c.jobs[i].count > 0; // (count: the saw's going)
        return 1;
    }
    if (s == FeedDrag || s == FeedPush)
        return 2;
    if (s == FeedRake)
        return 3;
    return 0;
}

// ---- Who goes where ------------------------------------------------------------------------

void CityServices::stormDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem&)
{
    if (!m_storm || !stormCrews)
        return;
    if (m_wind > stormWindCap)
        return; // (everyone waits the wind out)
    int line = 0;
    for (const auto& c : m_crews)
        if (c->kind == CrewKind::LineCrew && c->stormJob)
            ++line;
    const int forest = crewsOut(CrewKind::Forestry), pumps = crewsOut(CrewKind::WaterPump), sewer = crewsOut(CrewKind::Sewer);
    if (line + forest + pumps + sewer >= maxStormCrews)
        return;
    const glm::vec2 me = flat(in.player);
    // The storm keeps them in order: live wires first, then roads, then the rest.
    for (const StormJob& j : m_storm->jobs()) {
        if (j.crewed || m_stormClaimed.count(j.id) || glm::length(flat(j.at) - me) > noticeRange)
            continue;
        bool started = false;
        switch (j.kind) {
        case JK::MakeSafe:
        case JK::Restring:
        case JK::Transformer:
            if (line < 2)
                started = startStormLine(w, traffic, *m_storm, j);
            break;
        case JK::CutTree:
            // A tree with live wires in it waits for the line crew.
            if (forest < 2 && !liveWiresNear(*m_storm, j.at, 14.0f))
                started = startForestry(w, traffic, *m_storm, j);
            break;
        case JK::PumpOut:
            if (pumps < 1)
                started = startWaterCrew(w, traffic, j);
            break;
        case JK::Manhole:
            if (sewer < 1)
                started = startWaterCrew(w, traffic, j);
            break;
        }
        if (started)
            return; // (one a scan: they don't all turn up at once)
    }
}

bool CityServices::sendStormCrew(const World& w, TrafficSystem& traffic, PedestrianSystem&, weather::StormDamage& storm, uint32_t jobId)
{
    m_storm = &storm;
    const StormJob* j = storm.job(jobId);
    if (!j || m_stormClaimed.count(jobId))
        return false;
    const StormJob job = *j;
    switch (job.kind) {
    case JK::MakeSafe:
    case JK::Restring:
    case JK::Transformer: return startStormLine(w, traffic, storm, job);
    case JK::CutTree: return startForestry(w, traffic, storm, job);
    case JK::PumpOut:
    case JK::Manhole: return startWaterCrew(w, traffic, job);
    }
    return false;
}

void CityServices::stormFinish(Crew& c)
{
    if (!c.stormJob || c.stormDone)
        return;
    c.stormDone = true;
    m_stormClaimed.erase(c.stormJob);
    if (!m_storm || !m_storm->finishJob(c.stormJob))
        return;
    ++c.jobsDone;
    switch (JK(c.stormKind)) {
    case JK::CutTree: ++m_treesCleared; break;
    case JK::MakeSafe: ++m_wiresMadeSafe; break;
    case JK::Restring: ++m_linesRestrung; break;
    case JK::Transformer: ++m_transformersHung; break;
    case JK::PumpOut: ++m_floodsPumped; break;
    case JK::Manhole: ++m_lidsReplaced; break;
    }
    static const bool debug = std::getenv("CITY_DEBUG") != nullptr;
    if (debug)
        std::printf("[city] storm job %u (%d) done by crew %u\n", c.stormJob, int(c.stormKind), c.id);
}

void CityServices::stormRelease(Crew& c)
{
    if (!c.stormJob)
        return;
    m_stormClaimed.erase(c.stormJob);
    if (!c.stormDone && m_storm)
        m_storm->setCrewed(c.stormJob, false);
}

// ---- The Bureau of Forgetry ----------------------------------------------------------------

bool CityServices::startForestry(const World& w, TrafficSystem& traffic, const weather::StormDamage& storm, const StormJob& job)
{
    if (m_chipModel < 0)
        return false;
    const weather::Downed* d = nullptr;
    for (const weather::Downed& x : storm.downed())
        if (x.id == job.target)
            d = &x;
    if (!d || !d->landed)
        return false;
    const glm::vec3 foot = d->foot(), top = d->top();
    std::vector<glm::vec2> pts;
    for (int k = 0; k <= 4; ++k)
        pts.push_back(glm::mix(flat(foot), flat(top), float(k) / 4.0f));
    Face f;
    if (!nearestLane(w, pts, f, 24.0f))
        return false;
    const FaceGeometry g = faceGeometry(w, f);
    const float len = g.length();
    float aMin = 1e9f, aMax = -1e9f, inLane = 1e9f;
    for (glm::vec2 p : pts) {
        const float a = glm::dot(p - g.from, g.drive);
        aMin = std::min(aMin, a);
        aMax = std::max(aMax, a);
        inLane = std::min(inLane, glm::length(g.lane(std::clamp(a, 0.0f, len)) - p));
    }
    const float hl = carCatalogue()[size_t(m_chipModel)].length * 0.5f;
    const float tail = hl + 4.9f; // the chipper behind the truck
    float centre;
    if (inLane < 3.0f)
        centre = aMin - 4.0f - hl; // across the lane: stop short of it (the brush is dragged back to the chipper)
    else
        centre = 0.5f * (aMin + aMax) + hl + 4.45f; // beside it: the chipper's infeed level with the tree
    centre = std::clamp(centre, tail + 1.0f, len - hl - 1.0f);
    if (len < tail + hl + 2.0f)
        return false;
    const glm::vec2 target = g.lane(centre);
    Crew& c = newCrew(CrewKind::Forestry);
    TrafficAgent* a = traffic.spawnService(w, m_chipModel, 0, target - g.drive * 170.0f, target, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    c.face = f;
    c.along = centre;
    c.stormJob = job.id;
    c.stormKind = uint8_t(job.kind);
    c.stormTarget = d->id;
    c.stormAt = job.at;
    c.treeFoot = foot;
    c.treeTop = top;
    c.treeRadius = d->radius;
    // Cones: a taper behind the chipper out to the lane line, one off the front bumper.
    const float rear = centre - tail, laneOut = g.kerbToLane + 1.5f;
    for (int k = 0; k < 3; ++k) {
        const float a2 = rear - 12.0f + float(k) * 5.0f;
        const float lateral = g.kerbToLane - 0.8f + (laneOut - (g.kerbToLane - 0.8f)) * float(k + 1) / 3.0f;
        c.coneSpots.push_back(g.from + g.drive * std::max(0.5f, a2) + g.out * lateral);
    }
    c.coneSpots.push_back(g.from + g.drive * std::min(len - 0.5f, centre + hl + 1.5f) + g.out * laneOut);
    m_stormClaimed.insert(job.id);
    a->lightsOn = true;
    a->orders.speedCap = 11.0f;
    a->orders.pullOver = 0.0f;
    traffic.setDestination(w, *a, target, true);
    return true;
}

void CityServices::stepForestry(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    auto leave = [&] {
        for (uint32_t id : c.people)
            if (Pedestrian* p = people.find(id)) {
                p->keep = false;
                if (p->state == Pedestrian::State::Responding) {
                    p->state = Pedestrian::State::Walking;
                    p->orders = {};
                    p->activity = motion::Activity::None;
                }
            }
        c.people.clear();
        c.jobs.clear();
        c.dragging.clear();
        c.conesOut = 0;
        c.chipperOn = false;
        stormRelease(c);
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
    c.phaseTime += dt;
    if (c.phase == Crew::Phase::Driving) {
        if (!a->arrived && !(c.phaseTime > 150.0f && a->speed < 0.5f && glm::length(flat(a->position) - flat(c.stormAt)) < 40.0f))
            return;
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        if (m_storm)
            m_storm->setCrewed(c.stormJob, true);
        // Out of the cab, kerb side: two sawyers and the feeder.
        const ResponderLook looks[3] = {ResponderLook::Arborist, ResponderLook::Arborist2, ResponderLook::Arborist2};
        for (int k = 0; k < 3; ++k) {
            const glm::vec2 at = flat(a->position) + fwd * (2.2f - float(k) * 0.9f) - g.out * (a->halfWidth + 0.5f);
            if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(looks[k]), glm::vec3(at.x, 0.0f, at.y),
                                                      a->yaw, kCityUnitBase | c.id)) {
                c.people.push_back(p->id);
                Crew::Job j;
                j.stage = k < 2 ? int(SawTo) : int(FeedTo);
                c.jobs.push_back(j);
                c.dragging.push_back(0);
            }
        }
        if (c.people.empty())
            leave();
        return;
    }

    const size_t onJob = tendCrew(c, people, flat(a->position));
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.lostCrew > 45.0f || c.people.empty()) {
        leave();
        return;
    }
    c.dragging.resize(c.people.size(), 0);
    // The tree as it lies now (a storm's own clearing may have taken it).
    weather::Downed* tree = m_storm ? m_storm->downedById(c.stormTarget) : nullptr;
    if (!tree && !c.stormDone) {
        c.stormDone = true;
        m_stormClaimed.erase(c.stormJob);
        c.work = 1.0f;
    }
    const glm::vec3 infeed = chipperInfeed(tPos, tRot, a->halfLength);
    const glm::vec2 infeedStand = flat(infeed) - fwd * 1.1f - g.out * 0.2f;
    const glm::vec2 rearDoor = flat(tPos) - fwd * (a->halfLength - 0.6f) - g.out * (a->halfWidth + 0.5f);
    const glm::vec2 cabDoor = flat(tPos) + fwd * (a->halfLength - 1.4f) - g.out * (a->halfWidth + 0.5f);
    // Where the saws are cutting: from the crown back to the butt (limbing to 0.5, then bucking).
    // (Limbing takes the crown back to the bare trunk, 0.58 of the way up; bucking then works back to the butt.)
    const float frac = c.work < 0.5f ? 1.0f - 0.42f * (c.work / 0.5f) : 0.58f * (1.0f - (c.work - 0.5f) / 0.5f);
    const glm::vec2 cut = glm::mix(flat(c.treeFoot), flat(c.treeTop), std::max(0.05f, frac));
    glm::vec2 along = flat(c.treeTop) - flat(c.treeFoot);
    along = glm::length(along) > 0.1f ? glm::normalize(along) : glm::vec2(1.0f, 0.0f);
    const glm::vec2 across(-along.y, along.x);
    const bool windy = m_wind > stormWindCap;
    const float size = std::clamp(c.treeRadius / 0.22f, 0.6f, 2.2f);
    // The rounds go to the parkway, in a row along the kerb level with the tree.
    const float treeAlong = glm::dot(glm::mix(flat(c.treeFoot), flat(c.treeTop), 0.5f) - g.from, g.drive);

    int sawing = 0;
    bool anyLeft = false;
    for (size_t i = 0; i < c.people.size(); ++i) {
        Pedestrian* p = people.find(c.people[i]);
        Crew::Job& j = c.jobs[i];
        if (p && (j.stage == SawDone || j.stage == FeedDone)) {
            p->hidden = true;
            continue;
        }
        anyLeft = true;
        if (!working(p)) {
            c.dragging[i] = 0;
            continue;
        }
        j.time += dt;
        const float side = (i % 2 == 0) ? 1.0f : -1.0f;
        switch (j.stage) {
        // ---- Sawyers ----
        case SawTo: {
            // The saw from the truck's box, then out to the cut.
            const glm::vec2 spot = cut + across * (1.15f * side);
            goTo(*p, spot, 1.5f, 0.5f);
            p->orders.hasFace = false;
            doing(*p, Pedestrian::Action::None);
            if (near(*p, spot, 0.7f) || j.time > 45.0f) {
                j.stage = Saw;
                j.time = 0.0f;
                j.count = 0;
            }
            break;
        }
        case Saw: {
            if (c.stormDone || c.work >= 1.0f) {
                j.stage = SawStow;
                j.time = 0.0f;
                j.count = 0;
                break;
            }
            // Keeps up with the cut as it moves back along the trunk.
            const glm::vec2 spot = cut + across * (1.15f * side);
            if (!near(*p, spot, 1.0f))
                goTo(*p, spot, 1.2f, 0.4f);
            faceTo(*p, glm::vec3(cut.x, people.groundHeight(w, cut) + 0.5f, cut.y));
            // A gale: the saws stop, they stand off and wait.
            j.count = windy ? 0 : (j.time > 1.5f ? 1 : 0); // (a pull on the cord, then it's running)
            doing(*p, Pedestrian::Action::Work, j.count ? motion::Activity::Sweep : motion::Activity::Wait);
            if (j.count && near(*p, spot, 1.6f))
                ++sawing;
            break;
        }
        case SawStow:
            goTo(*p, rearDoor, 1.4f, 0.5f);
            p->orders.hasFace = false;
            doing(*p, Pedestrian::Action::None);
            if (near(*p, rearDoor, 0.7f) || j.time > 40.0f) {
                j.stage = SawBoard;
                j.time = 0.0f;
            }
            break;
        case SawBoard:
            if (c.conesOut > 0 || c.chipperOn) {
                doing(*p, Pedestrian::Action::None, motion::Activity::Wait);
                break;
            }
            goTo(*p, cabDoor, 1.5f, 0.5f);
            if (near(*p, cabDoor, 0.7f) || j.time > 40.0f) {
                p->hidden = true;
                j.stage = SawDone;
            }
            break;

        // ---- The feeder ----
        case FeedTo:
            // The chipper started first: the clutch in, the drum up to speed.
            if (!c.chipperOn) {
                goTo(*p, infeedStand, 1.5f, 0.5f);
                doing(*p, Pedestrian::Action::None);
                if (near(*p, infeedStand, 0.8f) || j.time > 30.0f) {
                    c.chipperOn = true;
                    j.time = 0.0f;
                }
                break;
            }
            if (c.conesOut < int(c.coneSpots.size())) {
                // ... and the cones out while it spins up.
                const glm::vec2 spot = c.coneSpots[size_t(c.conesOut)];
                goTo(*p, spot, 1.6f, 0.6f);
                doing(*p, Pedestrian::Action::None);
                if (near(*p, spot, 0.8f) || j.time > 30.0f) {
                    ++c.conesOut;
                    j.time = 0.0f;
                }
                break;
            }
            j.stage = FeedGrab;
            j.time = 0.0f;
            break;
        case FeedGrab: {
            if (c.work >= 0.5f || c.stormDone) {
                j.stage = c.stormDone ? FeedRake : FeedRound;
                j.time = 0.0f;
                break;
            }
            // Brush the saws have cut: just behind them toward the crown.
            const glm::vec2 brush = glm::mix(cut, flat(c.treeTop), 0.35f) + across * 0.8f;
            goTo(*p, brush, 1.6f, 0.6f);
            faceTo(*p, glm::vec3(brush.x, people.groundHeight(w, brush), brush.y));
            doing(*p, near(*p, brush, 1.0f) ? Pedestrian::Action::Kneel : Pedestrian::Action::None);
            if ((near(*p, brush, 1.0f) && j.time > 2.5f) || j.time > 30.0f) {
                j.stage = FeedDrag;
                j.time = 0.0f;
                c.dragging[i] = 1;
            }
            break;
        }
        case FeedDrag:
            // Butt first, walking backwards toward the chipper with the limbs trailing.
            goTo(*p, infeedStand, 1.1f, 0.5f);
            doing(*p, Pedestrian::Action::Drag);
            if (near(*p, infeedStand, 0.8f) || j.time > 40.0f) {
                j.stage = FeedPush;
                j.time = 0.0f;
            }
            break;
        case FeedPush:
            // Into the infeed, then step back and turn away (the feed wheels take it).
            faceTo(*p, infeed);
            doing(*p, Pedestrian::Action::Carry);
            if (j.time > 1.6f) {
                c.dragging[i] = 0;
                c.infeed = 1.0f;
                j.stage = FeedGrab;
                j.time = 0.0f;
            }
            break;
        case FeedRound: {
            if (c.stormDone || c.work >= 1.0f) {
                j.stage = FeedRake;
                j.time = 0.0f;
                break;
            }
            // Waits by the cut for the next round to come off.
            const glm::vec2 spot = cut - along * 1.2f + across * 1.4f;
            goTo(*p, spot, 1.4f, 0.6f);
            faceTo(*p, glm::vec3(cut.x, people.groundHeight(w, cut), cut.y));
            doing(*p, Pedestrian::Action::None, motion::Activity::Wait);
            if (j.count < int(m_logRounds.size()) && j.time > 3.0f) {
                j.stage = FeedRoll;
                j.time = 0.0f;
            }
            break;
        }
        case FeedRoll: {
            // Rolls the round to the parkway (kneeling behind it, pushing).
            const float k = std::min(1.0f, j.time / 6.0f);
            const glm::vec2 kerb = g.kerb(std::clamp(treeAlong + float(j.count % 8) * 0.8f - 3.0f, 1.0f, g.length() - 1.0f), 1.1f);
            goTo(*p, kerb + g.out * 0.9f, 1.0f, 0.5f);
            doing(*p, Pedestrian::Action::Kneel);
            if (k >= 1.0f || near(*p, kerb + g.out * 0.9f, 0.8f)) {
                ++j.count;
                j.stage = FeedRound;
                j.time = 0.0f;
            }
            break;
        }
        case FeedRake: {
            // Rakes the twigs and sawdust off the road, then gets the cones and shuts the chipper down.
            const glm::vec2 spot = glm::mix(flat(c.treeFoot), flat(c.treeTop), std::fmod(j.time * 0.05f, 1.0f));
            if (j.time < 16.0f) {
                goTo(*p, spot, 0.8f, 0.5f);
                doing(*p, Pedestrian::Action::Work, motion::Activity::Rake);
                break;
            }
            doing(*p, Pedestrian::Action::None);
            c.chipperOn = false;
            if (c.conesOut > 0) {
                const glm::vec2 cone = c.coneSpots[size_t(c.conesOut - 1)];
                goTo(*p, cone, 1.6f, 0.6f);
                if (near(*p, cone, 0.8f) || j.time > 70.0f) {
                    --c.conesOut;
                    j.time = 16.0f;
                }
                break;
            }
            j.stage = FeedBoard;
            j.time = 0.0f;
            break;
        }
        case FeedBoard:
            goTo(*p, cabDoor, 1.5f, 0.5f);
            doing(*p, Pedestrian::Action::None);
            if (near(*p, cabDoor, 0.7f) || j.time > 40.0f) {
                p->hidden = true;
                j.stage = FeedDone;
            }
            break;
        default: break;
        }
    }

    // The work: the saws through the crown (the chipper eats the brush as fast as it comes), then
    // the trunk in rounds about as long as they are thick (a man can roll one).
    if (!c.stormDone && tree && sawing > 0) {
        const float before = c.work;
        c.work = std::min(1.0f, c.work + dt * float(sawing) / (2.0f * 105.0f * size));
        if (c.work >= 0.5f) {
            const float roundLen = std::clamp(c.treeRadius * 2.4f, 0.45f, 0.9f);
            const float trunk = std::max(glm::length(flat(c.treeTop) - flat(c.treeFoot)) * 0.58f, 1.0f);
            const float step = 0.5f * roundLen / trunk; // work per round
            const int was = before < 0.5f ? 0 : int((before - 0.5f) / step), now = int((c.work - 0.5f) / step);
            for (int k = was; k < now && m_logRounds.size() < 120; ++k) {
                LogRound r;
                const float at = std::clamp(treeAlong + float(int(m_logRounds.size()) % 8) * 0.8f - 3.0f, 1.0f, g.length() - 1.0f);
                const glm::vec2 kerb = g.kerb(at, 1.1f);
                r.at = glm::vec3(kerb.x, people.groundHeight(w, kerb), kerb.y);
                r.radius = std::clamp(c.treeRadius * (1.0f - 0.25f * float(k) * step), 0.12f, 0.6f);
                r.length = roundLen;
                r.yaw = std::atan2(g.drive.x, g.drive.y) + 1.5707963f; // across the parkway
                r.placed = m_clock;
                m_logRounds.push_back(r);
                ++m_logDrops;
            }
        }
        m_storm->setWorked(c.stormTarget, c.work);
        if (c.work >= 1.0f)
            stormFinish(c); // the stump's all that's left
    }
    // The chipper: brush in the infeed chewed through in a few seconds, the chips into the box.
    c.infeed = std::max(0.0f, c.infeed - dt / 4.5f);
    if (c.chipperOn && c.infeed > 0.0f)
        c.chipBox = std::min(1.0f, c.chipBox + dt * 0.002f);

    if (!anyLeft && c.conesOut <= 0) {
        for (uint32_t id : c.people)
            people.remove(id);
        c.people.clear();
        c.jobs.clear();
        stormRelease(c);
        c.phase = Crew::Phase::Leaving;
        a->hold = false;
        return;
    }
    // The lane's coned off round the truck and the chipper.
    const float a0 = std::min(glm::dot(c.coneSpots.front() - g.from, g.drive), c.along - a->halfLength - 5.0f) - 1.0f;
    const float a1 = std::max(glm::dot(c.coneSpots.back() - g.from, g.drive), c.along + a->halfLength) + 0.5f;
    WorkZone z;
    z.forward = g.drive;
    z.centre = g.lane(0.5f * (a0 + a1));
    z.halfLength = 0.5f * (a1 - a0);
    z.halfWidth = 1.5f;
    m_workZones.push_back(z);
}

// ---- ComEdy on storm work ----------------------------------------------------------------

bool CityServices::startStormLine(const World& w, TrafficSystem& traffic, const weather::StormDamage& storm, const StormJob& job)
{
    if (m_lineModel < 0)
        return false;
    // The pole the truck works at.
    glm::vec3 base(0.0f);
    if (job.kind == JK::Transformer) {
        base = glm::vec3(job.at.x, 0.0f, job.at.z);
    } else {
        const weather::DownedSpan* sp = spanById(storm, job.span);
        if (!sp)
            return false;
        const weather::Downed* downA = poleDownAt(storm, sp->a);
        const weather::Downed* downB = poleDownAt(storm, sp->b);
        if (job.kind == JK::Restring && (downA || downB))
            base = downA ? sp->a : sp->b; // a new pole to stand there first
        else if (!downA && !downB)
            base = glm::length(flat(sp->a) - flat(sp->ground)) < glm::length(flat(sp->b) - flat(sp->ground)) ? sp->a : sp->b;
        else
            base = downA ? sp->b : sp->a;
    }
    Crew& c = newCrew(CrewKind::LineCrew);
    c.stormJob = job.id;
    c.stormKind = uint8_t(job.kind);
    c.stormSpan = job.span;
    c.stormAt = job.at;
    c.pole.id = job.span;
    if (!parkStormLine(w, c, traffic, nullptr, base)) {
        m_crews.pop_back();
        return false;
    }
    m_stormClaimed.insert(job.id);
    return true;
}

// Where the bucket truck parks for a pole at `base` (the lane beside it, the turret level with
// the pole), and off it goes: a new truck when `a` is null, else the same one driving on.
bool CityServices::parkStormLine(const World& w, Crew& c, TrafficSystem& traffic, TrafficAgent* a, glm::vec3 base)
{
    Face f;
    if (!nearestLane(w, {flat(base)}, f, 12.0f))
        return false;
    const FaceGeometry g = faceGeometry(w, f);
    const float len = g.length();
    const float truckHalf = 4.35f;
    const float along = glm::dot(flat(base) - g.from, g.drive);
    const float centre = std::clamp(along - 1.0f + 3.05f, truckHalf + 1.0f, len - truckHalf - 1.0f);
    if (len < 2.0f * truckHalf + 2.0f)
        return false;
    const glm::vec2 target = g.lane(centre);
    if (glm::length(target - flat(base)) > 11.0f)
        return false;
    if (!a) {
        a = traffic.spawnService(w, m_lineModel, 0, target - g.drive * 170.0f, target, kCityUnitBase | c.id);
        if (!a)
            return false;
    }
    c.agent = a->id;
    c.face = f;
    c.along = centre;
    c.pole.base = base;
    c.pole.top = base + glm::vec3(0.0f, 10.4f, 0.0f);
    c.coneSpots.clear();
    const float rear = centre - truckHalf, laneOut = g.kerbToLane + 1.5f;
    for (int k = 0; k < 3; ++k) {
        const float a2 = rear - 12.0f + float(k) * 5.0f;
        const float lateral = g.kerbToLane - 0.8f + (laneOut - (g.kerbToLane - 0.8f)) * float(k + 1) / 3.0f;
        c.coneSpots.push_back(g.from + g.drive * std::max(0.5f, a2) + g.out * lateral);
    }
    c.coneSpots.push_back(g.from + g.drive * (centre + truckHalf + 1.5f) + g.out * laneOut);
    c.phase = Crew::Phase::Driving;
    c.phaseTime = 0.0f;
    a->hold = false;
    a->arrived = false;
    a->lightsOn = true;
    a->orders.speedCap = 11.0f;
    a->orders.pullOver = 0.0f;
    traffic.setDestination(w, *a, target, true);
    return true;
}

void CityServices::stepStormLine(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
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
        stormRelease(c);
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
    c.phaseTime += dt;
    // What's there now: the span (MakeSafe, Restring), the pole down at the truck's end.
    const weather::DownedSpan* sp = m_storm ? spanById(*m_storm, c.stormSpan) : nullptr;
    const JK kind = JK(c.stormKind);
    weather::Downed* down = nullptr;
    if (m_storm && kind == JK::Restring)
        if (const weather::Downed* d = poleDownAt(*m_storm, c.pole.base))
            down = m_storm->downedById(d->id);
    if (c.phase == Crew::Phase::Driving) {
        if (!a->arrived && !(c.phaseTime > 150.0f && a->speed < 0.5f && glm::length(flat(a->position) - flat(c.pole.base)) < 30.0f))
            return;
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        if (m_storm)
            m_storm->setCrewed(c.stormJob, true);
        c.bucketAt = tPos + tRot * boomBucketFloor(BoomShape{}, boomStowed());
        for (int k = 0; k < 2; ++k) {
            const glm::vec2 at = flat(a->position) + fwd * (2.2f - float(k) * 0.8f) - g.out * (a->halfWidth + 0.5f);
            if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(ResponderLook::Lineworker),
                                                      glm::vec3(at.x, 0.0f, at.y), a->yaw, kCityUnitBase | c.id)) {
                c.people.push_back(p->id);
                Crew::Job j;
                j.stage = k == 0 ? int(SLToBucket) : int(SLGround);
                c.jobs.push_back(j);
            }
        }
        if (c.people.empty())
            leave();
        return;
    }
    const size_t onJob = tendCrew(c, people, flat(a->position));
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.lostCrew > 45.0f || c.people.empty()) {
        leave();
        return;
    }
    // The job went (cleared by the storm's own clock, or by another crew): wrap up.
    if (!c.stormDone && m_storm && !m_storm->job(c.stormJob)) {
        c.stormDone = true;
        m_stormClaimed.erase(c.stormJob);
    }
    const bool windy = m_wind > stormWindCap;
    // Where the bucket should be: by the standing pole's crossarm, or on the fallen pole's winch
    // point while it's stood up (the jib's line hangs a metre under the bucket).
    glm::vec3 aim = bucketBeside(c.pole.top, flat(tPos));
    if (kind == JK::Transformer)
        aim = bucketBeside(c.stormAt + glm::vec3(0.0f, 1.3f, 0.0f), flat(tPos));
    if (down)
        aim = hookPoint(*down) + glm::vec3(0.0f, 1.2f, 0.0f);
    {
        const glm::vec3 d = aim - c.bucketAt;
        const float l = glm::length(d), stepLen = dt * 1.1f;
        c.bucketAt = l <= stepLen ? aim : c.bucketAt + d * (stepLen / l);
        const glm::vec3 local = glm::inverse(tRot) * (c.bucketAt - tPos);
        c.boomUp = boomReach(BoomShape{}, local);
        c.boomSet = true;
    }
    bool lineDone = false, anyUp = false;
    for (size_t i = 0; i < c.jobs.size(); ++i) {
        if (c.jobs[i].stage >= SLOut && c.jobs[i].stage <= SLDone)
            lineDone = true;
        if (c.jobs[i].stage >= SLToBucket && c.jobs[i].stage <= SLDown)
            anyUp = true;
    }
    if (!anyUp && !lineDone)
        lineDone = true;
    const BoomShape shape;
    auto bucketWorld = [&] { return tPos + tRot * boomBucketFloor(shape, c.boom); };
    const glm::vec2 rearDoor = flat(tPos) - fwd * (a->halfLength - 0.4f) - g.out * (a->halfWidth + 0.45f);
    const glm::vec2 cabDoor = flat(a->position) + fwd * (a->halfLength - 1.4f) - g.out * (a->halfWidth + 0.5f);
    // The groundman watches from the pole's foot; with a pole going up he guides its butt; with
    // wires down he stands guard by their ends (live or not, nobody walks into them).
    glm::vec2 watchSpot = flat(c.pole.base) + glm::normalize(flat(tPos) - flat(c.pole.base) + glm::vec2(0.001f)) * 1.6f;
    if (down)
        watchSpot = flat(down->foot()) - down->dir * 1.0f;
    else if (sp && kind == JK::MakeSafe)
        watchSpot = flat(sp->ground) + glm::normalize(flat(tPos) - flat(sp->ground) + glm::vec2(0.001f)) * 4.0f;

    bool coneWorker = false;
    for (size_t i = 0; i < c.people.size(); ++i)
        if (c.jobs[i].stage >= SLGround && c.jobs[i].stage <= SLPickUp && working(people.find(c.people[i])))
            coneWorker = true;

    bool allAboard = true;
    for (size_t i = 0; i < c.people.size(); ++i) {
        Pedestrian* p = people.find(c.people[i]);
        Crew::Job& j = c.jobs[i];
        if (p && (j.stage == SLGroundDone || j.stage == SLDone)) {
            p->hidden = true;
            continue;
        }
        if (!working(p)) {
            if (p) {
                p->riding = false;
                p->raised = 0.0f;
            }
            allAboard = false;
            continue;
        }
        j.time += dt;
        switch (j.stage) {
        case SLGround: {
            if (c.conesOut >= int(c.coneSpots.size())) {
                j.stage = SLWatch;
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
        case SLWatch:
            goTo(*p, watchSpot, 1.4f, 0.5f);
            if (down) {
                faceTo(*p, down->foot() + glm::vec3(0.0f, 0.8f, 0.0f));
                doing(*p, Pedestrian::Action::Carry); // hands on the butt, walking it into the hole
            } else if (kind == JK::Restring && c.work > 0.0f) {
                faceTo(*p, c.pole.top);
                doing(*p, Pedestrian::Action::Work, motion::Activity::Hammer); // pulling up the new conductor on the hand line
            } else {
                faceTo(*p, kind == JK::Transformer ? c.stormAt : c.pole.top);
                doing(*p, Pedestrian::Action::None);
            }
            if (lineDone) {
                j.stage = SLPickUp;
                j.time = 0.0f;
            }
            break;
        case SLPickUp: {
            doing(*p, Pedestrian::Action::None);
            p->orders.hasFace = false;
            if (c.conesOut <= 0) {
                j.stage = SLBoard;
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
        case SLBoard:
            goTo(*p, cabDoor, 1.6f, 0.5f);
            if (near(*p, cabDoor, 0.7f) || j.time > 40.0f) {
                p->hidden = true;
                j.stage = SLGroundDone;
            }
            break;

        case SLToBucket:
            goTo(*p, rearDoor, 1.5f, 0.45f);
            p->orders.hasFace = false;
            doing(*p, windy ? Pedestrian::Action::None : Pedestrian::Action::None, windy ? motion::Activity::Wait : motion::Activity::None);
            if (!windy && (near(*p, rearDoor, 0.6f) || (j.time > 20.0f && near(*p, rearDoor, 3.0f)) || j.time > 45.0f)) {
                j.stage = SLUp;
                j.time = 0.0f;
            }
            break;
        case SLUp:
        case SLRaise:
        case SLWork:
        case SLDown: {
            const glm::vec3 floor = bucketWorld();
            p->riding = true;
            p->orders.hasGoal = false;
            p->velocity = glm::vec2(0.0f);
            p->position = floor;
            p->raised = std::max(0.0f, floor.y - people.groundHeight(w, flat(floor)));
            if (j.stage == SLUp) {
                faceTo(*p, aim + glm::vec3(0.0f, 1.0f, 0.0f));
                doing(*p, Pedestrian::Action::None);
                if (c.outriggers >= 1.0f)
                    c.lift = std::min(1.0f, c.lift + dt / 20.0f);
                if (c.lift >= 1.0f && glm::length(c.bucketAt - aim) < 0.3f) {
                    j.stage = down ? SLRaise : SLWork;
                    j.time = 0.0f;
                }
            } else if (j.stage == SLRaise) {
                // The winch takes the new pole up by its upper third, the groundman walking the butt in.
                doing(*p, Pedestrian::Action::Work, motion::Activity::DirectTraffic); // (working the levers, signalling below)
                if (!down) {
                    j.stage = SLWork;
                    j.time = 0.0f;
                    break;
                }
                faceTo(*p, hookPoint(*down));
                if (j.time > 4.0f && !windy) {
                    const float ang = std::max(0.0f, down->angle - dt * 0.034f);
                    m_storm->raisePole(down->id, ang);
                    if (ang <= 0.0f) {
                        m_storm->raisePole(down->id, 0.0f);
                        ++m_polesStood;
                        j.stage = SLWork;
                        j.time = 0.0f;
                    }
                }
            } else if (j.stage == SLWork) {
                faceTo(*p, (kind == JK::Transformer ? c.stormAt : c.pole.top) - glm::vec3(0.0f, 0.75f, 0.0f));
                const bool there = glm::length(c.bucketAt - aim) < 0.3f || down;
                doing(*p, Pedestrian::Action::Work, there && !windy ? motion::Activity::Hammer : motion::Activity::Wait);
                if (there && !windy && !c.stormDone)
                    c.work = std::min(1.0f, c.work + dt / (kind == JK::MakeSafe ? 35.0f : kind == JK::Transformer ? 75.0f : 70.0f));
                if (c.work >= 1.0f || c.stormDone) {
                    stormFinish(c);
                    // Made safe: the same crew stays on to restring the span if it can.
                    bool more = false;
                    if (kind == JK::MakeSafe && m_storm && c.jobsDone > 0)
                        for (const StormJob& o : m_storm->jobs())
                            if (o.kind == JK::Restring && o.span == c.stormSpan && !o.crewed && !m_stormClaimed.count(o.id)) {
                                c.stormJob = o.id;
                                c.stormKind = uint8_t(JK::Restring);
                                c.stormDone = false;
                                c.work = 0.0f;
                                m_stormClaimed.insert(o.id);
                                m_storm->setCrewed(o.id, true);
                                // The new pole goes where the old one fell (if it did, at the truck's end).
                                more = true;
                                if (sp)
                                    if (const weather::Downed* dd = poleDownAt(*m_storm, sp->a) ? poleDownAt(*m_storm, sp->a)
                                                                                                 : poleDownAt(*m_storm, sp->b)) {
                                        if (glm::length(flat(dd->base) - flat(tPos)) < 9.0f) {
                                            c.pole.base = dd->base;
                                            c.pole.top = dd->base + glm::vec3(0.0f, 10.4f, 0.0f);
                                        } else {
                                            // Out of the boom's reach: bucket down, cones in, and on
                                            // down the street to where it fell.
                                            c.relocate = true;
                                            c.pole.base = dd->base;
                                            more = false;
                                        }
                                    }
                                break;
                            }
                    j.stage = more ? SLUp : SLDown;
                    j.time = 0.0f;
                }
            } else {
                doing(*p, Pedestrian::Action::None);
                c.lift = std::max(0.0f, c.lift - dt / 18.0f);
                if (c.lift <= 0.0f) {
                    j.stage = SLOut;
                    j.time = 0.0f;
                    p->riding = false;
                    p->raised = 0.0f;
                    p->position = {rearDoor.x, people.groundHeight(w, rearDoor), rearDoor.y};
                }
            }
            break;
        }
        case SLOut:
            goTo(*p, rearDoor, 1.2f, 0.5f);
            doing(*p, Pedestrian::Action::None);
            if (j.time > 6.0f) {
                j.stage = SLBoard2;
                j.time = 0.0f;
            }
            break;
        case SLBoard2:
            goTo(*p, cabDoor, 1.5f, 0.5f);
            p->orders.hasFace = false;
            if (near(*p, cabDoor, 0.7f) || j.time > 40.0f) {
                p->hidden = true;
                j.stage = SLDone;
            }
            break;
        default: break;
        }
        if (j.stage != SLGroundDone && j.stage != SLDone)
            allAboard = false;
    }
    if (c.conesOut > 0 && !coneWorker && lineDone)
        for (size_t i = 0; i < c.people.size(); ++i) {
            Crew::Job& j = c.jobs[i];
            Pedestrian* p = people.find(c.people[i]);
            if (p && (j.stage == SLBoard2 || j.stage == SLDone || j.stage == SLGroundDone)) {
                p->hidden = false;
                j.stage = SLPickUp;
                j.time = 0.0f;
                allAboard = false;
                break;
            }
        }
    const bool stowed = c.lift <= 0.0f && lineDone;
    c.outriggers = stowed ? std::max(0.0f, c.outriggers - dt / 4.0f) : std::min(1.0f, c.outriggers + dt / 4.0f);
    c.boom = boomBetween(boomStowed(), c.boomUp, c.lift);
    if (allAboard && c.outriggers <= 0.0f) {
        for (uint32_t id : c.people)
            people.remove(id);
        c.people.clear();
        c.jobs.clear();
        c.conesOut = 0;
        if (c.relocate && !c.stormDone) {
            c.relocate = false;
            if (parkStormLine(w, c, traffic, a, c.pole.base))
                return;
        }
        c.relocate = false;
        stormRelease(c);
        c.phase = Crew::Phase::Leaving;
        a->hold = false;
        return;
    }
    const float a0 = std::min(glm::dot(c.coneSpots.front() - g.from, g.drive), c.along - 5.0f) - 1.0f;
    const float a1 = std::max(glm::dot(c.coneSpots.back() - g.from, g.drive), c.along + 5.0f) + 0.5f;
    WorkZone z;
    z.forward = g.drive;
    z.centre = g.lane(0.5f * (a0 + a1));
    z.halfLength = 0.5f * (a1 - a0);
    z.halfWidth = 1.5f;
    m_workZones.push_back(z);
}

// ---- Water Mismanagement -----------------------------------------------------------------

bool CityServices::startWaterCrew(const World& w, TrafficSystem& traffic, const StormJob& job)
{
    const bool pump = job.kind == JK::PumpOut;
    const int model = pump ? m_pumpModel : m_pickupModel;
    if (model < 0)
        return false;
    Face f;
    if (!nearestLane(w, {flat(job.at)}, f, pump ? 45.0f : 14.0f))
        return false;
    const FaceGeometry g = faceGeometry(w, f);
    const float len = g.length();
    const float hl = carCatalogue()[size_t(model)].length * 0.5f;
    const float along = glm::dot(flat(job.at) - g.from, g.drive);
    // The pump truck's back (its pump) toward the water; the pickup a car length short of the hole.
    const float centre = std::clamp(pump ? along + hl + 2.0f : along - hl - 3.5f, hl + 2.0f, len - hl - 1.0f);
    if (len < 2.0f * hl + 3.0f)
        return false;
    const glm::vec2 target = g.lane(centre);
    Crew& c = newCrew(pump ? CrewKind::WaterPump : CrewKind::Sewer);
    TrafficAgent* a = traffic.spawnService(w, model, 0, target - g.drive * 170.0f, target, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    c.face = f;
    c.along = centre;
    c.stormJob = job.id;
    c.stormKind = uint8_t(job.kind);
    c.stormTarget = job.target;
    c.stormAt = job.at;
    if (pump) {
        c.suctionEnd = flat(job.at);
        // Discharge: the nearest sewer inlet downstream, in the gutter a few metres behind the truck.
        c.dischargeEnd = g.kerb(std::clamp(centre - hl - 7.0f, 1.0f, len - 1.0f), -0.25f);
        const float rear = centre - hl, laneOut = g.kerbToLane + 1.5f;
        for (int k = 0; k < 3; ++k) {
            const float a2 = rear - 12.0f + float(k) * 5.0f;
            const float lateral = g.kerbToLane - 0.8f + (laneOut - (g.kerbToLane - 0.8f)) * float(k + 1) / 3.0f;
            c.coneSpots.push_back(g.from + g.drive * std::max(0.5f, a2) + g.out * lateral);
        }
    } else {
        // The hole and its lid: three cones round them.
        c.holeAt = flat(job.at);
        const weather::StormDamage::Mess* m = nullptr;
        if (m_storm)
            for (const auto& x : m_storm->messes())
                if (x.id == job.target)
                    m = &x;
        c.lidAt = thrownLid(c.holeAt, m ? m->key : 0u);
        for (int k = 0; k < 3; ++k) {
            const float ang = float(k) * 2.094f + 0.5f;
            c.coneSpots.push_back(c.holeAt + glm::vec2(std::cos(ang), std::sin(ang)) * 1.9f);
        }
    }
    m_stormClaimed.insert(job.id);
    a->lightsOn = true;
    a->orders.speedCap = 11.0f;
    a->orders.pullOver = 0.0f;
    traffic.setDestination(w, *a, target, true);
    return true;
}

void CityServices::stepWaterPump(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    auto leave = [&] {
        for (uint32_t id : c.people)
            if (Pedestrian* p = people.find(id)) {
                p->keep = false;
                if (p->state == Pedestrian::State::Responding) {
                    p->state = Pedestrian::State::Walking;
                    p->orders = {};
                    p->activity = motion::Activity::None;
                }
            }
        c.people.clear();
        c.jobs.clear();
        c.conesOut = 0;
        c.pumping = false;
        c.suctionOut = c.dischargeOut = 0.0f;
        stormRelease(c);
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
    c.phaseTime += dt;
    if (c.phase == Crew::Phase::Driving) {
        if (!a->arrived && !(c.phaseTime > 150.0f && a->speed < 0.5f && glm::length(flat(a->position) - flat(c.stormAt)) < 50.0f))
            return;
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        const ResponderLook looks[2] = {ResponderLook::WaterWorker, ResponderLook::WaterWorkerFemale};
        for (int k = 0; k < 2; ++k) {
            const glm::vec2 at = flat(a->position) + fwd * (2.2f - float(k) * 0.9f) - g.out * (a->halfWidth + 0.5f);
            if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(looks[k]), glm::vec3(at.x, 0.0f, at.y),
                                                      a->yaw, kCityUnitBase | c.id)) {
                c.people.push_back(p->id);
                Crew::Job j;
                j.stage = PumpLay;
                j.count = k; // 0 lays the suction hose, 1 the discharge
                c.jobs.push_back(j);
            }
        }
        if (c.people.empty())
            leave();
        return;
    }
    const size_t onJob = tendCrew(c, people, flat(a->position));
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.lostCrew > 45.0f || c.people.empty()) {
        leave();
        return;
    }
    if (!c.stormDone && m_storm && !m_storm->job(c.stormJob)) {
        c.stormDone = true; // (soaked away by itself)
        m_stormClaimed.erase(c.stormJob);
    }
    const glm::vec2 pumpAt = flat(tPos) - fwd * (a->halfLength + 0.3f);
    // How deep it still is where the suction hose lies.
    const float depth = m_floods ? m_floods->depthAt(c.suctionEnd) : 0.0f;
    bool allIn = true;
    for (size_t i = 0; i < c.people.size(); ++i) {
        Pedestrian* p = people.find(c.people[i]);
        Crew::Job& j = c.jobs[i];
        if (p && j.stage == PumpDone) {
            p->hidden = true;
            continue;
        }
        allIn = false;
        if (!working(p))
            continue;
        j.time += dt;
        const bool suction = j.count == 0;
        const glm::vec2 end = suction ? c.suctionEnd : c.dischargeEnd;
        float& laid = suction ? c.suctionOut : c.dischargeOut;
        switch (j.stage) {
        case PumpLay: {
            // Walks the hose out from the pump, paying it off the reel; the discharge man sets the
            // cones on his way.
            if (!suction && c.conesOut < int(c.coneSpots.size())) {
                const glm::vec2 spot = c.coneSpots[size_t(c.conesOut)];
                goTo(*p, spot, 1.6f, 0.6f);
                doing(*p, Pedestrian::Action::None);
                if (near(*p, spot, 0.8f) || j.time > 40.0f) {
                    ++c.conesOut;
                    j.time = 0.0f;
                }
                break;
            }
            goTo(*p, end, 1.1f, 0.6f);
            doing(*p, Pedestrian::Action::Carry);
            const float total = std::max(glm::length(end - pumpAt), 0.5f);
            laid = std::max(laid, std::clamp(1.0f - glm::length(flat(p->position) - end) / total, 0.0f, 1.0f));
            if (near(*p, end, 0.9f) || j.time > 60.0f) {
                laid = 1.0f;
                j.stage = PumpWatch;
                j.time = 0.0f;
            }
            break;
        }
        case PumpWatch: {
            // Both hoses down: the suction man primes it and starts the engine; they mind it (the
            // suction end off the bottom, the discharge in the inlet) until the street's clear.
            const glm::vec2 spot = suction ? c.suctionEnd + glm::normalize(pumpAt - c.suctionEnd + glm::vec2(0.001f)) * 1.2f
                                           : pumpAt - g.out * 1.4f;
            goTo(*p, spot, 1.2f, 0.6f);
            faceTo(*p, suction ? glm::vec3(c.suctionEnd.x, c.stormAt.y, c.suctionEnd.y) : glm::vec3(pumpAt.x, tPos.y + 1.4f, pumpAt.y));
            doing(*p, Pedestrian::Action::None, motion::Activity::Wait);
            if (c.suctionOut >= 1.0f && c.dischargeOut >= 1.0f && !c.pumping && !c.stormDone) {
                c.pumping = true;
                if (m_storm)
                    m_storm->setCrewed(c.stormJob, true); // (the flood sim pumps while the job's crewed)
            }
            if (c.pumping)
                c.pumped += dt / float(std::max<size_t>(1, c.people.size()));
            // Done: down to a film on the road, or it's run its time (what's left soaks away).
            const bool clear = c.pumping && c.pumped > 25.0f && (depth < 0.03f || c.pumped > 420.0f);
            if (clear && !c.stormDone)
                stormFinish(c);
            if (c.stormDone) {
                c.pumping = false;
                j.stage = PumpReel;
                j.time = 0.0f;
            }
            break;
        }
        case PumpReel: {
            // Walks back to the truck, the hose winding in behind.
            goTo(*p, pumpAt - g.out * 1.2f, 1.1f, 0.6f);
            doing(*p, Pedestrian::Action::Carry);
            const float total = std::max(glm::length(end - pumpAt), 0.5f);
            laid = std::min(laid, std::clamp(glm::length(flat(p->position) - pumpAt) / total, 0.0f, 1.0f));
            if (near(*p, pumpAt - g.out * 1.2f, 1.0f) || j.time > 60.0f) {
                laid = 0.0f;
                j.stage = PumpBoard;
                j.time = 0.0f;
            }
            break;
        }
        case PumpBoard: {
            if (c.conesOut > 0 && !suction) {
                const glm::vec2 spot = c.coneSpots[size_t(c.conesOut - 1)];
                goTo(*p, spot, 1.6f, 0.6f);
                doing(*p, Pedestrian::Action::None);
                if (near(*p, spot, 0.8f) || j.time > 40.0f) {
                    --c.conesOut;
                    j.time = 0.0f;
                }
                break;
            }
            const glm::vec2 door = flat(a->position) + fwd * (a->halfLength - 1.4f) + g.out * (suction ? 0.0f : 0.0f) -
                                   g.out * (a->halfWidth + 0.5f);
            goTo(*p, door, 1.5f, 0.5f);
            doing(*p, Pedestrian::Action::None);
            if (near(*p, door, 0.7f) || j.time > 40.0f) {
                p->hidden = true;
                j.stage = PumpDone;
            }
            break;
        }
        default: break;
        }
    }
    if (allIn) {
        for (uint32_t id : c.people)
            people.remove(id);
        c.people.clear();
        c.jobs.clear();
        stormRelease(c);
        c.phase = Crew::Phase::Leaving;
        a->hold = false;
        return;
    }
    if (!c.coneSpots.empty()) {
        const float a0 = std::min(glm::dot(c.coneSpots.front() - g.from, g.drive), c.along - a->halfLength - 4.0f) - 1.0f;
        const float a1 = c.along + a->halfLength + 0.5f;
        WorkZone z;
        z.forward = g.drive;
        z.centre = g.lane(0.5f * (a0 + a1));
        z.halfLength = 0.5f * (a1 - a0);
        z.halfWidth = 1.5f;
        m_workZones.push_back(z);
    }
}

void CityServices::stepSewer(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    auto leave = [&] {
        for (uint32_t id : c.people)
            if (Pedestrian* p = people.find(id)) {
                p->keep = false;
                if (p->state == Pedestrian::State::Responding) {
                    p->state = Pedestrian::State::Walking;
                    p->orders = {};
                    p->activity = motion::Activity::None;
                }
            }
        c.people.clear();
        c.jobs.clear();
        c.conesOut = 0;
        stormRelease(c);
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
    const glm::vec2 fwd = forwardOf(a->yaw);
    c.phaseTime += dt;
    if (c.phase == Crew::Phase::Driving) {
        if (!a->arrived && !(c.phaseTime > 150.0f && a->speed < 0.5f && glm::length(flat(a->position) - c.holeAt) < 30.0f))
            return;
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        if (m_storm)
            m_storm->setCrewed(c.stormJob, true);
        const glm::vec2 at = flat(a->position) + fwd * 1.0f - g.out * (a->halfWidth + 0.5f);
        if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(ResponderLook::WaterWorker),
                                                  glm::vec3(at.x, 0.0f, at.y), a->yaw, kCityUnitBase | c.id)) {
            c.people.push_back(p->id);
            Crew::Job j;
            j.stage = SewCones;
            c.jobs.push_back(j);
        }
        if (c.people.empty())
            leave();
        return;
    }
    const size_t onJob = tendCrew(c, people, flat(a->position));
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.lostCrew > 45.0f || c.people.empty()) {
        leave();
        return;
    }
    if (!c.stormDone && m_storm && !m_storm->job(c.stormJob)) {
        c.stormDone = true;
        m_stormClaimed.erase(c.stormJob);
    }
    weather::StormDamage::Mess* mess = m_storm && !c.stormDone ? m_storm->messById(c.stormTarget) : nullptr;
    const glm::vec2 door = flat(a->position) + fwd * (a->halfLength - 1.4f) - g.out * (a->halfWidth + 0.5f);
    bool done = true;
    for (size_t i = 0; i < c.people.size(); ++i) {
        Pedestrian* p = people.find(c.people[i]);
        Crew::Job& j = c.jobs[i];
        if (p && j.stage == SewDone) {
            p->hidden = true;
            continue;
        }
        done = false;
        if (!working(p))
            continue;
        j.time += dt;
        const glm::vec2 lidNow = glm::mix(c.lidAt, c.holeAt, mess ? mess->lidBack : 1.0f);
        switch (j.stage) {
        case SewCones: {
            if (c.conesOut >= int(c.coneSpots.size()) || c.stormDone) {
                j.stage = c.stormDone ? SewPickUp : SewHook;
                j.time = 0.0f;
                break;
            }
            const glm::vec2 spot = c.coneSpots[size_t(c.conesOut)];
            goTo(*p, spot, 1.5f, 0.6f);
            doing(*p, Pedestrian::Action::None);
            if (near(*p, spot, 0.8f) || j.time > 30.0f) {
                ++c.conesOut;
                j.time = 0.0f;
            }
            break;
        }
        case SewHook: {
            // The lid hook (a steel bar with a foot) into the lid's pick hole, on the far side of it.
            const glm::vec2 from = c.lidAt + glm::normalize(c.lidAt - c.holeAt + glm::vec2(0.001f)) * 0.75f;
            goTo(*p, from, 1.2f, 0.4f);
            faceTo(*p, glm::vec3(c.lidAt.x, c.stormAt.y, c.lidAt.y));
            doing(*p, Pedestrian::Action::Kneel);
            if ((near(*p, from, 0.6f) && j.time > 2.0f) || j.time > 30.0f) {
                j.stage = SewDrag;
                j.time = 0.0f;
            }
            break;
        }
        case SewDrag: {
            // Drags it across the road to the hole, stepping backwards.
            const float k = std::min(1.0f, j.time / 7.0f);
            if (mess)
                mess->lidBack = k * 0.92f;
            const glm::vec2 stand = lidNow + glm::normalize(c.lidAt - c.holeAt + glm::vec2(0.001f)) * 0.8f;
            p->position.x = stand.x;
            p->position.z = stand.y;
            p->orders.hasGoal = false;
            faceTo(*p, glm::vec3(lidNow.x, c.stormAt.y, lidNow.y));
            doing(*p, Pedestrian::Action::Drag);
            if (k >= 1.0f) {
                j.stage = SewSeat;
                j.time = 0.0f;
            }
            break;
        }
        case SewSeat:
            // Walks it the last bit over the hole and drops it in its frame: a heavy iron clank,
            // then stamps on it to seat it.
            faceTo(*p, glm::vec3(c.holeAt.x, c.stormAt.y, c.holeAt.y));
            doing(*p, Pedestrian::Action::Kneel);
            if (mess)
                mess->lidBack = std::min(1.0f, 0.92f + j.time * 0.05f);
            if (j.time > 1.6f && !c.stormDone) {
                ++m_lidClanks;
                stormFinish(c);
            }
            if (j.time > 4.0f) {
                j.stage = SewPickUp;
                j.time = 0.0f;
            }
            break;
        case SewPickUp: {
            doing(*p, Pedestrian::Action::None);
            p->orders.hasFace = false;
            if (c.conesOut <= 0) {
                j.stage = SewBoard;
                j.time = 0.0f;
                break;
            }
            const glm::vec2 spot = c.coneSpots[size_t(c.conesOut - 1)];
            goTo(*p, spot, 1.5f, 0.6f);
            if (near(*p, spot, 0.8f) || j.time > 30.0f) {
                --c.conesOut;
                j.time = 0.0f;
            }
            break;
        }
        case SewBoard:
            goTo(*p, door, 1.5f, 0.5f);
            if (near(*p, door, 0.7f) || j.time > 40.0f) {
                p->hidden = true;
                j.stage = SewDone;
            }
            break;
        default: break;
        }
    }
    if (done) {
        for (uint32_t id : c.people)
            people.remove(id);
        c.people.clear();
        c.jobs.clear();
        stormRelease(c);
        c.phase = Crew::Phase::Leaving;
        a->hold = false;
        return;
    }
    // A pickup at the kerb ahead of the cones: traffic goes round the lot.
    WorkZone z;
    z.forward = g.drive;
    const float a0 = std::min(c.along - a->halfLength, glm::dot(c.holeAt - g.from, g.drive) - 2.5f);
    const float a1 = std::max(c.along + a->halfLength, glm::dot(c.holeAt - g.from, g.drive) + 2.5f);
    z.centre = g.lane(0.5f * (a0 + a1));
    z.halfLength = 0.5f * (a1 - a0);
    z.halfWidth = 1.5f;
    m_workZones.push_back(z);
}

} // namespace sandbox::city
